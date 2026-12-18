#include "events.hpp"

#include <algorithm>
#include <format>
#include <map>
#include <random>

#include "common/simon.h"

#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

//
// Everything the events may ask for, except of the screen effects.
//

using namespace Chaos;

Frame_t Chaos::gFrame;
const Run_t *Chaos::gRunning;

// Two events may use the same numbers for their lamps and models.
static int SlotOf(int slot)
{
	return slot + (gRunning && gRunning->event ? static_cast<int>(gRunning->event - Events().data() + 1) << 10 : 0);
}

extern cvar_t *gChaosLethal;
extern cvar_t *gChaosLeave;
extern cvar_t *gChaosMonsters;

// References

Ref_t::Ref_t(const edict_t *ent) : index(ent ? U::Ent::IndexOf(ent) : 0), serial(ent ? ent->serialnumber : 0) {}

edict_t *Ref_t::Get() const
{
	auto ent = index > 0 ? U::Ent::Get(index) : nullptr;
	return ent && ent->serialnumber == serial && !(ent->v.flags & FL_KILLME) ? ent : nullptr;
}

bool Run_t::Every(float seconds)
{
	if (last || t < next)
		return false;

	next = t + seconds;
	return true;
}

// Random

static std::mt19937 gRandom(std::random_device{}());

float Chaos::Random(float low, float high)
{
	return std::uniform_real_distribution<float>(low, high)(gRandom);
}

int Chaos::RandomInt(int low, int high)
{
	return std::uniform_int_distribution<int>(low, max(low, high))(gRandom);
}

Vector Chaos::RandomDir()
{
	Vector v(Random(-1.0f, 1.0f), Random(-1.0f, 1.0f), Random(-1.0f, 1.0f));
	return v.Length() > 0.01f ? v.Normalize() : Vector(0.0f, 0.0f, 1.0f);
}

// Held values

template <typename T>
struct Held_t
{
	T *where;
	float before;
	float value;
	bool wanted;
};

static std::vector<Held_t<cvar_t>> gVars;
static std::vector<Held_t<float>> gFloats;


void Chaos::HoldVar(const char *name, float value)
{
	auto var = G::Engine.pfnGetCvarPointer(const_cast<char *>(name));
	if (!var)
		return;

	for (auto &&held : gVars)
	{
		if (held.where == var)
		{
			// Two that want something else from the same variable add up.
			static const char *const c_scales[] = { "sv_gravity", "sv_friction", "sv_accelerate", "sv_maxspeed" };
			const bool adds_up = held.wanted && held.before > 0.0f && std::any_of(std::begin(c_scales), std::end(c_scales), [=](auto scale) { return !strcmp(scale, name); });

			held.value = adds_up ? std::clamp(held.value * value / held.before, held.before * 0.03f, held.before * 6.0f) : value;
			held.wanted = true;
			return;
		}
	}

	gVars.push_back({ var, var->value, value, true });
}

// Requests of several events

void Chaos::Blend(Frame_t &to, const Frame_t &f)
{
	// Camera

	to.roll += f.roll;
	to.yaw += f.yaw;
	to.pitch += f.pitch;
	to.height = std::clamp(to.height + f.height, -56.0f, 120.0f);
	to.shift = to.shift + f.shift;
	to.through_walls |= f.through_walls;

	if (f.thirdperson)
	{
		to.thirdperson = true;
		to.distance = f.distance;
		to.orbit = f.orbit;
		to.tilt = f.tilt;
	}

	if (f.fov > 0.0f)
		to.fov = to.fov > 0.0f ? std::clamp(to.fov * f.fov / 90.0f, 18.0f, 150.0f) : f.fov;

	to.gun_down = max(to.gun_down, f.gun_down);
	to.gun_roll += f.gun_roll;

	// Input

	to.forward_scale *= f.forward_scale;
	to.side_scale *= f.side_scale;
	to.swap_move ^= f.swap_move;
	to.add_forward += f.add_forward;
	to.add_side += f.add_side;
	to.force_move |= f.force_move;
	to.yaw_scale *= f.yaw_scale;
	to.pitch_scale *= f.pitch_scale;
	to.add_yaw += f.add_yaw;
	to.add_pitch += f.add_pitch;
	to.release |= f.release;
	to.press = (to.press | f.press) & ~to.release;

	if (f.timescale != 1.0f)
		to.timescale = to.timescale != 1.0f ? std::clamp(to.timescale * f.timescale, 0.1f, 2.2f) : f.timescale;

	// Lighting

	if (f.has_tint)
	{
		for (int i = 0; i < 3; i++)
		{
			to.mul[i] *= f.mul[i];
			to.add[i] = min(to.add[i] + f.add[i], 0.6f);
		}

		// Red light on green paint is black, but nobody could play like that.
		if (const float brightest = max(to.mul[0], max(to.mul[1], to.mul[2])); to.has_tint && brightest > 0.0f && brightest < 0.5f)
		{
			for (float &m : to.mul)
				m *= 0.5f / brightest;
		}

		to.has_tint = true;

		if (f.spot_r > 0.0f && (to.spot_r <= 0.0f || f.spot_r < to.spot_r))
		{
			to.spot_x = f.spot_x;
			to.spot_y = f.spot_y;
			to.spot_r = f.spot_r;
			to.spot_dark = f.spot_dark;
		}
	}

	to.gamma = std::clamp(to.gamma * f.gamma, 0.45f, 2.2f);
	to.saturation = std::clamp(to.saturation * f.saturation, 0.0f, 3.0f);
	to.ambient *= f.ambient;

	if (f.fog > 0.0f)
	{
		const bool is_first = to.fog <= 0.0f;
		to.fog = is_first ? f.fog : min(to.fog, f.fog);
		for (int i = 0; i < 3; i++)
			to.fog_color[i] = is_first ? f.fog_color[i] : (to.fog_color[i] + f.fog_color[i]) * 0.5f;
	}

	if (f.ring > 0.0f)
	{
		to.ring = f.ring;
		to.ring_width = f.ring_width;
		std::copy_n(f.ring_color, 3, to.ring_color);
	}

	to.wireframe |= f.wireframe;

	if (f.shader && to.shader_count < Frame_t::MaxShaders)
	{
		auto &&s = to.shaders[to.shader_count++];
		s.name = f.shader;
		s.strength = f.strength;
		std::copy_n(f.sp, 4, s.sp);
	}

	// Monsters

	if (f.has_models)
	{
		auto &&m = to.models;
		auto &&with = f.models;
		to.has_models = true;

		m.x = std::clamp(m.x * with.x, 0.05f, 6.0f);
		m.y = std::clamp(m.y * with.y, 0.05f, 6.0f);
		m.z = std::clamp(m.z * with.z, 0.05f, 6.0f);
		m.head = std::clamp(m.head * with.head, 0.1f, 7.0f);
		m.spin += with.spin;
		m.tip += with.tip;
		m.lift += with.lift;

		if (with.rendermode >= 0 || with.renderfx >= 0)
		{
			m.rendermode = with.rendermode;
			m.renderfx = with.renderfx;
			m.renderamt = with.renderamt;
			m.color = with.color;
		}

		m.hidden |= with.hidden;
		m.through_walls |= with.through_walls;
		if (with.model)
			m.model = with.model;
		if (with.anim)
			m.anim = with.anim;
	}

	// Other

	to.hide_hud |= f.hide_hud;

	to.sound_pitch = std::clamp(to.sound_pitch * f.sound_pitch, 0.4f, 2.2f);
	to.sound_wobble = max(to.sound_wobble, f.sound_wobble);
	if (f.sound_mode)
		to.sound_mode = f.sound_mode;

	if (f.weather)
	{
		to.weather = f.weather;
		to.weather_strength = f.weather_strength;
	}
}

