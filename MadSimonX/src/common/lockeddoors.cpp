#include "lockeddoors.hpp"

#include "common/comfort.hpp"
#include "common/simon.h"
#include "fixes/patch.hpp"
#include "utils/ent_utils.hpp"

#include <fstream>
#include <map>
#include <set>
#include <string>

using Fixes::Member;

constexpr uintptr_t DoorLockedBy = 0x190; // What unlocks it, empty once it is open
constexpr float Reach = 110.0f;           // A little more than the reach of "use"
constexpr float LookTime = 0.4f, Again = 45.0f, AfterTrying = 8.0f;

static BYTE *gServer;
static std::set<std::string> gDoors; // "map model"
static bool gIsLoaded;

static std::string Path()
{
	return std::string(G::Engine.pfnGetGameDirectory()) + "\\madsimon_doors.txt";
}

static std::string MapName()
{
	auto level = G::Engine.pfnGetLevelName();
	std::string name = level ? level : "";
	if (auto slash = name.find_last_of("/\\"); slash != std::string::npos)
		name.erase(0, slash + 1);
	if (auto dot = name.rfind('.'); dot != std::string::npos)
		name.erase(dot);
	return name;
}

static std::string KeyOf(edict_t *door)
{
	return MapName() + " " + U::Ent::Str(door->v.model);
}

static void Load()
{
	gIsLoaded = true;
	std::ifstream file(Path());
	for (std::string line; std::getline(file, line);)
	{
		if (!line.empty())
			gDoors.insert(line);
	}
}

static bool IsLocked(edict_t *door)
{
	return door->pvPrivateData && Member<string_t>(door->pvPrivateData, DoorLockedBy) != 0;
}

static float Now()
{
	return G::Engine.GetClientTime();
}

static std::map<std::string, float> gSaid, gTried; // When, by key

static void(__fastcall *orgUse)(void *, int, void *, void *, int, float);

static void __fastcall hkUse(void *door, int, void *activator, void *caller, int type, float value)
{
	auto pev = door ? Member<entvars_t *>(door, 4) : nullptr; // CBaseEntity::pev
	auto ent = pev ? pev->pContainingEntity : nullptr;
	auto simon = CSimon::Instance().GetEntity();

	if (ent && simon && activator == simon->pvPrivateData && IsLocked(ent) && Comfort::IsOn(Comfort::LOCKED_DOORS))
	{
		if (!gIsLoaded)
			Load();

		const auto key = KeyOf(ent);
		gTried[key] = Now();
		if (gDoors.insert(key).second)
			std::ofstream(Path(), std::ios::app) << key << '\n';
	}

	orgUse(door, 0, activator, caller, type, value);
}

void LockedDoors::Update()
{
	static edict_t *s_looked;
	static float s_since;

	auto simon = CSimon::Instance().GetEntity();
	if (!gServer || !simon || simon->v.health <= 0.0f || !Comfort::IsOn(Comfort::LOCKED_DOORS))
		return;

	if (!gIsLoaded)
		Load();

	// What is right in front of the eyes
	Vector forward;
	G::Engine.pfnAngleVectors(simon->v.v_angle, forward, nullptr, nullptr);
	const Vector eyes = simon->v.origin + simon->v.view_ofs;
	TraceResult tr;
	G::Server.pfnTraceLine(eyes, eyes + forward * Reach, ignore_monsters, simon, &tr);

	auto door = tr.flFraction < 1.0f && tr.pHit && !tr.pHit->free && !strcmp(U::Ent::Str(tr.pHit->v.classname), "inter_door") ? tr.pHit : nullptr;
	const float now = Now();

	if (door != s_looked)
	{
		s_looked = door;
		s_since = now;
	}

	if (!door || now - s_since < LookTime || !IsLocked(door))
		return;

	const auto key = KeyOf(door);
	if (!gDoors.contains(key))
		return;

	// Not right after trying it, which says the door's own words, and not over and over
	auto said = gSaid.find(key), tried = gTried.find(key);
	if ((said != gSaid.end() && now - said->second < Again && now >= said->second) || (tried != gTried.end() && now - tried->second < AfterTrying && now >= tried->second))
		return;

	gSaid[key] = now;
	reinterpret_cast<void(__cdecl *)(void *, const char *, int, int)>(gServer + 0x119810)(simon->pvPrivateData, "I already tried this door. It's locked.", 5, 0);
}

bool LockedDoors::Install()
{
	const Fixes::Module server(M::GetModLib());

	static constexpr BYTE c_use[] = { 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x88, 0x00, 0x00, 0x00, 0xA1 };
	static constexpr BYTE c_locked[] = { 0x33, 0xC0, 0x39, 0x81, 0x90, 0x01, 0x00, 0x00 }; // IsLocked, which tells where it is
	if (memcmp(server.At(0x48F70), c_use, sizeof(c_use)) || memcmp(server.At(0x48540), c_locked, sizeof(c_locked)))
		return false;

	gServer = server.At<BYTE>(0);
	return server.Hook(0x48F70, hkUse, &orgUse);
}
