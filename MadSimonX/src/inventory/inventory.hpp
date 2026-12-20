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

	// Pictures of the asset files in place of the game's for an inventory script, or
	// null: the Pickaxe's own, and a centred Sledgehammer description.
	extern const char *OwnPicture(const char *script, const char *key);
}
