#include "inventory_internal.hpp"

#include "common/settings.hpp"
#include "fixes/fixes.hpp"
#include "items/item_files.hpp"
#include <algorithm>
#include <set>
#include <string_view>
#include "utils/ent_utils.hpp"

using namespace Inventory;

State_t Inventory::gState;

cvar_t *Inventory::gSpace, *Inventory::gStacking, *Inventory::gPreserve;

static bool gIsInstalled;
static cvar_t *gLight;
static cvar_t *gInfiniteTapes;
static bool gRecorderInstalled;
static void(__fastcall *orgTapeUse)(void *, int, void *, void *, int, float);
static void(__fastcall *orgPreSave)(void *, int, int);

static bool FreeSave(void *player)
{
	return gRecorderInstalled && gInfiniteTapes && gInfiniteTapes->value > 0 && IsPlayer(player) && IsHardest();
}

// Only the recorder sees a virtual tape. No temporary item is put in a slot.
bool Inventory::gUsingRecorder;

static void __fastcall hkTapeUse(void *recorder, int, void *user, void *caller, int type, float value)
{
	if (!FreeSave(user))
		return orgTapeUse(recorder, 0, user, caller, type, value);

	auto &uses = Member<int>(user, PlayerTapes);
	const int actual = uses;
	// In TapeUse this byte gates the finite "one more save" reminder.
	auto &reminded = Member<bool>(recorder, 0x10C);
	const bool previous = reminded;
	reminded = true;
	uses = max(1, actual);
	gUsingRecorder = true;
	orgTapeUse(recorder, 0, user, caller, type, value);
	gUsingRecorder = false;
	reminded = previous;
	uses = actual;
}

static void __fastcall hkPreSave(void *player, int, int slot)
{
	if (!FreeSave(player))
		return orgPreSave(player, 0, slot);

	// PreSave subtracts one and removes the tape at zero. The actual save
	// runs later, after the original count has been restored.
	auto &uses = Member<int>(player, PlayerTapes);
	const int actual = uses;
	uses = 2;
	orgPreSave(player, 0, slot);
	uses = actual;
}

static void(*orgPostThink)(edict_t *);
static void(*orgClientCommand)(edict_t *);

extern void ForgetStrings();

bool Inventory::IsSpaceOn()
{
	return gSpace->value > 0.0f;
}

bool Inventory::IsStackingOn()
{
	return gStacking->value > 0.0f;
}

bool Inventory::KeepsQuestItems()
{
	return gPreserve->value > 0.0f;
}

bool Inventory::HasBackpack()
{
	auto player = Player();
	return player && PageSizeOf(player) == PageSize;
}

static void hkPostThink(edict_t *ent)
{
	orgPostThink(ent);

	if (!ent || !IsPlayer(ent->pvPrivateData))
		return;
	Update(ent->pvPrivateData);

	// Dual wield keeps the flashlight as a separate owned weapon.
	if (gLight && gLight->value > 0)
		for (auto weapon : WeaponsOf(ent->pvPrivateData, "weapon_flashlight"))
			static_cast<CBasePlayerWeapon *>(weapon)->m_iClip = 100;
}

static int Argument(int index)
{
	return atoi(G::Server.pfnCmd_Argv(index));
}

static void FocusSlot(void *player, int slot)
{
	if (slot < 1 || slot > PageSize)
		return;
	if (auto weapon = FindWeapon(player, ItemAt(player, slot)))
		Focus(player, weapon);
}

//
// Two places on different pages. The second one is on the page that is open, and the
// first one is lent a place there for as long as the game takes.
//
// The game names weapons by their attack ID, and the Pickaxe and Shovel have
// the Sledgehammer's. These are the scripts of the two that are put together.
static std::string gDual[2];
static void(*orgMessage)(void *, const char *, int, int);

struct Dual_t
{
	Dual_t(std::string first, std::string second) { gDual[0] = std::move(first); gDual[1] = std::move(second); }
	~Dual_t() { gDual[0].clear(); gDual[1].clear(); }
};

