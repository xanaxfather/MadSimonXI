#pragma once

//
// How good the picture is, in four steps, and a measurement that finds the best one that this
// graphics card can hold.
//
namespace Graphics
{
	extern void Register();
	extern void Update(bool is_playing); // Every frame
	extern const char *Name(); // Of what is set right now
	extern bool IsMeasuring();

	// "-graphics high", from the launcher
	extern void OnGameLoaded();
}
