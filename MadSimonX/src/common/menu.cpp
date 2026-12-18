#include "menu.hpp"
#include "concmds.hpp"

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

#include "chaos/chaos.hpp"

#include "core/global.hpp"

#include "common/entedit.hpp"
#include "common/positions.hpp"
#include "common/settings.hpp"

#include "utils/ent_utils.hpp"
#include "utils/catalog.hpp"
#include "utils/gfx.hpp"

struct Item_t
{
	std::string label;
	std::string value;
	std::string help;

	std::function<void()> activate;      // Enter or click
	std::function<void(int dir)> adjust; // Left and right, optional

	bool is_toggle = false;
	bool is_on = false;
	bool medkit = false;
};

enum Tab
{
	TAB_PLAYER,
	TAB_VIEW,
	TAB_ENTITY,
	TAB_SPAWN,
	TAB_POSITIONS,
	TAB_CHAOS,

	TAB_COUNT
};

static const char *c_tabNames[TAB_COUNT] = { "Player", "View", "Entity", "Spawn", "Positions", "Chaos" };

// Sizes for a 720 pixels high screen. The preview uses the same ones.

constexpr float PanelX = 32.0f;
constexpr float PanelWidth = 430.0f;
constexpr float Pad = 16.0f;

constexpr float TitleY = 18.0f;
constexpr int TitleSize = 42;
constexpr float TabsY = 78.0f;
constexpr int TabSize = 17;

constexpr int VisibleRows = 11;
constexpr float RowHeight = 23.0f;

constexpr float PanelY = 108.0f;
constexpr float ListX = PanelX + Pad;
constexpr float ListY = PanelY + 50.0f;
constexpr float ListWidth = PanelWidth - Pad * 2;
constexpr float ListHeight = VisibleRows * RowHeight + 8.0f;
constexpr float HelpY = ListY + ListHeight + 12.0f;
constexpr float PanelHeight = HelpY + 72.0f - PanelY;
constexpr float HintY = PanelY + PanelHeight + 6.0f;

constexpr float FadeTime = 0.14f;

static cvar_t *gKey;
static cvar_t *gInfoKey;

static cvar_t *gBinding; // The key that is being chosen
static bool gWasRefused;

static bool gIsOpen;
static int gTab;
static int gRow;
static int gScroll;
static int gMoveStep = 8;
static int gTurnStep = 15;

static std::string gSearch;
static int gPage = -1; // The page that is open inside of the spawn or the chaos tab
static std::string gPageRow; // The row that has opened it

// The categories of events come before these pages.
enum ChaosPage
{
	PAGE_TIMING = 100,
	PAGE_RULES,
};

// The real cursor is held in the middle of the window by the game, ours is
// moved by raw input instead. Measured in the same units as the sizes above.
static float gMouseX = PanelX + 220.0f, gMouseY = ListY + 40.0f;
static bool gMouseMoved;
static bool gClicked;

static std::vector<Item_t> gItems;

static float gOpacity; // Fades the menu in and out
static float gLastDraw;

// Items

static void Run(const std::string &command)
{
	G::Engine.pfnClientCmd(const_cast<char *>((command + "\n").c_str()));
}

// The sounds of the game's inventory.
static void PlaySound(const char *name)
{
	G::Engine.pfnPlaySoundByName(const_cast<char *>(name), 1.0f);
}

static void AddAction(const std::string &label, const std::string &command, const std::string &value, const char *help)
{
	gItems.push_back({ label, value, help, [command] { Run(command); } });
}

static void AddSwitch(const char *label, bool is_on, std::function<void()> toggle, const char *help)
{
	gItems.push_back({ label, is_on ? "On" : "Off", help, toggle, [toggle](int) { toggle(); }, true, is_on });
}

static void AddToggle(const char *label, const char *cvar, const char *help)
{
	const bool is_on = G::Engine.pfnGetCvarFloat(const_cast<char *>(cvar)) > 0.0f;

	AddSwitch(label, is_on, [=] { G::Engine.Cvar_SetValue(const_cast<char *>(cvar), is_on ? 0.0f : 1.0f); }, help);
}

