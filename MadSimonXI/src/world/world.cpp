#include "world_internal.hpp"
#include "new_game_plus.hpp"

#include <algorithm>
#include <map>
#include <random>

#include "chaos/events.hpp"
#include "common/simon.h"
#include "utils/ent_utils.hpp"

using namespace World;

static std::vector<std::pair<cvar_t *, float>> gOptions; // With what is normal

void Option_t::Set(float value) const
{
	if (cvar && cvar->value != value)
		G::Engine.Cvar_SetValue(const_cast<char *>(cvar->name), value);
}

Option_t World::MakeOption(const char *name, const char *normal, bool is_kept)
{
	auto cvar = is_kept ? Settings::Register(name, normal) : G::Engine.pfnRegisterVariable(const_cast<char *>(name), const_cast<char *>(normal), 0);
	if (cvar)
		gOptions.push_back({ cvar, static_cast<float>(atof(normal)) });
	return { cvar };
}

void World::ResetAll()
{
	for (auto &&[cvar, normal] : gOptions)
		Option_t{ cvar }.Set(normal);
}

static Option_t gSpeed, gFreeze, gGravity, gFullbright;
static Option_t gFog, gFogRed, gFogGreen, gFogBlue, gFogDensity, gFogDistance;
static Option_t gWeather, gWeatherStrength;
static Option_t gLightRed, gLightGreen, gLightBlue, gLightRadius, gLightBright, gLightFlicker, gLightCarry;

bool World::IsTimeFrozen()
{
	return gFreeze.On() && (*P::gGlobals)->maxClients == 1;
}

bool World::IsFullbright()
{
	return gFullbright.On();
}

//
// Frozen time
//
// Simon is moved by his own commands, and everything else by one function of the
// engine. While time stands still, that function finds nothing that could move.
// Moments that were set for later are pushed back, so nobody catches up at once.
//

static void(__cdecl *orgPhysics)();

static void __cdecl hkPhysics()
{
	if (!IsTimeFrozen())
		return orgPhysics();

	struct Kept_t
	{
		edict_t *ent;
		int serial, movetype, flags;
		float nextthink;
		Vector velocity, basevelocity;
	};
	static std::vector<Kept_t> s_kept;
	s_kept.clear();

	const auto me = U::Ent::Get(1);
	const float passed = (*P::gGlobals)->frametime;

	for (int i = 2; me && i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);

		// What Simon carries goes on, or he could not use it.
		if (!ent || (ent->v.owner == me && ent->v.movetype == MOVETYPE_FOLLOW) || ent->v.aiment == me)
			continue;

		auto &&v = ent->v;
		s_kept.push_back({ ent, ent->serialnumber, v.movetype, v.flags, v.nextthink, v.velocity, v.basevelocity });

		v.movetype = MOVETYPE_NONE;
		v.nextthink = 0.0f;
		v.flags |= FL_BASEVELOCITY; // Or the engine adds it to the speed
	}

	orgPhysics();

	for (auto &&kept : s_kept)
	{
		if (kept.ent->free || kept.ent->serialnumber != kept.serial)
			continue;

		auto &&v = kept.ent->v;

		// Somebody may have been hit or removed meanwhile.
		v.flags = (v.flags & ~FL_BASEVELOCITY) | (kept.flags & FL_BASEVELOCITY);
		if (v.movetype == MOVETYPE_NONE)
			v.movetype = kept.movetype;
		if (v.velocity == kept.velocity)
			v.basevelocity = kept.basevelocity;
		if (v.nextthink == 0.0f)
		{
			// Doors count in a time of their own, which stands still already.
			const bool is_door = kept.movetype == MOVETYPE_PUSH;
			v.nextthink = kept.nextthink > 0.0f && !is_door ? kept.nextthink + passed : kept.nextthink;
		}

		// The pose on the screen is counted from this moment.
		if (v.animtime > 0.0f)
			v.animtime += passed;
	}
}

//
// Full brightness: the renderer of the game gets light maps that are all white.
//

static void(__cdecl *orgUploadLightmaps)(int base);

