#include "inventory_internal.hpp"

#include <algorithm>
#include <cstring>

//
// The places of the game show one page, all others are kept here. Whatever the game
// looks for in its places is looked for on the other pages as well.
//

using namespace Inventory;

bool Page_t::IsEmpty() const
{
	return std::all_of(items.begin(), items.end(), [](auto &&item) { return item.empty(); });
}

std::string Inventory::Get(void *player, Place_t place)
{
	return place.page == gState.open ? ItemAt(player, place.slot) : gState.pages[place.page].items[place.slot - 1];
}

void Inventory::Set(void *player, Place_t place, const std::string &script)
{
	if (place.page != gState.open)
	{
		gState.pages[place.page].items[place.slot - 1] = script;
		return;
	}

	if (ItemAt(player, place.slot) == script)
		return;

	Slot(player, place.slot) = StringOf(script);
	SendSlot(player, place.slot, true);
}

template <typename Function_t>
static Place_t FindPlace(void *player, Function_t function)
{
	// The open page comes first, as the game would have it.
	for (int i = -1; i < static_cast<int>(gState.pages.size()); i++)
	{
		if (i == gState.open)
			continue;

		const int page = i < 0 ? gState.open : i;
		for (int slot = 1; slot <= gState.page_size; slot++)
		{
			if (function(Get(player, { page, slot })))
				return { page, slot };
		}
	}

	return {};
}

Place_t Inventory::Find(void *player, const std::string &script)
{
	return script.empty() ? Place_t{} : FindPlace(player, [&](const std::string &item) { return item == script; });
}

Place_t Inventory::FindRoom(void *player, bool can_add)
{
	auto place = FindPlace(player, [](const std::string &item) { return item.empty(); });

	if (!place && can_add)
	{
		gState.pages.emplace_back();
		place = { static_cast<int>(gState.pages.size()) - 1, 1 };
	}

	return place;
}

void Inventory::Open(void *player, int page)
{
	if (page == gState.open)
		return;

	auto &old = gState.pages[gState.open].items;
	for (int slot = 1; slot <= gState.page_size; slot++)
		old[slot - 1] = ItemAt(player, slot);

	gState.open = page;

	auto &items = gState.pages[page].items;
	for (int slot = 1; slot <= gState.page_size; slot++)
	{
		Slot(player, slot) = StringOf(items[slot - 1]);
		SendSlot(player, slot, true);
	}

	items.fill({});
}

//
// Simon loses his backpack in the train, and half of the places go with it. Whatever
// was in there moves on to the next page.
//
static void ChangePageSize(void *player, int size)
{
	std::vector<std::string> items;

	for (int page = 0; page < static_cast<int>(gState.pages.size()); page++)
	{
		for (int slot = 1; slot <= gState.page_size; slot++)
		{
			if (auto item = Get(player, { page, slot }); !item.empty())
				items.push_back(item);
		}
	}

	// The screen would go on showing what was in the places that are gone.
	for (int slot = 1; slot <= PageSize; slot++)
	{
		Slot(player, slot) = 0;
		if (slot > size)
			SendSlot(player, slot, true);
	}

	gState.open = 0;
	gState.page_size = size;
	gState.pages.assign(max((items.size() + size - 1) / size, 1u), {});

	for (size_t i = 0; i < items.size(); i++)
	{
		if (i < static_cast<size_t>(size))
			Slot(player, i + 1) = StringOf(items[i]);
		else
			gState.pages[i / size].items[i % size] = items[i];
	}

	for (int slot = 1; slot <= size; slot++)
		SendSlot(player, slot, true);
}

void Inventory::SetBackpack(void *player, bool is_there)
{
	const int size = is_there ? PageSize : SmallPageSize;
	if (size == PageSizeOf(player))
		return;

	Member<bool>(player, PlayerThree) = !is_there;
	ChangePageSize(player, size);

	gState.was_active = true; // The quick slots have to find their items again.
	Update(player);
}