static bool IsKey(cvar_t *cvar, WPARAM key)
{
	return cvar->value > 0.0f && key == static_cast<WPARAM>(cvar->value);
}

static std::string KeyName(int key)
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
static bool CanBind(WPARAM key)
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

	gItems.push_back({ label, is_binding ? "Press a key" : KeyName(static_cast<int>(cvar->value)), help,
		[cvar] { gBinding = gBinding == cvar ? nullptr : cvar; gWasRefused = false; } });
}

static void AddNumber(const char *label, const char *cvar, float step, float low, float high, const char *help)
{
	const float value = G::Engine.pfnGetCvarFloat(const_cast<char *>(cvar));
	auto adjust = [=](int dir) { G::Engine.Cvar_SetValue(const_cast<char *>(cvar), std::clamp(value + step * dir, low, high)); };

	gItems.push_back({ label, "<  " + std::to_string(static_cast<int>(value)) + "  >", help, [=] { adjust(1); }, adjust });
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

	gItems.push_back({ label, "<  " + std::to_string(step) + "  >", help, [=] { adjust(1); }, adjust });
}

// One row that moves or turns in both directions along an axis.
static void AddAxis(const char *label, const char *command, int axis, int step, const char *help)
{
	auto adjust = [=](int dir)
		{
			int v[3] = {};
			v[axis] = step * dir;
			Run(std::string(command) + ' ' + std::to_string(v[0]) + ' ' + std::to_string(v[1]) + ' ' + std::to_string(v[2]));
		};

	gItems.push_back({ label, "<    >", help, [=] { adjust(1); }, adjust });
}

// The name has the typed text in it, in any case of letters.
static bool IsFound(const std::string &name)
{
	return std::search(name.begin(), name.end(), gSearch.begin(), gSearch.end(),
		[](char a, char b) { return tolower(a) == tolower(b); }) != name.end();
}

static void OpenPage(int page)
{
	if (page >= 0 && gRow < static_cast<int>(gItems.size()))
		gPageRow = gItems[gRow].label;

	gPage = page;
	gSearch.clear();
	gRow = 0;
	gScroll = 0;
}

static void AddPage(const char *label, int page, const std::string &value, const char *help)
{
	gItems.push_back({ label, value, help, [=] { OpenPage(page); }, [=](int dir) { if (dir > 0) OpenPage(page); } });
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
	gItems.push_back({ label, std::string("<  ") + choices[now].name + "  >", help,
		[=] { set((now + 1) % count); }, [=](int dir) { set(std::clamp(now + dir, 0, count - 1)); } });
}

// Spawn