static std::string NameOf(int index, std::string game)
{
	const auto &script = gDual[index];
	if (script.empty() || ClassOfItem(script) != "weapon_sledgehammer")
		return game;
	auto nice = ReadItem(script, "nice_name");
	return nice.empty() ? game : nice;
}

// "Both A and B cannot be dual wielded" and "A cannot be dual wielded with B"
static std::string Rename(const std::string &text)
{
	static constexpr std::string_view c_both = "Both ", c_and = " and ", c_end = " cannot be dual wielded", c_with = " cannot be dual wielded with ";

	if (text.starts_with(c_both) && text.ends_with(c_end))
	{
		const auto names = text.substr(c_both.size(), text.size() - c_both.size() - c_end.size());
		const auto at = names.find(c_and);
		if (at == names.npos)
			return {};
		return std::string(c_both) + NameOf(0, names.substr(0, at)) + std::string(c_and) + NameOf(1, names.substr(at + c_and.size())) + std::string(c_end);
	}

	if (const auto at = text.find(c_with); at != text.npos)
		return NameOf(0, text.substr(0, at)) + std::string(c_with) + NameOf(1, text.substr(at + c_with.size()));
	return {};
}

static void hkMessage(void *player, const char *text, int type, int flags)
{
	const auto fixed = text && (!gDual[0].empty() || !gDual[1].empty()) ? Rename(text) : std::string{};
	orgMessage(player, fixed.empty() ? text : fixed.c_str(), type, flags);
}

static void Combine(void *player, bool is_dual, Place_t first, Place_t second)
{
	const std::string from = Get(player, first), to = Get(player, second);

	if (from.empty() || to.empty() || (first.page == second.page && first.slot == second.slot))
		return PlaySound(player, "inventory/inventory_no.wav");

	if (second.page != gState.open)
		Open(player, second.page);

	int lent = first.slot;
	if (first.page != gState.open)
		lent = second.slot == 1 ? 2 : 1;

	const std::string own = ItemAt(player, lent);
	const bool is_lent = first.page != gState.open;

	if (is_lent)
		Slot(player, lent) = StringOf(from);

	if (is_dual)
	{
		const auto left = FindWeapon(player, from), right = FindWeapon(player, to);

		// Two kinds of one weapon are the same one for the game.
		if (left && right && !strcmp(ClassOf(left), ClassOf(right)))
			PlaySound(player, "inventory/inventory_no.wav");
		else
		{
			if (left && right)
			{
				Focus(player, left);
				Focus(player, right);
			}
			const Dual_t names(from, to);
			Call(0xDE990, player, lent, second.slot);
		}
	}
	else
	{
		auto result = ReadItem(from, "combined_result");
		Call(0xE3020, player, lent, second.slot, result.data());
	}

	if (is_lent)
	{
		const auto left = ItemAt(player, lent);
		Slot(player, lent) = StringOf(own);
		Set(player, first, left);
		SendSlot(player, lent, true);
	}
}

