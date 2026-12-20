#include "menu_internal.hpp"

#include <algorithm>

#include "blood/blood.hpp"
#include "chaos/chaos.hpp"

#include "common/entedit.hpp"
#include "npc/npc.hpp"
#include "common/positions.hpp"
#include "common/ui.hpp"

#include "inventory/inventory.hpp"

#include "utils/catalog.hpp"
#include "utils/ent_utils.hpp"

using namespace Menu;

std::vector<Row_t> Menu::gRows;

static int gMoveStep = 8;
static int gTurnStep = 15;

static void AddAction(const std::string &label, const std::string &command, const std::string &value, const char *help)
{
	gRows.push_back({ label, value, help, [command] { Ui::Run(command); } });
}

static void AddSwitch(const char *label, bool is_on, std::function<void()> toggle, const char *help)
{
	gRows.push_back({ label, is_on ? "On" : "Off", help, toggle, [toggle](int) { toggle(); }, true, is_on });
}

static void AddToggle(const char *label, const char *cvar, const char *help)
{
	const bool is_on = G::Engine.pfnGetCvarFloat(const_cast<char *>(cvar)) > 0.0f;

	AddSwitch(label, is_on, [=] { G::Engine.Cvar_SetValue(const_cast<char *>(cvar), is_on ? 0.0f : 1.0f); }, help);
}

bool Menu::IsKey(cvar_t *cvar, WPARAM key)
{
	return cvar->value > 0.0f && key == static_cast<WPARAM>(cvar->value);
}

std::string Menu::KeyName(int key)
{
	if (key <= 0)
		return "None";

	LONG code = MapVirtualKeyA(key, MAPVK_VK_TO_VSC) << 16;

	// These share their code with the number pad.
	if (key == VK_INSERT || key == VK_DELETE || key == VK_HOME || key == VK_END || key == VK_DIVIDE || key == VK_APPS)
		code |= 1 << 24;

	char name[32] = {};
	return GetKeyNameTextA(code, name, sizeof(name)) ? name : "Key " + std::to_string(key);
}

