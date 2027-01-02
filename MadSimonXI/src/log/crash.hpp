#pragma once

#include <string>

#include "fixes/patch.hpp"

//
// What happened when the game breaks. A thread that is made beforehand writes it down, as
// the one that crashed may have no room left, and a program of its own shows it, so that
// the game can end at once.
//
namespace Crash
{
	// The first as early as possible, the second when the game is running
	extern void Install();
	extern bool InstallGame(const Fixes::Module &engine);
	extern void Closing(); // From here on a crash is nothing that the player has to hear about
	extern void Remove();

	extern void Register();
	extern void Update(); // Every frame

	extern bool HasComputer(); // There is a graphics card to speak of
	extern std::string Computer(); // Graphics card, processor and Windows

	// Something that may explain a crash a moment later. The report shows the last ones.
	extern void Note(const char *format, ...);
}
