#include "world_internal.hpp"

#include <algorithm>

#include "bots/bots.hpp"
#include "common/simon.h"
#include "utils/ent_utils.hpp"

using namespace World;

//
// What keeps the player where the story wants them: doors, changes of the map,
// cutscenes and walls that can not be seen.
//

static Option_t gStay, gSkipScenes, gNoClipWalls;

static bool Is(const edict_t *ent, const char *classname)
{
	return !strcmp(U::Ent::Str(ent->v.classname), classname);
}

// Doors

enum DoorOffset_t : uintptr_t
{
	MASTER = 0x17C,	// Somebody else has to allow it
	DISABLED = 0x180,	// These are only there in an inter_door
	LOCKED_BY = 0x190,
	LOCKED_TEXT = 0x194,
};

static bool IsDoor(const edict_t *ent)
{
	return ent && ent->pvPrivateData && (Is(ent, "inter_door") || Is(ent, "func_door") || Is(ent, "func_door_rotating") || Is(ent, "momentary_door"));
}

static bool Unlock(edict_t *ent)
{
	auto door = ent->pvPrivateData;
	bool was_locked = Member<string_t>(door, MASTER) != 0;
	Member<string_t>(door, MASTER) = 0;

	if (Is(ent, "inter_door"))
	{
		was_locked |= Member<string_t>(door, LOCKED_BY) != 0 || Member<bool>(door, DISABLED);
		Member<string_t>(door, LOCKED_BY) = Member<string_t>(door, LOCKED_TEXT) = 0;
		Member<bool>(door, DISABLED) = false;
	}

	return was_locked;
}

static void UnlockAll_f()
{
	int count = 0;
	for (int i = 1; i < U::Ent::Count(); i++)
	{
		if (auto ent = U::Ent::Get(i); IsDoor(ent))
			count += Unlock(ent);
	}

	G::Engine.Con_Printf(count ? "%d doors have been unlocked.\n" : "No door on this map is locked.\n", count);
}

static void OpenDoor_f()
{
	auto me = U::Ent::Get(1);
	if (!me || (*P::gGlobals)->maxClients != 1)
		return;

	auto &&simon = CSimon::Instance();
	const Vector end = simon.GetViewTraceEnd();

	// Many doors are a model with the real door behind it, so the one that is
	// closest to where the player looks counts.
	edict_t *found = nullptr;
	float nearest = 64.0f;
	for (int i = 1; i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);
		if (!IsDoor(ent))
			continue;

		Vector to;
		for (int j = 0; j < 3; j++)
			to[j] = std::clamp(end[j], ent->v.absmin[j], ent->v.absmax[j]);

		if (const float distance = (to - end).Length(); distance < nearest)
		{
			nearest = distance;
			found = ent;
		}
	}

	if (!found)
	{
		G::Engine.Con_Printf("You are not looking at a door.\n");
		return;
	}

	Unlock(found);
	G::EntityInterface.pfnUse(found, me);
}

// Changes of the map

static void(__fastcall *orgChangeLevel)(void *, int, CBaseEntity *);

static void __fastcall hkChangeLevel(void *self, int edx, CBaseEntity *who)
{
	if (!gStay.On() || (*P::gGlobals)->maxClients != 1)
		return orgChangeLevel(self, edx, who);

	static float s_told = -10.0f;
	const float now = G::Engine.GetClientTime();
	if (now < s_told || now > s_told + 5.0f)
	{
		s_told = now;
		G::Engine.Con_Printf("This would lead to another map. Map transitions are switched off.\n");
	}
}

//
// Cutscenes. The camera of the game has a function for leaving one early, which
// also starts what comes after it.
//

static int gScene = -1;
static float gSceneStart;

static bool SkipScene()
{
	if (Bots::IsCoop())
		return CoopScenes::Skip();

	auto ent = U::Ent::Get(Camera::ViewEntity());
	if (Camera::ViewEntity() <= 1 || !ent || !ent->pvPrivateData || !Is(ent, "trigger_camera"))
		return false;

	CoopScenes::Hush(ent);
	Fixes::Module server(M::GetModLib());
	reinterpret_cast<void(__thiscall *)(void *)>(server.At(0x110340))(ent->pvPrivateData);
	return true;
}

static void SkipScene_f()
{
	if (!SkipScene())
		G::Engine.Con_Printf("There is no cutscene that can be skipped.\n");
}

static void UpdateScenes()
{
	const int view = Camera::ViewEntity();
	const float now = (*P::gGlobals)->time;

	if (view != gScene || now < gSceneStart)
	{
		gScene = view;
		gSceneStart = now;
	}

	// A moment later, when everything that starts with it has started. Once only:
	// some of them can't be left, and those have to play.
	if (view > 1 && gSkipScenes.On() && gSceneStart > 0.0f && now > gSceneStart + 0.3f)
	{
		gSceneStart = 0.0f;
		SkipScene();
	}
}

//
// Invisible walls
//
// Most of them are in the map itself: a place where the hull of the player can't
// go, with nothing in it that a point would hit. So whatever stops the player is
// looked at closely, and only counts if there is really something.
//

static playermove_t *gMove;
static pmtrace_t(*orgPlayerTrace)(float *start, float *end, int flags, int ignore);
static int(*orgTestPosition)(float *pos, pmtrace_t *trace);

static bool IsSolidAt(Vector point)
{
	return gMove->PM_PointContents(point, nullptr) == CONTENTS_SOLID;
}

