#pragma once

#include "core/global.hpp"

// Control over the enemies, in single player only: freezing, speed, health and
// damage, sides, taking one over, health bars, corpses and scares.
namespace Npc
{
	extern void Register();
	extern bool Install();

	extern void Update();	// Every frame
	extern void Draw();		// Health bars, and the hint while one is controlled
	extern void OnSave();	// The game is about to be saved
	extern void Reset();	// The map is gone

	extern void AfterCreateMove(usercmd_t *cmd);
	extern void OnCalcRefdef(ref_params_t *params);
	extern bool IsPossessing();
	extern void StopPossessing();

	// Scares are only hidden, so everything they set off still happens.
	extern bool HidesEntity(const edict_t *ent);

	// For the menu
	extern const char *SideName(const edict_t *ent);
	extern bool IsFrozen(const edict_t *ent);
	extern bool IsAlive(const edict_t *ent); // An enemy that has not been killed
	extern int FallenCount();
}