// Read the loaded map, including items that have gone away or have yet to
// spawn. The campaign supplies the paths and the engine resolves its files.
static void GiveKeys(void *player)
{
	if (auto reason = WhyNot())
		return Say(player, reason);

	auto world = U::Ent::LateLoading::ModelAt(1);
	if (!world || !world->entities)
		return Say(player, "Cannot read this map's entities.");

	Update(player);
	int added = 0, owned = 0, full = 0;
	std::set<std::string> seen;
	std::string_view text(world->entities);
	while (!text.empty())
	{
		const auto start = text.find('"');
		if (start == text.npos)
			break;
		text.remove_prefix(start + 1);
		const auto end = text.find('"');
		if (end == text.npos)
			break;
		const auto token = text.substr(0, end);
		text.remove_prefix(end + 1);
		if (token.size() < 5 || token.size() >= 128 || _strnicmp(token.data() + token.size() - 4, ".txt", 4))
			continue;

		std::string path(token);
		std::replace(path.begin(), path.end(), '\\', '/');
		if (path.front() == '/' || path.find("..") != path.npos || path.find_first_of(":;\r\n") != path.npos)
			continue;
		std::string lower = path;
		_strlwr_s(lower.data(), lower.size() + 1);
		if (lower == c_tape || !seen.insert(lower).second || _stricmp(Items::FromScript(path, "classname").c_str(), "item_key"))
			continue;

		if (Find(player, path))
			owned++;
		else if (auto room = FindRoom(player, IsSpaceOn()))
		{
			Set(player, room, path);
			added++;
		}
		else
			full++;
	}

	const auto report = "Map keys: " + std::to_string(added) + " added, " + std::to_string(owned)
		+ " already held." + (full ? " No room for " + std::to_string(full) + "." : "");
	G::Engine.Con_Printf("%s\n", report.c_str());
	Say(player, report.c_str());
}

static void hkClientCommand(edict_t *ent)
{
	auto player = ent ? ent->pvPrivateData : nullptr;
	if (!IsPlayer(player))
		return orgClientCommand(ent);

	// The game reads the words again, so these have to be copies.
	const std::string command = G::Server.pfnCmd_Argv(0);
	const int slot = Argument(1), other = Argument(2);

	if (command == "smn_inventory_page")
	{
		const int count = gState.pages.size();
		const std::string where = G::Server.pfnCmd_Argv(1);
		const int page = where == "next" ? (gState.open + 1) % count : where == "prev" ? (gState.open + count - 1) % count : slot - 1;

		if (page >= 0 && page < count)
			Open(player, page);
	}
	else if (command == "smn_inventory_pair")
	{
		const bool is_dual = !strcmp(G::Server.pfnCmd_Argv(1), "dual");
		const int count = gState.pages.size();
		const Place_t first{ Argument(2) - 1, Argument(3) }, second{ Argument(4) - 1, Argument(5) };

		const auto is_valid = [=](Place_t place) { return place.page >= 0 && place.page < count && place.slot >= 1 && place.slot <= gState.page_size; };
		if (is_valid(first) && is_valid(second))
			Combine(player, is_dual, first, second);
	}
	else if (command == "smn_quick_heal")
		QuickHeal(player);
	else if (command == "smn_inventory_keys")
		GiveKeys(player);
	else if (command == "smn_inventory_clear")
		RunClear(player, std::string(G::Server.pfnCmd_Argv(1)).c_str());
	else if (command == "smn_inventory_backpack")
	{
		SetBackpack(player, slot != 0);
		Say(player, slot ? "The backpack is back" : "The backpack is gone");
		PlaySound(player, "inventory/inventory_toggle.wav");
	}
	else if (command == "inventorydrop")
	{
		FocusSlot(player, slot);
		DropItem(player, slot, ent, orgClientCommand);
	}
	else if (command == "inventorydualwield" && slot >= 1 && slot <= PageSize && other >= 1 && other <= PageSize && HasVariants(player))
		Combine(player, true, { gState.open, slot }, { gState.open, other });
	else
	{
		if (command == "inventoryequip" || command == "inventoryclean")
			FocusSlot(player, slot);

		if (command == "quicksel" && slot >= 1 && slot <= 3)
		{
			// Two of them in a short time are two weapons at once.
			const int last = *reinterpret_cast<int *>(gServer + 0x226718);
			for (int i : { last, slot })
			{
				if (auto weapon = i >= 1 && i <= 3 ? FindWeapon(player, gState.quick[i]) : nullptr)
					Focus(player, weapon);
			}
		}

		// The first is the one pressed or picked up first, as the game says it
		const int last = *reinterpret_cast<int *>(gServer + 0x226718);
		const bool quick = command == "quicksel" && slot >= 1 && slot <= 3 && last >= 1 && last <= 3;
		const bool drag = command == "inventorydualwield" && slot >= 1 && slot <= PageSize && other >= 1 && other <= PageSize;
		const Dual_t names(quick ? gState.quick[slot] : drag ? ItemAt(player, slot) : "", quick ? gState.quick[last] : drag ? ItemAt(player, other) : "");
		orgClientCommand(ent);

		if (!command.compare(0, 11, "quickselset") && command.size() == 12 && slot >= 1 && slot <= PageSize)
		{
			const int number = command[11] - '0';
			if (number >= 1 && number <= 3 && IsWeapon(ItemAt(player, slot)))
				gState.quick[number] = ItemAt(player, slot);
		}
	}

	// The map can have ended in there.
	if (IsPlayer(player))
		Update(player);
}

