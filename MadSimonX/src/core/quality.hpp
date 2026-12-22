#pragma once

// The best picture that the engine can show. Only with '-maxquality' on the
// command line, otherwise nothing of this does anything.
namespace Quality
{
	// When the DLL loads: the hooks, and room for big textures.
	extern void Init();
	extern bool IsOn();

	// When the game has loaded: the settings and the window.
	extern void OnGameLoaded();

	// Around the writing of config.cfg: the player's own settings go in there.
	extern void PutVarsBack(bool before);
}
