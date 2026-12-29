#include "menu.hpp"
#include "menu_internal.hpp"
#include "main_menu.hpp"
#include "common/console_commands.hpp"

#include <algorithm>
#include <map>

#include "outfits.hpp"
#include "entities/entity_editor.hpp"
#include "utils/catalog.hpp"
#include "utils/ent_utils.hpp"
#include "chaos/chaos.hpp"
#include "common/settings.hpp"
#include "log/session_log.hpp"
#include "common/ui.hpp"

#include "utils/gfx.hpp"
#include "world/world.hpp"

using namespace Menu;

cvar_t *Menu::gKey;
cvar_t *Menu::gInfoKey;
cvar_t *Menu::gMarkKey;

cvar_t *Menu::gBinding;
bool Menu::gWasRefused;

int Menu::gTab = TAB_PLAYER;
int Menu::gRow;
int Menu::gScroll;
Ui::Scroller Menu::gScroller(ListX, ListY, ListWidth, VisibleRows, RowHeight);

std::string *Menu::gTyping;
std::function<void()> Menu::gTyped;

std::string Menu::gSearch;
int Menu::gPage = -1;

static bool gIsOpen;
bool Menu::gGlobal;
cvar_t *Menu::gTheme, *Menu::gStyle, *Menu::gOverlay;

struct Cheat
{
	const char *label, *name, *keyName;
	float normal = 0, limit = 1;
	cvar_t *key = nullptr;
};