void Inventory::LeaveEmptyPages(void *player)
{
	auto &pages = gState.pages;

	if (pages.size() < 2)
		return;

	for (int i = pages.size() - 1; i >= 0; i--)
	{
		if (i == gState.open || !pages[i].IsEmpty())
			continue;

		pages.erase(pages.begin() + i);
		if (i < gState.open)
			gState.open--;
	}

	for (int slot = 1; slot <= gState.page_size; slot++)
	{
		if (!ItemAt(player, slot).empty())
			return;
	}

	if (pages.size() > 1)
	{
		const int empty = gState.open;
		Open(player, empty ? empty - 1 : 1);
		pages.erase(pages.begin() + empty);
		if (empty < gState.open)
			gState.open--;
	}
}

// Variants

static void Unlink(void *player, void *weapon)
{
	for (int i = 0; i < ItemTypes; i++)
	{
		for (auto link = &(&Member<void *>(player, PlayerItems))[i]; *link; link = &Member<void *>(*link, WeaponNextItem))
		{
			if (*link == weapon)
			{
				*link = Member<void *>(weapon, WeaponNextItem);
				Member<void *>(weapon, WeaponNextItem) = nullptr;
				return;
			}
		}
	}
}

static int TypeOf(void *player, void *weapon)
{
	for (int i = 0; i < ItemTypes; i++)
	{
		for (auto other = (&Member<void *>(player, PlayerItems))[i]; other; other = Member<void *>(other, WeaponNextItem))
		{
			if (other == weapon)
				return i;
		}
	}

	return -1;
}

int Inventory::CountOf(void *player, const std::string &script)
{
	const int stack = StackOf(ClassOfItem(script));
	if (stack < 0)
		return 0;

	auto it = gState.counts[stack].find(script);
	return it != gState.counts[stack].end() ? it->second : AmmoOfStack(player, stack);
}

void Inventory::SetCount(void *player, const std::string &script, int count)
{
	const int stack = StackOf(ClassOfItem(script));
	if (stack < 0)
		return;

	if (gState.counted[stack] == script)
		AmmoOfStack(player, stack) = count;
	else
		gState.counts[stack][script] = count;
}

static void Count(void *player, int stack, const std::string &script)
{
	auto &counts = gState.counts[stack];
	auto &counted = gState.counted[stack];
	auto &amount = AmmoOfStack(player, stack);

	if (counted == script)
		return;

	if (!counted.empty())
		counts[counted] = amount;

	if (auto it = counts.find(script); it != counts.end())
	{
		amount = it->second;
		counts.erase(it);
	}
	else if (!counted.empty())
		amount = 1;

	counted = script;

	// The game sends an amount when it is another one than before.
	for (auto weapon : WeaponsOf(player, ClassOfItem(script)))
		Member<int>(weapon, WeaponSentAmmo) = -1;
}

// The game looks for the class of a weapon, and takes the first one that it finds.
void Inventory::Focus(void *player, void *weapon)
{
	const std::string classname = ClassOf(weapon), script = ScriptOf(weapon);
	const auto same = WeaponsOf(player, classname);

	if (same.size() > 1 && same.front() != weapon)
	{
		if (const int type = TypeOf(player, weapon); type >= 0)
		{
			auto &first = (&Member<void *>(player, PlayerItems))[type];

			Unlink(player, weapon);
			Member<void *>(weapon, WeaponNextItem) = first;
			first = weapon;
		}
	}

	if (const int stack = StackOf(classname); stack >= 0 && !script.empty())
		Count(player, stack, script);
}

bool Inventory::HasVariants(void *player)
{
	const auto weapons = Weapons(player);

	for (size_t i = 0; i < weapons.size(); i++)
	{
		for (size_t j = i + 1; j < weapons.size(); j++)
		{
			if (!strcmp(ClassOf(weapons[i]), ClassOf(weapons[j])))
				return true;
		}
	}

	return false;
}

