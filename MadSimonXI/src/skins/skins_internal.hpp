#pragma once

#include "skins.hpp"
#include "packs.hpp"

#include <string>

#include "fixes/patch.hpp"

namespace Skins
{
	extern cvar_t *gEnemies, *gMusic, *gWeapons;

	// Whether the enemy with this number wears the custom skin
	extern bool IsCustom(int index);
	extern int VoiceOf(int index); // 0 or 1, always the same for one enemy
	extern int PackOf(int index);  // The one that its skin is from, or NO_PACK

	// sounds.cpp
	extern bool InstallSounds();
	extern void RemoveSounds();
	extern void UpdateMusic();
	extern void PrintSounds();
}