static Cheat cheats[] = {
	{ "God mode", "god", "smn_bind_god" },
	{ "Noclip", "noclip", "smn_bind_noclip" },
	{ "No target", "notarget", "smn_bind_notarget" },
	{ "Unstuck", "smn_unstuck", "smn_bind_unstuck", 0, 0 },
	{ "Teleport to crosshair", "smn_teleport", "smn_bind_teleport", 0, 0 },
	{ "Movement speed", "smn_move_speed", "smn_bind_move_speed", 100, 300 },
	{ "Sprint speed", "smn_sprint_speed", "smn_bind_sprint_speed", 100, 300 },
	{ "Jump height", "smn_jump_height", "smn_bind_jump_height", 100, 400 },
	{ "No fall damage", "smn_no_fall_damage", "smn_bind_no_fall_damage" },
	{ "Infinite flashlight", "smn_infinite_flashlight", "smn_bind_infinite_flashlight" },
	{ "No breathing", "smn_no_breathing", "smn_bind_no_breathing" },
	{ "No slowdown", "smn_no_slowdown", "smn_bind_no_slowdown" },
	{ "Player scale", "smn_player_scale", "smn_bind_player_scale", 100, 200 },
	{ "Infinite health", "smn_infinite_health", "smn_bind_infinite_health" },
	{ "Infinite stamina", "smn_infinite_stamina", "smn_bind_infinite_stamina" },
	{ "Bunny hop", "smn_bhop", "smn_bind_bhop" },
	{ "Unlimited inventory", "smn_unlimited_inventory", "smn_bind_unlimited_inventory" },
	{ "Unlimited stacking", "smn_unlimited_stacking", "smn_bind_unlimited_stacking" },
	{ "Infinite cassette tapes", "smn_infinite_tapes", "smn_bind_infinite_tapes" },
	{ "Infinite ammo", "smn_infinite_ammo", "smn_bind_infinite_ammo" },
	{ "No recoil", "smn_no_recoil", "smn_bind_no_recoil" },
	{ "No spread", "smn_no_spread", "smn_bind_no_spread" },
	{ "No reload", "smn_no_reload", "smn_bind_no_reload" },
	{ "Full auto", "smn_full_auto", "smn_bind_full_auto" },
	{ "Infinite penetration", "smn_infinite_penetration", "smn_bind_infinite_penetration" },
	{ "No view shake", "smn_noviewpunch", "smn_bind_noviewpunch" },
	{ "Always first draw", "smn_always_first_deploy", "smn_bind_always_first_deploy" },
	{ "One-hit kills", "smn_one_hit_kills", "smn_bind_one_hit_kills" },
	{ "Triggers", "smn_show_triggers", "smn_bind_show_triggers" },
	{ "Hitboxes", "smn_show_hitboxes", "smn_bind_show_hitboxes" },
	{ "See through walls", "smn_show_xray", "smn_bind_show_xray" },
	{ "Event log", "smn_eventlog", "smn_bind_eventlog" },
	{ "Entity names", "ent_info", "smn_bind_ent_info" },
	{ "Inspector", "smn_inspect", "smn_bind_inspect" },
	{ "Chaos mode", "smn_chaos", "smn_bind_chaos" },
	{ "Freeze all enemies", "smn_npc_freeze", "smn_bind_npc_freeze" },
	{ "Disable enemy spawning", "smn_npc_no_spawn", "smn_bind_npc_no_spawn" },
	{ "Everyone's side", "smn_npc_sides", "smn_bind_npc_sides", 0, 3 },
	{ "Enemy health", "smn_npc_health", "smn_bind_npc_health", 1, 10 },
	{ "Enemy speed", "smn_npc_speed", "smn_bind_npc_speed", 1, 4 },
	{ "Enemy damage", "smn_npc_damage", "smn_bind_npc_damage", 1, 10 },
	{ "Enemy health bars", "smn_npc_health_bars", "smn_bind_npc_health_bars" },
	{ "Keep corpses", "smn_npc_keep_corpses", "smn_bind_npc_keep_corpses" },
	{ "Disable jumpscares", "smn_no_jumpscares", "smn_bind_no_jumpscares" },
	{ "Possess enemy", "smn_npc possess", "smn_bind_npc_possess", 0, 0 },
	{ "Fire rate", "smn_fire_rate", "smn_bind_fire_rate", 1, 10 },
	{ "Faster melee", "smn_melee_speed", "smn_bind_melee_speed", 1, 5 },
	{ "Melee reach", "smn_melee_reach", "smn_bind_melee_reach", 1, 10 },
	{ "Damage multiplier", "smn_damage_multiplier", "smn_bind_damage_multiplier", 1, 100 },
	{ "Game speed", "smn_timescale", "smn_bind_timescale", 100, 300 },
	{ "Random item placements", "smn_random_items", "smn_bind_random_items" },
	{ "Random enemy placements", "smn_random_enemies", "smn_bind_random_enemies" },
	{ "Freeze time", "smn_freeze_time", "smn_bind_freeze_time" },
	{ "Gravity", "smn_gravity", "smn_bind_gravity", 100, 300 },
	{ "Fullbright", "smn_fullbright", "smn_bind_fullbright" },
	{ "Place a light", "smn_light_add", "smn_bind_light_add", 0, 0 },
	{ "Carry a light", "smn_light_carry", "smn_bind_light_carry" },
	{ "Open door in sight", "smn_open_door", "smn_bind_open_door", 0, 0 },
	{ "Unlock all doors", "smn_unlock_doors", "smn_bind_unlock_doors", 0, 0 },
	{ "No invisible walls", "smn_no_invisible_walls", "smn_bind_no_invisible_walls" },
	{ "No map transitions", "smn_no_transitions", "smn_bind_no_transitions" },
	{ "Skip cutscenes", "smn_skip_cutscenes", "smn_bind_skip_cutscenes" },
	{ "Skip this cutscene", "smn_skip_scene", "smn_bind_skip_scene", 0, 0 },
	{ "Third person", "smn_thirdperson", "smn_bind_thirdperson" },
	{ "Free camera", "smn_freecam", "smn_bind_freecam" },
	{ "Photo mode", "smn_photo", "smn_bind_photo" },
	{ "Hide weapon", "smn_hide_weapon", "smn_bind_hide_weapon" },
	{ "Hide HUD", "smn_hide_hud", "smn_bind_hide_hud" },
	{ "No film grain", "smn_no_film_grain", "smn_bind_no_film_grain" },
	{ "No screen distortion", "smn_no_distortion", "smn_bind_no_distortion" },
	{ "No head bobbing", "smn_no_head_bob", "smn_bind_no_head_bob" },
	{ "No damage overlay", "smn_no_damage_overlay", "smn_bind_no_damage_overlay" },
	{ "Enemy outlines", "smn_outline_enemies", "smn_bind_outline_enemies" },
	{ "Item highlights", "smn_outline_items", "smn_bind_outline_items" },
	{ "Key and objective highlights", "smn_outline_keys", "smn_bind_outline_keys" },
	{ "Spawn the last one again", "ent_again", "smn_bind_again", 0, 0 },
};