void Chaos::HoldFloat(float *where, float value)
{
	for (auto &&held : gFloats)
	{
		if (held.where == where)
		{
			held.value = value;
			held.wanted = true;
			return;
		}
	}

	gFloats.push_back({ where, *where, value, true });
}

void Chaos::HoldLight(const char *pattern)
{
	// The game draws the world with its own renderer, which does not know about
	// light styles, so this is done on the finished picture. See fx.cpp.
	gFrame.ambient = (*pattern - 'a') / 12.0f;
}

static void SetVar(cvar_t *var, float value)
{
	if (var->value != value)
		G::Engine.Cvar_SetValue(const_cast<char *>(var->name), value);
}

void Chaos::PutVarsBack(bool back)
{
	for (auto &&held : gVars)
		SetVar(held.where, back ? held.before : held.value);
}

static void ForgetPhantoms();

namespace Chaos
{
	void BeginFrame()
	{
		gFrame = {};
		ForgetPhantoms();

		for (auto &&held : gVars)
			held.wanted = false;
		for (auto &&held : gFloats)
			held.wanted = false;
	}

	// What is not how the player has set it, for bug reports.
	std::string HeldNames()
	{
		std::string names;
		for (auto &&held : gVars)
			names += std::format(" {}={:g}", held.where->name, held.where->value);
		for (auto &&held : gFloats)
			names += std::format(" float={:g}", *held.where);

		return names.empty() ? " nothing" : names;
	}

	void EndFrame()
	{
		SoundFx::Set(gFrame);

		// The game's own model renderer can not do these two.
		if (gFrame.has_models && (gFrame.models.head != 1.0f || gFrame.models.renderfx >= 0))
			HoldVar("gl_modelrenderer", 0.0f);

		// The bars are not a part of what the game draws in its HUD function.
		if (gFrame.hide_hud)
			HoldVar("hud_draw", 0.0f);

		std::erase_if(gVars, [](auto &&held)
			{
				SetVar(held.where, held.wanted ? held.value : held.before);
				return !held.wanted;
			});

		std::erase_if(gFloats, [](auto &&held)
			{
				*held.where = held.wanted ? held.value : held.before;
				return !held.wanted;
			});

		// The engine forgets it by itself between the maps.
		auto timescale = reinterpret_cast<float *>(reinterpret_cast<BYTE *>(M::GetEngine().Handle) + 0x1BC8D4);
		static bool s_changed = false;

		if (gFrame.timescale != 1.0f || s_changed)
		{
			*timescale = gFrame.timescale;
			s_changed = gFrame.timescale != 1.0f;
		}
	}

	// The player's entity is gone, there is nothing to put back there.
	void ForgetHeld()
	{
		gFloats.clear();
	}
}

// Requests

void Chaos::UseShader(const char *name, float a, float b, float c, float d)
{
	gFrame.shader = name;
	gFrame.sp[0] = a;
	gFrame.sp[1] = b;
	gFrame.sp[2] = c;
	gFrame.sp[3] = d;
}

