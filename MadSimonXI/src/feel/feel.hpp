#pragma once

#include "core/global.hpp"

//
// How the game answers to the hands of the player: what a hit looks like, and that a
// button that was pressed a moment too early still counts.
//
namespace Feel
{
	extern void Register();
	extern bool Install();
	extern void Reset(); // The map ends

	// Hits. The server reports them, everything else is only drawn.

	extern void OnTrace(const Vector &start, const Vector &end, const TraceResult &tr, const edict_t *skip, bool is_swing);
	extern void OnDamage(const edict_t *victim, float amount, float health_before, bool bleeds);

	extern void MoveMonster(int index, float(*place)[4]); // Its matrix, right before it is drawn
	extern float HandDelay(float animtime); // Seconds that the animation of the hands is behind
	extern void OnCalcRefdef(ref_params_t *params);
	extern void DrawWorld();

	// Buttons

	extern void BeforeThink(edict_t *ent); // The server is about to look at the buttons
	extern void BeforeCreateMove();
	extern void AfterCreateMove(usercmd_s *cmd);
}
