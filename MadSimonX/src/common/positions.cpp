#include "positions.hpp"

#include <array>
#include <cstdio>
#include <map>
#include <optional>
#include <string>

#include "core/global.hpp"

#include "common/simon.h"

#define POSITIONS_FILE "madsimon_positions.txt"

struct Position_t
{
	// The bottom of the player's box rather than its center, so a position that
	// was saved crouched is valid when standing, and the other way around.
	Vector feet;
	Vector angles;
	Vector velocity;
};

using Slots_t = std::array<std::optional<Position_t>, Positions::MaxSlots>;

static std::map<std::string, Slots_t> gMaps;

static std::string GetFilePath()
{
	return std::string(G::Engine.pfnGetGameDirectory()) + "\\" POSITIONS_FILE;
}

// "maps/c_start.bsp" -> "c_start"
static std::string GetMapName()
{
	auto level = G::Engine.pfnGetLevelName();
	std::string name = level ? level : "";

	if (auto slash = name.find_last_of("/\\"); slash != std::string::npos)
		name.erase(0, slash + 1);

	if (auto dot = name.rfind('.'); dot != std::string::npos)
		name.erase(dot);

	return name;
}

static void ReadPositions()
{
	FILE *f = fopen(GetFilePath().c_str(), "r");
	if (!f)
		return;

	char line[256];
	while (fgets(line, sizeof(line), f))
	{
		char map[64];
		int slot;
		Position_t pos;

		const int read = sscanf(line, "%63s %d %f %f %f %f %f %f %f %f %f", map, &slot,
			&pos.feet.x, &pos.feet.y, &pos.feet.z,
			&pos.angles.x, &pos.angles.y, &pos.angles.z,
			&pos.velocity.x, &pos.velocity.y, &pos.velocity.z);

		if (read == 11 && slot >= 1 && slot <= Positions::MaxSlots)
			gMaps[map][slot - 1] = pos;
	}

	fclose(f);
}

static bool WritePositions()
{
	FILE *f = fopen(GetFilePath().c_str(), "w");
	if (!f)
		return false;

	for (auto &&[map, slots] : gMaps)
	{
		for (int i = 0; i < Positions::MaxSlots; i++)
		{
			if (!slots[i])
				continue;

			auto &&p = *slots[i];
			fprintf(f, "%s %d %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f\n", map.c_str(), i + 1,
				p.feet.x, p.feet.y, p.feet.z,
				p.angles.x, p.angles.y, p.angles.z,
				p.velocity.x, p.velocity.y, p.velocity.z);
		}
	}

	return fclose(f) == 0;
}

// Returns 0 if the argument is wrong.
static int GetSlotArg()
{
	if (G::Engine.Cmd_Argc() < 2)
		return 1;

	const int slot = atoi(G::Engine.Cmd_Argv(1));
	if (slot >= 1 && slot <= Positions::MaxSlots)
		return slot;

	G::Engine.Con_Printf("Syntax: %s [1-%d]\n", G::Engine.Cmd_Argv(0), Positions::MaxSlots);
	return 0;
}

static edict_t *GetLivingPlayer()
{
	auto ent = CSimon::Instance().GetEntity();

	if (!ent || ent->v.deadflag != DEAD_NO)
	{
		G::Engine.Con_Printf("You have to be alive and in the game.\n");
		return nullptr;
	}

	return ent;
}

static void SavePos_f()
{
	const int slot = GetSlotArg();
	if (!slot)
		return;

	auto ent = GetLivingPlayer();
	if (!ent)
		return;

	Position_t pos;
	pos.feet = ent->v.origin + Vector(0.0f, 0.0f, ent->v.mins.z);
	pos.velocity = ent->v.velocity;
	G::Engine.GetViewAngles(pos.angles);

	gMaps[GetMapName()][slot - 1] = pos;

	if (WritePositions())
		G::Engine.Con_Printf("Position %d saved.\n", slot);
	else
		G::Engine.Con_Printf("Position %d saved for this session only: could not write '%s'.\n", slot, GetFilePath().c_str());
}

static void LoadPos_f()
{
	const int slot = GetSlotArg();
	if (!slot)
		return;

	auto ent = GetLivingPlayer();
	if (!ent)
		return;

	if (!Positions::IsUsed(slot))
	{
		G::Engine.Con_Printf("Position %d is empty on this map.\n", slot);
		return;
	}

	Position_t pos = *gMaps[GetMapName()][slot - 1];
	const Vector origin = pos.feet - Vector(0.0f, 0.0f, ent->v.mins.z);

	if (ent->v.movetype != MOVETYPE_NOCLIP)
	{
		const int hull = (ent->v.flags & FL_DUCKING) ? head_hull : human_hull;

		TraceResult tr;
		G::Server.pfnTraceHull(origin, origin, dont_ignore_monsters, hull, ent, &tr);

		if (tr.fStartSolid)
		{
			G::Engine.Con_Printf("Position %d is blocked. If it was saved while crouching, crouch first.\n", slot);
			return;
		}
	}

	G::Server.pfnSetOrigin(ent, origin);

	ent->v.velocity = pos.velocity;
	ent->v.basevelocity = G::ZeroVec;
	ent->v.flags &= ~FL_ONGROUND;
	ent->v.groundentity = nullptr;

	// Otherwise the fall we have just left would hurt at the new place.
	ent->v.flFallVelocity = 0.0f;

	G::Engine.SetViewAngles(pos.angles);
}

bool Positions::IsUsed(int slot)
{
	auto it = gMaps.find(GetMapName());
	return it != gMaps.end() && it->second[slot - 1].has_value();
}

void Positions::Register()
{
	ReadPositions();

	G::Engine.pfnAddCommand("smn_savepos", SavePos_f);
	G::Engine.pfnAddCommand("smn_loadpos", LoadPos_f);
}