void Chaos::Tint(float r, float g, float b)
{
	gFrame.has_tint = true;
	gFrame.mul[0] *= r;
	gFrame.mul[1] *= g;
	gFrame.mul[2] *= b;
}

void Chaos::Spot(float x, float y, float radius, float darkness)
{
	gFrame.has_tint = true;
	gFrame.spot_x = x;
	gFrame.spot_y = y;
	gFrame.spot_r = radius;
	gFrame.spot_dark = darkness;
}

// Player

edict_t *Chaos::Me()
{
	return CSimon::Instance().GetEntity();
}

CBasePlayer *Chaos::Player()
{
	return CSimon::Instance().GetPlayer();
}

Vector Chaos::Eyes()
{
	return Me()->v.origin + Me()->v.view_ofs;
}

static Vector ViewAngles()
{
	Vector angles;
	G::Engine.GetViewAngles(angles);
	return angles;
}

Vector Chaos::Forward()
{
	Vector v;
	G::Engine.pfnAngleVectors(ViewAngles(), v, nullptr, nullptr);
	return v;
}

Vector Chaos::Right()
{
	Vector v;
	G::Engine.pfnAngleVectors(ViewAngles(), nullptr, v, nullptr);
	return v;
}

float Chaos::Yaw()
{
	return ViewAngles().y;
}

static Vector YawToDir(float yaw)
{
	const float r = yaw * 3.14159265f / 180.0f;
	return Vector(cosf(r), sinf(r), 0.0f);
}

Vector Chaos::FlatForward()
{
	return YawToDir(Yaw());
}

bool Chaos::OnGround()
{
	return (Me()->v.flags & FL_ONGROUND) != 0;
}

// The player stays on the ground if he does not go up faster than 180.
void Chaos::Push(const Vector &velocity)
{
	Me()->v.velocity = Me()->v.velocity + velocity;

	if (velocity.z > 0.0f)
	{
		Me()->v.flags &= ~FL_ONGROUND;
		Me()->v.groundentity = nullptr;
	}
}

static bool HasRoom(const Vector &origin, edict_t *ignore, int ignore_monsters = dont_ignore_monsters)
{
	const int contents = G::Server.pfnPointContents(origin);
	if (contents == CONTENTS_SOLID || contents == CONTENTS_SKY || contents == CONTENTS_LAVA || contents == CONTENTS_SLIME)
		return false;

	TraceResult tr;
	G::Server.pfnTraceHull(origin, origin, ignore_monsters, human_hull, ignore, &tr);
	return !tr.fStartSolid && !tr.fAllSolid;
}

bool Chaos::Teleport(const Vector &origin)
{
	// A bit higher if it is slightly in the floor.
	for (float lift : { 0.0f, 2.0f, 8.0f, 20.0f })
	{
		const Vector to = origin + Vector(0.0f, 0.0f, lift);
		if (!HasRoom(to, Me()))
			continue;

		Me()->v.velocity = G::ZeroVec;
		G::Server.pfnSetOrigin(Me(), to);
		return true;
	}

	return false;
}

bool Chaos::CanKill()
{
	return gChaosLethal->value > 0.0f;
}

static void TakeDamage(void *entity, entvars_t *by, float damage, int bits)
{
	U::Ent::CallVirtual<int>(entity, U::Ent::SLOT_TAKEDAMAGE, by, by, damage, bits);
}

void Chaos::Hurt(float damage)
{
	auto &&v = Me()->v;
	if (v.health <= 0.0f || (v.flags & FL_GODMODE))
		return;

	if (!CanKill())
		damage = min(damage, v.health - 1.0f);

	if (damage <= 0.0f)
		return;

	// Without the game's own function: it has armor, difficulty and a death that
	// may be somebody's fault to think of.
	if (damage < v.health)
	{
		v.health -= damage;
		v.dmg_take += damage;
		Punch(Random(-3.0f, 3.0f), Random(-3.0f, 3.0f), 0.0f);
		return;
	}

	auto world = &U::Ent::Get(0)->v;
	TakeDamage(Player(), reinterpret_cast<entvars_t *>(world), damage + 1.0f, DMG_GENERIC);
}

void Chaos::Heal(float amount)
{
	auto &&v = Me()->v;
	if (v.health > 0.0f)
		v.health = std::clamp(v.health + amount, 1.0f, max(v.health, v.max_health > 0.0f ? v.max_health : 100.0f));
}

void Chaos::Shake(float amplitude, float duration)
{
	Vector origin = Me()->v.origin;
	P::UTIL_ScreenShake(&origin, amplitude, 120.0f, duration, 1000.0f);
}

void Chaos::Punch(float pitch, float yaw, float roll)
{
	Me()->v.punchangle = Me()->v.punchangle + Vector(pitch, yaw, roll);
}

void Chaos::Run(const std::string &command)
{
	G::Engine.pfnClientCmd(const_cast<char *>((command + "\n").c_str()));
}

// Weapons

CBasePlayerItem *Chaos::ActiveItem()
{
	// The player of the game is bigger than in the headers of this project. This
	// is where the saved games of the game have it.
	constexpr size_t Offset = 0x252C;

	auto player = Me() ? static_cast<BYTE *>(Me()->pvPrivateData) : nullptr;
	return player ? *reinterpret_cast<CBasePlayerItem **>(player + Offset) : nullptr;
}

