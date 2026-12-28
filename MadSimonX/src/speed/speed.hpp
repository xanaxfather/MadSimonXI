#pragma once

#include <string>

#include "fixes/patch.hpp"

//
// Makes the game faster without a change to the picture. It draws most things one
// by one, so it waits for one core of the processor while the graphics card has
// little to do.
//

namespace Speed
{
	extern void Register();
	extern bool Install();

	// Around the drawing of the picture: options are found by their name faster in between.
	extern void StartLookups();
	extern void EndLookups();


	// Reads the files of items, hints and weapons once in the background. (B363)
	extern void WarmFiles();

	// Reads the files of the maps behind the exits, until the map is left.
	extern void RegisterNextMaps();
	extern void ReadNextMaps();
	extern void StopNextMaps();

	// The models and walls of the last map are gone.
	extern void OnNewMap();

	// The flashlight throws shadows, see lamp_shadow.cpp
	extern bool HasLampShadows();
	extern std::string DescribeLamps(); // One line for each, for smn_lamps and the session log

	// Loads what the first shot and the first hit need, once for each map.
	extern void GetReady();
	extern void ForgetReady();

	// Once per frame, for smn_frame_times.
	extern void CountFrame();

	// The intro, which any key skips, and the loading picture.
	extern void ShowStart(HWND window);
	extern void CloseStartScreen();

	// Watches the option for both.
	extern void UpdateStart();

	// Reads pictures and files faster.
	extern bool InstallLoading(const Fixes::Module &engine);

	// The game can use 4 GB of memory instead of 2, from its next start on.
	extern bool HasMoreMemory();
}
