#include "menu_internal.hpp"

#include <algorithm>
#include <map>
#include <utility>

#include "blood/blood.hpp"
#include "chaos/chaos.hpp"

#include "entities/entity_commands.hpp"
#include "entities/entity_editor.hpp"
#include "main_menu.hpp"
#include "menu.hpp"
#include "presets.hpp"
#include "common/settings.hpp"
#include "discord/presence.hpp"
#include "npc/npc.hpp"
#include "bots/bots.hpp"
#include "common/content.hpp"
#include "entities/own_entities.hpp"
#include "outfits.hpp"
#include "own_outfits.hpp"
#include "skins/own_sounds.hpp"
#include "skins/packs.hpp"
#include "skins/skins.hpp"
#include "player/positions.hpp"
#include "common/ui.hpp"

#include "inventory/inventory.hpp"

#include "utils/catalog.hpp"
#include "utils/gfx.hpp"
#include "utils/ent_utils.hpp"

#include "core/graphics.hpp"
#include "core/sync.hpp"
#include "speed/speed.hpp"
#include "world/world.hpp"

using namespace Menu;

std::vector<Row_t> Menu::gRows;

static int gMoveStep = 8;
static int gTurnStep = 15;

//
// Categories
//
// A heading, and the rows after it belong to it until the next one. Which of them
// are open is kept in one setting for each tab.
//

constexpr int SectionSets = TAB_COUNT + 1; // The chapters have their own

static cvar_t *gSections[SectionSets];
static int gSectionCount;
static int gOpened; // The one that has just been opened
static bool gIsCollecting; // For the search, which looks into all of them

void Menu::RegisterSections()
{
	// Only the first one is open, so every tab fits on one page.
	static const char *const c_names[SectionSets] = { "smn_menu_open_favorites", "smn_menu_open_player", "smn_menu_open_weapons", "smn_menu_open_spawn", "smn_menu_open_entity",
		"smn_menu_open_world", "smn_menu_open_camera", "smn_menu_open_chaos", "smn_menu_open_setup", "smn_menu_open_chapters" };
	for (int i = 0; i < SectionSets; i++)
		gSections[i] = Settings::Register(c_names[i], i == TAB_CHAOS ? "3" : "1");
}

static void AddSection(const char *name, const char *help)
{
	const int bit = 1 << gSectionCount++;
	cvar_t *cvar = gSections[gPage == PAGE_CHAPTERS ? TAB_COUNT : gTab];
	const int open = static_cast<int>(cvar->value);

	Row_t row{ name, "", help };
	row.section = bit;
	row.is_open = open & bit;

	auto set = [=](bool wanted)
	{
		if (wanted == static_cast<bool>(open & bit))
			return;

		G::Engine.Cvar_SetValue(const_cast<char *>(cvar->name), static_cast<float>(open ^ bit));

		gOpened = wanted ? bit : 0;
	};
	row.activate = [=] { set(!(open & bit)); };
	row.adjust = [=](int dir) { set(dir > 0); };
	gRows.push_back(std::move(row));
}

static void FoldSections()
{
	const bool is_flat = gIsCollecting || !gSearch.empty();

	std::vector<Row_t> rows;
	int heading = -1;
	for (auto &&row : gRows)
	{
		if (row.section >= 0)
		{
			if (is_flat)
				continue;
			heading = static_cast<int>(rows.size());
			rows.push_back(std::move(row));
			continue;
		}

		if (heading >= 0)
		{
			rows[heading].inside++;
			rows[heading].value = std::to_string(rows[heading].inside);
			if (!rows[heading].is_open)
				continue;
			row.is_inside = true;
		}
		rows.push_back(std::move(row));
	}
	gRows = std::move(rows);

	// What has just been opened should be in view. This has to wait for the longer list.
	if (const int bit = std::exchange(gOpened, 0); bit && !is_flat)
	{
		for (int i = 0; i < static_cast<int>(gRows.size()); i++)
		{
			if (gRows[i].section == bit)
				gScroll = min(max(gScroll, i + gRows[i].inside - VisibleLines() + 1), i);
		}
	}
}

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