CBasePlayerWeapon *Chaos::Gun()
{
	auto item = ActiveItem();
	if (!item || !item->pev)
		return nullptr;

	// Melee weapons have no clip. Too many bullets means it is something else.
	auto gun = reinterpret_cast<CBasePlayerWeapon *>(item);
	return gun->m_iClip >= 0 && gun->m_iClip <= 200 ? gun : nullptr;
}

static int gShots;

int Chaos::Shots()
{
	return gShots;
}

namespace Chaos
{
	void CountShots()
	{
		static CBasePlayerWeapon *s_gun;
		static int s_clip;
		static float s_trigger;

		auto gun = Gun();
		gShots = 0;

		// A burst goes on for a moment after the trigger is released.
		if ((Me()->v.button & IN_ATTACK) || s_trigger > Now())
			s_trigger = Now();

		// More than that at once is a magazine that was taken out.
		if (gun && gun == s_gun && gun->m_iClip < s_clip && s_clip - gun->m_iClip <= 3 && Now() - s_trigger < 0.4f)
			gShots = s_clip - gun->m_iClip;

		s_gun = gun;
		s_clip = gun ? gun->m_iClip : 0;
	}
}

bool Chaos::Aim(TraceResult *tr)
{
	const Vector eyes = Eyes();
	G::Server.pfnTraceLine(eyes, eyes + Forward() * 8192.0f, dont_ignore_monsters, Me(), tr);
	return tr->flFraction < 1.0f && !tr->fStartSolid;
}

void Chaos::Decal(const TraceResult &tr, const char *name)
{
	// The game has its own decals. The ones of the engine are never drawn.
	const int message = G::Server.pfnRegUserMsg("customdecal", -1); // It already exists, this finds it
	if (!message)
		return;

	G::Server.pfnMessageBegin(MSG_BROADCAST, message, nullptr, nullptr);
	for (int i = 0; i < 3; i++)
		G::Server.pfnWriteCoord((&tr.vecEndPos.x)[i]);
	for (int i = 0; i < 3; i++)
		G::Server.pfnWriteCoord((&tr.vecPlaneNormal.x)[i]);
	G::Server.pfnWriteByte(0); // Not kept in saved games
	G::Server.pfnWriteString(name);
	G::Server.pfnMessageEnd();
}

// Monsters

static bool StartsWith(const char *s, const char *prefix)
{
	return !strncmp(s, prefix, strlen(prefix));
}

bool Chaos::IsBoss(const edict_t *ent)
{
	const char *name = U::Ent::Str(ent->v.classname);

	for (auto s : { "monster_bosschainsaw", "monster_doctorboss", "monster_roofboss", "monster_sewerboss", "monster_booksimon", "monster_watro" })
	{
		if (StartsWith(name, s))
			return true;
	}

	return false;
}

bool Chaos::IsMonster(const edict_t *ent)
{
	if (!ent || !(ent->v.flags & FL_MONSTER) || (ent->v.flags & (FL_CLIENT | FL_KILLME)) || ent->v.health <= 0.0f || ent->v.deadflag != DEAD_NO || ent->v.takedamage == 0.0f)
		return false;

	const char *name = U::Ent::Str(ent->v.classname);
	if (!StartsWith(name, "monster_"))
		return false;

	// Furniture and actors of the cutscenes.
	for (auto s : { "monster_generic", "monster_furniture", "monster_cine", "monster_target", "monster_custom", "monster_mortar", "monster_hevsuit", "monster_nerd", "monster_ruben" })
	{
		if (StartsWith(name, s))
			return false;
	}

	return true;
}

std::vector<edict_t *> Chaos::Monsters(float range)
{
	std::vector<edict_t *> found;
	const Vector me = Me()->v.origin;

	for (int i = 2; i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);
		if (IsMonster(ent) && (ent->v.origin - me).Length() < range)
			found.push_back(ent);
	}

	std::sort(found.begin(), found.end(), [&](auto a, auto b)
		{
			return (a->v.origin - me).Length() < (b->v.origin - me).Length();
		});

	return found;
}

void Chaos::HurtMonster(edict_t *ent, float damage)
{
	auto monster = ent->pvPrivateData;
	if (!monster || !IsMonster(ent))
		return;

	auto me = reinterpret_cast<entvars_t *>(&Me()->v);

	const float left = ent->v.health - damage;
	TakeDamage(monster, me, damage, DMG_BULLET);

	// The game takes away less than asked for, depending on the difficulty.
	if (!IsMonster(ent) || ent->v.health <= left)
		return;

	if (left > 0.0f)
		ent->v.health = left;
	else
	{
		ent->v.health = 1.0f;
		TakeDamage(monster, me, 1000.0f, DMG_BULLET);
	}
}

// Spawning

static std::map<std::string, bool> gCanSpawn;

enum class SpawnedKind { Monster, Corpse, Thing };

struct Spawned_t
{
	Ref_t ref;
	float until; // Server time
	SpawnedKind kind;
};

static std::vector<Spawned_t> gSpawned; // The oldest goes first

constexpr float Forever = 1.0e9f;
constexpr int MaxThings = 28; // Weapons, items and bodies that came with events

// The player has it now, or it became a part of something else.
static bool IsTaken(const edict_t *ent)
{
	return ent->v.owner || ent->v.aiment || ent->v.movetype == MOVETYPE_FOLLOW || (ent->v.effects & EF_NODRAW);
}

