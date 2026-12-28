#include "inventory_internal.hpp"

#include "utils/ent_utils.hpp"

#include <algorithm>
#include <memory>

//
// Takes items away for good, and remembers them so that this can be undone once. A
// weapon is written down by the game itself as for a saved game, with everything that
// is special about it, and is made again from that.
//

using namespace Inventory;

enum Kind { KIND_WEAPONS = 1, KIND_AMMO = 2, KIND_HEALING = 4, KIND_UTILITY = 8, KIND_QUEST = 16, KIND_ALL = 31 };

struct Order_t
{
	const char *name;
	int kinds;
	const char *done;
	const char *empty;
};

static constexpr Order_t c_orders[] = {
	{ "all", KIND_ALL, "Cleared the inventory", "There is nothing to clear" },
	{ "weapons", KIND_WEAPONS, "Cleared all weapons", "There are no weapons to clear" },
	{ "ammo", KIND_AMMO, "Cleared all spare ammunition", "There is no spare ammunition to clear" },
	{ "healing", KIND_HEALING, "Cleared all healing items", "There are no healing items to clear" },
	{ "utility", KIND_UTILITY, "Cleared all utility items", "There are no utility items to clear" },
	{ "quest", KIND_QUEST, "Cleared all quest items", "There are no quest items to clear" },
};

// For loaded weapons only. Syringes, flares and batteries are no ammunition.
static constexpr const char *c_ammo[] = { "buckshot", "famas", "g43", "glock", "m16", "mp5", "p345", "revolver", "rifle", "tmp", "vp70" };

static constexpr const char *c_utility[] = {
	"weapon_flashlight", "weapon_lantern", "weapon_flare", "weapon_camera", "weapon_mobile", "weapon_radio",
	"item_glocktaclight", "item_phonebattery",
};

// What the game itself does not let the player drop. Some maps cannot be finished without.
static constexpr const char *c_needed[] = { "weapon_mobile", "weapon_radio" };

template <size_t Size>
static bool IsOneOf(const std::string &name, const char *const(&list)[Size])
{
	return std::any_of(std::begin(list), std::end(list), [&](const char *entry) { return name == entry; });
}

static int KindOf(const std::string &script)
{
	const auto &classname = ClassOfItem(script);

	if (script == c_tape || IsOneOf(classname, c_utility))
		return KIND_UTILITY;
	if (StackOf(classname) == STACK_SYRINGE)
		return KIND_HEALING;

	return IsWeapon(script) ? KIND_WEAPONS : KIND_QUEST;
}

// Writing a weapon down

constexpr int BufferSize = 0x10000, TokenCount = 0xFFF;

struct Removed_t
{
	std::string script;
	Place_t place;
	int count = 0;           // For those that the game stacks
	std::vector<char> data;  // Empty for items without an entity
	int ammo_type = 0;
	int quick = 0;           // Bits
};

struct Undo_t
{
	std::vector<Removed_t> items;
	std::vector<char *> tokens = std::vector<char *>(TokenCount); // Names of fields, from the game
	int ammo[AmmoTypes]{};
	int tapes = 0, tape_saves = 0;
	std::string active;

	// Where everything was. Empty pages are gone by the time that it comes back.
	std::vector<std::pair<Place_t, std::string>> places;
	int open = 0, page_size = 0;
};

static std::unique_ptr<Undo_t> gUndo;

static SAVERESTOREDATA MakeHeader(Undo_t &undo, std::vector<char> &buffer, ENTITYTABLE &table)
{
	SAVERESTOREDATA data{};

	data.pBaseData = data.pCurrentData = buffer.data();
	data.bufferSize = buffer.size();
	data.tokenCount = undo.tokens.size();
	data.pTokens = undo.tokens.data();
	data.tableCount = 1;
	data.pTable = &table;
	data.time = (*P::gGlobals)->time;

	return data;
}

static std::vector<char> WriteDown(Undo_t &undo, void *weapon)
{
	std::vector<char> buffer(BufferSize);

	ENTITYTABLE table{};
	table.id = 1;
	table.pent = EdictOf(weapon);

	auto data = MakeHeader(undo, buffer, table);
	G::EntityInterface.pfnSave(table.pent, &data);

	buffer.resize(std::clamp(data.size, 0, BufferSize));
	return buffer;
}

