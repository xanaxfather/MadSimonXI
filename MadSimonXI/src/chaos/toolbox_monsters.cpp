#include "chaos_internal.hpp"

#include <algorithm>
#include <map>

#include "log/session_log.hpp"
#include "utils/ent_utils.hpp"
#include "utils/file_utils.hpp"

using namespace Chaos;

// Monsters

static bool StartsWith(const char *s, const char *prefix)
{
	return !strncmp(s, prefix, strlen(prefix));
}

bool Chaos::IsBossName(const char *name)
{
	for (auto s : { "monster_bosschainsaw", "monster_doctorboss", "monster_roofboss", "monster_sewerboss", "monster_booksimon", "monster_watro" })
	{
		if (StartsWith(name, s))
			return true;
	}

	return false;
}

bool Chaos::IsBoss(const edict_t *ent)
{
	return IsBossName(U::Ent::Str(ent->v.classname));
}

bool Chaos::IsMonster(const edict_t *ent)
{
	return ent && (ent->v.flags & FL_MONSTER) && !(ent->v.flags & (FL_CLIENT | FL_KILLME)) && ent->v.health > 0.0f && ent->v.deadflag == DEAD_NO
		&& ent->v.takedamage != 0.0f && IsMonsterName(U::Ent::Str(ent->v.classname));
}

bool Chaos::IsMonsterName(const char *name)
{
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

std::vector<edict_t *> Chaos::KnownMonsters(float range)
{
	static std::vector<Ref_t> s_known;
	static float s_looked = -1.0f;

	// The time starts again with every map.
	if (Now() < s_looked || Now() > s_looked + 0.2f)
	{
		s_looked = Now();
		s_known.clear();
		for (auto ent : Monsters(8192.0f))
			s_known.push_back(ent);
	}

	std::vector<edict_t *> found;
	const Vector me = Me()->v.origin;
	for (auto &&ref : s_known)
	{
		if (auto ent = ref.Get(); ent && IsMonster(ent) && (ent->v.origin - me).Length() < range)
			found.push_back(ent);
	}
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

// How far a monster sticks out to the sides. The box that it walks with is much smaller for
// some: the wings and the frame of the flying ones went right through Simon.
static float ReachOf(edict_t *ent)
{
	const auto header = static_cast<const studiohdr_t *>(G::Server.pfnGetModelPtr(ent));
	if (!header || header->numseq <= 0)
		return 16.0f;
	const auto &sequence = reinterpret_cast<const mstudioseqdesc_t *>(reinterpret_cast<const BYTE *>(header) + header->seqindex)[std::clamp(ent->v.sequence, 0, header->numseq - 1)];
	return std::clamp(max(max(-sequence.bbmin.x, sequence.bbmax.x), max(-sequence.bbmin.y, sequence.bbmax.y)), 16.0f, 160.0f);
}

static void KeepAway(edict_t *ent, float near_dist, Vector &spot)
{
	const float least = ReachOf(ent) + 45.0f;
	const auto away = [&] { return (Vector(spot.x, spot.y, 0.0f) - Vector(Me()->v.origin.x, Me()->v.origin.y, 0.0f)).Length(); };

	for (int i = 0; i < 6 && away() < least; i++)
	{
		Vector other;
		if (!FindSpot(other, i ? Where::Anywhere : Where::Behind, max(near_dist, least + 40.0f + i * 40.0f), least + 400.0f))
			continue;
		spot = Vector(other.x, other.y, other.z - 35.0f);
		G::Server.pfnSetOrigin(ent, spot);
	}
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
	if (ent && near_dist >= 100.0f && StartsWith(classname, "monster_"))
		KeepAway(ent, near_dist, spot);
	if (ent)
	{
		G::Engine.pEfxAPI->R_TeleportSplash(spot);
		Session::Note(Session::EVENT, "%s appears, %.0f away", classname, (spot - Me()->v.origin).Length());
	}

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
	U::Ent::Remove(ent);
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
				G::Engine.Con_DPrintf("Mad Simon XI: no room to load %s for chaos mode.\n", name);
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
			if (count(models) < Limit - 48 && GetFileAttributesA((U::File::InMod(model)).c_str()) != INVALID_FILE_ATTRIBUTES)
				G::Server.pfnPrecacheModel(const_cast<char *>(model));
		}

		G::Engine.Con_DPrintf("Mad Simon XI: chaos mode is loaded, %d models and %d sounds in total.\n", count(models), count(sounds));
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

void Chaos::HurtMonstersAround(const Vector &at, float radius, float damage)
{
	for (auto ent : Monsters(4000.0f))
	{
		const float dist = (Middle(ent) - at).Length();
		if (dist < radius)
			HurtMonster(ent, damage * (1.0f - 0.6f * dist / radius));
	}
}