// The sides of the player's box that face the wall, a bit further in. Points are
// close enough to each other for a thin rail.
static bool TouchesSomething(const Vector &at, const Vector &normal)
{
	constexpr float Step = 4.0f, Reach = 2.0f;

	const Vector mins = gMove->player_mins[gMove->usehull], maxs = gMove->player_maxs[gMove->usehull];
	const Vector from = at - normal * Reach;

	for (int axis = 0; axis < 3; axis++)
	{
		if (fabsf(normal[axis]) < 0.05f)
			continue;

		const int a = (axis + 1) % 3, b = (axis + 2) % 3;
		for (float u = mins[a]; u <= maxs[a]; u += Step)
			for (float v = mins[b]; v <= maxs[b]; v += Step)
			{
				Vector point;
				point[axis] = normal[axis] > 0.0f ? mins[axis] : maxs[axis];
				point[a] = u;
				point[b] = v;
				if (IsSolidAt(from + point))
					return true;
			}
	}

	return false;
}

// Moves the box as a cloud of points, for the inside of an invisible wall.
static pmtrace_t TracePoints(const Vector &start, const Vector &end, int flags, int ignore)
{
	const int hull = gMove->usehull;
	const Vector mins = gMove->player_mins[hull], maxs = gMove->player_maxs[hull];
	const Vector middle = (mins + maxs) * 0.5f, half = (maxs - mins) * 0.5f;

	pmtrace_t best = {};
	best.fraction = 1.0f;
	best.ent = -1;
	best.inopen = true;

	gMove->usehull = 2; // Only a point
	for (int x = -1; x <= 1; x++)
		for (int y = -1; y <= 1; y++)
			for (int z = -2; z <= 2; z++)
			{
				const Vector part = middle + Vector(half.x * x, half.y * y, half.z * z * 0.5f);
				Vector from = start + part, to = end + part;
				const pmtrace_t trace = orgPlayerTrace(from, to, flags, ignore);
				if (!trace.startsolid && trace.fraction < best.fraction)
					best = trace;
			}
	gMove->usehull = hull;

	const Vector stop = start + (end - start) * best.fraction;
	for (int i = 0; i < 3; i++)
		best.endpos[i] = stop[i];
	return best;
}

static pmtrace_t hkPlayerTrace(float *start, float *end, int flags, int ignore)
{
	const pmtrace_t trace = orgPlayerTrace(start, end, flags, ignore);
	if (gMove->usehull == 2 || (trace.fraction >= 1.0f && !trace.startsolid) || trace.ent > 0)
		return trace;

	if (!trace.startsolid)
	{
		const Vector at(trace.endpos[0], trace.endpos[1], trace.endpos[2]);
		const Vector normal(trace.plane.normal[0], trace.plane.normal[1], trace.plane.normal[2]);
		if (TouchesSomething(at, normal))
			return trace;
	}

	return TracePoints(Vector(start[0], start[1], start[2]), Vector(end[0], end[1], end[2]), flags, ignore);
}

static int hkTestPosition(float *pos, pmtrace_t *trace)
{
	const int hit = orgTestPosition(pos, trace);
	if (hit != 0 || gMove->usehull == 2)
		return hit;

	// Stuck in the map. Only if one of the points is as well.
	const int hull = gMove->usehull;
	const Vector mins = gMove->player_mins[hull], maxs = gMove->player_maxs[hull];
	const Vector at(pos[0], pos[1], pos[2]), middle = (mins + maxs) * 0.5f, half = (maxs - mins) * 0.45f;
	for (int x = -1; x <= 1; x++)
		for (int y = -1; y <= 1; y++)
			for (int z = -2; z <= 2; z++)
				if (IsSolidAt(at + middle + Vector(half.x * x, half.y * y, half.z * z * 0.5f)))
					return hit;

	return -1;
}

// A wall that the map has as an entity, but never draws.
static bool IsUnseen(const edict_t *ent)
{
	if (!ent || ent->v.solid != SOLID_BSP || IsDoor(ent) || strncmp(U::Ent::Str(ent->v.classname), "func_", 5))
		return false;

	return (ent->v.effects & EF_NODRAW) || (ent->v.rendermode != kRenderNormal && ent->v.renderamt < 5.0f);
}

static void hkMove(playermove_t *move, int is_server)
{
	if (!gNoClipWalls.On() || !is_server || (*P::gGlobals)->maxClients != 1)
		return G::EntityInterface.pfnPM_Move(move, is_server);

	int count = 1;
	for (int i = 1; i < move->numphysent; i++)
	{
		if (!IsUnseen(U::Ent::Get(move->physents[i].info)))
			move->physents[count++] = move->physents[i];
	}
	move->numphysent = min(count, move->numphysent);

	gMove = move;
	orgPlayerTrace = move->PM_PlayerTrace;
	orgTestPosition = move->PM_TestPlayerPosition;
	move->PM_PlayerTrace = hkPlayerTrace;
	move->PM_TestPlayerPosition = hkTestPosition;

	G::EntityInterface.pfnPM_Move(move, is_server);

	move->PM_PlayerTrace = orgPlayerTrace;
	move->PM_TestPlayerPosition = orgTestPosition;
}

//

void World::UpdateLevel()
{
	UpdateScenes();
}

void World::RegisterLevel()
{
	gStay = MakeOption("smn_no_transitions", "0", false);
	gSkipScenes = MakeOption("smn_skip_cutscenes", "0");
	gNoClipWalls = MakeOption("smn_no_invisible_walls", "0", false);

	G::Engine.pfnAddCommand("smn_unlock_doors", UnlockAll_f);
	G::Engine.pfnAddCommand("smn_open_door", OpenDoor_f);
	G::Engine.pfnAddCommand("smn_skip_scene", SkipScene_f);
}

bool World::InstallLevel()
{
	U::Memory::WritePointer(&P::EntityInterface->pfnPM_Move, hkMove);
	return Fixes::Module(M::GetModLib()).Hook(0x109D40, hkChangeLevel, &orgChangeLevel);
}