static void __cdecl hkUploadLightmaps(int base)
{
	if (gFullbright.On())
	{
		const Fixes::Module client(M::GetClient());

		// The first one is the light itself at half of its strength, the others
		// are what the bumps add to it.
		const bool is_base = base == *client.At<int>(0x1CBF70);
		const bool is_added = base == *client.At<int>(0x1CBF74);
		if (is_base || is_added)
			memset(client.At(0x1CC098), is_base ? 118 : 0, 64 * 128 * 128 * 3);
	}

	orgUploadLightmaps(base);
}

static void UpdateBrightness()
{
	static bool s_was_on;
	if (s_was_on != gFullbright.On() && orgUploadLightmaps)
	{
		s_was_on = gFullbright.On();
		*Fixes::Module(M::GetClient()).At<int>(0x1CBF7C) = 0; // They are made again
	}
}

//
// Fog
//

struct FogValues_t
{
	float color[3], start, end;
};

static void(__cdecl *orgRenderFog)();
static void(__cdecl *orgBlackFog)();

// The values of the map stay where they are, they are only not seen.
static void WithFog(void(__cdecl *draw)())
{
	if (!gFog.On())
		return draw();

	auto values = Fixes::Module(M::GetClient()).At<FogValues_t>(0x542B88);
	const FogValues_t before = *values;

	if (gFog.Value() == 1.0f)
		values->start = values->end = 0.0f;
	else
	{
		values->color[0] = gFogRed.Value() / 255.0f;
		values->color[1] = gFogGreen.Value() / 255.0f;
		values->color[2] = gFogBlue.Value() / 255.0f;
		values->end = max(gFogDistance.Value(), 50.0f);
		values->start = max(values->end * (1.0f - std::clamp(gFogDensity.Value(), 0.0f, 100.0f) / 100.0f), 1.0f);
	}

	draw();
	*values = before;
}

static void __cdecl hkRenderFog() { WithFog(orgRenderFog); }
static void __cdecl hkBlackFog() { WithFog(orgBlackFog); }

//
// Lamps that the player has put somewhere. They stay on their map as long as the
// game runs.
//

namespace // Other files have a Lamp_t as well
{
	struct Lamp_t
	{
		Vector origin;
		Color color;
		float radius, flicker;
	};
}

static std::map<std::string, std::vector<Lamp_t>> gLamps;

static std::vector<Lamp_t> &LampsHere()
{
	return gLamps[U::Ent::Str((*P::gGlobals)->mapname)];
}

int World::LightCount()
{
	return static_cast<int>(LampsHere().size());
}

static Lamp_t MakeLamp(const Vector &origin)
{
	const float bright = gLightBright.Value() / 100.0f;
	auto part = [=](const Option_t &option) { return static_cast<BYTE>(std::clamp(option.Value() * bright, 0.0f, 255.0f)); };
	return { origin, Color(part(gLightRed), part(gLightGreen), part(gLightBlue)), gLightRadius.Value(), gLightFlicker.Value() / 100.0f };
}

static void AddLamp_f()
{
	constexpr size_t Most = 24; // As many as the light pass can take

	auto &&lamps = LampsHere();
	if (lamps.size() >= Most)
	{
		G::Engine.Con_Printf("There are %d lights already, remove one first.\n", static_cast<int>(Most));
		return;
	}

	// A bit in front of the wall, so it is lit as well.
	auto &&simon = CSimon::Instance();
	const Vector eyes = simon.GetEyes(), end = simon.GetViewTraceEnd();
	const Vector way = end - eyes;
	lamps.push_back(MakeLamp(way.Length() > 40.0f ? end - way.Normalize() * 24.0f : eyes));
}

static std::vector<Lamp_t>::iterator NearestLamp()
{
	auto &&lamps = LampsHere();
	const Vector end = CSimon::Instance().GetViewTraceEnd();
	return std::min_element(lamps.begin(), lamps.end(), [&](auto &&a, auto &&b) { return (a.origin - end).Length() < (b.origin - end).Length(); });
}