// A very fast timer would fill the whole map otherwise.
static void MakeRoom(bool for_monster)
{
	const int limit = for_monster ? std::clamp(static_cast<int>(gChaosMonsters->value), 1, 40) : MaxThings;

	while (std::count_if(gSpawned.begin(), gSpawned.end(), [=](auto &&s) { return (s.kind == SpawnedKind::Monster) == for_monster; }) >= limit)
	{
		auto oldest = std::find_if(gSpawned.begin(), gSpawned.end(), [=](auto &&s) { return (s.kind == SpawnedKind::Monster) == for_monster; });
		if (auto ent = oldest->ref.Get(); ent && (oldest->kind != SpawnedKind::Thing || !IsTaken(ent)))
			RemoveEntity(ent);
		gSpawned.erase(oldest);
	}
}

bool Chaos::CanSpawn(const char *classname)
{
	auto it = gCanSpawn.find(classname);
	if (it != gCanSpawn.end())
		return it->second;

	// Not loaded with the map, so it has to be now.
	return U::Ent::Exists(classname) && U::Ent::LateLoading::HasRoom();
}

edict_t *Chaos::SpawnAt(const char *classname, const Vector &origin)
{
	if (!CanSpawn(classname) || U::Ent::FreeSlots() < 60)
		return nullptr;

	const bool is_monster = StartsWith(classname, "monster_");
	MakeRoom(is_monster);

	// Faces the player.
	const Vector to = Me()->v.origin - origin;
	const Vector angles(0.0f, atan2f(to.y, to.x) * 180.0f / 3.14159265f, 0.0f);

	auto ent = U::Ent::Create(classname, origin, angles);
	if (!ent)
		return nullptr;

	gSpawned.push_back({ ent, is_monster ? Now() + 45.0f : Forever, is_monster ? SpawnedKind::Monster : SpawnedKind::Thing });
	return ent;
}

edict_t *Chaos::SpawnNear(const char *classname, Where where, float near_dist, float far_dist)
{
	Vector spot;
	if (!CanSpawn(classname) || !FindSpot(spot, where, near_dist, far_dist))
		return nullptr;

	// Monsters have their origin at the feet.
	if (StartsWith(classname, "monster_"))
		spot.z -= 35.0f;

	auto ent = SpawnAt(classname, spot);
	if (ent)
		G::Engine.pEfxAPI->R_TeleportSplash(spot);

	return ent;
}

edict_t *Chaos::SpawnEntry(const U::Catalog::Entry_t &entry, Where where, float near_dist, float far_dist)
{
	// These are the same as everywhere else.
	if (entry.classname == entry.id)
		return SpawnNear(entry.classname.c_str(), where, near_dist, far_dist);

	Vector spot;
	if (U::Ent::FreeSlots() < 60 || !FindSpot(spot, where, near_dist, far_dist))
		return nullptr;

	MakeRoom(false);
	auto ent = U::Catalog::Spawn(entry, Vector(spot.x, spot.y, FloorBelow(spot)), Random(0.0f, 360.0f));
	if (ent)
		gSpawned.push_back({ ent, Forever, SpawnedKind::Thing });
	return ent;
}

edict_t *Chaos::SpawnAny(std::vector<const char *> classes, Where where)
{
	std::shuffle(classes.begin(), classes.end(), gRandom);

	for (auto name : classes)
	{
		if (auto ent = SpawnNear(name, where))
			return ent;
	}

	return nullptr;
}

void Chaos::RemoveEntity(edict_t *ent)
{
	if (ent && ent->pvPrivateData)
		P::UTIL_Remove(static_cast<CBaseEntity *>(ent->pvPrivateData));
}

void Chaos::KeepSpawned(edict_t *ent)
{
	for (auto &&s : gSpawned)
	{
		if (s.ref.Get() == ent)
			s.until = Forever;
	}
}

namespace Chaos
{
	void UpdateSpawned()
	{
		std::erase_if(gSpawned, [](auto &&s)
			{
				auto ent = s.ref.Get();
				if (!ent || (s.kind == SpawnedKind::Thing && IsTaken(ent)))
					return true;

				// A body stays for a while, but not forever.
				if (s.kind == SpawnedKind::Monster && !IsMonster(ent))
				{
					s.kind = SpawnedKind::Corpse;
					s.until = Now() + 25.0f;
				}

				if (gChaosLeave->value <= 0.0f || Now() < s.until)
					return false;

				if (s.kind == SpawnedKind::Monster)
					G::Engine.pEfxAPI->R_TeleportSplash(ent->v.origin);
				RemoveEntity(ent);
				return true;
			});
	}

	void ForgetSpawned()
	{
		gSpawned.clear();
	}

