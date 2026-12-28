#pragma once

#include "inventory.hpp"

#include "fixes/patch.hpp"

#include <array>
#include <map>
#include <string>
#include <vector>

//
// The places of the game hold the name of a text file that describes the item. The
// weapon itself is an entity in a list of the player. Nothing in here points to an
// entity for longer than one call.
//
namespace Inventory
{
	using Fixes::Member;

	constexpr int PageSize = 6, SmallPageSize = 3;
	constexpr int MaxAmount = 30000; // The game sends amounts as a short
	constexpr char c_tape[] = "inventoryitems/cassettetape.txt";
	constexpr int SavesPerTape = 5;

	// These are their own ammunition, so the game can only count one kind of each.
	enum Stack { STACK_SYRINGE, STACK_FLARE, STACK_COUNT };

	struct Page_t
	{
		std::array<std::string, PageSize> items;

		bool IsEmpty() const;
	};

	struct State_t
	{
		// The one that is open is in the places of the game, its entry here is not used.
		std::vector<Page_t> pages = std::vector<Page_t>(1);
		int open = 0;
		int page_size = PageSize;

		// How many there are of the kinds that the game does not count at the moment,
		// and the one that it does.
		std::map<std::string, int> counts[STACK_COUNT];
		std::string counted[STACK_COUNT];

		std::string quick[4]; // From 1 on
		std::string dual[2];  // What is in the hands, if two weapons are
		bool was_active = false; // More than the game can do, so we look after the quick slots

		int tapes = 0;
		int tape_saves = -1; // To be set after the game has set its own value
	};

	extern State_t gState;

	extern cvar_t *gSpace, *gStacking, *gPreserve;

	// Game

	extern BYTE *gServer;

	template <typename Result_t = void, typename... Args_t>
	Result_t Call(uintptr_t function, void *object, Args_t... args)
	{
		return reinterpret_cast<Result_t(__thiscall *)(void *, Args_t...)>(gServer + function)(object, args...);
	}

	template <typename Result_t = void, typename... Args_t>
	Result_t CallVirtual(void *object, uintptr_t offset, Args_t... args)
	{
		const auto table = *static_cast<BYTE **>(object);
		return (*reinterpret_cast<Result_t(__thiscall **)(void *, Args_t...)>(table + offset))(object, args...);
	}

	constexpr uintptr_t PlayerSlots = 0x21FC, PlayerItems = 0x2514, PlayerActive = 0x252C, PlayerClientActive = 0x2530;
	constexpr uintptr_t PlayerLast = 0x2534, PlayerNext = 0x2538, PlayerAmmo = 0x2540, PlayerThree = 0x1E9C;
	constexpr uintptr_t PlayerTapes = 0x1EF4, PlayerSilent = 0x1EF8, PlayerDeploys = 0x1EF9, PlayerCalls = 0x1EE8;
	constexpr uintptr_t PlayerQuickSlot = 0x3D8, PlayerDualLeft = 0x1E70, PlayerDualRight = 0x1E74;
	constexpr uintptr_t PlayerDualLeftAmmo = 0x5DC, PlayerDualRightAmmo = 0x5E0;
	constexpr uintptr_t PlayerStoredAction = 0x253C, PlayerStoredNight = 0x3F0;
	constexpr uintptr_t WeaponScript = 0x110, WeaponSentAmmo = 0x120, WeaponPlayer = 0x160, WeaponNextItem = 0x164;
	constexpr uintptr_t WeaponId = 0x168, WeaponSights = 0x178, WeaponAmmoType = 0x1DC;
	constexpr int ItemTypes = 6, AmmoTypes = 32;

	// The player in a game of their own, null in any other.
	extern void *Player();
	extern bool IsPlayer(void *player);
	extern edict_t *EdictOf(void *entity);
	extern const char *ClassOf(void *weapon);
	extern const char *ScriptOf(void *weapon);

	extern string_t &Slot(void *player, int slot); // From 1 on
	extern std::string ItemAt(void *player, int slot);
	extern int PageSizeOf(void *player);

	// From the text file of an item
	extern std::string ReadItem(const std::string &script, const char *key);
	extern const std::string &ClassOfItem(const std::string &script);
	extern bool IsWeapon(const std::string &script);

	extern string_t StringOf(const std::string &text); // The same one each time, for one map

	extern std::vector<void *> Weapons(void *player);
	extern std::vector<void *> WeaponsOf(void *player, const std::string &classname);
	extern void *FindWeapon(void *player, const std::string &script);

	extern int AmmoIndex(const char *name);
	extern int &AmmoOf(void *player, int index);
	extern int StackOf(const std::string &classname); // Or -1
	extern int &AmmoOfStack(void *player, int stack);

	extern void SendSlot(void *player, int slot, bool is_silent);
	extern void Say(void *player, const char *text);
	extern void PlaySound(void *player, const char *name);
	extern bool gUsingRecorder;
	extern bool IsHardest(); // The difficulty with tapes

	// Pages

	extern bool IsSpaceOn();
	extern bool IsStackingOn();

	struct Place_t
	{
		int page = -1, slot = 0;
		explicit operator bool() const { return page >= 0; }
	};

	extern std::string Get(void *player, Place_t place);
	extern void Set(void *player, Place_t place, const std::string &script);
	extern Place_t Find(void *player, const std::string &script);
	extern Place_t FindRoom(void *player, bool can_add);
	extern void Open(void *player, int page);
	extern void LeaveEmptyPages(void *player);
	extern void SetBackpack(void *player, bool is_there);

	// Variants

	extern void Focus(void *player, void *weapon);
	extern int CountOf(void *player, const std::string &script);
	extern void SetCount(void *player, const std::string &script, int count);
	extern bool HasVariants(void *player);

	// Puts everything in order after the game has changed something.
	extern void Update(void *player);

	extern bool InstallPages();
	extern bool InstallStacks();
	extern bool InstallSaves();
	extern bool InstallPanel();

	// Stacks

	extern void DropItem(void *player, int slot, edict_t *ent, void (*drop)(edict_t *)); // With what is special about tapes

	// Clearing

	extern bool RunClear(void *player, const char *what);
	extern void ForgetUndo();

	// Shared by the screens, see panel.cpp
	extern int RoundsIn(void *player, const std::string &script); // Loaded rounds of a gun, or -1
	extern void *MakeTextLabel(void *parent);
	extern void ShowTextLabel(void *label, const std::string &text, int size, int x, int y, bool is_centered, unsigned ink = 0);
	extern void ShowDrop(void *label, int x, int y); // A drop of blood, centred there
	extern void *MakeScreenButton(void *parent, int w, int h, int command); // Its signal goes to the inventory

	// documents.cpp
	extern void ToggleDocumentOrder();
	extern bool InstallDocuments();

	// quick_heal.cpp
	extern void QuickHeal(void *player);
}