static void AddSpawnable(int kind)
{
	for (auto &&entry : U::Catalog::All())
	{
		if ((kind >= 0 && entry.kind != kind) || !(IsFound(entry.name) || IsFound(entry.id)))
			continue;

		const bool medkit = entry.id == U::Catalog::MedkitId;
		const std::string create = "ent_create " + entry.id, give = "give " + (medkit ? entry.id : entry.classname);
		const bool can_have = entry.kind == U::Catalog::KIND_WEAPON || entry.kind == U::Catalog::KIND_AMMO || entry.kind == U::Catalog::KIND_ITEM;

		Item_t item{ entry.name, entry.flags & U::Catalog::IS_UNUSED ? "Unused" : "", entry.help, [=] { Run(create); } };
		item.medkit = medkit;
		if (can_have)
			item.adjust = [=](int dir) { Run(dir > 0 ? give : create); };
		gItems.push_back(item);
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
			gItems.push_back({ "How often", std::string("<  ") + c_often[often + 1] + "  >", "Compared to the other kinds of events.", [=] { Chaos::SetHowOften(page, often == 1 ? -1 : often + 1); }, adjust });
	}

	for (size_t i = 0; i < entries.size(); i++)
	{
		auto &&e = entries[i];
		if ((gPage >= 0 && e.category != gPage) || !IsFound(e.name))
			continue;

		const bool is_on = e.is_on;
		const std::string id = e.id;
		auto toggle = [=] { Chaos::SetEntry(i, !is_on); };

		gItems.push_back({ e.name, is_on ? "On" : "Off", e.help, toggle, [=](int dir) { dir > 0 ? (void)Chaos::Fire(id) : toggle(); }, true, is_on });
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
	gItems.push_back({ "Speed", std::string("<  ") + (now < 0 ? "Custom" : c_speeds[now].name) + "  >", now < 0 ? "Your own values from the page Timing and overlap." : c_help[now],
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
	auto act = [](const char *label, void (*action)(), const char *help) { gItems.push_back({ label, "", help, action }); };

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
			gItems.push_back({ "All events", value, "Left turns all of them off, right turns all of them on.", [=] { set(on == total ? -1 : 1); }, set });
		else
			gItems.push_back({ categories[i].name, value, categories[i].help, [=] { OpenPage(i); }, set });
	}
}

// Enter on these rows opens a page, left and right do something else.
static bool HasPages() { return gTab == TAB_SPAWN || gTab == TAB_CHAOS; }

static std::string PageName()
{
	if (gPage < 0)
		return c_tabNames[gTab];
	if (gTab == TAB_SPAWN)
		return U::Catalog::Kind(gPage).name;
	return gPage == PAGE_TIMING ? "Timing and overlap" : gPage == PAGE_RULES ? "Rules and display" : Chaos::Categories()[gPage].name;
}

static void BuildItems()
{
	gItems.clear();

	auto me = U::Ent::Get(1);

	switch (gTab)
	{
	case TAB_PLAYER:
	{
		const int flags = me ? me->v.flags : 0;

		AddSwitch("God mode", flags & FL_GODMODE, [] { Run("god"); }, "Nothing can hurt you.");
		AddSwitch("Noclip", me && me->v.movetype == MOVETYPE_NOCLIP, [] { Run("noclip"); }, "Fly through walls.");
		AddSwitch("No target", flags & FL_NOTARGET, [] { Run("notarget"); }, "Monsters do not notice you.");

		AddToggle("Infinite health", "smn_infinite_health", "Your health never goes down.");
		AddToggle("Infinite stamina", "smn_infinite_stamina", "Run and dodge without getting tired.");
		AddToggle("Infinite ammo", "smn_infinite_ammo", "Weapons never run dry.");
		AddToggle("Bunny hop", "smn_bhop", "Hold jump to keep hopping without losing speed.");
		AddToggle("No view shake", "smn_noviewpunch", "Stops the camera from shaking.");
		AddToggle("Raw mouse input", "m_rawinput", "Mouse movement without Windows acceleration.");
		AddKey("Menu key", gKey, "Opens and closes this menu.");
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
		auto selected = EntEdit::GetSelected();
		auto target = EntEdit::GetTarget();

		AddAction(selected ? "Change selection" : "Select", "ent_select",
			selected ? U::Ent::Str(selected->v.classname) : "None", "Selects what you are looking at.");

		AddToggle("Inspector", "smn_inspect", "Shows details about the entity.");
		AddAction(EntEdit::IsGrabbing() ? "Release" : "Grab and carry", "ent_grab", "", "Carries it in front of you until you release it.");
		AddAction("Bring to crosshair", "ent_here", "", "Puts the selected entity where you are looking.");
		AddSwitch("Freeze", target && EntEdit::IsFrozen(target), [] { Run("ent_freeze"); }, "Stops it from moving and thinking.");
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
				gItems.push_back({ "Position " + slot, "Save  <   >  Load", "Left saves over it, right takes you back to it.",
					[=] { Run(load); }, [=](int dir) { Run(dir > 0 ? load : save); } });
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

// State

static void SetTab(int tab)
{
	gBinding = nullptr;

	tab = (tab + TAB_COUNT) % TAB_COUNT;
	if (tab != gTab)
	{
		PlaySound("inventory/inventory_toggle.wav");
		gSearch.clear();
		gPage = -1;
	}

	gTab = tab;
	gRow = 0;
	gScroll = 0;
}

static void SetRow(int row)
{
	const int count = static_cast<int>(gItems.size());

	gRow = count ? (row + count) % count : 0;
	gScroll = std::clamp(gScroll, max(gRow - VisibleRows + 1, 0), gRow);
}

static void Toggle()
{
	if (gIsOpen)
	{
		Menu::Close();
		return;
	}

	if (*P::cstate != ca_active || P::gameui->IsGameUIActive())
		return;

	gIsOpen = true;
	gClicked = false;
	gMouseMoved = false;

	PlaySound("inventory/inventory_open.wav");

	// Do not leave the player running with nobody holding the key.
	Run("-forward;-back;-moveleft;-moveright;-attack;-attack2;-jump;-duck;-use");
}

void Menu::Close()
{
	if (gIsOpen)
		PlaySound("inventory/inventory_close.wav");

	gIsOpen = false;
	gBinding = nullptr;
}

bool Menu::IsOpen()
{
	return gIsOpen && !P::gameui->IsGameUIActive();
}

// Input

// The direction is 0 for Enter and for a click on the label.
static void Use(int dir)
{
	if (gRow >= static_cast<int>(gItems.size()))
		return;

	// A copy, as the list is made again when a tab is changed.
	const Item_t item = gItems[gRow];

	if (dir && !item.adjust)
		return;

	PlaySound("inventory/inventory_click.wav");

	if (dir)
		item.adjust(dir);
	else
		item.activate();
}

static void LeavePage()
{
	const bool was_page = gPage >= 0;

	PlaySound("inventory/inventory_toggle.wav");

	// A search on a page goes first, the page stays.
	if (!gSearch.empty())
	{
		OpenPage(gPage);
		return;
	}

	OpenPage(-1);

	// Back to the row that has opened it
	BuildItems();
	for (int i = 0; was_page && i < static_cast<int>(gItems.size()); i++)
	{
		if (gItems[i].label == gPageRow)
			SetRow(i);
	}
}

static void OnKey(WPARAM key)
{
	switch (key)
	{
	case VK_ESCAPE:
		if (gPage >= 0 || !gSearch.empty())
			LeavePage();
		else
			Menu::Close();
		break;

	case VK_UP: SetRow(gRow - 1); break;
	case VK_DOWN: SetRow(gRow + 1); break;
	case VK_PRIOR: SetRow(max(gRow - VisibleRows, 0)); break;
	case VK_NEXT: SetRow(min(gRow + VisibleRows, static_cast<int>(gItems.size()) - 1)); break;

	case VK_TAB:
		SetTab(gTab + ((GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1));
		break;

	case VK_LEFT: Use(-1); break;
	case VK_RIGHT: Use(1); break;
	case VK_RETURN: Use(0); break;

	case VK_BACK:
		if (!gSearch.empty())
		{
			gSearch.pop_back();
			SetTab(gTab);
		}
		else if (gPage >= 0)
			LeavePage();
		break;
	}
}

static void OnRawMouse(HWND hwnd, LPARAM lParam)
{
	RAWINPUT raw;
	UINT size = sizeof(raw);

	if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) == static_cast<UINT>(-1))
		return;

	if (raw.header.dwType != RIM_TYPEMOUSE || (raw.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE))
		return;

	if (!raw.data.mouse.lLastX && !raw.data.mouse.lLastY)
		return;

	gMouseX = std::clamp(gMouseX + raw.data.mouse.lLastX / U::Gfx::Scale(), 0.0f, U::Gfx::Width() - 1.0f);
	gMouseY = std::clamp(gMouseY + raw.data.mouse.lLastY / U::Gfx::Scale(), 0.0f, U::Gfx::Height - 1.0f);
	gMouseMoved = true;

	// The game does not recenter the real cursor while its camera is still, and
	// a click must not land outside of the window.
	if (GetForegroundWindow() == hwnd)
		SetCursorPos(G::Engine.GetWindowCenterX(), G::Engine.GetWindowCenterY());
}

bool Menu::ProcessInput(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	const bool is_repeat = (lParam & (1 << 30)) != 0;

	if (msg == WM_KEYDOWN && gBinding && IsOpen())
	{
		if (is_repeat)
			return true;

		gWasRefused = wParam != VK_ESCAPE && !CanBind(wParam);
		if (gWasRefused)
			return true;

		if (wParam != VK_ESCAPE)
		{
			G::Engine.Cvar_SetValue(const_cast<char *>(gBinding->name), static_cast<float>(wParam));
			PlaySound("inventory/inventory_click.wav");
		}

		gBinding = nullptr;
		return true;
	}

	// Not while something is typed into the chat or the console.
	const bool is_our_key = msg == WM_KEYDOWN && !is_repeat && *P::key_dest != 1 && !P::gameui->IsGameUIActive();

	if (is_our_key && IsKey(gKey, wParam))
	{
		Toggle();
		return true;
	}

	if (is_our_key && IsKey(gInfoKey, wParam))
	{
		G::Engine.Cvar_SetValue(const_cast<char *>("smn_showinfo"), C::show_info->value > 0.0f ? 0.0f : 1.0f);
		return true;
	}

	if (!IsOpen())
		return false;

	switch (msg)
	{
	case WM_INPUT:
		OnRawMouse(hwnd, lParam);
		return false; // Windows has to clean up after it

	case WM_KEYDOWN:
		// The console and the function keys keep working.
		if (wParam == VK_OEM_3 || (wParam >= VK_F1 && wParam <= VK_F12))
			return false;

		OnKey(wParam);
		return true;

	case WM_CHAR:
		if (HasPages() && gPage < PAGE_TIMING && gSearch.size() < 24
			&& (isalnum(static_cast<int>(wParam & 0xFF)) || wParam == '_' || (wParam == ' ' && !gSearch.empty())))
		{
			gSearch += static_cast<char>(tolower(static_cast<int>(wParam)));
			SetTab(gTab);
		}
		return true;

	case WM_LBUTTONDOWN:
	case WM_LBUTTONDBLCLK:
		gClicked = true;
		return true;

	case WM_MOUSEWHEEL:
		gMouseMoved = false;
		SetRow(std::clamp(gRow + (GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? -1 : 1), 0, max(static_cast<int>(gItems.size()) - 1, 0)));
		return true;

	// The state of the buttons comes with the movement as well. Releases go
	// through, the game may be waiting for one since before the menu was opened.
	case WM_MOUSEMOVE:
	case WM_RBUTTONDOWN:
	case WM_MBUTTONDOWN:
	case WM_XBUTTONDOWN:
		return true;
	}

	return false;
}

// Drawing

static bool IsHovered(float x, float y, float w, float h)
{
	return gMouseX >= x && gMouseX < x + w && gMouseY >= y && gMouseY < y + h;
}

static void DrawTabs()
{
	float widths[TAB_COUNT];
	float gap = PanelWidth - 24.0f;

	for (int i = 0; i < TAB_COUNT; i++)
	{
		widths[i] = U::Gfx::TextWidth(c_tabNames[i], TabSize);
		gap -= widths[i];
	}
	gap /= TAB_COUNT - 1;

	float x = PanelX + 12.0f;
	for (int i = 0; i < TAB_COUNT; i++)
	{
		const bool hovered = IsHovered(x - 8.0f, TabsY - 4.0f, widths[i] + 16.0f, 28.0f);

		if (hovered && gClicked)
		{
			SetTab(i);
			gClicked = false;
		}

		U::Gfx::SmearText(x, TabsY, c_tabNames[i], TabSize,
			i == gTab ? U::Gfx::Red : hovered ? Color(255, 255, 255) : Color(176, 173, 168));

		x += widths[i] + gap;
	}
}

static void DrawValue(const Item_t &item, float y, bool selected)
{
	constexpr int Size = 13;

	float right = ListX + ListWidth - 14.0f;

	if (item.is_toggle)
	{
		constexpr float Box = 13.0f;

		right -= Box;
		U::Gfx::Rect(right, y + 5.0f, Box, Box, Color(0, 0, 0), 0.7f);
		U::Gfx::Outline(right, y + 5.0f, Box, Box, Color(150, 146, 138), item.is_on ? 0.8f : 0.45f);
		if (item.is_on)
			U::Gfx::Rect(right + 3.0f, y + 8.0f, Box - 6.0f, Box - 6.0f, U::Gfx::Red, 1.0f);
		right -= 8.0f;
	}

	const char *text = item.value.c_str();
	U::Gfx::Text(right - U::Gfx::TextWidth(text, Size), y + 4.0f, text, Size,
		(item.is_toggle ? item.is_on : selected) ? U::Gfx::White : U::Gfx::Dim);
}

void Menu::Draw()
{
	// The time jumps back when a save is loaded.
	const float now = G::Engine.GetClientTime();
	const float passed = std::clamp(now - gLastDraw, 0.0f, 0.1f);
	gLastDraw = now;

	gOpacity = std::clamp(gOpacity + (IsOpen() ? passed : -passed) / FadeTime, 0.0f, 1.0f);
	if (gOpacity <= 0.0f)
		return;

	U::Gfx::SetOpacity(gOpacity);

	// Darkest behind the menu, the rest of the game stays in view.
	U::Gfx::Fade(0.0f, 0.0f, 820.0f, U::Gfx::Height, Color(0, 0, 0), 0.72f);

	static const char c_title[] = "MADSIMON X";
	U::Gfx::SmearText(PanelX + (PanelWidth - U::Gfx::TextWidth(c_title, TitleSize)) / 2.0f, TitleY, c_title, TitleSize, U::Gfx::White);

	// Tabs go first: a click on one changes the items below.
	DrawTabs();
	BuildItems();

	const int count = static_cast<int>(gItems.size());
	if (gRow >= count)
		SetRow(max(count - 1, 0));

	for (int i = gScroll; i < min(gScroll + VisibleRows, count); i++)
	{
		if (!IsHovered(ListX, ListY + 4.0f + (i - gScroll) * RowHeight, ListWidth, RowHeight))
			continue;

		if (gMouseMoved || gClicked)
			gRow = i;

		if (gClicked)
		{
			// The two halves of the value work like the arrow keys.
			const float right = ListX + ListWidth - 14.0f;
			const float width = U::Gfx::TextWidth(gItems[i].value.c_str(), 13);

			const bool on_value = gItems[i].adjust && !gItems[i].is_toggle && gMouseX >= right - width - 6.0f;
			Use(!on_value ? 0 : gMouseX >= right - width / 2.0f ? 1 : -1);
		}
	}

	gClicked = false;
	gMouseMoved = false;

	U::Gfx::Panel(PanelX, PanelY, PanelWidth, PanelHeight);

	std::string heading = PageName();
	for (auto &&c : heading)
		c = static_cast<char>(toupper(c));
	U::Gfx::SmearText(PanelX + Pad + 2.0f, PanelY + 13.0f, heading.c_str(), 24, U::Gfx::White);

	const std::string counter = std::to_string(count ? gRow + 1 : 0) + " / " + std::to_string(count);
	U::Gfx::Text(PanelX + PanelWidth - Pad - U::Gfx::TextWidth(counter.c_str(), 12), PanelY + 26.0f, counter.c_str(), 12, U::Gfx::Dim);

	U::Gfx::Slot(ListX, ListY, ListWidth, ListHeight);

	for (int i = gScroll; i < min(gScroll + VisibleRows, count); i++)
	{
		auto &&item = gItems[i];
		const float y = ListY + 4.0f + (i - gScroll) * RowHeight;

		if (i == gRow)
		{
			U::Gfx::Fade(ListX + 1.0f, y, ListWidth - 2.0f, RowHeight, Color(120, 6, 4), 0.5f);
			U::Gfx::Rect(ListX + 1.0f, y, 2.0f, RowHeight, U::Gfx::Red, 1.0f);
			U::Gfx::SmearText(ListX + 14.0f, y + 3.0f, item.label.c_str(), 15, Color(236, 34, 26));
		}
		else
			U::Gfx::Text(ListX + 14.0f, y + 3.0f, item.label.c_str(), 15, U::Gfx::Normal);

		DrawValue(item, y, i == gRow);
		if (item.medkit)
			U::Gfx::MedkitArt(ListX + ListWidth - RowHeight - 10, y, RowHeight, false);
	}

	if (count > VisibleRows)
	{
		constexpr float Track = ListHeight - 8.0f;

		const float thumb = Track * VisibleRows / count;
		const float offset = (Track - thumb) * gScroll / (count - VisibleRows);

		U::Gfx::Rect(ListX + ListWidth - 5.0f, ListY + 4.0f + offset, 2.0f, thumb, Color(150, 146, 138), 0.7f);
	}

	U::Gfx::SmearText(ListX + 1.0f, HelpY, "DESCRIPTION", 11, U::Gfx::White);
	U::Gfx::Slot(ListX, HelpY + 18.0f, ListWidth, 38.0f);

	std::string help = count ? gItems[gRow].help : "Nothing has this name.";
	const bool medkit = count && gItems[gRow].medkit;
	if (medkit)
		U::Gfx::MedkitArt(ListX + ListWidth - 104, HelpY + 21, 32, true);
	int help_size = 13;
	while (U::Gfx::TextWidth(help.c_str(), help_size) > ListWidth - (medkit ? 120.0f : 24.0f) && help_size > 10)
		help_size--;
	U::Gfx::Text(ListX + 12.0f, HelpY + 29.0f, help.c_str(), help_size, U::Gfx::Normal);

	std::string hint = "Arrows and Enter to use    Tab to switch    Esc to close";
	if (!gSearch.empty())
		hint = "Search: " + gSearch + (gTab == TAB_CHAOS ? "    Right to try it now" : "    Enter to create");
	else if (gTab == TAB_SPAWN && gPage < 0)
		hint = "Enter to open    Type to search in all of them";
	else if (gTab == TAB_SPAWN)
		hint = gPage == U::Catalog::KIND_MONSTER || gPage == U::Catalog::KIND_MISC ? "Enter to create    Type to search    Esc to go back" : "Enter to create    Right to carry it    Type to search    Esc to go back";
	else if (gTab == TAB_CHAOS && gPage >= PAGE_TIMING)
		hint = "Left and right to change    Esc to go back";
	else if (gTab == TAB_CHAOS)
		hint = gPage >= 0 ? "Enter for on or off    Right to try it now    Esc to go back" : "Enter to use    Left and right to change    Type to search";

	U::Gfx::HintBar(PanelX, HintY, PanelWidth, 26.0f);
	U::Gfx::Text(PanelX + (PanelWidth - U::Gfx::TextWidth(hint.c_str(), 12)) / 2.0f, HintY + 6.0f, hint.c_str(), 12, U::Gfx::White);

	if (IsOpen())
		U::Gfx::Cursor(gMouseX, gMouseY);

	U::Gfx::SetOpacity(1.0f);
}

void Menu::Register()
{
	// Virtual key code, 45 is Insert.
	gKey = Settings::Register("smn_menu_key", "45");

	// 36 is Home.
	gInfoKey = Settings::Register("smn_info_key", "36");

	G::Engine.pfnAddCommand("smn_menu", Toggle);
}