static void UpdateVariants(void *player)
{
	const auto weapons = Weapons(player);
	const auto active = Member<void *>(player, PlayerActive);
	const bool is_dual = active && !strcmp(ClassOf(active), "weapon_dualweapon");

	std::vector<void *> wanted;
	bool has_variants = false;

	// The first one of each class, and the one in the hand in place of it
	for (auto weapon : weapons)
	{
		auto it = std::find_if(wanted.begin(), wanted.end(), [=](void *other) { return !strcmp(ClassOf(other), ClassOf(weapon)); });

		if (it == wanted.end())
			wanted.push_back(weapon);
		else
		{
			has_variants = true;
			if (weapon == active)
				*it = weapon;
		}
	}

	if (!is_dual)
	{
		for (auto &script : gState.dual)
			script.clear();
	}
	else if (gState.dual[0].empty() && gState.dual[1].empty())
	{
		for (int i = 0; i < 2; i++)
		{
			const int id = Member<int>(player, i ? PlayerDualRight : PlayerDualLeft);
			for (auto weapon : weapons)
			{
				if (Member<int>(weapon, WeaponId) == id)
				{
					gState.dual[i] = ScriptOf(weapon);
					break;
				}
			}
		}
	}

	if (has_variants)
	{
		auto &bits = EdictOf(player)->v.weapons;

		for (auto &weapon : wanted)
		{
			for (auto &&script : gState.dual)
			{
				auto other = is_dual ? FindWeapon(player, script) : nullptr;
				if (other && !strcmp(ClassOf(other), ClassOf(weapon)))
					weapon = other;
			}

			Focus(player, weapon);

			// One of them takes it away for all when it is dropped.
			bits |= 1 << Member<int>(weapon, WeaponId);
		}
	}

	for (int stack = 0; stack < STACK_COUNT; stack++)
	{
		const char *classname = stack == STACK_SYRINGE ? "weapon_syringe" : "weapon_flare";
		auto &counts = gState.counts[stack];
		auto &counted = gState.counted[stack];

		auto it = std::find_if(wanted.begin(), wanted.end(), [=](void *weapon) { return !strcmp(ClassOf(weapon), classname); });

		if (it == wanted.end())
		{
			counts.clear();
			counted.clear();
			continue;
		}

		// The last one has been used up, its amount belongs to nobody.
		if (!counted.empty() && !FindWeapon(player, counted))
		{
			counted.clear();
			if (const std::string script = ScriptOf(*it); !counts.contains(script))
				counts[script] = 1;
		}

		Focus(player, *it);
		std::erase_if(counts, [=](auto &&entry) { return !FindWeapon(player, entry.first); });
	}
}

// The game remembers the class and a place on the page that was open.
static void UpdateQuickSlots(void *player, bool is_active)
{
	constexpr uintptr_t c_classes[] = { 0, 0x204C, 0x20CC, 0x214C };

	for (int i = 1; i <= 3; i++)
	{
		auto name = &Member<char>(player, c_classes[i]);
		auto &place = (&Member<int>(player, PlayerQuickSlot))[i];
		auto &script = gState.quick[i];

		if (!gState.was_active)
		{
			// Keep up with the game.
			if (!name[0])
				script.clear();
			else if (script.empty() || ClassOfItem(script) != name)
			{
				script.clear();
				for (int slot = 1; slot <= gState.page_size && script.empty(); slot++)
				{
					if (auto item = ItemAt(player, slot); IsWeapon(item) && ClassOfItem(item) == name)
						script = item;
				}
			}
		}

		if (!is_active && !gState.was_active)
			continue;

		const auto found = Find(player, script);
		if (!found)
		{
			script.clear();
			name[0] = '\0';
			place = 0;
			continue;
		}

		strncpy_s(name, 128, ClassOfItem(script).c_str(), _TRUNCATE);
		place = found.page == gState.open ? found.slot : 0;
	}
}

