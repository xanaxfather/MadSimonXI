#pragma once

#include <functional>
#include <string>
#include <vector>

#include "core/global.hpp"
#include "common/ui.hpp"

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
		int tab = -1, page = -1; // Where it belongs, if that is not the open page
		bool is_pinned = false;

		int section = -1; // The row is the heading of a category that can be folded
		bool is_open = false, is_inside = false;
		int inside = 0; // How many rows the category has
		bool has_color = false;
		Color color;
		std::string preview; // A large picture beside the menu
	};

	enum Tab
	{
		TAB_FAVORITES,
		TAB_PLAYER,
		TAB_WEAPONS,
		TAB_SPAWN,
		TAB_ENTITY,
		TAB_WORLD,
		TAB_CAMERA,
		TAB_CHAOS,
		TAB_SETUP,

		TAB_COUNT
	};

	inline constexpr const char *c_tabNames[TAB_COUNT] = { "Favorites", "Player", "Weapons", "Spawn", "Entity", "World", "Camera", "Chaos", "Setup" };

	// Sizes for a 720 pixels high screen. The preview uses the same ones.

	inline constexpr float PanelX = 32.0f;
	inline constexpr float PanelWidth = 492.0f;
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

	enum OtherPage
	{
		PAGE_CHAPTERS = 250,
		PAGE_MAPS,
		PAGE_ENDINGS, PAGE_ROUTE, // five route pages
		PAGE_BOTS = 260,
		PAGE_CONTENT = 280, // What the player has added
		PAGE_SOUNDS, PAGE_OUTFITS,
		PAGE_PRESENCE,
		PAGE_PRESETS = 300,
		PAGE_PRESET, // One for each
	};

	extern cvar_t *gKey, *gInfoKey, *gMarkKey;
	extern cvar_t *gBinding; // The key that is being chosen
	extern bool gWasRefused, gGlobal;
	extern cvar_t *gTheme, *gStyle, *gOverlay;
	extern cvar_t *BindingFor(const std::string &label);
	extern std::string KeyName(int key);
	extern std::vector<std::string> Active();
	extern void ResetCheats();

	extern int gTab, gRow, gScroll;
	extern Ui::Scroller gScroller;
	extern std::string gSearch;
	extern int gPage; // The page that is open inside of a tab, or -1

	extern std::string *gTyping; // A name that is being typed
	extern std::function<void()> gTyped; // It is finished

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
	extern std::vector<Row_t> CollectRows(int tab, int page, const std::string &search = ""); // Of any page, without headings

	// Favorites
	extern void AddFavorites();
	extern void MarkFavorites();
	extern bool CanPin(const Row_t &row);
	extern void TogglePin();

	void DrawStory(float x, float y, Color accent);
	extern void DrawPresence(float x, float y, float width); // The card on Discord

	// The look with the rounded window. It shows the same rows.
	extern bool IsGlass();
	extern void DrawGlass(float opacity);
	extern void PrepareGlass();
	extern int Columns(); // More than one where rows are tiles
	extern int VisibleLines();
	extern float GlassWidth(const std::string &text, float size, bool is_bold = false);
	extern void GlassText(float x, float y, const std::string &text, float size, const Color &c, bool is_bold = false, float width = 0.0f);
	extern void FaceText(float x, float y, const std::string &text, float size, const Color &c, int face, float width = 0.0f); // 0: as long as it is
	extern float FaceWidth(const std::string &text, float size, int face);
	extern float GlassParagraph(float x, float y, const std::string &text, float size, const Color &c, float width, int lines);

	extern Color Accent();
	extern bool DrawSpawnModel(const U::Catalog::Entry_t &entry, float x, float y, float size);
	extern bool CycleSkin(const U::Catalog::Entry_t &entry, int direction);
	extern std::string PreviewName(const Row_t &row);
	extern std::string PreviewSource();
	extern std::string PreviewStory(); // Empty if its pack tells nothing about it
	extern void RefreshRows();
	extern void Invalidate();

	extern bool IsKey(cvar_t *cvar, WPARAM key);
	extern bool CanBind(WPARAM key);
	extern bool HasPages();
	extern void RegisterSections();
	extern std::string PageName();
}
