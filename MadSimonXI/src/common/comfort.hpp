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
		DOCUMENT_TOOLS, // Search, sorting and "NEW" in the documents
		QUICK_HEAL,    // Virtual key that heals, 0 for none
		SAVE_REMINDER, // Minutes without saving until a reminder, 0 for none
		SAVE_HINT,     // 1 smoke trail, 2 Simon's words, 3 compass
		LOCKED_DOORS,  // Simon remembers doors that were locked
		PAUSE_READING, // The game stops while notes and documents are open
		COMBINE_HINTS, // Items that go together are marked in the inventory
		FOOTSTEPS,
		STEP_REFLECTIONS,
		WEAPON_OBSTRUCTION,
		MAGAZINE_DROPS,
		OPTION_COUNT,
	};

	extern bool IsOn(Option option);

	// The inventory, a note, puzzle or menu of the game
	extern bool IsScreenOpen();
	extern float Value(Option option);

	// Right after a load or a new map, when the game gives everything again
	extern bool IsQuiet();

	extern void Register();
	extern bool Install();

	extern bool ProcessInput(UINT msg, WPARAM wParam);
	extern void Update(); // Every frame of play
	extern void Draw();
	extern void Reset();
	extern bool IsPausedToRead(); // By "Pause while reading", not by the menu

	// From the server, when ammunition was given with a message. The script is that of
	// a custom item that was picked up, or null.
	extern void NoteAmmo(const char *ammo, int amount, const char *script);
}