	//
	// Models and sounds can only be loaded together with the map. A monster that
	// comes without them takes the whole game down, so everything that chaos may
	// need is loaded here, as long as the engine has room for it.
	//
	void PrecacheSpawnable()
	{
		const auto engine = reinterpret_cast<BYTE *>(M::GetEngine().Handle);
		const auto models = reinterpret_cast<const char **>(engine + 0x8614F0);
		const auto sounds = reinterpret_cast<const char **>(engine + 0x863FF0);

		constexpr int Limit = 768;
		auto count = [](const char **table)
			{
				int n = 0;
				while (n < Limit && table[n])
					n++;
				return n;
			};

		static const char *c_classes[] =
		{
			"monster_slower", "monster_slower3", "monster_faster", "monster_child", "monster_crazybitch", "monster_stranger",
			"monster_suicider", "monster_taller", "monster_faceless", "monster_baby", "monster_sawrunner", "monster_sawcrazy",
			"monster_krypande", "monster_rcrazy", "monster_spitter", "monster_crab", "monster_sewmo", "monster_twitcher", "monster_twitcher2",
			"monster_twitcher3", "monster_twitcher4", "monster_facelessv", "monster_zombie", "monster_watro", "monster_nerd",
			"weapon_glock", "weapon_vp70", "weapon_p345", "weapon_revolver", "weapon_shotgun", "weapon_tmp", "weapon_mp5", "weapon_m16",
			"weapon_famas", "weapon_rifle", "weapon_g43", "weapon_branch", "weapon_nightstick", "weapon_sledgehammer", "weapon_axe",
			"weapon_switchblade", "weapon_syringe",
			"ammo_glock", "ammo_vp70", "ammo_p345", "ammo_revolver", "ammo_shells", "ammo_tmp", "ammo_m16", "ammo_rifle", "ammo_g43",
		};

		gCanSpawn.clear();

		for (auto name : c_classes)
		{
			if (count(models) > Limit - 48 || count(sounds) > Limit - 64)
			{
				G::Engine.Con_DPrintf("MadSimonX: no room to load %s for chaos mode.\n", name);
				continue;
			}

			auto ent = G::Server.pfnCreateNamedEntity(MAKE_STRING(name));
			if (!ent)
				continue;

			if (ent->pvPrivateData)
			{
				U::Ent::CallVirtual<void>(ent->pvPrivateData, U::Ent::SLOT_PRECACHE);
				gCanSpawn[name] = true;
			}

			G::Server.pfnRemoveEntity(ent);
		}

		static const char *const c_models[] =
		{
			"sprites/laserbeam.spr", "sprites/lgtning.spr", "sprites/zerogxplode.spr", "sprites/xfireball3.spr",

			// For the ghosts, the faces and the things that rain down
			"models/player.mdl", "models/player_sick.mdl", "models/hangingman.mdl", "models/Facehead.mdl", "models/hookedhead.mdl",
			"models/psycho.mdl", "models/crazywoman.mdl", "models/shotgunshell.mdl", "models/weapons/mobile/w_mobile.mdl",
			"models/weapons/axe/w_axe.mdl", "models/weapons/m16/w_m16.mdl", "models/weapons/mp5/w_mp5.mdl",
			"models/weapons/glock/w_glock.mdl", "models/weapons/shotgun/w_shotgun.mdl",
			"models/props/blandat/dead_cat.mdl", "models/props/blandat/bowling_ball.mdl", "models/props/inomhusd/shoes.mdl",
			"models/props/inomhusd/kartong2.mdl",
		};

		for (auto model : c_models)
		{
			if (count(models) < Limit - 48 && GetFileAttributesA((std::string(G::Engine.pfnGetGameDirectory()) + "/" + model).c_str()) != INVALID_FILE_ATTRIBUTES)
				G::Server.pfnPrecacheModel(const_cast<char *>(model));
		}

		G::Engine.Con_DPrintf("MadSimonX: chaos mode is loaded, %d models and %d sounds in total.\n", count(models), count(sounds));
	}
}

bool Chaos::FindSpot(Vector &out, Where where, float near_dist, float far_dist)
{
	const Vector base = Me()->v.origin + Vector(0.0f, 0.0f, 4.0f);

	for (int i = 0; i < 100; i++)
	{
		// Better somewhere else than nowhere.
		if (i == 60 && where != Where::Far)
			where = Where::Anywhere;

		float yaw = Random(0.0f, 360.0f);

		if (where == Where::Behind)
			yaw = Yaw() + 180.0f + Random(-55.0f, 55.0f);
		else if (where == Where::Front)
			yaw = Yaw() + Random(-35.0f, 35.0f);

		// Comes closer if there is no better place.
		const float closer = 1.0f - 0.6f * ((i % 60) / 60.0f);
		const float dist = Random(near_dist, far_dist) * closer;

		TraceResult tr;
		G::Server.pfnTraceHull(base, base + YawToDir(yaw) * dist, ignore_monsters, human_hull, Me(), &tr);

		if (tr.fStartSolid || tr.fAllSolid)
			continue;

		Vector spot = tr.vecEndPos;
		const float reached = (spot - base).Length();
		if (reached < near_dist * closer * 0.75f)
			continue;

		if (tr.flFraction < 1.0f)
			spot = spot - YawToDir(yaw) * 8.0f;

		G::Server.pfnTraceHull(spot, spot - Vector(0.0f, 0.0f, 250.0f), ignore_monsters, human_hull, Me(), &tr);
		if (tr.flFraction >= 1.0f || tr.fStartSolid)
			continue;

		spot = tr.vecEndPos + Vector(0.0f, 0.0f, 1.0f);
		if (!HasRoom(spot, nullptr))
			continue;

		out = spot;
		return true;
	}

	return false;
}

// World

float Chaos::Now()
{
	return (*P::gGlobals)->time;
}

Vector Chaos::Trace(const Vector &from, const Vector &to)
{
	TraceResult tr;
	G::Server.pfnTraceLine(from, to, ignore_monsters, Me(), &tr);
	return tr.vecEndPos;
}

float Chaos::FloorBelow(const Vector &from)
{
	return Trace(from, from - Vector(0.0f, 0.0f, 2000.0f)).z;
}

Vector Chaos::OnWall(float range)
{
	const Vector eyes = Eyes();
	return Trace(eyes, eyes + RandomDir() * range);
}