// Letters and digits are for typing, the others are used by the menu or the game.
bool Menu::CanBind(WPARAM key)
{
	if ((key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z'))
		return false;

	switch (key)
	{
	case VK_BACK: case VK_TAB: case VK_RETURN: case VK_ESCAPE: case VK_SPACE:
	case VK_SHIFT: case VK_CONTROL: case VK_MENU: case VK_LWIN: case VK_RWIN:
	case VK_UP: case VK_DOWN: case VK_LEFT: case VK_RIGHT: case VK_PRIOR: case VK_NEXT:
	case VK_OEM_3: // The console
		return false;
	}

	return !IsKey(gBinding == gKey ? gInfoKey : gKey, key);
}

static void AddKey(const char *label, cvar_t *cvar, const char *help)
{
	const bool is_binding = gBinding == cvar;

	if (is_binding)
		help = gWasRefused ? "That key is needed for something else. Press another one, or Esc to cancel." : "Press the key you want. Esc to cancel.";

	gRows.push_back({ label, is_binding ? "Press a key" : KeyName(static_cast<int>(cvar->value)), help,
		[cvar] { gBinding = gBinding == cvar ? nullptr : cvar; gWasRefused = false; } });
}

static void AddNumber(const char *label, const char *cvar, float step, float low, float high, const char *help, bool percent = false)
{
	const float value = G::Engine.pfnGetCvarFloat(const_cast<char *>(cvar));
	auto adjust = [=](int dir) { G::Engine.Cvar_SetValue(const_cast<char *>(cvar), std::clamp(value + step * dir, low, high)); };

	gRows.push_back({ label, std::to_string(static_cast<int>(value)), help, [=] { adjust(1); }, adjust });
	auto &row = gRows.back();
	if (percent)
		row.value += "%";
	row.slider = cvar;
	row.low = low;
	row.high = high;
	row.step = step;
}

// Picks one of the steps used by the buttons below it.
static void AddStep(const char *label, int &step, std::vector<int> choices, const char *help)
{
	auto adjust = [&step, choices](int dir)
		{
			const int count = static_cast<int>(choices.size());
			const int i = static_cast<int>(std::find(choices.begin(), choices.end(), step) - choices.begin());
			step = choices[(i + dir + count) % count];
		};

	gRows.push_back({ label, "<  " + std::to_string(step) + "  >", help, [=] { adjust(1); }, adjust });
}

// One row that moves or turns in both directions along an axis.
static void AddAxis(const char *label, const char *command, int axis, int step, const char *help)
{
	auto adjust = [=](int dir)
		{
			int v[3] = {};
			v[axis] = step * dir;
			Ui::Run(std::string(command) + ' ' + std::to_string(v[0]) + ' ' + std::to_string(v[1]) + ' ' + std::to_string(v[2]));
		};

	gRows.push_back({ label, "<    >", help, [=] { adjust(1); }, adjust });
}

// The name has the typed text in it, in any case of letters.
static bool IsFound(const std::string &name)
{
	return std::search(name.begin(), name.end(), gSearch.begin(), gSearch.end(),
		[](char a, char b) { return tolower(a) == tolower(b); }) != name.end();
}

static void AddPage(const char *label, int page, const std::string &value, const char *help)
{
	gRows.push_back({ label, value, help, [=] { OpenPage(page); }, [=](int dir) { if (dir > 0) OpenPage(page); } });
}

// One of some fixed values
struct Choice_t
{
	float value;
	const char *name;
};

static void AddChoice(const char *label, const char *cvar, std::vector<Choice_t> choices, const char *help)
{
	const float value = G::Engine.pfnGetCvarFloat(const_cast<char *>(cvar));

	// The value can be anything in the console, the closest one counts here.
	int now = 0;
	for (int i = 1; i < static_cast<int>(choices.size()); i++)
	{
		if (fabsf(choices[i].value - value) < fabsf(choices[now].value - value))
			now = i;
	}

	auto set = [=](int i) { G::Engine.Cvar_SetValue(const_cast<char *>(cvar), choices[i].value); };
	const int count = static_cast<int>(choices.size());
	gRows.push_back({ label, std::string("<  ") + choices[now].name + "  >", help,
		[=] { set((now + 1) % count); }, [=](int dir) { set(std::clamp(now + dir, 0, count - 1)); } });
}

// Spawn

static void AddSpawnable(int kind)
{
	for (auto &&entry : U::Catalog::All())
	{
		if ((kind >= 0 && entry.kind != kind) || !(IsFound(entry.name) || IsFound(entry.id)
			|| (entry.id == "weapon_nightstick" && IsFound("baton"))))
			continue;

		const std::string create = "ent_create " + entry.id, give = "give " + (entry.custom ? entry.id : entry.classname);
		const bool can_have = entry.kind == U::Catalog::KIND_WEAPON || entry.kind == U::Catalog::KIND_AMMO || entry.kind == U::Catalog::KIND_ITEM || entry.kind == U::Catalog::KIND_QUEST;

		Row_t row{ entry.name, entry.flags & U::Catalog::IS_UNUSED ? "Unused" : "", entry.help, [=] { Ui::Run(create); } };
		row.entry = &entry;
		if (can_have)
			row.adjust = [=](int dir) { Ui::Run(dir > 0 ? give : create); };
		gRows.push_back(std::move(row));
	}
}

static void AddSpawnKinds()
{
	auto &&all = U::Catalog::All();

	for (int i = 0; i < U::Catalog::KIND_COUNT; i++)
	{
		const auto count = std::count_if(all.begin(), all.end(), [=](auto &&e) { return e.kind == i; });
		AddPage(U::Catalog::Kind(i).name, i, std::to_string(count) + "  >", U::Catalog::Kind(i).help);
	}

	AddAction("Undo", "ent_undo", "", "Removes the last thing you have created, and then the one before.");
	AddAction("Undo all", "ent_undo all", "", "Removes everything you have created on this map.");
	AddAction("Remove what you look at", "ent_remove", "", "Takes a thing or a monster away again.");
	AddAction("Kill what you look at", "ent_killed", "", "Not all of them can die.");
	AddAction("Kill all monsters", "ent_killall", "", "Everyone near you who can be hurt.");
}

// Chaos

static void AddChaosEvents()
{
	auto &&entries = Chaos::Entries();

	if (gPage >= 0)
	{
		static const char *const c_often[] = { "Rarely", "Normal", "Often" };
		const int page = gPage, often = Chaos::HowOften(page);
		auto adjust = [=](int dir) { Chaos::SetHowOften(page, often + dir); };
		if (gSearch.empty())
			gRows.push_back({ "How often", std::string("<  ") + c_often[often + 1] + "  >", "Compared to the other kinds of events.", [=] { Chaos::SetHowOften(page, often == 1 ? -1 : often + 1); }, adjust });
	}

	for (size_t i = 0; i < entries.size(); i++)
	{
		auto &&e = entries[i];
		if ((gPage >= 0 && e.category != gPage) || !IsFound(e.name))
			continue;

		const bool is_on = e.is_on;
		const std::string id = e.id;
		auto toggle = [=] { Chaos::SetEntry(i, !is_on); };

		gRows.push_back({ e.name, is_on ? "On" : "Off", e.help, toggle, [=](int dir) { dir > 0 ? (void)Chaos::Fire(id) : toggle(); }, true, is_on });
	}
}

static const std::vector<Choice_t> c_intervals =
{
	{ 0.1f, "0.1" }, { 0.2f, "0.2" }, { 0.3f, "0.3" }, { 0.5f, "0.5" }, { 0.75f, "0.75" }, { 1.0f, "1" }, { 1.5f, "1.5" }, { 2.0f, "2" }, { 3.0f, "3" }, { 4.0f, "4" },
	{ 5.0f, "5" }, { 7.0f, "7" }, { 10.0f, "10" }, { 12.0f, "12" }, { 15.0f, "15" }, { 20.0f, "20" }, { 25.0f, "25" }, { 30.0f, "30" }, { 40.0f, "40" }, { 50.0f, "50" },
	{ 60.0f, "60" }, { 90.0f, "90" }, { 120.0f, "120" }, { 180.0f, "180" }, { 240.0f, "240" }, { 300.0f, "300" },
};

// The two settings that matter most, in one row
static void AddSpeed()
{
	struct Speed_t { const char *name; float interval, at_once; };
	static const Speed_t c_speeds[] = { { "Calm", 60.0f, 2.0f }, { "Normal", 25.0f, 5.0f }, { "Busy", 12.0f, 6.0f }, { "Frantic", 5.0f, 8.0f }, { "Mayhem", 2.0f, 12.0f }, { "Extreme", 0.5f, 20.0f } };
	constexpr int Count = static_cast<int>(std::size(c_speeds));

	char interval[] = "smn_chaos_interval", at_once[] = "smn_chaos_max";
	const float now_interval = G::Engine.pfnGetCvarFloat(interval), now_at_once = G::Engine.pfnGetCvarFloat(at_once);

	// Own values are somewhere between two of them.
	int now = -1, above = 0;
	for (int i = 0; i < Count; i++)
	{
		if (c_speeds[i].interval == now_interval && c_speeds[i].at_once == now_at_once)
			now = i;
		if (c_speeds[i].interval > now_interval)
			above = i;
	}

	auto adjust = [=](int dir)
		{
			const int i = now >= 0 ? now + dir : dir > 0 ? above + 1 : above;
			const auto &speed = c_speeds[std::clamp(i, 0, Count - 1)];
			G::Engine.Cvar_SetValue(const_cast<char *>("smn_chaos_interval"), speed.interval);
			G::Engine.Cvar_SetValue(const_cast<char *>("smn_chaos_max"), speed.at_once);
		};

	static const char *const c_help[] =
	{
		"One event a minute, two at once.", "An event every 25 seconds, five at once.", "An event every 12 seconds, six at once.",
		"An event every 5 seconds, eight at once.", "An event every 2 seconds, twelve at once.", "Two events a second, twenty at once. Good luck.",
	};
	gRows.push_back({ "Speed", std::string("<  ") + (now < 0 ? "Custom" : c_speeds[now].name) + "  >", now < 0 ? "Your own values from the page Timing and overlap." : c_help[now],
		[=] { adjust(now == Count - 1 ? 1 - Count : 1); }, adjust });
}

static void AddTiming()
{
	AddChoice("Seconds between events", "smn_chaos_interval", c_intervals, "How often something happens.");
	AddChoice("Randomness", "smn_chaos_jitter", { { 0.0f, "None" }, { 15.0f, "15%" }, { 30.0f, "30%" }, { 50.0f, "50%" }, { 75.0f, "75%" }, { 100.0f, "100%" } }, "How far the time between two events may be off.");
	AddChoice("Faster over time", "smn_chaos_ramp", { { 0.0f, "No" }, { 1.0f, "Slowly" }, { 2.0f, "Quickly" } }, "Slowly: twice as fast after 10 minutes. Quickly: after 3.");
	AddNumber("Events each time", "smn_chaos_burst", 1.0f, 1.0f, 5.0f, "So many of them start together.");
	AddNumber("Events at once", "smn_chaos_max", 1.0f, 1.0f, 24.0f, "The oldest one ends when there are too many.");
	AddToggle("Mix similar events", "smn_chaos_mix", "On: effects of the same kind are combined. Off: the new one replaces the old one.");
	AddChoice("Length of events", "smn_chaos_length", { { 0.25f, "25%" }, { 0.5f, "50%" }, { 0.75f, "75%" }, { 1.0f, "100%" }, { 1.5f, "150%" }, { 2.0f, "200%" }, { 3.0f, "300%" }, { 4.0f, "400%" } }, "How long they last.");
	AddNumber("Monsters from events", "smn_chaos_monsters", 2.0f, 2.0f, 40.0f, "So many at the same time, the oldest one leaves for a new one.");
	AddToggle("Grace period", "smn_chaos_grace", "Some quiet time when it starts, and a bit on every new map.");
	AddNumber("Grace period, seconds", "smn_chaos_grace_time", 5.0f, 5.0f, 180.0f, "How long nothing happens after you turn it on.");
}

static void AddRules()
{
	AddToggle("Events can kill you", "smn_chaos_lethal", "Off: an event itself never takes your last health.");
	AddToggle("Spawned monsters leave", "smn_chaos_leave", "Monsters that came with an event go away after a while.");
	AddToggle("Flashing lights", "smn_chaos_flashing", "Turn this off if flashing is bad for you.");
	AddToggle("Sound of a new event", "smn_chaos_sound", "One sound for nice events, others for the rest.");
	AddToggle("Name of a new event", "smn_chaos_banner", "Shows it in the middle of the screen.");
	AddToggle("List of active events", "smn_chaos_list", "Shows the timer and what is going on in the corner.");
}

static void AddChaosSettings()
{
	auto act = [](const char *label, void (*action)(), const char *help) { gRows.push_back({ label, "", help, action }); };

	AddToggle("Chaos mode", "smn_chaos", "Random things happen until you turn it off.");
	AddSpeed();
	act("Random event now", Chaos::FireRandom, "Does not wait for the timer. Works with chaos mode off, too.");
	act("Stop all events", Chaos::StopAll, "Everything goes back to normal.");
	AddPage("Timing and overlap", PAGE_TIMING, ">", "How often, how many at once, how long, and the grace period.");
	AddPage("Rules and display", PAGE_RULES, ">", "What events may do, and what you see and hear of them.");

	// What may happen

	auto &&entries = Chaos::Entries();
	auto &&categories = Chaos::Categories();

	for (int i = -1; i < static_cast<int>(categories.size()); i++)
	{
		auto belongs = [=](const Chaos::Entry_t &e) { return i < 0 || e.category == i; };
		const auto total = std::count_if(entries.begin(), entries.end(), belongs);
		const auto on = std::count_if(entries.begin(), entries.end(), [=](auto &&e) { return belongs(e) && e.is_on; });

		const std::string value = "<  " + std::to_string(on) + " of " + std::to_string(total) + "  >";
		auto set = [=](int dir) { Chaos::SetCategory(i, dir > 0); };

		if (i < 0)
			gRows.push_back({ "All events", value, "Left turns all of them off, right turns all of them on.", [=] { set(on == total ? -1 : 1); }, set });
		else
			gRows.push_back({ categories[i].name, value, categories[i].help, [=] { OpenPage(i); }, set });
	}
}

// Inventory

struct Clear_t
{
	const char *label, *command, *yes, *help;
};

static constexpr Clear_t c_clears[] = {
	{ "Clear inventory", "smn_clear_inventory", "Yes, clear everything", "Takes away all items, weapons and spare ammunition." },
	{ "Clear weapons", "smn_clear_weapons", "Yes, clear all weapons", "Takes away all weapons. Spare ammunition stays." },
	{ "Clear ammunition", "smn_clear_ammo", "Yes, clear the ammunition", "Takes away spare ammunition. What is loaded stays." },
	{ "Clear healing items", "smn_clear_healing", "Yes, clear all healing items", "Takes away syringes and Medkits." },
	{ "Clear utility items", "smn_clear_utility", "Yes, clear all utility items", "Takes away lights, flares, the camera, tapes and the like." },
	{ "Clear quest items", "smn_clear_quest", "Yes, clear all quest items", "Keys and parts can be needed to finish the game!" },
};

static void AddInventory()
{
	const auto reason = Inventory::WhyNot();

	AddToggle("Unlimited inventory", "smn_unlimited_inventory", reason ? reason : "Opens another page when the inventory is full. Items on other pages are never lost.");
	AddToggle("Unlimited stacking", "smn_unlimited_stacking", reason ? reason : "Carry any amount of ammunition, syringes, Medkits, flares and tapes.");
	AddToggle("Infinite cassette tapes", "smn_infinite_tapes", reason ? reason : "Save on Nightmare even with no tapes. Keeps your real tapes intact.");
	AddAction("Give all map keys", "smn_give_keys", ">", reason ? reason : "Adds keys and puzzle items from this map. May skip story steps.");
	AddToggle("Preserve quest items", "smn_preserve_quest_items", reason ? reason : "Clearing leaves keys, parts, the phone and the radio alone.");

	const auto toggle = [=] { reason ? Ui::PlaySound("inventory/inventory_no.wav") : Ui::Run("smn_backpack"); };
	AddSwitch("Backpack", Inventory::HasBackpack(), toggle, reason ? reason : "Three more places. Simon loses it in chapter 5. What was in there moves to the next page.");

	for (size_t i = 0; i < std::size(c_clears); i++)
	{
		const auto &clear = c_clears[i];
		const bool is_kept = i == std::size(c_clears) - 1 && Inventory::KeepsQuestItems();

		// The game says why it does not do it.
		if (reason)
			gRows.push_back({ clear.label, ">", reason, [] { Ui::PlaySound("inventory/inventory_no.wav"); } });
		else if (is_kept)
			gRows.push_back({ clear.label, "Kept", "Turn off \"Preserve quest items\" first.", [=] { Ui::Run(clear.command); } });
		else
			AddPage(clear.label, PAGE_CLEAR + i, ">", clear.help);
	}

	if (reason || !Inventory::CanUndo())
		gRows.push_back({ "Undo last clear", "Nothing", reason ? reason : "There is nothing to undo on this map.", [] { Ui::PlaySound("inventory/inventory_no.wav"); } });
	else
		AddAction("Undo last clear", "smn_undo_clear", ">", "Brings back what was taken away last. Until the map changes or a game is loaded.");
}

static void AddClear(const Clear_t &clear)
{
	gRows.push_back({ "No, go back", "", "Nothing happens.", [] { LeavePage(); } });
	gRows.push_back({ clear.yes, "", clear.help, [&clear] { Ui::Run(clear.command); LeavePage(); } });
}

int Menu::ParentOf(int page)
{
	return page >= PAGE_CLEAR ? PAGE_INVENTORY : -1;
}

// Enter on these rows opens a page, left and right do something else.
bool Menu::HasPages() { return gTab == TAB_SPAWN || gTab == TAB_CHAOS; }

std::string Menu::PageName()
{
	if (gGlobal)
		return "Search all";
	if (gPage < 0)
		return c_tabNames[gTab];
	if (gTab == TAB_SPAWN)
		return U::Catalog::Kind(gPage).name;
	if (gTab == TAB_ENTITY)
		return "NPC and enemy control";
	if (gTab == TAB_PLAYER)
		return gPage == PAGE_INVENTORY ? "Inventory" : c_clears[gPage - PAGE_CLEAR].label;
	return gPage == PAGE_TIMING ? "Timing and overlap" : gPage == PAGE_RULES ? "Rules and display" : Chaos::Categories()[gPage].name;
}

static void AddEnemies()
{
	const std::vector<Choice_t> c_amounts = { { 0.25f, "x0.25" }, { 0.5f, "x0.5" }, { 1.0f, "x1" }, { 1.5f, "x1.5" }, { 2.0f, "x2" }, { 3.0f, "x3" }, { 5.0f, "x5" }, { 10.0f, "x10" } };
	auto damage = c_amounts;
	damage.insert(damage.begin(), { 0.0f, "None" });

	AddToggle("Freeze all enemies", "smn_npc_freeze", "Nobody moves or thinks. They can still be hurt, and scenes go on.");
	AddToggle("Disable enemy spawning", "smn_npc_no_spawn", "No new monsters. Turn it off if a fight of the story does not begin.");
	AddChoice("Everyone's side", "smn_npc_sides", { { 0, "Normal" }, { 1, "Passive" }, { 2, "Allied" }, { 3, "Two teams" } },
		"Passive leaves you alone. Allied fights the others for you. Two teams fight each other.");
	AddChoice("Enemy health", "smn_npc_health", c_amounts, "How much they can take.");
	AddChoice("Enemy speed", "smn_npc_speed", { { 0.25f, "x0.25" }, { 0.5f, "x0.5" }, { 0.75f, "x0.75" }, { 1.0f, "x1" }, { 1.5f, "x1.5" }, { 2.0f, "x2" }, { 3.0f, "x3" }, { 4.0f, "x4" } },
		"How fast they walk and attack.");
	AddChoice("Enemy damage", "smn_npc_damage", damage, "How hard they hit. Your own damage is in Weapons.");
	AddToggle("Enemy health bars", "smn_npc_health_bars", "Over everybody you can see. Green ones are on your side.");
	AddToggle("Keep corpses", "smn_npc_keep_corpses", "Bodies stay where they fall instead of disappearing.");
	AddToggle("Disable jumpscares", "smn_no_jumpscares", "Hides sudden faces and screams of the maps. Monsters still attack.");

	auto target = EntEdit::GetTarget();
	if (!Npc::IsAlive(target))
		target = nullptr;

	AddAction("Select enemy", "ent_select", target ? U::Ent::Str(target->v.classname) : "None", "The rows below are for this one, or else for what you look at.");
	AddAction("Possess enemy", "smn_npc possess", "", "Walk and fight as this monster. The use key brings you back to Simon.");
	AddSwitch("Freeze enemy", target && Npc::IsFrozen(target), [target] { Ui::Run(Npc::IsFrozen(target) ? "smn_npc resume" : "smn_npc freeze"); }, "Stops only this one.");

	static const std::pair<const char *, const char *> c_sides[] = { { "Normal", "normal" }, { "Passive", "passive" }, { "Allied", "ally" }, { "Team A", "team_a" }, { "Team B", "team_b" } };
	const std::string side = target ? Npc::SideName(target) : "Normal";
	const int now = static_cast<int>(std::find_if(std::begin(c_sides), std::end(c_sides), [&](auto &&s) { return side == s.first; }) - std::begin(c_sides));
	auto set = [now](int dir) { Ui::Run(std::string("smn_npc ") + c_sides[(now + dir + 5) % 5].second); };
	gRows.push_back({ "Side of enemy", "<  " + side + "  >", "Give two of them different teams to see them fight.", [set] { set(1); }, set });

	AddAction("Turn enemy to you", "smn_npc face", "", "Makes it look at you.");
	AddAction("Everybody back to normal", "smn_npc normal all", "", "Takes back every chosen side on this map.");

	const std::string fallen = std::to_string(Npc::FallenCount());
	AddAction("Respawn last killed", "smn_npc respawn", fallen, "Comes back where it was first. Bosses do not.");
	AddAction("Respawn all killed", "smn_npc respawn all", fallen, "All you have killed on this map since you entered it.");
}

void Menu::BuildRows()
{
	gRows.clear();
	if (gGlobal)
	{
		const auto query = gSearch;
		const int tab = gTab, page = gPage;
		gGlobal = false;
		std::vector<Row_t> matches;
		auto collect = [&](int source, int sub, bool filter = false)
		{
			gTab = source;
			gPage = sub;
			gSearch = filter ? query : "";
			BuildRows();
			gSearch = query;
			for (auto &row : gRows)
			{
				if (!filter && !query.empty() && !IsFound(row.label))
					continue;
				row.tab = source;
				row.page = sub;
				row.help = std::string(c_tabNames[source]) + "  /  " + row.help;
				matches.push_back(std::move(row));
			}
		};
		for (int i = 0; i < TAB_COUNT; ++i)
			collect(i, -1);
		collect(TAB_PLAYER, PAGE_INVENTORY);
		collect(TAB_ENTITY, PAGE_NPC);
		collect(TAB_CHAOS, PAGE_TIMING);
		collect(TAB_CHAOS, PAGE_RULES);
		if (!query.empty())
		{
			collect(TAB_SPAWN, -1, true);
			collect(TAB_CHAOS, -1, true);
		}
		gTab = tab;
		gPage = page;
		gSearch = query;
		gGlobal = true;
		gRows = std::move(matches);
		return;
	}

	auto me = U::Ent::Get(1);

	switch (gTab)
	{
	case TAB_PLAYER:
	{
		if (gPage >= 0)
		{
			gPage == PAGE_INVENTORY ? AddInventory() : AddClear(c_clears[gPage - PAGE_CLEAR]);
			break;
		}

		const int flags = me ? me->v.flags : 0;

		AddSwitch("God mode", flags & FL_GODMODE, [] { Ui::Run("god"); }, "Nothing can hurt you.");
		AddSwitch("Noclip", me && me->v.movetype == MOVETYPE_NOCLIP, [] { Ui::Run("noclip"); }, "Fly through walls.");
		AddSwitch("No target", flags & FL_NOTARGET, [] { Ui::Run("notarget"); }, "Monsters do not notice you.");

		const int hp = me ? int(me->v.health) : 0;
		auto setHealth = [hp](int dir) { Ui::Run("smn_health " + std::to_string(std::clamp(hp + dir, 1, 100))); };
		gRows.push_back({ "Health editor", std::to_string(hp), "Set current HP from 1 to 100. Use arrows for exact values.", [=] { setHealth(1); }, setHealth });
		auto &health = gRows.back();
		health.slider = "smn_health";
		health.low = health.step = 1;
		health.high = 100;
		AddToggle("Infinite health", "smn_infinite_health", "Your health never goes down.");
		AddToggle("Infinite stamina", "smn_infinite_stamina", "Run and dodge without getting tired.");
		AddNumber("Movement speed", "smn_move_speed", 5, 25, 300, "Walking speed in percent. 100 is normal.", true);
		AddNumber("Sprint speed", "smn_sprint_speed", 5, 25, 300, "Running speed in percent. Half-Life movement disables sprinting.", true);
		AddNumber("Jump height", "smn_jump_height", 5, 25, 400, "Jump height in percent. 100 keeps the map setting.", true);
		AddToggle("No fall damage", "smn_no_fall_damage", "Prevent landing damage without turning on god mode.");
		AddToggle("Infinite flashlight", "smn_infinite_flashlight", "Keep the handheld flashlight charged.");
		AddToggle("No breathing", "smn_no_breathing", "Mute your heavy breathing and exhaustion sounds.");
		AddToggle("No slowdown", "smn_no_slowdown", "Keep your usual walking speed while injured.");
		AddNumber("Player scale", "smn_player_scale", 5, 50, 200, "Model size and eye height in percent. Collision size stays the same.", true);
		AddAction("Unstuck", "smn_unstuck", ">", "Move to the closest clear patch of ground nearby.");
		AddAction("Teleport to crosshair", "smn_teleport", ">", "Move beside the surface in your sights. You can fall from walls.");
		AddToggle("Bunny hop", "smn_bhop", "Hold jump to keep hopping.");
		AddToggle("Raw mouse input", "m_rawinput", "Mouse movement without Windows acceleration.");
		AddPage("Inventory", PAGE_INVENTORY, ">", "More pages, larger stacks, and taking items away.");
		AddToggle("Active cheats overlay", "smn_active_cheats", "Show enabled cheats during gameplay. F2 binds the highlighted cheat.");
		AddChoice("Menu theme", "smn_menu_theme", {{0, "Crimson"}, {1, "Amber"}, {2, "Frost"}, {3, "Jade"}}, "Choose the menu and overlay colors.");
		AddAction("Reset all cheats", "smn_reset_cheats", ">", "Disable cheats, stop chaos and restore multipliers. Keeps inventory, hotkeys and appearance.");
		AddKey("Menu key", gKey, "Opens and closes this menu.");
		break;
	}

	case TAB_WEAPONS:
	{
		AddToggle("Infinite ammo", "smn_infinite_ammo", "Weapons never run dry.");
		AddToggle("No recoil", "smn_no_recoil", "Stops gunfire from kicking your aim off target.");
		AddToggle("No spread", "smn_no_spread", "Shots follow your aim, including shotgun pellets.");
		AddToggle("No reload", "smn_no_reload", "Keeps rounds in the current magazine. Load an empty gun once first.");
		AddToggle("Full auto", "smn_full_auto", "Hold fire to repeat shots. Dual wield supports both attack buttons.");
		AddNumber("Fire rate", "smn_fire_rate", 1, 1, 10, "Shortens the delay between shots. 1 is normal speed.");
		AddToggle("Infinite penetration", "smn_infinite_penetration", "Hit monsters through walls and other targets along the whole shot.");
		AddNumber("Faster melee", "smn_melee_speed", 1, 1, 5, "Swing speed for either hand, including dual wield. 1 is normal.");
		AddNumber("Melee reach", "smn_melee_reach", 1, 1, 10, "Swing distance multiplier. Walls still block melee hits.");
		AddToggle("No view shake", "smn_noviewpunch", "Stops the camera from shaking.");
		AddToggle("Always first draw", "smn_always_first_deploy", "Replay the first draw animation when equipping a weapon.");
		AddToggle("One-hit kills", "smn_one_hit_kills", "Overrides the multiplier on direct hits against monsters in single player.");
		AddNumber("Damage multiplier", "smn_damage_multiplier", 1, 0, 100, "Direct hits against monsters in single player. 1 is normal damage.");
		AddToggle("Weapon blood", "smn_weapon_blood", "Blood builds up on melee weapons as you hit monsters.");
		if (const int stage = Blood::HeldStage())
		{
			auto adjust = [stage](int dir) {
				Ui::Run("smn_blood " + std::to_string(std::clamp(stage + dir, Blood::FirstStage, Blood::LastStage)));
			};
			gRows.push_back({ "Blood stage", std::to_string(stage), "1 is clean. 7 covers your hands and sleeves.", [=] { adjust(1); }, adjust });
			auto &row = gRows.back();
			row.slider = "smn_blood";
			row.low = Blood::FirstStage;
			row.high = Blood::LastStage;
			row.step = 1;
		}
		else
			gRows.push_back({ "Blood stage", "-", "Enable weapon blood and hold a melee weapon.", [] {} });
		gRows.push_back({ "Give weapon", ">", "Browse weapons in Spawn.", [] { SetTab(TAB_SPAWN); OpenPage(U::Catalog::KIND_WEAPON); } });
		gRows.push_back({ "Give ammunition", ">", "Browse ammunition in Spawn.", [] { SetTab(TAB_SPAWN); OpenPage(U::Catalog::KIND_AMMO); } });
		break;
	}

	case TAB_VIEW:
		AddToggle("Triggers", "smn_show_triggers", "Shows the invisible areas that start events.");
		AddToggle("Hitboxes", "smn_show_hitboxes", "Shows where monsters can be hit.");
		AddToggle("See through walls", "smn_show_xray", "Draws triggers and hitboxes behind walls too.");
		AddNumber("Draw distance", "smn_show_distance", 250.0f, 250.0f, 8000.0f, "How far away triggers and hitboxes are drawn.");
		AddToggle("Event log", "smn_eventlog", "Lists what happens on the map. Hidden while this menu is open.");
		AddAction("Clear event log", "smn_eventlog_clear", "", "Removes every line from the log.");
		AddToggle("Vertical sync", "smn_vsync", "Stops the picture from tearing. Off reacts a little faster.");
		AddToggle("Entity names", "ent_info", "Shows a name on everything in the map.");
		AddToggle("Info text", "smn_showinfo", "The text on the right: health, speed, weapon and map.");
		AddKey("Info text key", gInfoKey, "Hides and shows the text on the right, without this menu.");
		break;

	case TAB_ENTITY:
	{
		if (gPage == PAGE_NPC)
		{
			AddEnemies();
			break;
		}
		AddPage("NPC and enemy control", PAGE_NPC, ">", "Freeze, change sides, possess, respawn and more. Single player only.");
		auto selected = EntEdit::GetSelected();
		auto target = EntEdit::GetTarget();

		AddAction(selected ? "Change selection" : "Select", "ent_select",
			selected ? U::Ent::Str(selected->v.classname) : "None", "Selects what you are looking at.");

		AddToggle("Inspector", "smn_inspect", "Shows details about the entity.");
		AddAction(EntEdit::IsGrabbing() ? "Release" : "Grab and carry", "ent_grab", "", "Carries it in front of you until you release it.");
		AddAction("Bring to crosshair", "ent_here", "", "Puts the selected entity where you are looking.");
		AddSwitch("Freeze", target && EntEdit::IsFrozen(target), [] { Ui::Run("ent_freeze"); }, "Stops it from moving and thinking.");
		AddAction("Unfreeze all", "ent_unfreeze_all", "", "Use this before saving your game.");

		AddStep("Move step", gMoveStep, { 1, 8, 32, 128 }, "How far each press moves it.");
		AddAxis("Move X", "ent_move", 0, gMoveStep, "Moves it along the X axis.");
		AddAxis("Move Y", "ent_move", 1, gMoveStep, "Moves it along the Y axis.");
		AddAxis("Move Z", "ent_move", 2, gMoveStep, "Moves it up or down.");

		AddStep("Turn step", gTurnStep, { 1, 15, 45, 90 }, "How far each press turns it, in degrees.");
		AddAxis("Turn", "ent_rotate", 1, gTurnStep, "Turns it left or right. Freeze monsters first.");
		AddAxis("Tilt", "ent_rotate", 0, gTurnStep, "Tilts it forward or back.");
		AddAxis("Roll", "ent_rotate", 2, gTurnStep, "Rolls it sideways.");
		break;
	}

	case TAB_SPAWN:
		if (gPage < 0 && gSearch.empty())
			AddSpawnKinds();
		else
			AddSpawnable(gPage);
		break;

	case TAB_POSITIONS:
		for (int i = 1; i <= Positions::MaxSlots; i++)
		{
			const std::string slot = std::to_string(i);
			const std::string save = "smn_savepos " + slot, load = "smn_loadpos " + slot;

			if (Positions::IsUsed(i))
			{
				gRows.push_back({ "Position " + slot, "Save  <   >  Load", "Left saves over it, right takes you back to it.",
					[=] { Ui::Run(load); }, [=](int dir) { Ui::Run(dir > 0 ? load : save); } });
			}
			else
				AddAction("Position " + slot, save, "Empty", "Saves where you are standing.");
		}
		break;

	case TAB_CHAOS:
		if (gPage < 0 && gSearch.empty())
			AddChaosSettings();
		else if (gPage == PAGE_TIMING)
			AddTiming();
		else if (gPage == PAGE_RULES)
			AddRules();
		else
			AddChaosEvents();
		break;
	}
}

static DWORD gBuiltAt;
static bool gIsStale = true;

void Menu::Invalidate()
{
	gIsStale = true;
}

void Menu::RefreshRows()
{
	constexpr DWORD Interval = 50;

	const DWORD now = GetTickCount();
	if (!gIsStale && now - gBuiltAt < Interval)
		return;

	gIsStale = false;
	gBuiltAt = now;
	BuildRows();
}