static void *MakeAgain(Undo_t &undo, void *player, const Removed_t &item)
{
	if (U::Ent::FreeSlots() < 1)
		return nullptr;

	auto ent = G::Server.pfnCreateNamedEntity(StringOf(ClassOfItem(item.script)));
	if (!ent || !ent->pvPrivateData)
		return nullptr;

	{
		const U::Ent::LateLoading loading;

		// The game reads behind the last field to see if there is another one.
		auto buffer = item.data;
		buffer.resize(buffer.size() + 64);

		ENTITYTABLE table{};
		table.id = 1;
		table.pent = ent;
		table.size = item.data.size();
		table.classname = ent->v.classname;

		auto data = MakeHeader(undo, buffer, table);
		if (G::EntityInterface.pfnRestore(ent, &data, 0) < 0 || ent->free || !ent->pvPrivateData)
			return nullptr;
	}

	auto weapon = ent->pvPrivateData;

	// The same as when the player picks it up, without its messages.
	Call(0x11B920, weapon, player); // AttachToPlayer

	const int type = CallVirtual<int>(weapon, 0x180);
	if (type < 0 || type >= ItemTypes)
	{
		G::Server.pfnRemoveEntity(ent);
		return nullptr;
	}

	auto &first = (&Member<void *>(player, PlayerItems))[type];

	Member<void *>(weapon, WeaponPlayer) = player;
	Member<void *>(weapon, WeaponNextItem) = first;
	Member<string_t>(weapon, WeaponScript) = StringOf(item.script);
	Member<int>(weapon, WeaponAmmoType) = item.ammo_type;
	Member<int>(weapon, WeaponSentAmmo) = -1;
	first = weapon;

	EdictOf(player)->v.weapons |= 1 << Member<int>(weapon, WeaponId);

	// A flare that was burning has been put out.
	if (StackOf(ClassOf(weapon)) == STACK_FLARE)
		ent->v.iuser1 = 0;

	return weapon;
}

// Clearing

// The same steps as when the game drops something, but nothing is left on the floor.
static void RemoveWeapon(void *player, void *weapon)
{
	const bool is_active = Member<void *>(player, PlayerActive) == weapon;

	if (Member<bool>(weapon, WeaponSights))
		CallVirtual(weapon, 0x130);

	if (is_active)
	{
		G::Server.pfnMessageBegin(MSG_ONE, *reinterpret_cast<int *>(gServer + 0x2264CC), nullptr, EdictOf(player));
		for (int i = 0; i < 3; i++)
			G::Server.pfnWriteByte(0);
		G::Server.pfnMessageEnd();
	}

	EdictOf(player)->v.weapons &= ~(1 << Member<int>(weapon, WeaponId));
	Call<int>(0xF1350, player, weapon);

	if (Member<void *>(player, PlayerNext) == weapon)
		Member<bool>(player, PlayerDeploys) = false;

	for (auto offset : { PlayerActive, PlayerClientActive, PlayerLast, PlayerNext, PlayerStoredAction, PlayerStoredNight })
	{
		if (auto &place = Member<void *>(player, offset); place == weapon)
			place = nullptr;
	}

	CallVirtual(weapon, 0x160); // Kill
}

// Two weapons at once are a weapon of their own, which needs both of them.
static void PutDualAway(void *player)
{
	for (auto weapon : WeaponsOf(player, "weapon_dualweapon"))
		RemoveWeapon(player, weapon);

	Call(0xF2E10, player, 0);
	Member<int>(player, PlayerDualLeftAmmo) = Member<int>(player, PlayerDualRightAmmo) = -2;
}

static bool IsInDual(void *player, void *weapon)
{
	const int id = Member<int>(weapon, WeaponId);
	return !WeaponsOf(player, "weapon_dualweapon").empty()
		&& (Member<int>(player, PlayerDualLeft) == id || Member<int>(player, PlayerDualRight) == id);
}

