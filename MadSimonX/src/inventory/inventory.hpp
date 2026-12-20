#pragma once

#include "core/global.hpp"

//
// More pages for the inventory, larger stacks, and emptying it again. The game keeps
// its six places, they are a window onto the page that is open. Everything here is
// for the game of one player, and off the game behaves as it always did. See
// docs/inventory.md.
//
namespace Inventory
{
	extern void Register();
	extern bool Install();
	extern void Reset(); // The map ends

	// The pages in the screen of the inventory, every frame.
	extern bool IsPanelOpen();
	extern void UpdatePanel();
	extern bool ProcessInput(UINT msg, WPARAM wParam);

	// For the menu: null if it can be done, or what is in the way.
	extern const char *WhyNot();
	extern bool CanUndo();
	extern bool KeepsQuestItems();
	extern bool HasBackpack();

	// The pickaxe's own pictures for an inventory script, or null. The game shows
	// the hammer's, with its text too high. Only if the asset files are installed.
	extern const char *OwnPicture(const char *script, const char *key);
}
