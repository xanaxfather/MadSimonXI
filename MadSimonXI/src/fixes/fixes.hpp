#pragma once

#include <string>

//
// Bugs of the game that are fixed while it runs. Most were found, and first fixed,
// by caixax for ReCoF (https://github.com/caixax/ReCoF, MIT License). The numbers
// in the comments (B117) are the ones of its bug list.
//
// Only mistakes are fixed. Nothing here changes how the game is meant to look or
// play.
//

struct edict_s;

namespace Fixes
{
	// As early as possible, before the game has drawn any text.
	void InstallEngine();

	// More room in the tables of the engine
	void InstallLimits();
	void InstallRainLimit();

	// With the deferred fixes, when the engine has its commands and GameUI is loaded.
	void InstallOptions();
	bool InstallScreen();
	bool InstallMenus();
	void InstallStutter();

	// The gas mask with the night vision is on, not just being put on or taken off (B199)
	bool IsMaskOn();

	// Smoke, sparks and blood of the game (B189)
	void ForgetParticle(void *system);
	int ParticleSystems();

	// Models are drawn past the engine, which then thinks that the last picture it used is
	// still there. Blood became a box with the skin of a monster, white or black.
	void ForgetTexture();

	// Whether a dead monster can be seen although its feet cannot
	bool IsBodyInView(edict_s *entity, unsigned char *set);

	// When hl.dll and client.dll are loaded.
	void Install();

	// Takes out all hooks, before Mad Simon XI is unloaded. The game loads client.dll
	// twice when it starts, and Mad Simon XI with it.
	void Remove();

	// Shows which fixes do not fit this copy of the game.
	void PrintProblems();
	std::string Problems(); // The names of those that do not fit, empty if all do

	// For the files in this folder.
	void InstallServer();
	void InstallClientEarly();
	void InstallClient();
	void InstallCoop();
	void InstallButtons();
	bool InstallFiles();
	void FreeProcessor();

	// The line that is being typed into the chat.
	void DrawChat();

	// Counts a fix and keeps its name if it failed.
	void Check(const char *name, bool is_installed);
}