static float Value(const Cheat &cheat)
{
	if (!cheat.limit) // One-shot actions have no state to reset or display.
		return 0;
	auto me = U::Ent::Get(1);
	if (!strcmp(cheat.name, "god")) return me && (me->v.flags & FL_GODMODE);
	if (!strcmp(cheat.name, "noclip")) return me && me->v.movetype == MOVETYPE_NOCLIP;
	if (!strcmp(cheat.name, "notarget")) return me && (me->v.flags & FL_NOTARGET);
	return G::Engine.pfnGetCvarFloat(const_cast<char *>(cheat.name));
}

static void Change(const Cheat &cheat, float value)
{
	if (!cheat.limit || !strcmp(cheat.name, "noclip") || !strcmp(cheat.name, "notarget") || !strcmp(cheat.name, "god"))
		Ui::Run(cheat.name);
	else
		G::Engine.Cvar_SetValue(const_cast<char *>(cheat.name), value);
	Invalidate();
}

void Menu::ResetCheats()
{
	if (*P::cstate != ca_active)
		return;
	for (auto &cheat : cheats)
		if (Value(cheat) != cheat.normal)
			Change(cheat, cheat.normal);
	World::ResetAll();
	Chaos::StopAll();
	if (EntEdit::IsGrabbing())
		Ui::Run("ent_grab");
	Ui::Run("ent_unfreeze_all");
}

static std::string Amount(float value)
{
	char text[16];
	snprintf(text, sizeof(text), "%g", value);
	return text;
}

std::vector<std::string> Menu::Active()
{
	std::vector<std::string> result;
	for (auto &cheat : cheats)
	{
		const float value = Value(cheat);
		if (value != cheat.normal)
			result.push_back(std::string(cheat.label) + (cheat.normal ? "  " + Amount(value) + (cheat.normal == 100 ? "%" : "x") : ""));
	}
	return result;
}

cvar_t *Menu::BindingFor(const std::string &label)
{
	for (auto &cheat : cheats)
		if (label == cheat.label)
			return cheat.key;
	return nullptr;
}
static std::map<int, std::string> gPageRows; // The rows that have opened the pages
static int gFavoritePage = -1; // Opened from the favorites, so that is where it leads back to

// State

static void ShowPage(int page)
{
	gPage = page;
	gTyping = nullptr;
	gSearch.clear();
	gRow = 0;
	gScroll = 0;
	gScroller.Reset();
	Invalidate();
}

void Menu::OpenPage(int page)
{
	if (gRow < static_cast<int>(gRows.size()))
		gPageRows[page] = gRows[gRow].label;

	ShowPage(page);
}

void Menu::SetTab(int tab)
{
	gBinding = nullptr;
	gTyping = nullptr;

	tab = (tab + TAB_COUNT) % TAB_COUNT;
	if (tab != gTab)
	{
		Ui::PlaySound("inventory/inventory_toggle.wav");
		gGlobal = false;
		gSearch.clear();
		gPage = -1;
		gFavoritePage = -1;
	}

	gTab = tab;
	gRow = 0;
	gScroll = 0;
	gScroller.Reset();
	Invalidate();
}

