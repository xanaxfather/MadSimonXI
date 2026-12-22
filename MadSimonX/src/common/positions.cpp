#include "world/ghost.hpp"
#include "positions.hpp"

#include <array>
#include <cstdio>
#include <map>
#include <optional>
#include <string>

#include "core/global.hpp"

#include "common/simon.h"
#include "common/movement.hpp"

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
	Ghost::Spoil();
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
	Movement::ClearFall(ent);

	G::Engine.SetViewAngles(pos.angles);
}

bool Positions::IsUsed(int slot)
{
	auto it = gMaps.find(GetMapName());
	return it != gMaps.end() && it->second[slot - 1].has_value();
}

static edict_t *LocalPlayer()
{
	if (G::Engine.GetMaxClients() == 1)
		return GetLivingPlayer();
	G::Engine.Con_Printf("Start a single-player game first.\n");
	return nullptr;
}

static void Health()
{
	auto ent = LocalPlayer();
	if (!ent)
		return;
	if (G::Engine.Cmd_Argc() > 1)
	{
		char *end;
		const long hp = strtol(G::Engine.Cmd_Argv(1), &end, 10);
		if (*end || hp < 1 || hp > 100)
			return G::Engine.Con_Printf("Usage: smn_health [1-100]\n");
		ent->v.health = float(hp);
	}
	G::Engine.Con_Printf("Health: %.0f\n", ent->v.health);
}

static bool ClearSpot(edict_t *ent, const Vector &spot, int hull)
{
	TraceResult tr;
	G::Server.pfnTraceHull(spot, spot, dont_ignore_monsters, hull, ent, &tr);
	const int contents = G::Server.pfnPointContents(spot);
	return !tr.fStartSolid && !tr.fAllSolid && (contents == CONTENTS_EMPTY || contents == CONTENTS_WATER);
}

static void Relocate(bool aim)
{
	auto ent = LocalPlayer();
	if (!ent)
		return;

	const int hull = (ent->v.flags & FL_DUCKING) ? head_hull : human_hull;
	const float half = hull == head_hull ? 18.f : 36.f;
	Vector best;
	float nearest = 1e9f;
	TraceResult tr;
	if (aim)
	{
		Vector angles, forward;
		G::Engine.GetViewAngles(angles);
		G::Engine.pfnAngleVectors(angles, forward, nullptr, nullptr);
		Vector eyes = ent->v.origin + ent->v.view_ofs;
		eyes.z += (ent->v.view_ofs.z + half) * (Movement::PlayerScale() - 1);
		G::Server.pfnTraceLine(eyes, eyes + forward * 8192.f, dont_ignore_monsters, ent, &tr);
		if (tr.flFraction == 1 || tr.fStartSolid || tr.fAllSolid)
			return G::Engine.Con_Printf("Aim at a visible surface.\n");

		// Offset by the hull extent along the surface normal, including corners.
		const Vector n = tr.vecPlaneNormal;
		const Vector target = tr.vecEndPos + n * (1.f + 16.f * (fabsf(n.x) + fabsf(n.y)) + half * fabsf(n.z));
		for (int back = 0; back <= 64; back += 4)
		{
			best = target - forward * float(back);
			if (ClearSpot(ent, best, hull))
			{
				nearest = 0;
				break;
			}
		}
	}
	else
	{
		// Rank walkable landings by actual distance, including differences in floor height.
		for (int radius : { 8, 16, 24, 32, 48, 64, 96, 128, 192, 256 })
		{
			if (radius >= nearest)
				break;
			for (int i = 0; i < 16; ++i)
			{
				const float a = i * 0.39269908f;
				const Vector base = ent->v.origin + Vector(radius * cosf(a), radius * sinf(a), 0);
				for (float lift : { 1.f, 20.f, 48.f })
				{
					G::Server.pfnTraceHull(base + Vector(0, 0, lift), base - Vector(0, 0, 64), dont_ignore_monsters, hull, ent, &tr);
					if (tr.fStartSolid || tr.fAllSolid || tr.flFraction == 1 || tr.vecPlaneNormal.z < 0.7f)
						continue;
					const Vector spot = tr.vecEndPos + Vector(0, 0, 1);
					const float distance = (spot - ent->v.origin).Length();
					if (distance < nearest && ClearSpot(ent, spot, hull))
					{
						nearest = distance;
						best = spot;
					}
					break;
				}
			}
		}
	}
	if (nearest == 1e9f)
		return G::Engine.Con_Printf("No clear destination.\n");
	ent->v.velocity = ent->v.basevelocity = G::ZeroVec;
	ent->v.flags &= ~FL_ONGROUND;
	ent->v.groundentity = nullptr;
	Movement::ClearFall(ent);
	G::Server.pfnSetOrigin(ent, best);
	G::Engine.Con_Printf("Moved to %.1f %.1f %.1f\n", best.x, best.y, best.z);
}

void Positions::Register()
{
	ReadPositions();

	G::Engine.pfnAddCommand("smn_health", Health);
	G::Engine.pfnAddCommand("smn_unstuck", [] { Relocate(false); });
	G::Engine.pfnAddCommand("smn_teleport", [] { Relocate(true); });
	G::Engine.pfnAddCommand("smn_savepos", SavePos_f);
	G::Engine.pfnAddCommand("smn_loadpos", LoadPos_f);
}