static std::map<int, Light_t> gLights; // By the slot

void Chaos::Light(int slot, const Vector &origin, float radius, const Color &color, float life, bool dark)
{
	gLights[SlotOf(slot)] = { origin, radius, color, dark, G::Engine.GetClientTime(), life };
}

std::vector<Light_t> Chaos::ActiveLights()
{
	const float now = G::Engine.GetClientTime();
	std::erase_if(gLights, [now](auto &&l) { return now < l.second.born || now > l.second.born + l.second.life; });

	std::vector<Light_t> lights;
	for (auto &&[slot, light] : gLights)
		lights.push_back(light);

	// The nearest ones, if there are too many of them.
	const Vector eyes = Eyes();
	std::sort(lights.begin(), lights.end(), [&](auto &&a, auto &&b) { return (a.origin - eyes).Length() - a.radius < (b.origin - eyes).Length() - b.radius; });

	// Those that live longer fade away at the end.
	for (auto &&light : lights)
	{
		if (light.life > 0.15f)
			light.radius *= std::clamp((light.born + light.life - now) / min(light.life, 1.0f), 0.0f, 1.0f) * 0.6f + 0.4f;
	}

	return lights;
}

void Chaos::ForgetLights()
{
	gLights.clear();
}

void Chaos::Beam(const Vector &from, const Vector &to, const Color &color, float width, float noise, float life, const char *sprite)
{
	const int model = ClientModel(sprite);
	if (model)
	{
		G::Engine.pEfxAPI->R_BeamPoints(const_cast<float *>(static_cast<const float *>(from)), const_cast<float *>(static_cast<const float *>(to)),
			model, life, width, noise, 1.0f, 20.0f, 0, 0.0f, color.r / 255.0f, color.g / 255.0f, color.b / 255.0f);
	}
}

// The engine only knows the models that the map uses. Others are loaded when an
// event shows them for the first time.
static model_s *FindModel(const char *name, int &index)
{
	index = -1;
	if (auto model = G::Engine.CL_LoadModel(name, &index); model && index > 0)
		return model;

	static std::map<std::string, int> s_late;

	if (auto it = s_late.find(name); it != s_late.end())
	{
		auto model = U::Ent::LateLoading::ModelAt(index = it->second);
		if (model && !_stricmp(model->name, name))
			return model;
		s_late.erase(it);
	}

	if (!*P::sv_edicts || !U::Ent::LateLoading::HasRoom() || G::Server.pfnGetFileSize(const_cast<char *>(name)) <= 0)
		return nullptr;

	{
		U::Ent::LateLoading loading;
		index = G::Server.pfnPrecacheModel(const_cast<char *>(U::Ent::KeepName(name)));
	}

	s_late[name] = index;
	return U::Ent::LateLoading::ModelAt(index);
}

int Chaos::ClientModel(const char *name)
{
	int index;
	return FindModel(name, index) ? index : 0;
}

model_s *Chaos::ClientModelPtr(const char *name)
{
	int index;
	return FindModel(name, index);
}

void Chaos::Explosion(const Vector &origin, float scale, bool with_sound)
{
	auto efx = G::Engine.pEfxAPI;
	Vector at = origin;

	if (const int model = ClientModel("sprites/fexplo.spr"))
		efx->R_Explosion(at, model, scale, 18.0f, 4 /* no sound */);

	efx->R_SparkShower(at);

	static int s_slot = 0;
	Light(100 + s_slot++ % 8, at, 260.0f + scale * 60.0f, Color(255, 170, 70), 0.35f);

	if (with_sound)
		SoundAt(RandomInt(0, 1) ? "weapons/explode3.wav" : "weapons/explode4.wav", origin, 0.9f);
}

// The engine mixes a limited number of sounds, more than that only cut each other off.
static bool IsTooLoud()
{
	static float s_since;
	static int s_count;

	const float now = G::Engine.GetClientTime();
	if (fabsf(now - s_since) > 0.25f)
	{
		s_since = now;
		s_count = 0;
	}
	return ++s_count > 12;
}

static void Play(const char *name, float volume, int pitch)
{
	SoundFx::Own(true);
	if (pitch == 100)
		G::Engine.pfnPlaySoundByName(const_cast<char *>(name), volume);
	else
		G::Engine.pfnPlaySoundByNameAtPitch(const_cast<char *>(name), volume, pitch);
	SoundFx::Own(false);
}

void Chaos::Sound(const char *name, float volume, int pitch)
{
	if (!IsTooLoud() && !SoundFx::IsLooping(name))
		Play(name, volume, pitch);
}

void Chaos::Loop(const char *name, float volume, int pitch)
{
	if (!SoundFx::IsLooping(name))
		Play(name, volume, pitch);
}

void Chaos::SoundAt(const char *name, const Vector &origin, float volume)
{
	if (IsTooLoud() || SoundFx::IsLooping(name))
		return;

	SoundFx::Own(true);
	G::Engine.pfnPlaySoundByNameAtLocation(const_cast<char *>(name), volume, const_cast<float *>(static_cast<const float *>(origin)));
	SoundFx::Own(false);
}

Color Chaos::Hue(float turn, float brightness)
{
	auto channel = [=](float shift)
		{
			const float x = fabsf((turn + shift - floorf(turn + shift)) * 6.0f - 3.0f) - 1.0f;
			return static_cast<uint8_t>(std::clamp(x, 0.0f, 1.0f) * brightness * 255.0f);
		};

	return Color(channel(0.0f), channel(0.667f), channel(0.333f));
}