void Inventory::Update(void *player)
{
	if (gState.pages.size() > 1)
	{
		if (const int size = PageSizeOf(player); size != gState.page_size)
			ChangePageSize(player, size);
		LeaveEmptyPages(player);
	}
	else
		gState.page_size = PageSizeOf(player);

	if (gState.tape_saves >= 0)
		Member<int>(player, PlayerTapes) = std::exchange(gState.tape_saves, -1);

	gState.tapes = Find(player, c_tape) ? max(gState.tapes, 1) : 0;

	UpdateVariants(player);

	const bool is_active = gState.pages.size() > 1 || HasVariants(player);
	UpdateQuickSlots(player, is_active);
	gState.was_active = is_active;
}

// Hooks

static int(__fastcall *orgAddItem)(void *, int, string_t, string_t, string_t);
static int(__fastcall *orgHasItem)(void *, int, const char *, bool);
static void(__fastcall *orgClearSlot)(void *, int, int, int);
static void(__fastcall *orgClearNamed)(void *, int, string_t, int);
static int(__fastcall *orgIsFull)(void *, int);
static int(__fastcall *orgHasNamedWeapon)(void *, int, const char *);
static int(__fastcall *orgHasWeapon)(void *, int, void *);
static int(__fastcall *orgAddWeapon)(void *, int, void *);
static void(__fastcall *orgTouch)(void *, int, void *);

static int __fastcall hkAddItem(void *player, int, string_t script, string_t model, string_t classname)
{
	if (IsPlayer(player) && script && (IsSpaceOn() || gState.pages.size() > 1))
	{
		if (const auto place = FindRoom(player, IsSpaceOn()); place && place.page != gState.open)
			Open(player, place.page);
	}

	return orgAddItem(player, 0, script, model, classname);
}

static int __fastcall hkHasItem(void *player, int, const char *script, bool is_removed)
{
	if (!IsPlayer(player) || !script)
		return orgHasItem(player, 0, script, is_removed);

	const std::string name = script;

	if (gUsingRecorder && !is_removed && name == c_tape)
		return 1;

	// One tape of several, unless the last save has used them all up.
	if (is_removed && name == c_tape && gState.tapes > 1 && !(IsHardest() && Member<int>(player, PlayerTapes) <= 0))
	{
		gState.tapes--;
		return 1;
	}

	if (orgHasItem(player, 0, script, is_removed))
		return 1;

	const auto place = gState.pages.size() > 1 ? Find(player, name) : Place_t{};
	if (place && is_removed)
		Set(player, place, {});

	return place ? 1 : 0;
}

static void ClearOtherPages()
{
	for (int i = 0; i < static_cast<int>(gState.pages.size()); i++)
	{
		if (i != gState.open)
			gState.pages[i].items.fill({});
	}
}

static void __fastcall hkClearSlot(void *player, int, int slot, int all)
{
	orgClearSlot(player, 0, slot, all);

	if (all && IsPlayer(player))
		ClearOtherPages();
}

static void __fastcall hkClearNamed(void *player, int, string_t name, int all)
{
	if (IsPlayer(player) && gState.pages.size() > 1)
	{
		if (all)
			ClearOtherPages();
		else if (const auto place = Find(player, name ? STRING(name) : ""); place && place.page != gState.open)
			return Set(player, place, {});
	}

	orgClearNamed(player, 0, name, all);
}

static int __fastcall hkIsFull(void *player, int)
{
	if (!IsPlayer(player) || (!IsSpaceOn() && gState.pages.size() < 2))
		return orgIsFull(player, 0);

	return !IsSpaceOn() && !FindRoom(player, false);
}

//
// A weapon that is being picked up, while another one of its class but with a
// different text file is carried. The game would take them for the same.
//
static void *gNew;

static int __fastcall hkHasNamedWeapon(void *player, int, const char *name)
{
	if (gNew && name && !strcmp(name, ClassOf(gNew)))
		return 0;

	return orgHasNamedWeapon(player, 0, name);
}

