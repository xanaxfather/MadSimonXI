#pragma once

#include <Windows.h>

//
// A tab of our own in the options of the game, for what changes how the game is
// played. It is a second copy of the game's "Advanced" page, which makes its rows
// out of a text. That text comes from here, so no file of the game is changed.
//
namespace GameOptions
{
	extern bool Install();

	// The mouse wheel while the engine's menu is open. True if it did not turn far enough yet.
	extern bool ProcessWheel(UINT msg, WPARAM &wParam);
}