static void RemoveLamp_f()
{
	if (auto lamp = NearestLamp(); lamp != LampsHere().end())
		LampsHere().erase(lamp);
}

static void ChangeLamp_f()
{
	if (auto lamp = NearestLamp(); lamp != LampsHere().end())
		*lamp = MakeLamp(lamp->origin);
}

static void ClearLamps_f()
{
	LampsHere().clear();
}

static void DrawLamps()
{
	constexpr int Slot = 7400;

	const float now = G::Engine.GetClientTime();
	auto show = [=](int i, const Lamp_t &lamp)
	{
		float radius = lamp.radius;
		if (lamp.flicker > 0.0f)
		{
			// Two waves that never meet look like a bad bulb.
			const float wave = sinf(now * 13.0f + i * 1.7f) * sinf(now * 31.0f + i * 0.9f);
			radius *= 1.0f - lamp.flicker * (wave > 0.35f ? 0.8f : 0.12f * fabsf(wave));
		}
		Chaos::Light(Slot + i, lamp.origin, radius, lamp.color, 0.1f);
	};

	int i = 0;
	for (auto &&lamp : LampsHere())
		show(i++, lamp);

	if (gLightCarry.On())
		show(i, MakeLamp(CSimon::Instance().GetEyes() - Vector(0.0f, 0.0f, 10.0f)));
}

//

void World::AddFrame()
{
	using Chaos::gFrame;

	gFrame = {};

	if (gSpeed.Value() != 100.0f)
		gFrame.timescale = std::clamp(gSpeed.Value(), 10.0f, 300.0f) / 100.0f;

	if (gGravity.Value() != 100.0f)
		Chaos::HoldVar("sv_gravity", Chaos::OwnValue("sv_gravity") * std::clamp(gGravity.Value(), 0.0f, 300.0f) / 100.0f);

	if (gWeather.On())
	{
		gFrame.weather = std::clamp(static_cast<int>(gWeather.Value()), 1, 5);
		gFrame.weather_strength = gWeatherStrength.Value() / 100.0f;
	}

	DrawLamps();
	Camera::AddFrame();
}

static Option_t gItems, gEnemies;
static bool gRestored;
static int gMoved[2];

// Swap existing entities. Their model, class, ammo and AI remain intact.
static bool Eligible(edict_t *ent, bool enemies)
{
	if (!ent || !ent->pvPrivateData)
		return false;
	const auto &v = ent->v;
	if (v.owner || v.targetname || v.target || v.globalname || (v.effects & EF_NODRAW)
		|| (v.flags & (FL_KILLME | FL_CLIENT)) || v.solid == SOLID_NOT || !v.modelindex)
		return false;

	const char *name = U::Ent::Str(v.classname);
	if (enemies)
		return v.movetype == MOVETYPE_STEP && Chaos::IsMonster(ent) && !Chaos::IsBoss(ent)
			&& !(v.spawnflags & 1) && !v.enemy && !v.aiment;
	// Quest scripts, puzzle items, phones, keys and the doctor's pistol stay put.
	return v.solid == SOLID_TRIGGER && (!strncmp(name, "ammo_", 5) || !strcmp(name, "weapon_syringe")
		|| !strcmp(name, "weapon_medkit") || !strcmp(name, "weapon_flare") || !strcmp(name, "weapon_glock")
		|| !strcmp(name, "weapon_shotgun") || !strcmp(name, "weapon_m16") || !strcmp(name, "weapon_rifle")
		|| !strcmp(name, "weapon_vp70") || !strcmp(name, "weapon_revolver") || !strcmp(name, "weapon_nightstick"));
}