static int __fastcall hkHasWeapon(void *player, int, void *weapon)
{
	return gNew && gNew == weapon ? 0 : orgHasWeapon(player, 0, weapon);
}

static int __fastcall hkAddWeapon(void *player, int, void *weapon)
{
	if (!gNew || gNew != weapon)
		return orgAddWeapon(player, 0, weapon);

	gNew = nullptr;

	const auto others = WeaponsOf(player, ClassOf(weapon));
	const int type = others.empty() ? -1 : TypeOf(player, others.front());

	for (auto other : others)
		Unlink(player, other);

	const int result = orgAddWeapon(player, 0, weapon);

	if (type >= 0)
	{
		auto link = &(&Member<void *>(player, PlayerItems))[type];
		while (*link)
			link = &Member<void *>(*link, WeaponNextItem);

		for (auto other : others)
		{
			*link = other;
			link = &Member<void *>(other, WeaponNextItem);
		}
		*link = nullptr;
	}

	return result;
}

static void __fastcall hkTouch(void *weapon, int, void *other)
{
	const std::string classname = ClassOf(weapon), script = ScriptOf(weapon);
	const auto same = IsPlayer(other) && !script.empty() ? WeaponsOf(other, classname) : std::vector<void *>{};

	if (same.empty() || classname == "weapon_dualweapon" || classname == "weapon_action")
		return orgTouch(weapon, 0, other);

	if (auto held = FindWeapon(other, script))
	{
		if (same.size() > 1)
			Focus(other, held);
		orgTouch(weapon, 0, other);
		return Update(other);
	}

	// The stock heavy tools share attack ID 18. Use their individual
	// inventory scripts as IDs even on the normal, capacity-limited page.
	auto tool = [](const std::string &id) {
		return id == "inventoryitems/weapons/weapon_sledgehammer.txt" ||
			id == "inventoryitems/weapons/weapon_pickaxe.txt" ||
			id == "inventoryitems/weapons/weapon_sledgeshovel.txt";
	};
	const bool heavy = classname == "weapon_sledgehammer" && tool(script) &&
		std::all_of(same.begin(), same.end(), [&](void *item) { return tool(ScriptOf(item)); });
	if (!heavy && !IsSpaceOn() && !IsStackingOn())
		return orgTouch(weapon, 0, other);

	// It starts to count from zero, the others keep theirs.
	const int stack = StackOf(classname);
	const std::string counted = stack < 0 ? "" : gState.counted[stack].empty() ? ScriptOf(same.front()) : gState.counted[stack];

	if (stack >= 0)
	{
		auto &amount = AmmoOfStack(other, stack);
		gState.counts[stack][counted] = amount;
		gState.counted[stack] = script;
		amount = 0;
	}

	gNew = weapon;
	orgTouch(weapon, 0, other);
	gNew = nullptr;

	if (stack >= 0)
	{
		auto &amount = AmmoOfStack(other, stack);

		if (FindWeapon(other, script))
			amount = max(amount, 1);
		else
		{
			amount = gState.counts[stack][counted];
			gState.counts[stack].erase(counted);
			gState.counted[stack] = counted;
		}
	}

	Update(other);
}

bool Inventory::InstallPages()
{
	const Fixes::Module server(M::GetModLib());

	return server.Hook(0xDAD40, hkAddItem, &orgAddItem)
		&& server.Hook(0xE2240, hkHasItem, &orgHasItem)
		&& server.Hook(0xDD990, hkClearSlot, &orgClearSlot)
		&& server.Hook(0xDDA70, hkClearNamed, &orgClearNamed)
		&& server.Hook(0xE42F0, hkIsFull, &orgIsFull)
		&& server.Hook(0xE2380, hkHasNamedWeapon, &orgHasNamedWeapon)
		&& server.Hook(0xE2410, hkHasWeapon, &orgHasWeapon)
		&& server.Hook(0xDAF10, hkAddWeapon, &orgAddWeapon)
		&& server.Hook(0x11C7D0, hkTouch, &orgTouch);
}