static int ClearAmmo(void *player, Undo_t &undo)
{
	int cleared = 0;

	for (auto name : c_ammo)
	{
		const int index = AmmoIndex(name);
		if (!index || AmmoOf(player, index) <= 0)
			continue;

		undo.ammo[index] = AmmoOf(player, index);
		AmmoOf(player, index) = 0;
		cleared++;
	}

	for (auto weapon : Weapons(player))
		Member<int>(weapon, WeaponSentAmmo) = -1;

	return cleared;
}

static bool Clear(void *player, const Order_t &order)
{
	const bool keeps_quest = KeepsQuestItems();

	if (order.kinds == KIND_QUEST && keeps_quest)
	{
		Say(player, "Turn off \"Preserve quest items\" first");
		PlaySound(player, "inventory/inventory_no.wav");
		return false;
	}

	auto undo = std::make_unique<Undo_t>();
	int ammo = 0;

	if (auto active = Member<void *>(player, PlayerActive))
		undo->active = ScriptOf(active);

	undo->open = gState.open;
	undo->page_size = gState.page_size;

	for (int page = 0; page < static_cast<int>(gState.pages.size()); page++)
	{
		for (int slot = 1; slot <= gState.page_size; slot++)
		{
			if (auto script = Get(player, { page, slot }); !script.empty())
				undo->places.push_back({ { page, slot }, script });
		}
	}

	if (order.kinds & KIND_AMMO)
		ammo = ClearAmmo(player, *undo);

	for (int page = 0; page < static_cast<int>(gState.pages.size()); page++)
	{
		for (int slot = 1; slot <= gState.page_size; slot++)
		{
			const Place_t place{ page, slot };
			const auto script = Get(player, place);

			if (script.empty())
				continue;

			const int kind = KindOf(script);
			if (!(order.kinds & kind) || (keeps_quest && (kind == KIND_QUEST || IsOneOf(ClassOfItem(script), c_needed))))
				continue;

			Removed_t item{ script, place };

			for (int i = 1; i <= 3; i++)
				item.quick |= gState.quick[i] == script ? 1 << i : 0;

			if (script == c_tape)
			{
				undo->tapes = std::exchange(gState.tapes, 0);
				undo->tape_saves = std::exchange(Member<int>(player, PlayerTapes), 0);
			}

			if (auto weapon = IsWeapon(script) ? FindWeapon(player, script) : nullptr)
			{
				if (IsInDual(player, weapon))
					PutDualAway(player);

				item.count = CountOf(player, script);
				item.ammo_type = Member<int>(weapon, WeaponAmmoType);
				item.data = WriteDown(*undo, weapon);

				RemoveWeapon(player, weapon);
				SetCount(player, script, 0);
			}

			Set(player, place, {});
			undo->items.push_back(std::move(item));
		}
	}

	if (undo->items.empty() && !ammo)
	{
		Say(player, order.empty);
		PlaySound(player, "inventory/inventory_no.wav");
		return false;
	}

	gUndo = std::move(undo);

	Update(player);
	Say(player, order.done);
	PlaySound(player, "inventory/inventory_click.wav");
	return true;
}

// Undo

static Place_t FindPlaceFor(void *player, Place_t old)
{
	const bool is_free = old.page < static_cast<int>(gState.pages.size()) && old.slot <= gState.page_size && Get(player, old).empty();
	return is_free ? old : FindRoom(player, true); // Nothing is lost, whatever is turned on.
}

//
// Puts everything on its old place. What has come since then changes places with it,
// so nothing gets lost.
//
static void RestorePlaces(void *player, const Undo_t &undo)
{
	if (undo.page_size != gState.page_size)
		return;

	const auto is_right = [&](Place_t place, const std::string &script)
	{
		return std::any_of(undo.places.begin(), undo.places.end(), [&](auto &&old)
		{
			return old.first.page == place.page && old.first.slot == place.slot && old.second == script;
		});
	};

	const auto find = [&](const std::string &script)
	{
		for (int page = 0; page < static_cast<int>(gState.pages.size()); page++)
		{
			for (int slot = 1; slot <= gState.page_size; slot++)
			{
				const Place_t place{ page, slot };
				if (Get(player, place) == script && !is_right(place, script))
					return place;
			}
		}

		return Place_t{ -1, 0 };
	};

	for (auto &&[place, script] : undo.places)
	{
		while (static_cast<int>(gState.pages.size()) <= place.page)
			gState.pages.emplace_back();

		const std::string here = Get(player, place);
		if (here == script)
			continue;

		const auto from = find(script);
		if (from.page < 0)
			continue;

		Set(player, from, here);
		Set(player, place, script);
	}

	Open(player, undo.open);
}

