#pragma once

#include <functional>
#include <string>
#include <vector>

#include "core/global.hpp"

namespace U::Catalog { struct Entry_t; }

// What the files of the menu share with each other.
namespace Menu
{
	struct Row_t
	{
		std::string label;
		std::string value;
		std::string help;

		std::function<void()> activate;      // Enter or click
		std::function<void(int dir)> adjust; // Left and right, optional

		bool is_toggle = false;
		bool is_on = false;
		const U::Catalog::Entry_t *entry = nullptr;
		const char *slider = nullptr;
		float low = 0, high = 0, step = 0;
		int tab = -1, page = -1;
	};

	enum Tab
	{
		TAB_PLAYER,
		TAB_WEAPONS,
		TAB_VIEW,
		TAB_ENTITY,
		TAB_SPAWN,
		TAB_POSITIONS,
		TAB_CHAOS,

		TAB_COUNT
	};

	inline constexpr const char *c_tabNames[TAB_COUNT] = { "Player", "Weapons", "View", "Entity", "Spawn", "Positions", "Chaos" };

	// Sizes for a 720 pixels high screen. The preview uses the same ones.

	inline constexpr float PanelX = 32.0f;
	inline constexpr float PanelWidth = 430.0f;
	inline constexpr float Pad = 16.0f;

	inline constexpr float TitleY = 18.0f;
	inline constexpr int TitleSize = 42;
	inline constexpr float TabsY = 78.0f;
	inline constexpr int TabSize = 14;

	inline constexpr int VisibleRows = 11;
	inline constexpr float RowHeight = 23.0f;

	inline constexpr float PanelY = 108.0f;
	inline constexpr float ListX = PanelX + Pad;
	inline constexpr float ListY = PanelY + 50.0f;
	inline constexpr float ListWidth = PanelWidth - Pad * 2;
	inline constexpr float ListHeight = VisibleRows * RowHeight + 8.0f;
	inline constexpr float HelpY = ListY + ListHeight + 12.0f;
	inline constexpr float PanelHeight = HelpY + 88.0f - PanelY;
	inline constexpr float HintY = PanelY + PanelHeight + 6.0f;

	// The categories of events come before these pages.
	enum ChaosPage
	{
		PAGE_TIMING = 100,
		PAGE_RULES,
	};

	enum PlayerPage
	{
		PAGE_NPC = 150,
		PAGE_INVENTORY = 200,
		PAGE_CLEAR, // One for each kind of items, asks before it is done
	};

	extern cvar_t *gKey, *gInfoKey;
	extern cvar_t *gBinding; // The key that is being chosen
	extern bool gWasRefused, gGlobal;
	extern cvar_t *gTheme, *gOverlay;
	extern cvar_t *BindingFor(const std::string &label);
	extern std::string KeyName(int key);
	extern std::vector<std::string> Active();
	extern void ResetCheats();

	extern int gTab, gRow, gScroll;
	extern std::string gSearch;
	extern int gPage; // The page that is open inside of a tab, or -1

	extern std::vector<Row_t> gRows;

	extern void SetTab(int tab);
	extern void SetRow(int row);
	extern void OpenPage(int page);
	extern void LeavePage();    // To the one that it was opened from
	extern int ParentOf(int page);
	extern void Use(int dir); // 0 for Enter and for a click on the label

	// Rows show values that can change at any time. Making them again for every
	// picture would be a waste, so it happens some times a second and after input.
	extern void BuildRows();
	extern void RefreshRows();
	extern void Invalidate();

	extern bool IsKey(cvar_t *cvar, WPARAM key);
	extern bool CanBind(WPARAM key);
	extern bool HasPages();
	extern std::string PageName();
}
