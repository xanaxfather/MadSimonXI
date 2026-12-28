#pragma once

#include <string>
#include <utility>
#include <vector>

#include "core/global.hpp"

#include <string>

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
	extern bool ProcessInput(UINT msg, WPARAM wParam, LPARAM flags);

	// For the menu: null if it can be done, or what is in the way.
	extern const char *WhyNot();
	extern bool CanUndo();
	extern bool KeepsQuestItems();
	extern bool HasBackpack();

	// A line of the file of an item, like its name. Never null.
	extern const char *ItemText(const char *key, const char *script);

	// Loaded rounds of a gun that the player has, or -1.
	extern int LoadedRounds(const std::string &script);

	// Weapons, syringes and rounds without the things of the story, for New Game+
	struct Gear_t
	{
		std::vector<std::pair<std::string, int>> items, rounds;
	};
	extern Gear_t GetGear();
	extern void GiveRounds(const Gear_t &gear);
	extern void Tell(const char *text); // As the game writes messages

	// The screen of the documents, every frame and for keys and clicks.
	extern bool DocumentsInput(UINT msg, WPARAM wParam);
	extern void OpenDocuments();

	// Heals with the weakest healing item, from the key or "smn_quick_heal".
	extern void UpdateQuickHeal();

	// Pictures of the asset files in place of the game's for an inventory script, or
	// null: the Pickaxe's own, and a centred Sledgehammer description.
	extern const char *OwnPicture(const char *script, const char *key);
}