float Chaos::ScreenScale()
{
	return U::Gfx::Scale();
}

void Chaos::Spark(const Vector &at, const Vector &velocity, const Color &color, float life, bool falls)
{
	auto efx = G::Engine.pEfxAPI;
	auto p = efx->R_AllocParticle(nullptr);
	if (!p)
		return;

	p->org = at;
	p->vel = velocity;
	p->color = efx->R_LookupColor(color.r, color.g, color.b);
	efx->R_GetPackedColor(&p->packedColor, p->color);
	p->type = falls ? pt_grav : pt_static;
	p->die = G::Engine.GetClientTime() + life;
}

// Phantoms

struct PhantomSlot_t
{
	cl_entity_t ent;
	int slot = -1; // Who has it
	std::string model;
	std::string sequence;
	bool wanted;
	float drop;
};

static PhantomSlot_t gPhantoms[48];

static PhantomSlot_t *FindPhantom(int slot)
{
	slot = SlotOf(slot);

	PhantomSlot_t *unused = nullptr;
	for (auto &&p : gPhantoms)
	{
		if (p.slot == slot)
			return &p;
		if (p.slot < 0 && !unused)
			unused = &p;
	}

	if (unused)
	{
		unused->slot = slot;
		unused->model.clear();
	}
	return unused;
}

void Chaos::Glow(int slot, const char *sprite, const Vector &origin, float scale, const Color &color, int alpha)
{
	auto loaded = ClientModelPtr(sprite);
	auto found = loaded ? FindPhantom(slot) : nullptr;
	if (!found)
		return;

	auto &&ent = found->ent;
	if (found->model != sprite)
	{
		ent = {};
		found->model = sprite;
		found->sequence.clear();
	}

	ent.model = loaded;
	ent.curstate.modelindex = ClientModel(sprite);
	ent.origin = ent.curstate.origin = ent.latched.prevorigin = origin;
	ent.curstate.scale = scale;
	ent.curstate.rendermode = kRenderTransAdd;
	ent.curstate.renderamt = alpha;
	ent.curstate.rendercolor = { color.r, color.g, color.b };
	found->drop = 0.0f;
	found->wanted = true;
}

// The game lights a model with what there is in the middle of its box. Things
// that stand on the floor would get the darkness inside of it.
static void LightFrom(cl_entity_t &ent)
{
	static constexpr float c_heights[] = { 24.0f, 48.0f, 0.0f, -24.0f, -48.0f };

	float height = 0.0f;
	for (float h : c_heights)
	{
		Vector at = ent.origin + Vector(0.0f, 0.0f, h);
		if (G::Engine.PM_PointContents(at, nullptr) != CONTENTS_SOLID)
		{
			height = h;
			break;
		}
	}

	ent.curstate.mins = Vector(-16.0f, -16.0f, height - 16.0f);
	ent.curstate.maxs = Vector(16.0f, 16.0f, height + 16.0f);
}

void Chaos::Phantom(int slot, const char *model, const Vector &origin, const Vector &angles, const char *sequence, int alpha, float speed)
{
	auto loaded = ClientModelPtr(model);
	auto found = loaded ? FindPhantom(slot) : nullptr;
	if (!found)
		return;

	auto &&p = *found;
	auto &&ent = p.ent;

	if (p.model != model || p.sequence != sequence || ent.model != loaded)
	{
		ent = {};
		p.model = model;
		p.sequence = sequence;

		ent.model = loaded;
		ent.curstate.modelindex = ClientModel(model);
		ent.curstate.sequence = max(FindSequence(model, sequence), 0);
		ent.curstate.animtime = G::Engine.GetClientTime();
		ent.latched.prevanimtime = ent.curstate.animtime;
		ent.latched.prevsequence = ent.curstate.sequence;
		ent.curstate.scale = 1.0f;
	}

	// The light of a model is taken from below its origin: one that is in the
	// floor would be black. It is only drawn lower then, see models.cpp.
	const Vector me = Me()->v.origin;
	const float floor = me.z - 34.0f;
	p.drop = (origin - me).Length2D() < 80.0f ? std::clamp(floor - origin.z, 0.0f, 60.0f) : 0.0f;
	const Vector place = origin + Vector(0.0f, 0.0f, p.drop);

	p.wanted = true;
	ent.origin = ent.curstate.origin = ent.latched.prevorigin = place;
	LightFrom(ent);
	ent.angles = ent.curstate.angles = ent.latched.prevangles = angles;
	ent.curstate.framerate = speed;
	ent.curstate.rendermode = alpha < 255 ? kRenderTransTexture : kRenderNormal;
	ent.curstate.renderamt = alpha;
}

float Chaos::PhantomDrop(const cl_entity_t *ent)
{
	for (auto &&p : gPhantoms)
	{
		if (ent == &p.ent)
			return p.drop;
	}

	return 0.0f;
}

void Chaos::CreateEntities()
{
	for (auto &&p : gPhantoms)
	{
		if (p.wanted && p.ent.model)
			G::Engine.CL_CreateVisibleEntity(ET_NORMAL, &p.ent);
	}
}

static void ForgetPhantoms()
{
	for (auto &&p : gPhantoms)
	{
		// Nobody has asked for it since the last frame.
		if (!p.wanted)
			p.slot = -1;
		p.wanted = false;
	}
}