void Menu::SetRow(int row)
{
	const int count = static_cast<int>(gRows.size());

	gRow = count ? (row + count) % count : 0;
	gScroll = Ui::ScrollTo(gRow / Columns(), gScroll, VisibleLines());
}

static void Toggle()
{
	if (gIsOpen)
	{
		Menu::Close();
		return;
	}

	if (*P::cstate != ca_active || P::gameui->IsGameUIActive() || Outfits::IsOpen())
		return;

	gIsOpen = true;
	Invalidate();

	Ui::OnOpen();
	Ui::PlaySound("inventory/inventory_open.wav");
}

static bool gIsOverMainMenu;

bool Menu::IsOverMainMenu() { return gIsOverMainMenu && IsOpen() && gPage == PAGE_BOTS && !gGlobal && MainMenu::Menu(); }

// From the menu of the engine, which would lie over ours, or from the 3D menu
static void ShowBots()
{
	if (*P::cstate != ca_active)
		return;
	P::gameui->HideGameUI();
	if (!gIsOpen)
	{
		gIsOpen = true;
		Ui::OnOpen();
	}
	SetTab(TAB_WORLD);
	OpenPage(PAGE_BOTS);
	gIsOverMainMenu = MainMenu::Menu() != nullptr;
	Invalidate();
	if (!gIsOverMainMenu)
		return;
	// Enter is enough there.
	RefreshRows();
	for (size_t i = 0; i < gRows.size(); i++)
		if (gRows[i].label == "Start co-op")
			SetRow(static_cast<int>(i));
}

void Menu::Close()
{
	if (gIsOpen)
		Ui::PlaySound("inventory/inventory_close.wav");

	gIsOpen = gIsOverMainMenu = false;
	gBinding = nullptr;
	gTyping = nullptr;
}

bool Menu::IsOpen()
{
	return gIsOpen && !P::gameui->IsGameUIActive();
}

// Input

void Menu::Use(int dir)
{
	RefreshRows();
	if (gRow >= static_cast<int>(gRows.size()))
		return;

	// A copy, as the list is made again when a tab is changed.
	const Row_t row = gRows[gRow];

	if (dir && !row.adjust)
		return;
	if (gGlobal && row.tab >= 0 && !row.is_toggle && !row.slider && !row.entry)
	{
		gGlobal = false;
		SetTab(row.tab);
		ShowPage(row.page);
	}

	Ui::PlaySound("inventory/inventory_click.wav");

	const bool is_favorite = gTab == TAB_FAVORITES;
	if (dir)
		row.adjust(dir);
	else
		row.activate();

	// Its page belongs to another tab.
	if (is_favorite && gTab == TAB_FAVORITES && gPage >= 0)
	{
		gTab = row.tab;
		gFavoritePage = gPage;
	}

	Invalidate();
}

void Menu::LeavePage()
{
	const int old = gPage;

	Ui::PlaySound("inventory/inventory_toggle.wav");

	// A search on a page goes first, the page stays.
	if (!gSearch.empty())
	{
		ShowPage(gPage);
		return;
	}

	if (old >= 0 && old == gFavoritePage)
	{
		gFavoritePage = -1;
		gTab = TAB_FAVORITES;
		ShowPage(-1);
	}
	else
		ShowPage(ParentOf(gPage));

	// Back to the row that has opened it
	BuildRows();
	for (int i = 0; old >= 0 && i < static_cast<int>(gRows.size()); i++)
	{
		if (gRows[i].label == gPageRows[old])
			SetRow(i);
	}
}