// They go through the server, so that they stay behind what the inventory has sent.
template <size_t Size>
static void Send(const char(&words)[Size])
{
	if (auto reason = Inventory::WhyNot())
		G::Engine.Con_Printf("%s\n", reason);
	else
		G::Engine.pfnServerCmd(const_cast<char *>(words));
}

// "smn_inventory" lists everything, also what the screen has no room for.
static void Print()
{
	auto player = Player();
	if (!player)
		return G::Engine.Con_Printf("Start a game for one player first.\n");

	const auto name_of = [](void *weapon) {
		if (!weapon)
			return "nothing";
		return !strcmp(ClassOf(weapon), "weapon_sledgehammer") ? ScriptOf(weapon) : ClassOf(weapon);
	};

	for (int page = 0; page < static_cast<int>(gState.pages.size()); page++)
	{
		G::Engine.Con_Printf("Page %i of %i%s\n", page + 1, static_cast<int>(gState.pages.size()), page == gState.open ? ", open" : "");

		for (int slot = 1; slot <= gState.page_size; slot++)
		{
			const auto script = Get(player, { page, slot });
			if (script.empty())
				continue;

			const auto weapon = IsWeapon(script) ? FindWeapon(player, script) : nullptr;
			const int count = script == c_tape ? gState.tapes : weapon ? CountOf(player, script) : 0;

			std::string more = count ? " x" + std::to_string(count) : "";
			if (const int loaded = weapon && !count ? RoundsIn(player, script) : -1; loaded >= 0)
				more = " " + std::to_string(loaded) + " loaded";
			if (IsWeapon(script) && !weapon)
				more = " without a weapon";
			for (int i = 1; i <= 3; i++)
			{
				if (gState.quick[i] == script)
					more += " [quick " + std::to_string(i) + "]";
			}

			G::Engine.Con_Printf("  %i. %s%s\n", slot, script.c_str(), more.c_str());
		}
	}

	G::Engine.Con_Printf("In the hand: %s\n", name_of(Member<void *>(player, PlayerActive)));

	for (auto name : { "glock", "vp70", "p345", "revolver", "rifle", "buckshot", "m16", "tmp", "mp5", "famas", "g43", "syringe", "flares" })
	{
		if (const int index = AmmoIndex(name); index && AmmoOf(player, index))
			G::Engine.Con_Printf("  %s: %i\n", name, AmmoOf(player, index));
	}

	if (Member<int>(player, PlayerTapes))
		G::Engine.Con_Printf("  saves left on tape: %i\n", Member<int>(player, PlayerTapes));
}

