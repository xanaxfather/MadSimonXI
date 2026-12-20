#pragma once

#include "skins.hpp"

#include <string>

#include "fixes/patch.hpp"

namespace Skins
{
	// Files of the custom folder, by the path inside of it: "models/slower.mdl"
	extern bool Has(const std::string &file);
	extern std::string PathTo(const std::string &file); // From the folder of the game
	extern std::string Tidy(const char *path);			// Lower case, one kind of slash

	extern cvar_t *gEnemies, *gMusic, *gWeapons;

	// Whether the enemy with this number wears the custom skin
	extern bool IsCustom(int index);
	extern int VoiceOf(int index); // 0 or 1, always the same for one enemy

	// sounds.cpp
	extern bool InstallSounds();
	extern void RemoveSounds();
	extern void UpdateMusic();
	extern void PrintSounds();
}