// Tiles stand next to each other, so the arrows move between them.
static bool OnTileKey(WPARAM key)
{
	const int columns = Columns(), count = static_cast<int>(gRows.size()), page = columns * VisibleLines();
	if (columns == 1)
		return false;
	switch (key)
	{
	case VK_LEFT: SetRow(gRow - 1); return true;
	case VK_RIGHT: SetRow(gRow + 1); return true;
	case VK_UP: SetRow(gRow >= columns ? gRow - columns : count - 1); return true;
	case VK_DOWN: SetRow(gRow + columns < count ? gRow + columns : gRow / columns < (count - 1) / columns ? count - 1 : 0); return true;
	case VK_PRIOR: SetRow(max(gRow - page, 0)); return true;
	case VK_NEXT: SetRow(min(gRow + page, count - 1)); return true;
	case VK_RETURN: Use((GetKeyState(VK_SHIFT) & 0x8000) ? 1 : 0); return true;
	}
	return false;
}

static void OnKey(WPARAM key)
{
	if ((key == VK_LEFT || key == VK_RIGHT) && gRow >= 0 && gRow < static_cast<int>(gRows.size()))
	{
		const auto entry = gRows[gRow].entry;
		if (entry && entry->kind == U::Catalog::KIND_MONSTER && CycleSkin(*entry, key == VK_LEFT ? -1 : 1))
			return;
	}
	if (OnTileKey(key))
		return;

	switch (key)
	{
	case VK_ESCAPE:
		if (gGlobal)
		{
			gGlobal = false;
			ShowPage(-1);
		}
		else if (gPage >= 0 || !gSearch.empty())
			LeavePage();
		else
			Menu::Close();
		break;

	case VK_UP: SetRow(gRow - 1); break;
	case VK_DOWN: SetRow(gRow + 1); break;
	case VK_PRIOR: SetRow(max(gRow - VisibleRows, 0)); break;
	case VK_NEXT: SetRow(min(gRow + VisibleRows, static_cast<int>(gRows.size()) - 1)); break;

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

bool Menu::ProcessInput(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	const bool is_repeat = (lParam & (1 << 30)) != 0;

	if (msg == WM_KEYDOWN && gBinding && IsOpen())
	{
		Invalidate();

		if (is_repeat)
			return true;

		if (wParam == VK_DELETE && gBinding != gKey && gBinding != gInfoKey)
		{
			G::Engine.Cvar_SetValue(gBinding->name, 0);
			gBinding = nullptr;
			return true;
		}
		gWasRefused = wParam != VK_ESCAPE && (!CanBind(wParam) || (IsKey(gKey, wParam) && gBinding != gKey)
			|| (IsKey(gInfoKey, wParam) && gBinding != gInfoKey) || (IsKey(gMarkKey, wParam) && gBinding != gMarkKey) || wParam == VK_F2 || wParam == VK_F3
			|| std::any_of(std::begin(cheats), std::end(cheats), [=](const Cheat &c) { return c.key && c.key != gBinding && IsKey(c.key, wParam); }));
		if (gWasRefused)
			return true;

		if (wParam != VK_ESCAPE)
		{
			G::Engine.Cvar_SetValue(const_cast<char *>(gBinding->name), static_cast<float>(wParam));
			Ui::PlaySound("inventory/inventory_click.wav");
		}

		gBinding = nullptr;
		return true;
	}

	if (gTyping && IsOpen() && (msg == WM_KEYDOWN || msg == WM_CHAR))
	{
		Invalidate();
		if (msg == WM_CHAR && wParam >= ' ' && wParam < 127 && gTyping->size() < 24)
			*gTyping += static_cast<char>(wParam);
		else if (msg == WM_KEYDOWN && wParam == VK_BACK && !gTyping->empty())
			gTyping->pop_back();
		else if (msg == WM_KEYDOWN && (wParam == VK_RETURN || wParam == VK_ESCAPE))
		{
			gTyping = nullptr;
			if (wParam == VK_RETURN)
				gTyped();
		}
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

	if (is_our_key && *P::cstate == ca_active && Session::ProcessKey(static_cast<unsigned>(wParam)))
		return true;

	if (!IsOpen())
	{
		if (msg == WM_KEYDOWN && *P::key_dest != 1 && !P::gameui->IsGameUIActive() && *P::cstate == ca_active && !Outfits::IsOpen())
			for (auto &cheat : cheats)
				if (cheat.key && IsKey(cheat.key, wParam))
				{
					if (is_repeat)
						return true;
					const float value = Value(cheat);
					Change(cheat, value >= cheat.limit ? cheat.normal : value + (cheat.normal == 100 ? 5 : 1));
					return true;
				}
		return false;
	}

	if (msg == WM_RBUTTONDOWN)
	{
		// The keys may have chosen another row than the one below the pointer.
		const auto &list = gScroller;
		if (Columns() > 1)
			TogglePin(); // The tile below the pointer is the chosen one
		else if (Ui::Pointer.IsOver(list.x, list.y + 4, list.width, min(VisibleRows, int(gRows.size()) - gScroll) * list.row_height))
		{
			SetRow(gScroll + int((Ui::Pointer.y - list.y - 4) / list.row_height));
			TogglePin();
		}
		return true;
	}

	if (const auto handled = Ui::ProcessMouse(hwnd, msg, lParam))
		return handled == Ui::SWALLOW;

	switch (msg)
	{
	case WM_KEYDOWN:
		if (wParam == VK_F3 || (wParam == 'F' && (GetKeyState(VK_CONTROL) & 0x8000)))
		{
			gGlobal = true;
			ShowPage(-1);
			return true;
		}
		if (wParam == VK_F2 && !is_repeat && gRow < int(gRows.size()))
		{
			gBinding = BindingFor(gRows[gRow].label);
			gWasRefused = false;
			Invalidate();
			return true;
		}
		if (wParam == VK_F4 && !(GetKeyState(VK_MENU) & 0x8000))
		{
			if (!is_repeat)
				TogglePin();
			return true;
		}
		// The console and the function keys keep working.
		if (wParam == VK_OEM_3 || (wParam >= VK_F1 && wParam <= VK_F12))
			return false;

		OnKey(wParam);
		return true;

	case WM_CHAR:
		if ((gGlobal || HasPages()) && gSearch.size() < 24
			&& (isalnum(static_cast<int>(wParam & 0xFF)) || wParam == '_' || (wParam == ' ' && !gSearch.empty())))
		{
			gSearch += static_cast<char>(tolower(static_cast<int>(wParam)));
			SetTab(gTab);
		}
		return true;

	case WM_MOUSEWHEEL:
	{
		const int columns = Columns(), count = static_cast<int>(gRows.size());
		int line = gRow / columns;
		const int before = line;
		gScroller.OnWheel(wParam, (count + columns - 1) / columns, line, gScroll);
		if (line != before)
			gRow = min(line * columns + gRow % columns, max(count - 1, 0));
	}
		return true;
	}

	return false;
}

void Menu::Register()
{
	Ui::Pointer.x = PanelX + 220.0f;
	Ui::Pointer.y = ListY + 40.0f;

	// Virtual key code, 45 is Insert.
	gKey = Settings::Register("smn_menu_key", "45");

	// 36 is Home.
	gInfoKey = Settings::Register("smn_info_key", "36");

	gTheme = Settings::Register("smn_menu_theme", "0");
	gStyle = Settings::Register("smn_menu_style", "0");
	Settings::Register("smn_weapon_pictures", "0");
	gOverlay = Settings::Register("smn_active_cheats", "0");
	RegisterSections();
	for (auto &cheat : cheats)
		cheat.key = Settings::Register(cheat.keyName, "0");
	G::Engine.pfnAddCommand("smn_reset_cheats", ResetCheats);
	G::Engine.pfnAddCommand("smn_menu", Toggle);
	G::Engine.pfnAddCommand("smn_bots_menu", ShowBots);
}