// Three sliders for one color
static void AddColor(const std::string &name, const std::string &cvar, const char *help)
{
	// The slider keeps the pointer.
	static std::map<std::string, std::string> s_names;
	auto keep = [](const std::string &text) { return s_names.try_emplace(text, text).first->second.c_str(); };

	const char *const red = keep(cvar + "_red"), *const green = keep(cvar + "_green"), *const blue = keep(cvar + "_blue");
	auto part = [](const char *name) { return static_cast<BYTE>(std::clamp(G::Engine.pfnGetCvarFloat(const_cast<char *>(name)), 0.0f, 255.0f)); };
	const Color color(part(red), part(green), part(blue));

	AddNumber((name + ", red").c_str(), red, 5, 0, 255, help);
	gRows.back().has_color = true;
	gRows.back().color = color;
	AddNumber((name + ", green").c_str(), green, 5, 0, 255, help);
	AddNumber((name + ", blue").c_str(), blue, 5, 0, 255, help);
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

static void AddEntry(const U::Catalog::Entry_t &entry)
{
	const std::string create = "ent_create " + entry.id, give = "give " + (entry.custom ? entry.id : entry.classname);
	const bool can_have = entry.kind == U::Catalog::KIND_WEAPON || entry.kind == U::Catalog::KIND_AMMO || entry.kind == U::Catalog::KIND_ITEM || entry.kind == U::Catalog::KIND_QUEST;

	Row_t row{ entry.name, entry.flags & U::Catalog::IS_UNUSED ? "Unused" : "", entry.help, [=] { Ui::Run(create); } };
	row.entry = &entry;
	row.page = entry.kind;
	if (can_have)
		row.adjust = [=](int dir) { Ui::Run(dir > 0 ? give : create); };
	gRows.push_back(std::move(row));
}

static void AddSpawnable(int kind)
{
	for (auto &&entry : U::Catalog::All())
	{
		if ((kind < 0 || entry.kind == kind) && (IsFound(entry.name) || IsFound(entry.id)
			|| (entry.id == "weapon_nightstick" && IsFound("baton"))))
			AddEntry(entry);
	}

	// This model belongs to maps and has no standalone monster class.
	if ((kind < 0 || kind == U::Catalog::KIND_MONSTER) && IsFound("Citalopram"))
	{
		static const U::Catalog::Entry_t model{ "preview_citalopram", "Citalopram", U::Catalog::KIND_MONSTER,
			"", "models/citalopram.mdl", 0, "Map model only. Left and Right browse the available skins." };
		Row_t row{ model.name, "Preview", model.help, [] { CycleSkin(model, 1); } };
		row.entry = &model;
		row.page = model.kind;
		gRows.push_back(std::move(row));
	}
}

static void AddSpawnKinds()
{
	auto &&all = U::Catalog::All();

	AddNumber("Quantity", "smn_spawn_count", 1, 1, 20, "How many are spawned at once. They stand around the place you look at.");

	AddSection("Categories", "Everything that can be spawned, sorted.");
	for (int i = 0; i < U::Catalog::KIND_COUNT; i++)
	{
		const auto count = std::count_if(all.begin(), all.end(), [=](auto &&e) { return e.kind == i; });
		AddPage(U::Catalog::Kind(i).name, i, std::to_string(count + (i == U::Catalog::KIND_MONSTER)) + "  >", U::Catalog::Kind(i).help);
	}

	if (!OwnEntities::All().empty())
	{
		AddSection("Your own", "Made from text files in madsimon/entities. See Setup, Custom content.");
		for (const auto &own : OwnEntities::All())
			if (auto entry = U::Catalog::Find(own->id.c_str()))
				AddEntry(*entry);
	}

	AddSection("Recently spawned", "What you have spawned before, the last one first.");
	AddAction("Spawn the last one again", "ent_again", "", "The same thing once more, as many as the quantity says.");
	for (auto &&id : EntCmds::Recent())
	{
		if (auto entry = U::Catalog::Find(id.c_str()))
			AddEntry(*entry);
	}

	AddSection("Clean up", "Takes things and monsters away again.");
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
		gRows.back().page = e.category;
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

	AddSection("Mode", "Random events, how often and by which rules.");
	AddToggle("Chaos mode", "smn_chaos", "Random things happen until you turn it off.");
	AddSpeed();
	act("Random event now", Chaos::FireRandom, "Does not wait for the timer. Works with chaos mode off, too.");
	act("Stop all events", Chaos::StopAll, "Everything goes back to normal.");
	AddPage("Timing and overlap", PAGE_TIMING, ">", "How often, how many at once, how long, and the grace period.");
	AddPage("Rules and display", PAGE_RULES, ">", "What events may do, and what you see and hear of them.");

	// What may happen

	AddSection("Events", "Choose what may happen. Enter opens a kind of events.");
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
	if (page >= PAGE_ROUTE && page < PAGE_ROUTE + 5) return PAGE_ENDINGS;
	if (page == PAGE_SOUNDS || page == PAGE_OUTFITS) return PAGE_CONTENT;
	return page >= PAGE_PRESET ? PAGE_PRESETS : page >= PAGE_CLEAR && page < PAGE_CHAPTERS ? PAGE_INVENTORY : -1;
}

// Enter on these rows opens a page, left and right do something else.
bool Menu::HasPages() { return ((gTab == TAB_SPAWN || gTab == TAB_CHAOS) && gPage < PAGE_TIMING) || gPage == PAGE_CHAPTERS || gPage == PAGE_MAPS; }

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
	if (gTab == TAB_WORLD && gPage == PAGE_BOTS) return "Bots and co-op";
	if (gTab == TAB_WORLD && gPage == PAGE_ENDINGS) return "Ending selector";
	if (gTab == TAB_WORLD && gPage >= PAGE_ROUTE) return "Ending 0" + std::to_string(gPage - PAGE_ROUTE + 1);
	if (gTab == TAB_WORLD)
		return gPage == PAGE_CHAPTERS ? "Chapters" : "Map browser";
	if (gTab == TAB_SETUP)
		return gPage == PAGE_CONTENT ? "Custom content" : gPage == PAGE_SOUNDS ? "Sounds heard last" : gPage == PAGE_OUTFITS ? "Your outfits" : gPage == PAGE_PRESENCE ? "Discord profile" : gPage == PAGE_PRESETS ? "Presets" : "Preset " + std::to_string(gPage - PAGE_PRESET + 1);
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

// Pages of the world and the presets

static void AddMap(const std::string &label, const std::string &value, const std::string &map, const std::string &help, const std::string &picture)
{
	gRows.push_back({ label, value, help, [map] { Close(); Ui::Run("smn_map " + map); } });
	gRows.back().preview = picture;
}

static void AddChapters()
{
	const char *campaign = "";
	for (auto &&chapter : World::Chapters())
	{
		const std::string title = std::string(chapter.campaign) + " " + chapter.name;
		if (!IsFound(title) && !IsFound(chapter.map))
			continue;

		if (strcmp(campaign, chapter.campaign))
		{
			campaign = chapter.campaign;
			AddSection(campaign, "The chapters of this campaign.");
		}
		AddMap(chapter.name, chapter.map, chapter.map, "Starts here as a new game. Simon has nothing with him, save first.", World::PictureOf(chapter.map));
	}
}

static void AddMaps()
{
	for (auto &&map : World::Maps())
	{
		if (IsFound(map.name) || IsFound(map.title))
			AddMap(map.name, map.title, map.name, "Starts this map as a new game. Type to search. Maps without a picture get one when you play them.", map.picture);
	}
}

static void AddPresets()
{
	for (int i = 0; i < Presets::Count; i++)
	{
		const auto &preset = Presets::Get(i);
		AddPage(preset.name.c_str(), PAGE_PRESET + i, preset.is_used ? std::to_string(preset.changes) + " changed  >" : "Empty  >",
			preset.is_used ? "Load it, save over it, give it a name or delete it." : "Nothing has been saved here yet.");
	}
}

static void AddPreset(int i)
{
	const auto &preset = Presets::Get(i);

	static std::string s_name;
	const bool is_typing = gTyping == &s_name;

	if (preset.is_used)
		gRows.push_back({ "Load", "", "Everything in the menu becomes as it was saved here.", [=] { Presets::Load(i); } });
	gRows.push_back({ preset.is_used ? "Save over it" : "Save", "", "Keeps every cheat and option as it is now. Keys and the look of the menu are not a part of it.", [=] { Presets::Save(i); } });
	gRows.push_back({ "Name", is_typing ? s_name + "_" : preset.name, is_typing ? "Type a name. Enter keeps it, Esc does not." : "Enter lets you type another name.", [=]
		{
			s_name.clear();
			gTyping = &s_name;
			gTyped = [=] { Presets::Rename(i, s_name); };
		} });
	if (preset.is_used)
		gRows.push_back({ "Delete", "", "Empties this preset. What is switched on now stays on.", [=] { Presets::Delete(i); LeavePage(); } });
}

static void AddHealth(const edict_t *me)
{
	const int hp = me ? int(me->v.health) : 0;
	auto set = [hp](int dir) { Ui::Run("smn_health " + std::to_string(std::clamp(hp + dir, 1, 100))); };
	gRows.push_back({ "Health editor", std::to_string(hp), "Set current HP from 1 to 100. Use arrows for exact values.", [=] { set(1); }, set });
	auto &health = gRows.back();
	health.slider = "smn_health";
	health.low = health.step = 1;
	health.high = 100;
}

static void AddPositions()
{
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
}

static void AddPlayer()
{
	auto me = U::Ent::Get(1);
	const int flags = me ? me->v.flags : 0;

	AddPage("Inventory", PAGE_INVENTORY, ">", "More pages, larger stacks, and taking items away.");

	AddSection("Health and protection", "What can hurt you, and what you have left.");
	AddSwitch("God mode", flags & FL_GODMODE, [] { Ui::Run("god"); }, "Nothing can hurt or kill you, not even grabs and the Sawer.");
	AddSwitch("No target", flags & FL_NOTARGET, [] { Ui::Run("notarget"); }, "Monsters do not notice you.");
	AddToggle("Infinite health", "smn_infinite_health", "Your health never goes down.");
	AddHealth(me);
	AddToggle("Infinite stamina", "smn_infinite_stamina", "Run and dodge without getting tired.");
	AddNumber("Stamina recovery", "smn_stamina_recovery", 10, 50, 400, "How fast stamina comes back, also after you used all of it. 100 is the original.", true);
	AddToggle("No fall damage", "smn_no_fall_damage", "Prevent landing damage without turning on god mode.");

	AddSection("Movement", "How fast, how high, and through walls.");
	AddSwitch("Noclip", me && me->v.movetype == MOVETYPE_NOCLIP, [] { Ui::Run("noclip"); }, "Fly through walls.");
	AddNumber("Movement speed", "smn_move_speed", 5, 25, 300, "Walking speed in percent. 100 is normal.", true);
	AddNumber("Sprint speed", "smn_sprint_speed", 5, 25, 300, "Running speed in percent. Half-Life movement disables sprinting.", true);
	AddNumber("Jump height", "smn_jump_height", 5, 25, 400, "Jump height in percent. 100 keeps the map setting.", true);
	AddToggle("Bunny hop", "smn_bhop", "Hold jump to keep hopping.");
	AddToggle("No slowdown", "smn_no_slowdown", "Keep your usual walking speed while injured.");

	AddSection("Teleport", "Gets you somewhere else on this map.");
	AddAction("Teleport to crosshair", "smn_teleport", ">", "Move beside the surface in your sights. You can fall from walls.");
	AddAction("Unstuck", "smn_unstuck", ">", "Move to the closest clear patch of ground nearby.");
	AddPositions();

	AddSection("Simon", "His size, his light and his breath.");
	AddNumber("Player scale", "smn_player_scale", 5, 50, 200, "Model size and eye height in percent. Collision size stays the same.", true);
	AddToggle("Infinite flashlight", "smn_infinite_flashlight", "Keep the handheld flashlight charged.");
	AddToggle("No breathing", "smn_no_breathing", "Mute your heavy breathing and exhaustion sounds.");
}

static void AddWeapons()
{
	gRows.push_back({ "Give weapon", ">", "Browse weapons in Spawn.", [] { SetTab(TAB_SPAWN); OpenPage(U::Catalog::KIND_WEAPON); } });
	gRows.push_back({ "Give ammunition", ">", "Browse ammunition in Spawn.", [] { SetTab(TAB_SPAWN); OpenPage(U::Catalog::KIND_AMMO); } });

	AddSection("Ammunition and firing", "How long and how fast a gun fires.");
	AddToggle("Infinite ammo", "smn_infinite_ammo", "Weapons never run dry.");
	AddToggle("No reload", "smn_no_reload", "Keeps rounds in the current magazine. Load an empty gun once first.");
	AddToggle("Full auto", "smn_full_auto", "Hold fire to repeat shots. Dual wield supports both attack buttons.");
	AddNumber("Fire rate", "smn_fire_rate", 1, 1, 10, "Shortens the delay between shots. 1 is normal speed.");

	AddSection("Aim and recoil", "Where the shots go.");
	AddToggle("No recoil", "smn_no_recoil", "Stops gunfire from kicking your aim off target.");
	AddToggle("No spread", "smn_no_spread", "Shots follow your aim, including shotgun pellets.");
	AddToggle("No view shake", "smn_noviewpunch", "Stops the camera from shaking.");

	AddSection("Damage", "What a hit does.");
	AddToggle("One-hit kills", "smn_one_hit_kills", "Overrides the multiplier on direct hits against monsters in single player.");
	AddNumber("Damage multiplier", "smn_damage_multiplier", 1, 0, 100, "Direct hits against monsters in single player. 1 is normal damage.");
	AddToggle("Infinite penetration", "smn_infinite_penetration", "Hit monsters through walls and other targets along the whole shot.");

	AddSection("Melee", "Swings, and the blood on the blade.");
	AddNumber("Faster melee", "smn_melee_speed", 1, 1, 5, "Swing speed for either hand, including dual wield. 1 is normal.");
	AddNumber("Melee reach", "smn_melee_reach", 1, 1, 10, "Swing distance multiplier. Walls still block melee hits.");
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

	AddSection("In the hands", "How a weapon is held and drawn.");
	AddToggle("Always first draw", "smn_always_first_deploy", "Replay the first draw animation when equipping a weapon.");
	AddToggle("Hide weapon", "smn_hide_weapon", "The hands and what is in them are not drawn. You can still fire.");
	AddNumber("Weapon FOV", "smn_weapon_fov", 5, 40, 140, "Field of view of the weapon alone, in degrees. 90 is normal.");
	AddNumber("Weapon position X", "smn_weapon_x", 1, -20, 20, "Moves the weapon to the left or to the right. 0 is normal.");
	AddNumber("Weapon position Y", "smn_weapon_y", 1, -20, 20, "Moves the weapon closer or further away. 0 is normal.");
	AddNumber("Weapon position Z", "smn_weapon_z", 1, -20, 20, "Moves the weapon down or up. 0 is normal.");
}

static void AddEntity()
{
	AddPage("NPC and enemy control", PAGE_NPC, ">", "Freeze, change sides, possess, respawn and more. Single player only.");
	auto selected = EntEdit::GetSelected();
	auto target = EntEdit::GetTarget();

	AddSection("Selection", "Pick something, then grab, freeze or inspect it.");
	AddAction(selected ? "Change selection" : "Select", "ent_select",
		selected ? U::Ent::Str(selected->v.classname) : "None", "Selects what you are looking at.");
	AddToggle("Inspector", "smn_inspect", "Shows details about the entity.");
	AddAction(EntEdit::IsGrabbing() ? "Release" : "Grab and carry", "ent_grab", "", "Carries it in front of you until you release it.");
	AddAction("Bring to crosshair", "ent_here", "", "Puts the selected entity where you are looking.");
	AddSwitch("Freeze", target && EntEdit::IsFrozen(target), [] { Ui::Run("ent_freeze"); }, "Stops it from moving and thinking.");
	AddAction("Unfreeze all", "ent_unfreeze_all", "", "Use this before saving your game.");

	AddAction("Make an entity of your own from it", "smn_entities new", "", "Writes a text file into madsimon/entities. Change it there: model, health, speed, sounds and more.");

	AddSection("Move", "Moves the selected entity step by step.");
	AddStep("Move step", gMoveStep, { 1, 8, 32, 128 }, "How far each press moves it.");
	AddAxis("Move X", "ent_move", 0, gMoveStep, "Moves it along the X axis.");
	AddAxis("Move Y", "ent_move", 1, gMoveStep, "Moves it along the Y axis.");
	AddAxis("Move Z", "ent_move", 2, gMoveStep, "Moves it up or down.");

	AddSection("Turn", "Turns the selected entity step by step.");
	AddStep("Turn step", gTurnStep, { 1, 15, 45, 90 }, "How far each press turns it, in degrees.");
	AddAxis("Turn", "ent_rotate", 1, gTurnStep, "Turns it left or right. Freeze monsters first.");
	AddAxis("Tilt", "ent_rotate", 0, gTurnStep, "Tilts it forward or back.");
	AddAxis("Roll", "ent_rotate", 2, gTurnStep, "Rolls it sideways.");
}

// The index is the game's unlock bit, independent of the menu order.
struct Reward { unsigned bit; const char *name, *help; };
static constexpr const char *InSecretRoom = "Outfit. Put it on in the secret room.";
static constexpr Reward rewards[] = {
	{ 0, "Ending 1", "Let Carcass live and keep the P345." },
	{ 1, "Ending 2", "Let Carcass live and give the doctor the P345." },
	{ 2, "Ending 3", "Defeat Carcass and keep the P345." },
	{ 3, "Ending 4", "Defeat Carcass and give the doctor the P345." },
	{ 4, "Ending 5", "Deliver the secret package." },
	{ 5, "Nightmare difficulty", "The hardest difficulty, for a new game." },
	{ 22, "Developer commentary", "Switch it on in the difficulty menu." },
	{ 31, "Doctor's Story", "Click the doctor on the Unlockables screen to play." },
	{ 24, "Night vision mask", "Press the flashlight key to see in the dark." },
	{ 23, "Hidden package", "Deliver it for Ending 5." },
	{ 6, "FAMAS", "Assault rifle with infinite ammo." },
	{ 19, "AoMDC axe", "Melee weapon from Afraid of Monsters." },
	{ 20, "Camera of death", "A camera used as a weapon." },
	{ 21, "Simon's book", "The book of Simon, used as a weapon." },
	{ 7, "David Leatherhoff", InSecretRoom }, { 8, "ModDB", InSecretRoom }, { 9, "Hello Kitty", InSecretRoom },
	{ 10, "Afraid of Monsters", InSecretRoom }, { 11, "Camouflage", InSecretRoom },
	{ 12, "Half-Life Creations", InSecretRoom }, { 13, "Black Metal", InSecretRoom },
	{ 14, "Team Psykskallar", InSecretRoom }, { 15, "Awesome", InSecretRoom },
	{ 16, "Sick Simon", InSecretRoom }, { 17, "AoM Twitcher", InSecretRoom }
};

static bool progress;
static int pressed;
bool Menu::UnlockScreen()
{
	if (!P::cstate || *P::cstate != ca_active || !P::gameui || P::gameui->IsGameUIActive() || Menu::IsOpen())
		return false;
	// The 3D menu opens the page over its own map, other ways to it over the map "c_unlockables".
	if (MainMenu::Unlockables()) return true;
	progress = false;
	pressed = 0;
	return false;
}

// Main Menu and Information stand side by side in the middle, Back alone.
enum { BUTTON_NONE, BUTTON_MENU, BUTTON_TOGGLE, BUTTON_GAME };

static int ButtonAt(int x, int y)
{
	if (y < 503 || y >= 557) return BUTTON_NONE;
	if (progress) return x >= 304 && x < 496 ? BUTTON_TOGGLE : BUTTON_NONE;
	if (x >= 201 && x < 393) return BUTTON_MENU;
	if (x >= 407 && x < 599) return BUTTON_TOGGLE;
	return x >= 393 && x < 407 ? BUTTON_GAME : BUTTON_NONE; // The game's own button is still under the gap
}

bool Menu::UnlockInput(UINT msg, WPARAM key, LPARAM pos)
{
	if (msg != WM_LBUTTONDOWN && msg != WM_LBUTTONUP && msg != WM_KEYDOWN) return false;
	const bool is_escape = msg == WM_KEYDOWN && key == VK_ESCAPE;
	if (!UnlockScreen())
		return is_escape && P::gameui && !P::gameui->IsGameUIActive() && !Menu::IsOpen() && MainMenu::CloseBook();
	if (is_escape)
	{
		if (progress) progress = false;
		else { Ui::PlaySound("ui/3d_click.wav"); MainMenu::CloseUnlockables(); }
		return true;
	}
	if (msg == WM_KEYDOWN) return false;
	const int x = short(LOWORD(pos)) - int(U::Gfx::Width()*U::Gfx::Scale())/2 + 400;
	const int y = short(HIWORD(pos)) - int(720*U::Gfx::Scale())/2 + 300;
	const int button = ButtonAt(x,y);
	if (msg == WM_LBUTTONUP && pressed)
	{
		if (button == pressed && button != BUTTON_GAME)
		{
			Ui::PlaySound("ui/3d_click.wav");
			if (button == BUTTON_TOGGLE) progress = !progress;
			else MainMenu::CloseUnlockables();
		}
		pressed = 0;
		return true;
	}
	if (msg == WM_LBUTTONDOWN && button) { pressed = button; return true; }
	return progress && x >= 84 && x <= 716 && y >= 138 && y <= 475;
}

void Menu::DrawUnlocks()
{
	using namespace U::Gfx;
	if (!UnlockScreen()) { progress = false; pressed = 0; return; }
	const float unit = 1 / Scale(), left = Width()/2 - 400*unit, top = Height/2 - 300*unit;
	auto box = [&](int x,int y,int w,int h,Color c) {
		Rect(left+x*unit,top+y*unit,w*unit,h*unit,c,1);
	};
	auto text = [&](int x,int y,const std::string &s,int px,Color c,bool center=false) {
		int font = max(7,int(px*unit+.5f));
		const float tx = left+x*unit-(center ? TextWidth(s.c_str(),font)*.5f : 0);
		Text(tx,top+y*unit,s.c_str(),font,c);
	};
	const Color black(4,3,3), steel(129,119,111), red(171,30,22);
	int mx,my;
	G::Engine.GetMousePosition(&mx,&my);
	const int hot = ButtonAt(mx-int(left/unit+.5f),my-int(top/unit+.5f));
	// Made from the Main Menu button, which is a part of the game's background picture.
	const std::string art = progress ? "madsimon/menu/back.tga" : "madsimon/menu/buttons.tga";
	const int from = progress ? 304 : 201;
	auto plain = [&](int x,const char *label) {
		box(x,503,192,54,steel);
		box(x+5,508,182,44,black);
		text(x+96,517,label,22,red,true);
	};
	if (PictureWidth(art,54*unit) > 0)
		Picture(art,left+from*unit,top+503*unit,54*unit);
	else if (progress)
		plain(304,"BACK");
	else
	{
		box(393,503,14,54,black);
		plain(201,"MAIN MENU");
		plain(407,"INFORMATION");
	}
	if (hot == BUTTON_MENU || hot == BUTTON_TOGGLE)
		Outline(left+(progress ? 304 : hot == BUTTON_MENU ? 201 : 407)*unit,top+503*unit,192*unit,54*unit,red,1);
	if (!progress) return;
	const unsigned flags = World::Unlocks();
	auto earned = [&](int i){ return (flags & (1u << rewards[i].bit)) != 0; };
	int total = 0;
	for (int i=0;i<int(std::size(rewards));++i) total += earned(i);
	box(84,138,632,272,steel);
	box(85,139,630,270,black);
	text(400,151,"COLLECTION    /    " + std::to_string(total) + " OF 25    /    " + std::to_string(total*4) + "%",21,White,true);
	box(113,180,574,4,Color(58,52,50));
	box(113,180,574*total/int(std::size(rewards)),4,red);

	struct Group { const char *name; int first, last, x, y; };
	static constexpr Group groups[] = {
		{"Endings",0,5,113,194}, {"Modes and extras",5,8,113,318},
		{"Equipment",8,14,310,194}, {"Outfits",14,25,500,194}
	};
	const int px = int(mx-left/unit), py = int(my-top/unit);
	std::string hint = "Red: unlocked.  Grey: still locked.  Point at a name to see what it is.";
	for (auto &&group : groups)
	{
		int done = 0;
		for (int i=group.first;i<group.last;++i)
		{
			const int y = group.y+23+17*(i-group.first);
			const bool hover = px >= group.x && px < group.x+185 && py >= y && py < y+17;
			done += earned(i);
			box(group.x,y+5,7,7,earned(i) ? red : Color(58,52,50));
			text(group.x+15,y,rewards[i].name,14,hover ? White : earned(i) ? Color(205,198,192) : Color(105,99,95));
			if (hover) hint = std::string(rewards[i].name) + (earned(i) ? " (unlocked): " : " (locked): ") + rewards[i].help;
		}
		text(group.x,group.y,std::string(group.name)+"   "+std::to_string(done)+" / "+std::to_string(group.last-group.first),16,White);
	}
	box(125,427,551,49,steel);
	box(126,428,549,47,black);
	text(400,442,hint,15,White,true);
}

static constexpr const char *routes[] = {
	"Leave Carcass alive. Keep the P345. Do not deliver the package.",
	"Leave Carcass alive. Give the doctor the P345. Do not deliver the package.",
	"Defeat Carcass. Keep the P345. Do not deliver the package.",
	"Defeat Carcass. Give the doctor the P345. Do not deliver the package.",
	"Deliver the secret package. This overrides the roof and doctor choices."
};

static void AddStory()
{
	const unsigned bits = World::Unlocks();
	const int n = gPage - PAGE_ROUTE + 1;
	if (n > 0)
	{
		const auto id = std::to_string(n);
		AddAction("Apply ending " + id, "smn_ending " + id, "Set route", "Changes the current run's choices. Save first. Later story events can change them.");
		AddMap("Start ending map", "c_ending" + id, "c_ending" + id, "Leaves this run and starts the ending map. Save first.", "");
		return;
	}

	const int route = World::Route();
	for (int i = 0; i < 5; ++i)
	{
		const auto label = "Ending 0" + std::to_string(i + 1);
		AddPage(label.c_str(), PAGE_ROUTE + i, route == i + 1 ? "Current  >" : bits & (1u << i) ? "Earned  >" : "Locked  >", routes[i]);
	}
}

void Menu::DrawStory(float x, float y, Color accent)
{
	if (gGlobal || gTab != TAB_WORLD || gPage < PAGE_ENDINGS || gPage > PAGE_ROUTE + 4)
		return;
	using namespace U::Gfx;
	const unsigned bits = World::Unlocks();
	const float width = min(315.f, Width() - x - 12);
	if (width < 235) return;
	if (IsGlass())
		RoundRect(x, y, width, 268, 12.0f, Color(0, 0, 0), 0.28f);
	else
	{
		Panel(x, y, width, 268);
		Rect(x, y, width, 2, accent, 0.9f);
	}
	auto line = [&](float top, const std::string &left, const std::string &right, bool on) {
		Text(x + 18, y + top, left.c_str(), 13, White);
		Text(x + width - 18 - TextWidth(right.c_str(), 13), y + top, right.c_str(), 13, on ? accent : Dim);
	};
	const int route = World::Route(), flags = World::Choices();
	const int target = gPage >= PAGE_ROUTE ? gPage - PAGE_ROUTE + 1 : gRow < 5 ? gRow + 1 : route;
	Text(x + 18, y + 16, "STORY   /   CURRENT FLAGS", 11, accent);
	Text(x + 18, y + 35, route ? ("Ending 0" + std::to_string(route)).c_str() : "Outside campaign", 22, White);
	if (!route || !target) return;
	line(80, "Carcass defeated", flags & 1 ? "Yes" : "No", flags & 1);
	line(109, "P345 given", flags & 2 ? "Yes" : "No", flags & 2);
	line(138, "Package delivered", flags & 4 ? "Yes" : "No", flags & 4);
	Rect(x + 18, y + 171, width - 36, 1, White, 0.15f);
	int count = target == 5 ? 1 : 3;
	int matches = target == 5 ? !!(flags & 4) : !(flags & 4) + (!!(flags & 1) == (target >= 3)) + (!!(flags & 2) == (target % 2 == 0));
	line(186, "Ending 0" + std::to_string(target), std::to_string(matches) + " / " + std::to_string(count) + " match", matches == count);
	Rect(x + 18, y + 211, width - 36, 4, White, 0.15f);
	Rect(x + 18, y + 211, (width - 36)*matches/count, 4, accent, 1);
	Text(x + 18, y + 230, "Choices can still change.", 12, Dim);
}

// Partners

static void AddBots()
{
	const bool is_coop = Bots::IsCoop();
	const auto bots = Bots::List();
	const std::string count = std::to_string(bots.size()) + (bots.size() == 1 ? " bot" : " bots");

	AddSection("Partners", "They follow you, fight, talk and help. F2 gives an order a key.");
	if (is_coop)
	{
		AddAction("Add a bot", "smn_bot add", count, "Comes into this co-op game. Four players are the most that the game allows.");
		AddAction("Remove a bot", "smn_bot remove", count, "The last one leaves the game.");
	}
	else
	{
		AddChoice("Partners in the story", "smn_bots_story", { { 0, "None" }, { 1, "1" }, { 2, "2" }, { 3, "3" } },
			"They come along in any campaign, through every door. They are never in your saved games.");
	}
	for (auto &&bot : bots)
	{
		const int id = bot.id, skill = bot.skill;
		auto set = [=](int dir) { Ui::Run("smn_bot skill " + std::to_string(id) + " " + std::to_string((skill + 1 + dir + 6) % 6 - 1)); };
		gRows.push_back({ bot.name, std::string("<  ") + Bots::SkillName(skill) + "  >", bot.state + ". " + std::to_string(bot.kills) + (bot.kills == 1 ? " kill" : " kills") + ". Left and right give this one a skill of its own.",
			[set] { set(1); }, set });
	}
	AddAction("Follow or wait", "smn_bots_order toggle", "", "They stay where they are, or come along again.");
	AddAction("Go there", "smn_bots_order go", "", "They walk to the place that you look at, and wait there.");
	AddAction("Attack this", "smn_bots_order attack", "", "Everybody on the enemy that you look at, also if they hold their fire.");
	AddAction("Bring me that", "smn_bots_order fetch", "", "One of them gets the puzzle item that you look at. In the story also ammunition and morphine.");
	AddAction("Come here", "smn_bots_order come", "", "They stand next to you at once.");
	AddAction("New names", "smn_bot names", "", "Picks others. You can write your own into madsimon/bot_names.txt.");

	AddSection("Co-op with bots", "Starts a co-op game with bots in the free places.");
	static size_t s_map;
	const auto maps = Bots::CoopMaps();
	if (!maps.empty())
	{
		s_map = min(s_map, maps.size() - 1);
		const auto &map = maps[s_map];
		const auto amount = static_cast<int>(maps.size());
		auto set = [amount](int dir) { s_map = (s_map + dir + amount) % amount; };
		gRows.push_back({ "Start co-op", "Enter", "Leaves this game. The bots join on their own, and say that they are ready in the lobby.",
			[name = map.name] { Close(); Ui::Run("smn_coop_start " + name); } });
		gRows.push_back({ "Co-op map", "<  " + (map.title.empty() ? map.name : map.title) + "  >", map.name, [set] { set(1); }, set });
		gRows.back().preview = map.picture;
		AddChoice("Bots at the start", "smn_bots_count", { { 0, "None" }, { 1, "1" }, { 2, "2" }, { 3, "3" } }, "The game has four places. Leave one free for every friend who wants to join.");
	}

	AddSection("How they are", "From helpless to frightening.");
	AddChoice("Skill", "smn_bots_skill", { { 0, "Noob" }, { 1, "Rookie" }, { 2, "Regular" }, { 3, "Veteran" }, { 4, "Aimbot" }, { 5, "Mixed" } },
		"Counts for all, also for those with a skill of their own. Noobs miss, freeze and panic. An aimbot sees everything and never misses. Mixed gives everybody another one.");
	AddChoice("Behavior", "smn_bots_style", { { 0, "Mixed" }, { 1, "Balanced" }, { 2, "Careful" }, { 3, "Bold" } }, "Careful ones stay close and keep away from enemies. Bold ones look for them.");
	AddNumber("Distance to you", "smn_bots_distance", 20, 60, 600, "How far behind they stay.");
	AddChoice("Weapons", "smn_bots_weapons", { { 0, "Pistols" }, { 1, "Random" }, { 2, "Big guns" }, { 3, "Melee only" } }, "For the next bot that comes. The row below changes it now.");
	AddAction("Change weapons now", "smn_bot weapons", "", "Everybody gets something else of this kind.");
	AddToggle("Two weapons at once", "smn_bots_dual", "Good ones take a second pistol or another small gun.");
	AddToggle("Two weapons for you in co-op", "smn_coop_dual", "The game does not allow it there. For the one who hosts the game.");
	AddChoice("Damage", "smn_bots_damage", { { 0, "None" }, { 0.5f, "x0.5" }, { 1, "x1" }, { 2, "x2" }, { 5, "x5" } }, "Of partners in the story. In co-op they have the weapons of the game.");
	AddToggle("Hold fire", "smn_bots_hold_fire", "They only shoot at what you order them to attack.");
	AddChoice("Enemies go for them", "smn_bots_hunted", { { 0, "Never" }, { 1, "All" }, { 2, "Not the annoying ones" } },
		"The annoying ones are saw runners, saw crazies, tallers, strangers and the drowned. They only go for you then.");
	AddToggle("Sawrunner goes for them", "smn_bots_hunted_sawrunner", "Off: it only goes for you, and its saw does nothing to the bots.");
	AddToggle("Saw crazy goes for them", "smn_bots_hunted_sawcrazy", "Off: it only goes for you, and its saw does nothing to the bots.");
	AddToggle("Partners never fall", "smn_bots_immortal", "Nothing hurts them in the story.");

	AddSection("Friendly fire", "Who can hurt whom.");
	AddToggle("You can hurt them", "smn_bots_hurt_by_you", "Your shots hit the bots. Off, they do no harm.");
	AddToggle("They can hurt you", "smn_bots_hurt_you", "Stray shots of the bots hit you. Good ones look out for you, noobs do not.");

	AddSection("Helping", "What they do between the fights.");
	AddToggle("Hand things out", "smn_bots_share", "Ammunition and weapons, to you and each other, as soon as somebody needs them.");
	AddToggle("Supplies of their own", "smn_bots_supplies", "In co-op. A magazine when they run low, and another syringe a while after the last one.");
	AddToggle("Revive players", "smn_bots_revive", "In co-op they run to whoever lies on the ground.");
	AddToggle("Morphine for Simon", "smn_bots_medic", "In the story one of them helps when you are badly hurt, every 90 seconds.");
	AddChoice("Pick things up", "smn_bots_loot", { { 0, "Never" }, { 1, "What you leave" }, { 2, "Everything" } }, "In co-op. They only take weapons, ammunition and morphine.");
	AddChoice("Bring you things", "smn_bots_fetch", { { 0, "Only if told" }, { 1, "What you leave" }, { 2, "Everything" } }, "Puzzle items, and in the story also ammunition and morphine.");
	AddToggle("Lights in the dark", "smn_bots_light", "They switch a flashlight on where they see nothing. Noobs do not think of it.");
	AddToggle("Chaos hits them, too", "smn_bots_chaos", "In chaos mode they are pushed, hurt, healed and confused like you.");
	AddChoice("Come to you when lost", "smn_bots_catch_up", { { 0, "Only far away" }, { 1, "Normal" }, { 2, "At once" } }, "If they are stuck, or you went through a door that they can not use.");

	AddSection("Talking", "What you read and hear of them.");
	AddChoice("They talk", "smn_bots_talk", { { 0, "Never" }, { 1, "Sometimes" }, { 2, "A lot" } }, "With the voices of the officers.");
	AddToggle("Names over their heads", "smn_bots_names", "With their health.");
	AddToggle("Bots in the main menu", "smn_menu_bots", "The entry Co-op with Bots.");
}

static void AddWorld()
{
	AddPage("Bots and co-op", PAGE_BOTS, ">", "Partners who follow and help you in the story, and co-op games that are never empty.");
	AddPage("Ending selector", PAGE_ENDINGS, ">", "Compare live campaign choices with the five endings. Contains spoilers.");
	AddPage("Chapters", PAGE_CHAPTERS, ">", "Starts at any chapter of the story or of another campaign.");
	AddPage("Map browser", PAGE_MAPS, ">", "Every map that is installed, with a picture.");

	AddSection("Placement randomizer", "Shuffle existing pickups or enemies without adding extra entities.");
	AddToggle("Random item placements", "smn_random_items", "Shuffle compatible supplies when entering fresh maps. Keeps quest items in place.");
	AddToggle("Random enemy placements", "smn_random_enemies", "Shuffle idle enemies of matching size on new maps. Excludes bosses.");
	AddAction("Shuffle items now", "smn_reshuffle items", std::to_string(World::Moved(false)) + " moved", "Swap eligible pickups on this map. Save first.");
	AddAction("Shuffle enemies now", "smn_reshuffle enemies", std::to_string(World::Moved(true)) + " moved", "Swap idle enemies on this map. Save first.");
	AddSection("Time and gravity", "Slow motion, frozen time, and how heavy everything is.");
	AddNumber("Game speed", "smn_timescale", 5, 10, 300, "Slow motion below 100, fast-forward above.", true);
	AddToggle("Freeze time", "smn_freeze_time", "Everything stops except for you. Single player only.");
	AddNumber("Gravity", "smn_gravity", 5, 0, 300, "In percent of what the game uses. 0 lets you float.", true);

	AddSection("Light", "How bright the map is.");
	AddToggle("Fullbright", "smn_fullbright", "Every corner of the map is bright, there are no shadows.");

	AddSection("Lights of your own", "Puts lamps into the map. They stay until you close the game.");
	AddAction("Place a light", "smn_light_add", std::to_string(World::LightCount()) + " placed", "Where you are looking, with the settings below.");
	AddAction("Change nearest light", "smn_light_change", "", "The light closest to where you are looking gets the settings below.");
	AddAction("Remove nearest light", "smn_light_remove", "", "The one closest to where you are looking.");
	AddAction("Remove all lights", "smn_light_clear", "", "Only the ones that you have placed on this map.");
	AddToggle("Carry a light", "smn_light_carry", "A light with the settings below goes with you.");
	AddNumber("Light size", "smn_light_radius", 20, 40, 1000, "How far it reaches.");
	AddNumber("Light brightness", "smn_light_brightness", 5, 5, 200, "In percent.", true);
	AddNumber("Light flicker", "smn_light_flicker", 5, 0, 100, "Like a bad bulb. 0 is a steady light.", true);
	AddColor("Light", "smn_light", "The color of the next light you place.");

	AddSection("Fog", "The fog of the map, none, or your own.");
	AddChoice("Fog", "smn_fog", { { 0, "Of the map" }, { 1, "None" }, { 2, "Custom" } }, "Custom uses the settings below.");
	AddNumber("Fog distance", "smn_fog_distance", 50, 100, 5000, "Where it hides everything. Set the fog to Custom.");
	AddNumber("Fog density", "smn_fog_density", 5, 0, 100, "At 100 it starts right in front of you.", true);
	AddColor("Fog", "smn_fog", "The color of your own fog.");

	AddSection("Weather", "Rain and snow, also inside.");
	AddChoice("Weather", "smn_weather", { { 0, "Of the map" }, { 1, "Rain" }, { 2, "Snow" }, { 3, "Blood rain" }, { 4, "Embers" }, { 5, "Ash" } }, "Comes in addition to the weather of the map.");
	AddNumber("Weather intensity", "smn_weather_strength", 5, 5, 150, "How much of it falls.", true);

	AddSection("Doors and ways", "Gets you past whatever is in the way.");
	AddAction("Open door in sight", "smn_open_door", "", "Unlocks and opens the door you are looking at.");
	AddAction("Unlock all doors", "smn_unlock_doors", "", "Every door on this map. A saved game keeps them unlocked.");
	AddToggle("No invisible walls", "smn_no_invisible_walls", "Walk through walls that can not be seen. Off the map you may fall.");
	AddToggle("No map transitions", "smn_no_transitions", "Nothing takes you to another map.");
	AddToggle("Skip cutscenes", "smn_skip_cutscenes", "Leaves them as soon as they start. The few that can't be skipped play on.");
	AddAction("Skip this cutscene", "smn_skip_scene", "", "Ends the one that is running. F2 gives it a key.");
}

static void AddCamera()
{
	AddSection("View", "Where the camera is.");
	AddNumber("Camera FOV", "smn_fov", 5, 60, 140, "Field of view in degrees. 90 is normal.");
	AddToggle("Third person", "smn_thirdperson", "Look at Simon from behind.");
	AddNumber("Camera distance", "smn_thirdperson_distance", 5, 20, 300, "How far behind Simon the camera is, in third person.");
	AddNumber("Camera to the side", "smn_thirdperson_side", 2, -60, 60, "Looks over one of his shoulders, in third person.");
	AddNumber("Camera height", "smn_thirdperson_height", 2, -40, 60, "Above or below his eyes, in third person.");
	AddToggle("Free camera", "smn_freecam", "Fly around while Simon stands still.");
	AddToggle("Photo mode", "smn_photo", "A free camera in frozen time, without any text. Fire takes a photo.");
	AddNumber("Free camera speed", "smn_freecam_speed", 25, 25, 1500, "Hold sprint to go three times as fast.");

	AddSection("Picture", "What the game puts over the picture.");
	AddToggle("Hide HUD", "smn_hide_hud", "No ammunition, no hints, no crosshair of the game.");
	AddToggle("No film grain", "smn_no_film_grain", "Removes the noise over the picture.");
	AddToggle("No screen distortion", "smn_no_distortion", "Removes blur and washed out colors.");
	AddToggle("No head bobbing", "smn_no_head_bob", "The camera stays level while you walk.");
	AddToggle("No damage overlay", "smn_no_damage_overlay", "No red and blurry picture when something hits you.");

	AddSection("Crosshair", "Draw your own one.");
	AddChoice("Crosshair", "smn_crosshair", { { 0, "Of the game" }, { 1, "Dot" }, { 2, "Cross" }, { 3, "Cross and dot" }, { 4, "T shape" }, { 5, "Circle" } }, "Replaces the one of the game.");
	AddNumber("Crosshair size", "smn_crosshair_size", 1, 1, 40, "The length of the lines, or how large the circle is.");
	AddNumber("Crosshair gap", "smn_crosshair_gap", 1, 0, 30, "The space in the middle.");
	AddNumber("Crosshair thickness", "smn_crosshair_width", 1, 1, 10, "How thick the lines and the dot are.");
	AddNumber("Crosshair opacity", "smn_crosshair_opacity", 5, 5, 100, "Lower is easier to see through.", true);
	AddToggle("Crosshair outline", "smn_crosshair_edge", "A dark edge, so it can be seen on bright walls.");
	AddColor("Crosshair", "smn_crosshair", "The color of the crosshair.");

	AddSection("Highlights", "Outlines around what matters.");
	AddToggle("Enemy outlines", "smn_outline_enemies", "Red. Everyone who can still hurt you.");
	AddToggle("Item highlights", "smn_outline_items", "Blue. Weapons, ammunition and other things to pick up.");
	AddToggle("Key and objective highlights", "smn_outline_keys", "Yellow. Keys, puzzles, notes, tape recorders and doors that need a key.");
	AddToggle("Highlight names", "smn_outline_names", "Writes the name and the distance on them.");
	AddToggle("Highlights through walls", "smn_outline_xray", "Shows them behind walls too.");
	AddNumber("Outline width", "smn_outline_width", 1, 1, 8, "How thick the outlines are.");
	AddNumber("Highlight distance", "smn_outline_range", 100, 200, 6000, "How far away something can be.");

	AddSection("Behind the scenes", "What the game normally never shows.");
	AddToggle("Triggers", "smn_show_triggers", "Shows the invisible areas that start events.");
	AddToggle("Hitboxes", "smn_show_hitboxes", "Shows where monsters can be hit.");
	AddToggle("See through walls", "smn_show_xray", "Draws triggers and hitboxes behind walls too.");
	AddNumber("Draw distance", "smn_show_distance", 250.0f, 250.0f, 8000.0f, "How far away triggers and hitboxes are drawn.");
	AddToggle("Entity names", "ent_info", "Shows a name on everything in the map.");
}

// The original, or one of the packs that have something for it
static void AddPack(const char *label, const char *cvar, Skins::Kind_t kind, const char *help)
{
	std::vector<int> packs { Skins::NO_PACK };
	for (int i = 0; i < static_cast<int>(Skins::Packs().size()); i++)
		if (Skins::Packs()[i].count[kind])
			packs.push_back(i);
	if (kind == Skins::KIND_MONSTERS && packs.size() > 2)
		packs.push_back(Skins::ALL_PACKS);

	if (packs.size() == 1)
	{
		gRows.push_back({ label, "No pack yet", "Put a folder with models, sound or mp3 in it into madsimon/skins. See the page Custom content.", [] {} });
		return;
	}

	const bool is_on = G::Engine.pfnGetCvarFloat(const_cast<char *>(cvar)) > 0.0f;
	const int chosen = is_on ? Skins::ChosenPack(kind) : Skins::NO_PACK;
	const int now = static_cast<int>(std::find(packs.begin(), packs.end(), chosen) - packs.begin()) % static_cast<int>(packs.size());

	auto set = [=](int i)
	{
		const bool is_wanted = packs[i] != Skins::NO_PACK;
		if (is_wanted)
			Skins::ChoosePack(kind, packs[i]);
		if (is_wanted != is_on)
			G::Engine.Cvar_SetValue(const_cast<char *>(cvar), is_wanted ? 1.0f : 0.0f);
	};

	const int count = static_cast<int>(packs.size());
	gRows.push_back({ label, "<  " + (chosen == Skins::NO_PACK ? std::string("Original") : Skins::PackName(chosen)) + "  >", help,
		[=] { set((now + 1) % count); }, [=](int dir) { set(std::clamp(now + dir, 0, count - 1)); } });
}

// What the player has added

static void AddContent()
{
	AddAction("Look at all files again", "smn_content reload", OwnSounds::IsBusy() ? "Looking..." : ">", "For files that you have changed or added while the game runs.");
	gRows.push_back({ "Open the folder", ">", "cryoffear/madsimon in the Explorer. In it are skins, sounds, entities and items.", [] { Content::OpenFolder("madsimon"); } });

	const auto problems = Content::Problems();
	if (!problems.empty())
	{
		AddSection("Problems", "What could not be used. The console says the same.");
		for (const auto &text : problems)
		{
			// The file is enough here, the box below has room for all of it.
			auto label = text.substr(0, text.find(": "));
			if (label.size() > 40)
				label = label.substr(0, 38) + "...";
			gRows.push_back({ label, "", text, [] {} });
		}
	}

	AddSection("Skin packs", "Folders in madsimon/skins with models, sound or mp3 in them. Choose what comes from which one on the page before.");
	int number = 0;
	for (const auto &pack : Skins::Packs())
	{
		std::string used;
		for (const auto &[kind, cvar, name] : { std::tuple(Skins::KIND_MONSTERS, "smn_monster_skins", "monsters"), std::tuple(Skins::KIND_MUSIC, "smn_custom_music", "music"), std::tuple(Skins::KIND_WEAPONS, "smn_custom_weapon_sounds", "weapons") })
		{
			const int chosen = Skins::ChosenPack(kind);
			if (G::Engine.pfnGetCvarFloat(const_cast<char *>(cvar)) > 0.0f && pack.count[kind] && (chosen == number || chosen == Skins::ALL_PACKS))
				used += (used.empty() ? "" : ", ") + std::string(name);
		}
		number++;
		AddAction(pack.name, "smn_skins use " + std::to_string(number), used.empty() ? "Use" : "For " + used, pack.help.empty() ? "Uses everything of this pack at once." : pack.help.c_str());
	}
	if (Skins::Packs().empty())
		gRows.push_back({ "No pack yet", "", "Put the folder of a mod into madsimon/skins.", [] { Content::OpenFolder("madsimon/skins"); } });

	AddSection("Sounds", "Files in madsimon/sounds, in any format that Windows can play.");
	AddToggle("Own sounds", "smn_own_sounds", "Your sounds in place of those of the game.");
	AddPage("Sounds heard last", PAGE_SOUNDS, ">", "Mute a sound that you have just heard, or choose one of your files for it.");
	gRows.push_back({ "Files", std::to_string(OwnSounds::Files().size()) + ", for " + std::to_string(OwnSounds::Count()) + " sounds", "Opens madsimon/sounds. A file that is called like a sound of the game takes its place.", [] { Content::OpenFolder("madsimon/sounds"); } });

	AddSection("Outfits", "Pictures and folders in models/costumes/custom.");
	AddPage("Your outfits", PAGE_OUTFITS, ">", "Put one on right here. They are in the wardrobe as well.");
	gRows.push_back({ "Open their folder", ">", "models/costumes/custom. Each picture or folder is an outfit.", [] { Content::OpenFolder("models/costumes/custom"); } });

	AddSection("Entities", "Text files in madsimon/entities. They are at the end of their list in the spawn menu.");
	AddAction("Make one from what you look at", "smn_entities new", ">", "Writes a file with its class and health. Change it, and look at all files again.");
	for (const auto &own : OwnEntities::All())
		AddAction(own->name, "ent_create " + own->id, "Spawn", own->help.c_str());
}

static void AddSounds()
{
	if (OwnSounds::Heard().empty())
		gRows.push_back({ "Nothing yet", "", "Play for a moment, and the sounds of the game are listed here.", [] {} });

	for (const auto &name : OwnSounds::Heard())
	{
		// Original, muted, and then every file
		const bool is_music = name.starts_with("mp3/");
		std::vector<std::string> choices { "Original", "Muted" };
		for (const auto &file : OwnSounds::Files())
			choices.push_back(file);

		const auto now = OwnSounds::Describe(name);
		const auto at = static_cast<int>(std::find(choices.begin(), choices.end(), now) - choices.begin());
		const int count = static_cast<int>(choices.size());
		gRows.push_back({ name, "<  " + now + "  >", is_music ? "Left and right choose what is played, from the next time on." : "Enter plays it. Left and right mute it or choose one of your files, from the next time on.",
			[=] { OwnSounds::Play(name); },
			[=](int dir) { if (const int wanted = at == count ? (dir > 0 ? 1 : 0) : std::clamp(at + dir, 0, count - 1); wanted != at) OwnSounds::Choose(name, choices[wanted]); } });
	}
}

static void AddOutfits()
{
	// It looks at the disk, so not for every frame.
	static std::vector<OwnOutfits::Own_t> s_all;
	static DWORD s_last;
	if (s_all.empty() || GetTickCount() - s_last > 2000)
	{
		s_all = OwnOutfits::Find();
		s_last = GetTickCount();
	}

	const auto worn = Outfits::NowWorn();
	gRows.push_back({ "Normal clothes", worn.empty() ? "Worn" : "", "What Simon has on from the start.", [] { Outfits::WearOwn(""); } });
	for (const auto &own : s_all)
		gRows.push_back({ own.name, !own.problem.empty() ? "Problem" : _stricmp(worn.c_str(), own.file.c_str()) ? "" : "Worn", own.problem.empty() ? own.help : own.problem,
			[file = own.file, is_good = own.problem.empty()] { if (is_good) Outfits::WearOwn(file); } });
}

static void AddPresence()
{
	const auto pieces = [] {
		std::vector<Choice_t> all;
		for (int i = 0; i < Presence::PIECE_COUNT; i++)
			all.push_back({ static_cast<float>(i), Presence::c_pieceNames[i] });
		return all;
	}();

	AddToggle("Show it on Discord", "smn_presence", "Friends see what you do in the game. Discord has to be open on this computer.");
	const int layout = Presence::Layout();
	const auto change = [layout](int dir) {
		// Your own is not one to choose, it is there as soon as something is changed.
		const int next = layout + dir;
		Presence::UseLayout(next < 1 ? Presence::LayoutCount - 1 : next >= Presence::LayoutCount ? 1 : next);
	};
	gRows.push_back({ "Layout", std::string("<  ") + Presence::LayoutName(layout) + "  >", "A finished card to begin with. Everything below can be changed afterwards.",
		[change] { change(1); }, change });

	AddSection("Text", "What the two lines say.");
	AddChoice("First line", "smn_presence_line1", pieces, "Below the name of the game.");
	AddChoice("First line, second part", "smn_presence_line1_more", pieces, "Follows on the same line.");
	AddChoice("Second line", "smn_presence_line2", pieces, "The one below it.");
	AddChoice("Second line, second part", "smn_presence_line2_more", pieces, "Follows on the same line.");
	AddChoice("Playtime", "smn_presence_time", { { 0, "Off" }, { 1, "This session" }, { 2, "This map" } }, "The green clock that counts up.");
	AddChoice("Next to your name", "smn_presence_status", { { 0, "Cry of Fear" }, { 1, "First line" } }, "What the list of your friends shows without a click.");

	AddSection("Pictures and button", "The left side of the card, and what is below it.");
	AddChoice("Picture", "smn_presence_picture", { { 0, "None" }, { 1, "Current map" }, { 2, "Cover" } }, "Pictures of maps have to be uploaded once, see docs/discord.md.");
	AddChoice("Small picture", "smn_presence_badge", { { 0, "None" }, { 1, "Health" }, { 2, "Game mode" } }, "In the corner of the large one.");
	AddChoice("Text on the picture", "smn_presence_tip", pieces, "Seen when the mouse is on the picture.");
	AddToggle("Button to the shop", "smn_presence_button", "Others can go to Cry of Fear on Steam. Discord doesn't show it to yourself.");
	AddToggle("Big moments", "smn_presence_moments", "A boss fight or an ending takes the second line for as long as it lasts.");
	AddToggle("Hide places", "smn_presence_no_spoilers", "No names and pictures of maps, no bosses and endings, for friends who still want to play it.");
}

static void AddSetup()
{
	AddPage("Presets", PAGE_PRESETS, ">", "Save all of your cheats and options, and load them again.");
	AddPage("Custom content", PAGE_CONTENT, ">", "Your own skin packs, sounds, outfits and entities: what is there, and what is wrong with it.");
	AddAction("Reset all cheats", "smn_reset_cheats", ">", "Disable cheats, stop chaos and restore multipliers. Keeps inventory, hotkeys and appearance.");

	AddSection("Discord", "What friends see on your profile.");
	AddPage("Discord profile", PAGE_PRESENCE, Presence::IsOn() ? "On  >" : "Off  >", "Map, playtime, health and more on your profile. You choose what is on the card, with a preview.");

	AddSection("Menu", "How it looks, and its key.");
	AddChoice("Menu style", "smn_menu_style", { { 0, "Default" }, { 1, "Glass" } }, "Default is dark and gritty. Glass is a rounded window with pictures of the weapons.");
	AddChoice("Menu theme", "smn_menu_theme", { { 0, "Crimson" }, { 1, "Amber" }, { 2, "Frost" }, { 3, "Jade" } }, "Choose the menu and overlay colors.");
	AddChoice("Weapon pictures", "smn_weapon_pictures", { { 0, "Inventory" }, { 1, "Studio" }, { 2, "From the game" } }, "For the Glass style. Inventory is tilted with a soft shadow, Studio is bright and from the side.");
	AddKey("Menu key", gKey, "Opens and closes this menu.");
	AddChoice("Active cheats overlay", "smn_active_cheats", {{0, "Off"}, {1, "Compact"}, {2, "List"}}, "Compact folds into a counter after changes. List keeps up to six cheats visible.");
	AddToggle("Statistics in the main menu", "smn_menu_statistics", "What you have done in each campaign, behind an entry below Unlockables, also in the pause menu. It is counted either way.");
	AddToggle("Unlockables over the 3D menu", "smn_menu_background", "The 3D menu stays visible around the page, also when you come from the pause menu. Off, it is black as in the original.");

	AddSection("Skins and sounds", "Packs in madsimon/skins, next to the original files. Nothing is overwritten.");
	AddPack("Monster skins", "smn_monster_skins", Skins::KIND_MONSTERS, "Choose one pack or All packs. In Spawn, use Left and Right to preview each available skin.");
	AddSwitch("Mix with the original", Skins::IsMixed(), [] { G::Engine.Cvar_SetValue("smn_monster_skins", Skins::IsMixed() ? 1.0f : 2.0f); },
		"Half stay original on average. The rest draw from the available versions in the selected pack or all packs.");
	AddPack("Music", "smn_custom_music", Skins::KIND_MUSIC, "The soundtrack. The song that plays starts again in its other version.");
	AddPack("Weapon sounds", "smn_custom_weapon_sounds", Skins::KIND_WEAPONS, "Shots, reloading and hits.");
	AddToggle("Repaired models", "smn_fixed_files", "Hands, weapons, officers and icons from the Unofficial Patch. Counts from the next start of the game.");

	AddSection("Information", "Text about what is going on.");
	AddToggle("Info text", "smn_showinfo", "The text on the right: health, speed, weapon and map.");
	AddKey("Info text key", gInfoKey, "Hides and shows the text on the right, without this menu.");
	AddToggle("Event log", "smn_eventlog", "Lists what happens on the map. Hidden while this menu is open.");
	AddAction("Clear event log", "smn_eventlog_clear", "", "Removes every line from the log.");

	AddSection("Graphics", "How good the picture is. Each part has its own option under Camera.");
	gRows.push_back({ "Graphics preset", std::string("<  ") + Graphics::Name() + "  >", "Low, Medium, High or Ultra. Ultra draws the picture twice as wide and high. Custom: you changed something yourself.",
		[] { Ui::Run("smn_graphics_next 1"); }, [](int dir) { Ui::Run(dir > 0 ? "smn_graphics_next 1" : "smn_graphics_next -1"); } });
	AddAction("Find the best preset", "smn_graphics auto", Graphics::IsMeasuring() ? "Measuring..." : ">", "Measures your graphics card for a few seconds, right where you stand. Best done in a place with a lot to see.");
	AddChoice("Supersampling", "smn_supersample", { { 1, "Off" }, { 1.25f, "1.25x" }, { 1.5f, "1.5x" }, { 1.75f, "1.75x" }, { 2, "2x" } }, "Draws a bigger picture and makes it smaller. The best way against edges and flicker, and the most expensive one.");
	AddChoice("Edge samples", "smn_samples", { { 0, "Off" }, { 2, "2" }, { 4, "4" }, { 8, "8" } }, "Smooth edges of walls and models (MSAA).");
	AddChoice("Sharp floors", "smn_anisotropy", { { 0, "Game" }, { 4, "4x" }, { 8, "8x" }, { 16, "16x" } }, "How sharp floors and walls stay in the distance. Costs next to nothing.");
	AddToggle("Big textures", "smn_big_textures", "Textures up to 1024 pixels instead of 512. From the next map on.");
	AddToggle("Automatic quality", "smn_auto_quality", "Draws a little less for a moment when the graphics card cannot keep up, instead of dropping frames: supersampling, corner shadows, light shafts, then the resolution.");
	AddChoice("Lowest resolution", "smn_lowest_resolution", { { 100, "Off" }, { 90, "90%" }, { 75, "75%" }, { 60, "60%" }, { 50, "50%" } }, "How far Automatic quality may lower the resolution of the world. The HUD and texts always stay sharp.");

	AddSection("Speed", "Rendering quality and performance.");
	AddToggle("Frame time graph", "smn_frame_graph", "How long every frame takes, and which effects cost the most right now.");
	AddToggle("Less input delay", "smn_less_input_delay", "Reads the mouse as late as possible, and never lets frames pile up in the graphics driver.");
	AddToggle("Soft wall highlights", "smn_soft_highlights", "Softens moving reflections on glossy walls. Requires Faster walls and high quality specular lighting.");
	AddToggle("Faster walls", "smn_fast_walls", "Draws walls and their light in large groups, not one by one. Helps most with lamps, the flashlight and night vision.");
	AddToggle("Faster models", "smn_fast_models", "The graphics card moves and lights monsters and weapons, not the processor. Helps most in a crowd.");
	AddToggle("Steady distance", "smn_smooth_distance", "Trees and other things far away get smaller pictures, so they flicker less when you move. Requires Faster models.");
	AddToggle("Full speed in background", "smn_background_speed", "The game keeps its frame rate while another window is in front. Off, it drops to about 30 frames per second.");
	AddToggle("Stutter log", "smn_stutter_log", "Writes down each long frame, with the place and the reason: madsimon_stutters.txt in the folder cryoffear. smn_stutters counts them.");
	AddToggle("Session log", "smn_session_log", "Writes down what happens and when, like maps, cutscenes, chaos events and deaths: madsimon_session.txt in the folder cryoffear. It costs no frame rate.");
	AddToggle("Black box", "smn_black_box", "Remembers the last minute: where everything was, which keys you held, what was heard. It is only written when you press the key below, or when the game notices a bug.");
	AddKey("Something is wrong key", gMarkKey, "Press it when you see a bug: takes a picture and writes down the last minute, everything nearby, the lamps, the chaos events and all options.");
	AddAction("Make a bug report", "smn_report", "", "Puts the logs, crash reports and last pictures into one file and shows it: cryoffear\\bugreports. Your name is not in it. Look at the pictures before you send it.");
	AddToggle("Quick start", "smn_quick_start", "Any key or click skips the intro, and the loading picture shows at once. Works from the next start on.");
	AddToggle("Faster map changes", "smn_fast_map_changes", "Reads the maps behind the exits in the background while you play, so that an exit takes a moment and not seconds.");
	AddAction("4 GB of memory", "smn_more_memory", Speed::HasMoreMemory() ? "On" : "Off", "Stops crashes and black textures from full memory. Changes one flag in cof.exe, after a restart. Press again for the normal 2 GB.");

	AddSection("Screen", "Options that the game does not have.");
	AddToggle("Vertical sync", "smn_vsync", Sync::State() == Sync::FORCED_ON
		? "Your graphics card settings force it on, whatever you choose here. Set it to \"Use the 3D application setting\" there for smoother frames."
		: Sync::State() == Sync::FORCED_OFF ? "The screen does not hold the frames back. Your graphics card settings may force it off."
		: "Stops tearing and uneven frames: the screen sets the pace if it can, not fps_max. Off reacts a little faster.");
}

static void BuildTab()
{
	switch (gTab)
	{
	case TAB_FAVORITES: AddFavorites(); break;

	case TAB_PLAYER:
		if (gPage < 0)
			AddPlayer();
		else
			gPage == PAGE_INVENTORY ? AddInventory() : AddClear(c_clears[gPage - PAGE_CLEAR]);
		break;

	case TAB_WEAPONS: AddWeapons(); break;

	case TAB_SPAWN:
		if (gPage < 0 && gSearch.empty())
			AddSpawnKinds();
		else
			AddSpawnable(gPage);
		break;

	case TAB_ENTITY: gPage == PAGE_NPC ? AddEnemies() : AddEntity(); break;

	case TAB_WORLD:
		if (gPage == PAGE_BOTS) AddBots();
		else if (gPage >= PAGE_ENDINGS) AddStory();
		else gPage == PAGE_CHAPTERS ? AddChapters() : gPage == PAGE_MAPS ? AddMaps() : AddWorld();
		break;

	case TAB_CAMERA: AddCamera(); break;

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

	case TAB_SETUP:
		if (gPage == PAGE_CONTENT) AddContent();
		else if (gPage == PAGE_SOUNDS) AddSounds();
		else if (gPage == PAGE_OUTFITS) AddOutfits();
		else if (gPage == PAGE_PRESENCE) AddPresence();
		else gPage >= PAGE_PRESET ? AddPreset(gPage - PAGE_PRESET) : gPage == PAGE_PRESETS ? AddPresets() : AddSetup();
		break;
	}
}

std::vector<Row_t> Menu::CollectRows(int tab, int page, const std::string &search)
{
	const auto old_search = std::exchange(gSearch, search);
	const int old_tab = std::exchange(gTab, tab), old_page = std::exchange(gPage, page);
	const bool was_collecting = std::exchange(gIsCollecting, true);
	auto rows = std::exchange(gRows, {});

	gSectionCount = 0;
	BuildTab();
	FoldSections();
	for (auto &row : gRows)
	{
		row.tab = tab;
		if (row.page < 0)
			row.page = page;
	}

	gSearch = old_search;
	gTab = old_tab;
	gPage = old_page;
	gIsCollecting = was_collecting;
	rows.swap(gRows);
	return rows;
}

static void SearchAll()
{
	std::vector<Row_t> matches;

	// Long lists look for the text themselves, also in what their rows do not show.
	auto collect = [&](int tab, int page, bool is_list = false)
	{
		for (auto &row : CollectRows(tab, page, is_list ? gSearch : ""))
		{
			if (!is_list && !IsFound(row.label))
				continue;
			row.help = std::string(c_tabNames[tab]) + "  /  " + row.help;
			matches.push_back(std::move(row));
		}
	};

	for (int i = TAB_PLAYER; i < TAB_COUNT; ++i)
		collect(i, -1);
	collect(TAB_PLAYER, PAGE_INVENTORY);
	collect(TAB_ENTITY, PAGE_NPC);
	collect(TAB_WORLD, PAGE_BOTS);
	collect(TAB_SETUP, PAGE_CONTENT);
	collect(TAB_SETUP, PAGE_PRESENCE);
	collect(TAB_CHAOS, PAGE_TIMING);
	collect(TAB_CHAOS, PAGE_RULES);
	if (!gSearch.empty())
	{
		collect(TAB_SPAWN, -1, true);
		collect(TAB_CHAOS, -1, true);
		collect(TAB_WORLD, PAGE_CHAPTERS, true);
		collect(TAB_WORLD, PAGE_MAPS, true);
		collect(TAB_WORLD, PAGE_ENDINGS);
	}

	gRows = std::move(matches);
}

void Menu::BuildRows()
{
	if (gGlobal)
		SearchAll();
	else
	{
		gRows.clear();
		gSectionCount = 0;
		BuildTab();
		FoldSections();
	}
	MarkFavorites();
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
