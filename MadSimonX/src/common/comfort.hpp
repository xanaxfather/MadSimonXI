#pragma once

#include <Windows.h>

//
// Small things that make the game easier to read and to use. Each one is an option
// on the Gameplay tab of the game's own options. Off, the game is as it was.
//
namespace Comfort
{
	enum Option
	{
		STACK_SIZES,   // "x3" on stacks
		AMMO_COUNTS,   // Loaded and spare rounds on guns
		HEALING_GAUGE, // How many syringes there are, under them
		PAGE_DOTS,     // Pages as dots instead of "PAGE 1 / 3"
		PICKUP_NOTES,  // Picture and words at the side for what was picked up
		HOLD_TO_DROP,  // Drop only after holding the button
		ESC_CLOSES,    // Esc leaves keypads, padlocks and computers
		OPTION_COUNT,
	};

	extern bool IsOn(Option option);

	extern void Register();
	extern bool Install();

	extern bool ProcessInput(UINT msg, WPARAM wParam);
	extern void Draw();
	extern void Reset();

	// From the server, when ammunition was given with a message. The script is that of
	// a custom item that was picked up, or null.
	extern void NoteAmmo(const char *ammo, int amount, const char *script);
}