static int Shuffle(bool enemies, edict_t *base, int count)
{
	std::vector<edict_t *> pool;
	for (int i = 2; i < count; ++i)
		if (!base[i].free && Eligible(base + i, enemies))
			pool.push_back(base + i);

	static std::mt19937 rng(GetTickCount());
	std::shuffle(pool.begin(), pool.end(), rng);
	int moved = 0;
	while (pool.size() > 1)
	{
		auto a = pool.back();
		pool.pop_back();
		auto it = std::find_if(pool.begin(), pool.end(), [=](edict_t *b) {
			if (a->v.classname == b->v.classname && a->v.modelindex == b->v.modelindex)
				return false;
			// Both enemies must fit in the exact space previously occupied.
			if (enemies && (a->v.mins != b->v.mins || a->v.maxs != b->v.maxs))
				return false;
			return (a->v.origin - b->v.origin).Length() > 32;
		});
		if (it == pool.end())
			continue;
		auto b = *it;
		pool.erase(it);
		const Vector origin = a->v.origin;
		G::Server.pfnSetOrigin(a, b->v.origin);
		G::Server.pfnSetOrigin(b, origin);
		moved += 2;
	}
	gMoved[enemies] = moved;
	G::Engine.Con_Printf("Remixed %d %s positions.\n", moved, enemies ? "enemy" : "item");
	return moved;
}

void World::MarkRestored() { gRestored = true; }
bool World::IsRestored() { return gRestored; }

void World::Place(edict_t *base, int count, int clients)
{
	if (clients == 1 && !gRestored)
	{
		if (gItems.On()) Shuffle(false, base, count);
		if (gEnemies.On() || NewGamePlus::MovesEnemies()) Shuffle(true, base, count);
	}
	gRestored = false;
}

static void Reshuffle()
{
	if (!CSimon::Instance().IsValid() || (*P::gGlobals)->maxClients != 1)
		return;
	const bool enemies = !strcmp(G::Engine.Cmd_Argv(1), "enemies");
	Shuffle(enemies, *P::sv_edicts, U::Ent::Count());
}

static void *StoryPlayer()
{
	auto me = CSimon::Instance().GetEntity();
	if (!me || !me->pvPrivateData || (*P::gGlobals)->maxClients != 1)
		return nullptr;
	const auto map = U::Ent::Str((*P::gGlobals)->mapname);
	return !strncmp(map, "c_", 2) ? me->pvPrivateData : nullptr;
}

// Steam's save field table lists RoofBossKilled, GivenP345 and DeliveredPackage
// as consecutive bytes. The package overrides both other choices at the exit.
int World::Route()
{
	auto p = StoryPlayer();
	if (!p) return 0;
	return Member<bool>(p, 0x4CF) ? 5 : 1 + 2 * Member<bool>(p, 0x4CD) + Member<bool>(p, 0x4CE);
}

static void Ending()
{
	auto p = StoryPlayer();
	const int n = atoi(G::Engine.Cmd_Argv(1));
	if (!p) return;
	if (n >= 1 && n <= 5)
	{
		if (n < 5)
		{
			Member<bool>(p, 0x4CD) = n >= 3;
			Member<bool>(p, 0x4CE) = n == 2 || n == 4;
		}
		Member<bool>(p, 0x4CF) = n == 5;
	}
	G::Engine.Con_Printf("Ending route %d. Roof %d, P345 %d, package %d.\n", World::Route(),
		Member<bool>(p, 0x4CD), Member<bool>(p, 0x4CE), Member<bool>(p, 0x4CF));
}

int World::Choices()
{
	auto p = StoryPlayer();
	return p ? int(Member<bool>(p, 0x4CD)) | (Member<bool>(p, 0x4CE) << 1) | (Member<bool>(p, 0x4CF) << 2) : 0;
}

