#pragma once

#include "core/global.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

//
// Everything that can be created, sorted and with readable names. The spawn
// menu, "ent_create", "ent_dump" and chaos mode use this list.
//
namespace Items { struct Item_t; }
namespace OwnEntities { struct Own_t; }

namespace U::Catalog
{
	enum Kind_t
	{
		KIND_WEAPON,
		KIND_AMMO,
		KIND_MONSTER,
		KIND_ITEM,
		KIND_MISC,

		KIND_QUEST,
		KIND_COUNT
	};

	enum Flags_t
	{
		// For the classes of monsters
		IS_WEAK = 1 << 0,	// Fine in larger groups
		IS_STRONG = 1 << 1,	// One of them is enough
		IS_BOSS = 1 << 2,	// Belongs to a certain place, chaos mode has special events for them

		IS_UNUSED = 1 << 3,	// On no map of the game
		IS_SOLID = 1 << 4,	// Props that stand in the way
		IS_FLOATING = 1 << 5,	// Is not put on the floor
	};

	struct Entry_t
	{
		std::string id; // For the console
		std::string name;
		Kind_t kind;
		std::string classname;
		const char *model;
		int flags;
		std::string help;
		std::string slot, preview;
		const Items::Item_t *custom = nullptr; // Variant or custom item configuration
		std::shared_ptr<const OwnEntities::Own_t> own; // One of the player
	};

	struct KindInfo_t
	{
		const char *name;
		const char *help;
	};

	extern const KindInfo_t &Kind(int kind);

	// Only what this version of the game has.
	extern const std::vector<Entry_t> &All();
	extern const Entry_t *Find(const char *id);
	extern const std::string &IconOf(const Entry_t &entry); // A picture for any size, or empty

	// Null if it could not be created.
	extern edict_t *Spawn(const Entry_t &entry, const Vector &pos, float yaw);
	// The same, and something is done to it before the game brings it to life
	extern edict_t *SpawnWith(const Entry_t &entry, const Vector &pos, float yaw, const std::function<void(edict_t *)> &prepare);

	// The entities of the player have been read anew.
	extern void RefreshOwn();

	// Puts anything that can be carried into the inventory, also things that are
	// not on the list. Custom items go by their own name.
	extern void Give(const char *id);

	// Every frame, for the ones that had to wait.
	extern void Update(bool is_playing);
}
