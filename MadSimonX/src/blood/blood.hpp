#pragma once

#include "core/global.hpp"

struct cl_entity_s;

//
// Every melee weapon gets bloodier with each hit, in seven stages. The first one is
// clean and the last one reaches the hands. The game has this for the switchblade
// only, up to the fourth stage. Each weapon remembers its blood, also in saved
// games, until it is cleaned in the inventory.
//
namespace Blood
{
	constexpr int FirstStage = 1, LastStage = 7;

	extern int HeldStage(); // Zero when unavailable
	extern void Register();
	extern bool Install();

	// More blood around a hit, and marks around bullet holes
	extern void RegisterDecals();
	extern bool InstallDecals();
	extern void ReadyDecals(); // The game reads its list at the first hole otherwise

	extern void OnMapStart();
	extern void Reset(); // The map ends

	// Around the drawing of a model that is held.
	extern int DroppedStage(int index, const char *model);
	extern void BeginModel(const char *model, bool is_left, int droppedStage = 0);
	extern void EndModel();
	extern float WipeProgress(bool left);
	extern bool BeginWipe(bool left);
	extern void EndWipe();
}
