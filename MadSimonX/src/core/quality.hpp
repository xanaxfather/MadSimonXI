#pragma once

// Present the finished frame and optionally supersample it with -maxquality.
namespace Quality
{
	// When the DLL loads: the hooks, and room for big textures.
	extern void Init();
	extern void Register();
	extern void Update(); // Every frame
	extern bool IsOn();
	extern void TouchWindow(); // Draws something into it that nobody sees

	// How much bigger the picture is than the window right now
	extern float Scale();
	extern void TextureViewport(int width, int height);

	// When the game has loaded: the settings and the window.
	extern void OnGameLoaded();
	extern void SteamFrame();
	extern void Shutdown();

	// Around the writing of config.cfg: the player's own settings go in there.
	extern void PutVarsBack(bool before);
}