void Inventory::Register()
{
	G::Engine.pfnAddCommand("smn_inventory", Print);
	G::Engine.pfnAddCommand("smn_give_keys", [] { Send("smn_inventory_keys\n"); });
	G::Engine.pfnAddCommand("smn_quick_heal", [] { Send("smn_quick_heal\n"); });
	G::Engine.pfnAddCommand("smn_documents", OpenDocuments);
	gLight = Settings::Register("smn_infinite_flashlight", "0");
	gInfiniteTapes = Settings::Register("smn_infinite_tapes", "0");
	gSpace = Settings::Register("smn_unlimited_inventory", "0");
	gStacking = Settings::Register("smn_unlimited_stacking", "0");
	gPreserve = Settings::Register("smn_preserve_quest_items", "1");

	// "smn_backpack" is the other way round each time, "smn_backpack 1" gives it back.
	G::Engine.pfnAddCommand("smn_backpack", []
	{
		const bool is_wanted = G::Engine.Cmd_Argc() > 1 ? atoi(G::Engine.Cmd_Argv(1)) != 0 : !HasBackpack();
		is_wanted ? Send("smn_inventory_backpack 1\n") : Send("smn_inventory_backpack 0\n");
	});

	G::Engine.pfnAddCommand("smn_clear_inventory", [] { Send("smn_inventory_clear all\n"); });
	G::Engine.pfnAddCommand("smn_clear_weapons", [] { Send("smn_inventory_clear weapons\n"); });
	G::Engine.pfnAddCommand("smn_clear_ammo", [] { Send("smn_inventory_clear ammo\n"); });
	G::Engine.pfnAddCommand("smn_clear_healing", [] { Send("smn_inventory_clear healing\n"); });
	G::Engine.pfnAddCommand("smn_clear_utility", [] { Send("smn_inventory_clear utility\n"); });
	G::Engine.pfnAddCommand("smn_clear_quest", [] { Send("smn_inventory_clear quest\n"); });
	G::Engine.pfnAddCommand("smn_undo_clear", [] { Send("smn_inventory_clear undo\n"); });
	G::Engine.pfnAddCommand("smn_inventory_next", [] { Send("smn_inventory_page next\n"); });
	G::Engine.pfnAddCommand("smn_inventory_prev", [] { Send("smn_inventory_page prev\n"); });
}

const char *Inventory::WhyNot()
{
	if (!gIsInstalled)
		return "This version of the game is not supported.";

	auto player = Player();
	if (!player)
		return (*P::gGlobals)->maxClients > 1 ? "This is for single player only." : "Start a game first.";
	if (EdictOf(player)->v.health <= 0.0f)
		return "Not while you are dead.";
	if (Member<bool>(player, PlayerCalls))
		return "Not during a phone call.";

	return nullptr;
}

//
// A function that does not start as expected belongs to another version, or to
// another mod. 0xE9 is one that is hooked already, by us.
//
struct Start_t
{
	uintptr_t function;
	BYTE code[5];
};

static constexpr Start_t c_server[] = {
	{ 0xDAD40, { 0x55, 0x8B, 0xEC, 0x83, 0x7D } }, { 0xDAF10, { 0x55, 0x8B, 0xEC, 0x51, 0x53 } },
	{ 0xDD990, { 0x55, 0x8B, 0xEC, 0x83, 0x7D } }, { 0xDDA70, { 0x55, 0x8B, 0xEC, 0x51, 0xA1 } },
	{ 0xDE990, { 0x55, 0x8B, 0xEC, 0x81, 0xEC } }, { 0xDFE60, { 0x55, 0x8B, 0xEC, 0x56, 0x57 } },
	{ 0xDFF70, { 0x55, 0x8B, 0xEC, 0x81, 0xEC } }, { 0xE04D0, { 0x55, 0x8B, 0xEC, 0x81, 0xEC } },
	{ 0xE2240, { 0x55, 0x8B, 0xEC, 0x51, 0x8B } }, { 0xE2380, { 0x55, 0x8B, 0xEC, 0x51, 0x53 } },
	{ 0xE2410, { 0x55, 0x8B, 0xEC, 0x53, 0x56 } }, { 0xE2F80, { 0x55, 0x8B, 0xEC, 0xA1 } },
	{ 0xE3020, { 0x55, 0x8B, 0xEC, 0x81, 0xEC } }, { 0xE42F0, { 0x53, 0x8B, 0xD9, 0x56, 0x57 } },
	{ 0xE4360, { 0x55, 0x8B, 0xEC, 0x53, 0x56 } }, { 0xF1350, { 0x55, 0x8B, 0xEC, 0x56, 0x8B } },
	{ 0xF14C0, { 0x55, 0x8B, 0xEC, 0x83, 0xEC } }, { 0xF1940, { 0x55, 0x8B, 0xEC, 0x56, 0xFF } },
	{ 0xF1A50, { 0x55, 0x8B, 0xEC, 0x83, 0xEC } }, { 0xF2E10, { 0x55, 0x8B, 0xEC, 0x8B, 0x45 } },
	{ 0xAF520, { 0x55, 0x8B, 0xEC, 0x8B, 0x45 } }, { 0x117010, { 0x55, 0x8B, 0xEC, 0x83, 0xEC } },
	{ 0x119810, { 0x55, 0x8B, 0xEC, 0x80, 0x7D } }, { 0x11ADC0, { 0x55, 0x8B, 0xEC, 0x81, 0xEC } },
	{ 0x11B920, { 0x55, 0x8B, 0xEC, 0x53, 0x56 } }, { 0x11C7D0, { 0x55, 0x8B, 0xEC, 0x83, 0xEC } },
};