unsigned World::Unlocks()
{
	static unsigned bits;
	static DWORD checked;

	// What the server told the game, which is all that its own page of the unlockables looks at. The
	// function below can only be asked while there is a player.
	unsigned told = 0;
	const Fixes::Module client(M::GetClient());
	const auto message = client.At<BYTE>(0x71A16); // CHud::MsgFunc_Unlocks
	if (!memcmp(message, "\x8B\x4D\x08\x89\x81\x38\x03\x00\x00", 9))
		told = *client.At<unsigned>(0x18A0C0 + 0x338);

	auto p = CSimon::Instance().GetPlayer();
	if (!p || (*P::gGlobals)->maxClients != 1)
		return told;
	if (!checked || GetTickCount() - checked > 5000)
	{
		const auto check = Fixes::Module(M::GetModLib()).At<BYTE>(0xDD000);
		if (memcmp(check, "\x55\x8b\xec\x6a\xff", 5) || memcmp(check + 0x341, "\xc2\x0c\x00", 3))
			return told;
		checked = GetTickCount();
		bits = 0;
		auto earned = reinterpret_cast<bool(__thiscall *)(void *, int, bool, bool)>(check);
		for (unsigned i = 0; i < 32; ++i)
			if (earned(p, 1u << i, false, false))
				bits |= 1u << i;
	}
	return bits | told;
}

int World::Moved(bool enemies) { return gMoved[enemies]; }

void World::Update()
{
	UpdateBrightness();
	UpdateLevel();
	CoopScenes::Update();
}

void World::Reset()
{
	gFreeze.Set(0.0f);
	gRestored = false;
	gMoved[0] = gMoved[1] = 0;
	ResetMaps();
	CoopScenes::Reset();
}

void World::Register()
{
	gSpeed = MakeOption("smn_timescale", "100", false);
	gFreeze = MakeOption("smn_freeze_time", "0", false);
	gGravity = MakeOption("smn_gravity", "100", false);

	gFullbright = MakeOption("smn_fullbright", "0");

	gFog = MakeOption("smn_fog", "0");
	gFogRed = MakeOption("smn_fog_red", "120");
	gFogGreen = MakeOption("smn_fog_green", "125");
	gFogBlue = MakeOption("smn_fog_blue", "135");
	gFogDensity = MakeOption("smn_fog_density", "80");
	gFogDistance = MakeOption("smn_fog_distance", "1200");

	gWeather = MakeOption("smn_weather", "0");
	gWeatherStrength = MakeOption("smn_weather_strength", "100");

	gLightRed = MakeOption("smn_light_red", "255");
	gLightGreen = MakeOption("smn_light_green", "220");
	gLightBlue = MakeOption("smn_light_blue", "170");
	gLightRadius = MakeOption("smn_light_radius", "300");
	gLightBright = MakeOption("smn_light_brightness", "100");
	gLightFlicker = MakeOption("smn_light_flicker", "0");
	gLightCarry = MakeOption("smn_light_carry", "0");

	G::Engine.pfnAddCommand("smn_light_add", AddLamp_f);
	G::Engine.pfnAddCommand("smn_light_change", ChangeLamp_f);
	G::Engine.pfnAddCommand("smn_light_remove", RemoveLamp_f);
	G::Engine.pfnAddCommand("smn_light_clear", ClearLamps_f);

	RegisterLevel();
	gItems = MakeOption("smn_random_items", "0");
	gEnemies = MakeOption("smn_random_enemies", "0");
	G::Engine.pfnAddCommand("smn_reshuffle", Reshuffle);
	G::Engine.pfnAddCommand("smn_ending", Ending);
	G::Engine.pfnAddCommand("smn_unlock_progress", [] { 
		const unsigned all = World::Unlocks(), told = *Fixes::Module(M::GetClient()).At<unsigned>(0x18A0C0 + 0x338);
		G::Engine.Con_Printf("Unlock flags: %08x (the game's own page: %08x)\n", all, told); });
	RegisterMaps();
}

bool World::Install()
{
	const Fixes::Module engine(M::GetEngine()), client(M::GetClient());

	bool ok = engine.Hook(0xE8FDA, hkPhysics, &orgPhysics);
	ok &= client.Hook(0x5A570, hkUploadLightmaps, &orgUploadLightmaps);
	ok &= client.Hook(0x93BC0, hkRenderFog, &orgRenderFog);
	ok &= client.Hook(0x92320, hkBlackFog, &orgBlackFog);
	if (!InstallCoopScenes())
		G::Engine.Con_Printf("Cutscenes of co-op can not be skipped.\n");
	return InstallLevel() && ok;
}