static bool Undo(void *player)
{
	if (!gUndo)
	{
		Say(player, "There is nothing to undo");
		PlaySound(player, "inventory/inventory_no.wav");
		return false;
	}

	const auto undo = std::move(gUndo);
	int failed = 0;

	// All pages that there were, so that everything finds its old place.
	for (auto &&item : undo->items)
	{
		while (static_cast<int>(gState.pages.size()) <= item.place.page)
			gState.pages.emplace_back();
	}

	for (auto &&item : undo->items)
	{
		auto held = item.data.empty() ? nullptr : FindWeapon(player, item.script);

		// The player has found the same one in the meantime.
		if (held)
		{
			if (item.count > 0)
				SetCount(player, item.script, min(CountOf(player, item.script) + item.count, MaxAmount));
		}
		else
		{
			if (item.script == c_tape && Find(player, c_tape))
			{
				gState.tapes = min(gState.tapes + undo->tapes, MaxAmount);
				Member<int>(player, PlayerTapes) = min(Member<int>(player, PlayerTapes) + undo->tape_saves, MaxAmount);
				continue;
			}

			const int stack = StackOf(ClassOfItem(item.script));
			const bool is_first = stack >= 0 && WeaponsOf(player, ClassOfItem(item.script)).empty();

			if (!item.data.empty() && !MakeAgain(*undo, player, item))
			{
				failed++;
				continue;
			}

			if (is_first)
			{
				gState.counts[stack].clear();
				gState.counted[stack] = item.script;
			}
			if (stack >= 0)
				SetCount(player, item.script, max(item.count, 1));

			Set(player, FindPlaceFor(player, item.place), item.script);

			if (item.script == c_tape)
			{
				gState.tapes = undo->tapes;
				Member<int>(player, PlayerTapes) = undo->tape_saves;
			}
		}

		for (int i = 1; i <= 3; i++)
		{
			if ((item.quick & 1 << i) && gState.quick[i].empty())
				gState.quick[i] = item.script;
		}
	}

	for (int i = 0; i < AmmoTypes; i++)
	{
		if (undo->ammo[i] > 0)
			AmmoOf(player, i) = min(AmmoOf(player, i) + undo->ammo[i], max(MaxAmount, undo->ammo[i]));
	}

	for (auto weapon : Weapons(player))
		Member<int>(weapon, WeaponSentAmmo) = -1;

	RestorePlaces(player, *undo);

	gState.was_active = true; // The quick slots are ours until the next frame.
	Update(player);

	// Back into the hand, if there is nothing else in it.
	if (auto weapon = FindWeapon(player, undo->active); weapon && strcmp(ClassOf(weapon), "weapon_dualweapon"))
	{
		auto active = Member<void *>(player, PlayerActive);
		if (!active || !strcmp(ClassOf(active), "weapon_action"))
		{
			Focus(player, weapon);
			Call(0xF1A50, player, ClassOf(weapon));
		}
	}

	if (failed)
		G::Engine.Con_Printf("%i items could not be brought back.\n", failed);

	Say(player, failed ? "Some items could not be brought back" : "Everything is back");
	PlaySound(player, failed ? "inventory/inventory_no.wav" : "weapons/item_get.wav");
	return true;
}

bool Inventory::RunClear(void *player, const char *what)
{
	if (auto reason = WhyNot())
	{
		Say(player, reason);
		return false;
	}

	if (!strcmp(what, "undo"))
		return Undo(player);

	for (auto &&order : c_orders)
	{
		if (!strcmp(what, order.name))
			return Clear(player, order);
	}

	return false;
}

bool Inventory::CanUndo()
{
	return gUndo != nullptr;
}

void Inventory::ForgetUndo()
{
	gUndo.reset();
}
