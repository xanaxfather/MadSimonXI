#pragma once

//
// Bugs of the game that are fixed while it runs. Most were found, and first fixed,
// by caixax for ReCoF (https://github.com/caixax/ReCoF, MIT License). The numbers
// in the comments (B117) are the ones of its bug list.
//
// Only mistakes are fixed. Nothing here changes how the game is meant to look or
// play.
//

namespace Fixes
{
	// As early as possible, before the game has drawn any text.
	void InstallEngine();

	// When hl.dll and client.dll are loaded.
	void Install();

	// Takes out all hooks, before MadSimonX is unloaded. The game loads client.dll
	// twice when it starts, and MadSimonX with it.
	void Remove();

	// Shows which fixes do not fit this copy of the game.
	void PrintProblems();

	// For the files in this folder.
	void InstallServer();
	void InstallClientEarly();
	void InstallClient();
	void FreeProcessor();

	// Counts a fix and keeps its name if it failed.
	void Check(const char *name, bool is_installed);
}
