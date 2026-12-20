#pragma once

#include "npc.hpp"

#include "fixes/patch.hpp"

namespace Npc
{
	using Fixes::Member;

	// Members of CBaseMonster in 1.6a
	enum Offset_t : uintptr_t
	{
		GroundSpeed = 0xF0,
		SequenceFinished = 0xF8,
		Conditions = 0x180,
		Enemy = 0x184,		// The edict of the handle, the serial number comes after it
		OldEnemies = 0x194,	// Four handles
		MonsterActivity = 0x214,
		MonsterState = 0x224,
		IdealState = 0x228,
		Memory = 0x2EC,
		Class = 0x350,		// Both are in the saved game, so sides are as well
		PlayerReact = 0x354,
		MakerClassname = 0x368,
	};

	constexpr int MemoryKilled = 1 << 7;
	constexpr int StateAlert = 3, StateScript = 6;

	// The game has factions of its own. These are its numbers for them.
	enum Side_t
	{
		SIDE_NORMAL = 0,
		SIDE_PASSIVE = 6,
		SIDE_ALLY = 11,
		SIDE_A = 14,
		SIDE_B = 15,
	};

	// What is known about an enemy of this map
	struct State_t
	{
		int serial = -1;
		bool is_enemy = false;

		bool frozen = false;	// Chosen by the player
		bool held = false;		// It stands still right now
		float held_rate = 1.0f;

		float rate = 0.0f;		// Speed of the animation before and after the change
		float scaled = 0.0f;	// 0 if it was not changed

		bool killed = false;
		bool has_mode = false;	// Its side is settled, the setting for all of them is done with it
		bool has_original = false;
		int original_class = 0, original_react = 0;

		Vector home = Vector(0, 0, 0), home_angles = Vector(0, 0, 0);

		float look_again = 0.0f;
		bool is_seen = false;
	};

	extern cvar_t *gFreeze, *gNoSpawn, *gHealth, *gSpeed, *gDamage, *gSides, *gBars, *gNoScares, *gCorpses;

	extern float Now();
	extern bool IsSinglePlayer();
	extern edict_t *Player();
	extern edict_t *EntOf(const void *monster);
	extern State_t &StateOf(const edict_t *ent);
	extern bool IsEnemy(const edict_t *ent); // Dead or alive
	extern void ThinkAgain(void *monster, float delay);

	// sides.cpp
	extern bool InstallSides(const Fixes::Module &server);
	extern Side_t SideOf(const edict_t *ent);
	extern void SetSide(edict_t *ent, Side_t side);
	extern void ForgetEnemies(edict_t *ent);
	extern void ApplyMode(edict_t *ent); // The side that the setting gives to everybody

	// possess.cpp
	extern bool Possess(edict_t *ent);
	extern bool IsPossessed(const edict_t *ent);
	extern void ThinkPossessed(edict_t *ent);
	extern void UpdatePossessed();
	extern void DrawPossessed();
	extern void ForgetPossessed();

	// scares.cpp
	extern bool InstallScares(const Fixes::Module &server);
}