static constexpr Start_t c_client[] = {
	{ 0x43130, { 0x55, 0x8B, 0xEC, 0x81, 0xEC } }, { 0x44670, { 0x55, 0x8B, 0xEC, 0x81, 0xEC } },
	{ 0x6CDD0, { 0x55, 0x8B, 0xEC, 0x8B, 0x45 } }, { 0x6EE90, { 0x55, 0x8B, 0xEC, 0x81, 0xEC } },
	{ 0x72160, { 0x55, 0x8B, 0xEC, 0x53, 0x56 } }, { 0x726C0, { 0x55, 0x8B, 0xEC, 0x8B, 0x45 } },
	{ 0x97020, { 0x55, 0x8B, 0xEC, 0x56, 0xFF } },
};

template <size_t Size>
static bool IsKnown(const Fixes::Module &module, const Start_t(&starts)[Size])
{
	for (auto &&start : starts)
	{
		const auto code = module.At<BYTE>(start.function);
		const size_t length = start.function == 0xE2F80 ? 4 : sizeof(start.code);
		if (*code != 0xE9 && memcmp(code, start.code, length))
			return false;
	}

	return true;
}

bool Inventory::Install()
{
	const Fixes::Module server(M::GetModLib()), client(M::GetClient());

	if (!IsKnown(server, c_server) || !IsKnown(client, c_client))
		return false;

	gServer = server.At<BYTE>(0);

	if (!InstallPages() || !InstallStacks() || !InstallSaves() || !InstallPanel() || !server.Hook(0x119810, hkMessage, &orgMessage))
	{
		gServer = nullptr; // There is no player for any of it.
		return false;
	}

	Fixes::Check("documents", InstallDocuments());

	// After the others, so that this sees a command first.
	orgPostThink = P::EntityInterface->pfnPlayerPostThink;
	P::EntityInterface->pfnPlayerPostThink = hkPostThink;
	orgClientCommand = P::EntityInterface->pfnClientCommand;
	P::EntityInterface->pfnClientCommand = hkClientCommand;

	static constexpr Start_t recorder[] = {
		{ 0x7C930, { 0x55, 0x8B, 0xEC, 0x81, 0xEC } },
		{ 0xEF1D0, { 0x55, 0x8B, 0xEC, 0x56, 0x8B } },
	};
	gRecorderInstalled = IsKnown(server, recorder)
		&& server.Hook(0x7C930, hkTapeUse, &orgTapeUse)
		&& server.Hook(0xEF1D0, hkPreSave, &orgPreSave);
	Fixes::Check("infinite cassette tapes", gRecorderInstalled);
	gIsInstalled = true;
	return true;
}

void Inventory::Reset()
{
	gState = {};
	ForgetStrings();
	ForgetUndo();
}
