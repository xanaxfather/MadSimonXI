#pragma once

#include "core/global.hpp"

#include <string>
#include <utility>
#include <vector>

//
// New weapons and items, made from the ones of the game. Each one is a text file
// in "madsimon\items" that names the weapon it behaves like and what is different
// about it. Nothing here knows a certain item, see docs/custom-items.md.
//
namespace Items
{
	// A picture next to the ammunition that is replaced while the item is held.
	struct Icon_t
	{
		std::string sprite; // Its name in the HUD of the game
		std::string file;
		int offset;         // Moves it down, or up if it is negative
	};

	struct Item_t
	{
		std::string id; // The name of the file, also for "give" and "ent_create"
		std::string name;
		std::string base;
		std::string kind = "weapon";
		std::string help;

		std::string view_model, world_model;
		std::string script;                        // For the inventory, in the format of the game
		std::string slot_picture, preview_picture; // From the script

		std::vector<Icon_t> icons;
		std::vector<std::pair<std::string, std::string>> texts; // What the game says, and what it says instead
	};

	// Only those that have all of their files.
	extern const std::vector<Item_t> &All();

	// Between creating the entity and spawning it.
	extern bool Configure(edict_t *ent, const Item_t &item);

	// The script of the custom item that is being picked up, or null.
	extern const char *TouchedScript();

	extern void Install();
	extern void Remove();

	// Draws the HUD of the game with the pictures of the item that is held.
	extern int DrawHud(float time, int intermission);
	extern void ResetHud();
}
