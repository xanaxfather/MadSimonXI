#include "game_options.hpp"

#include "fixes/patch.hpp"

#include <type_traits>

// The tab shows the current values of the variables, not the ones written here.
static const char c_options[] =
	"VERSION 1.0 DESCRIPTION INFO_OPTIONS {"
	"\"smn_hl_movement\" { \"Half-Life movement\" { BOOL } { \"0\" } }"
	"\"smn_bhop_cap\" { \"Bunny hop speed cap\" { BOOL } { \"0\" } }"
	"\"smn_door_skip\" { \"Skip door fades\" { BOOL } { \"0\" } }"
	"\"smn_weapon_blood\" { \"Blood on every melee weapon\" { BOOL } { \"1\" } }"
	"\"smn_esc_closes\" { \"Esc closes keypads, padlocks and computers\" { BOOL } { \"1\" } }"
	"\"smn_hold_to_drop\" { \"Hold to drop items\" { BOOL } { \"0\" } }"
	"\"smn_pickup_notes\" { \"Show what was picked up\" { BOOL } { \"1\" } }"
	"\"smn_stack_sizes\" { \"Inventory: amounts of stacked items\" { BOOL } { \"1\" } }"
	"\"smn_ammo_counts\" { \"Inventory: ammunition of guns\" { BOOL } { \"1\" } }"
	"\"smn_healing_gauge\" { \"Inventory: syringe gauge\" { BOOL } { \"1\" } }"
	"\"smn_page_dots\" { \"Inventory: pages as dots\" { BOOL } { \"1\" } }"
	"\"smn_combine_hints\" { \"Inventory: mark what can be combined\" { BOOL } { \"1\" } }"
	"\"smn_pause_reading\" { \"Pause while reading\" { BOOL } { \"1\" } }"
	"\"smn_footsteps\" { \"Enhanced footsteps\" { BOOL } { \"1\" } }"
	"\"smn_step_reflections\" { \"Footstep reflections\" { BOOL } { \"1\" } }"
	"\"smn_weapon_obstruction\" { \"Lower weapon near walls\" { BOOL } { \"1\" } }"
	"\"smn_magazine_drops\" { \"Physical magazine drops\" { BOOL } { \"1\" } }"
	"\"smn_locked_doors\" { \"Remember locked doors\" { BOOL } { \"1\" } }"
	"\"smn_document_tools\" { \"Documents: search, sorting and new ones\" { BOOL } { \"1\" } }"
	"\"smn_quick_heal_key\" { \"Quick heal key\" { LIST \"None\" \"0\" \"H\" \"72\" \"Q\" \"81\" \"G\" \"71\" \"T\" \"84\" \"6\" \"54\" \"Mouse 4\" \"5\" \"Mouse 5\" \"6\" } { \"72\" } }"
	"\"smn_save_reminder\" { \"Remind me to save\" { LIST \"Never\" \"0\" \"After 10 minutes\" \"10\" \"After 15 minutes\" \"15\" \"After 20 minutes\" \"20\" \"After 30 minutes\" \"30\" } { \"15\" } }"
	"\"smn_save_hint_style\" { \"Way to the tape recorder\" { LIST \"Red smoke trail\" \"1\" \"Simon's words\" \"2\" \"Compass\" \"3\" } { \"1\" } }"
	"}";

constexpr size_t PageSize = 0xC0;
constexpr int TabWidth = 64; // 72 in the game, which has room for six tabs

static void *(__cdecl *pfnNew)(size_t);
static void *(__fastcall *pfnPage)(void *page, int, void *parent);
static void(__fastcall *pfnAddPage)(void *dialog, int, void *page, const char *title);
static void *(__fastcall *pfnGetSheet)(void *dialog);
static void(__fastcall *pfnSetTabWidth)(void *sheet, int, int width);
static bool(__fastcall *pfnReadFromBuffer)(void *description, int, char **buffer);
static void(__fastcall *pfnGatherValues)(void *options);
static void(__fastcall *pfnWriteToConfig)(void *description);
static void *(__fastcall *pfnFindChild)(void *panel, int, const char *name, bool is_recursive);
static void(__fastcall *pfnSetVisible)(void *panel, int, bool is_visible);
static void(__fastcall *pfnSetBounds)(void *panel, int, int x, int y, int w, int h);

static void *(__fastcall *orgDialog)(void *, int, void *);
static bool(__fastcall *orgInitFromFile)(void *, int, char *);
static void(__fastcall *orgSaveValues)(void **);

static bool gIsOurPage; // While our page is being made
static void *gDescription; // The list of options of our page

static void *__fastcall hkDialog(void *dialog, int, void *parent)
{
	orgDialog(dialog, 0, parent);

	if (auto page = pfnNew(PageSize))
	{
		gIsOurPage = true;
		pfnPage(page, 0, dialog);
		gIsOurPage = false;

		// The title is a picture that says "Advanced options". The list gets its place.
		if (auto title = pfnFindChild(page, 0, "ImagePanel1", false))
			pfnSetVisible(title, 0, false);
		if (auto list = pfnFindChild(page, 0, "PanelListPanel", false))
			pfnSetBounds(list, 0, 10, 10, 485, 302);

		pfnAddPage(dialog, 0, page, "Gameplay");
		pfnSetTabWidth(pfnGetSheet(dialog), 0, TabWidth);
	}

	return dialog;
}

static bool __fastcall hkInitFromFile(void *description, int, char *name)
{
	if (!gIsOurPage)
	{
		// An old page may have been at the same place.
		if (description == gDescription)
			gDescription = nullptr;

		return orgInitFromFile(description, 0, name);
	}

	char text[sizeof(c_options)];
	memcpy(text, c_options, sizeof(text));

	auto buffer = text;
	gDescription = description;
	return pfnReadFromBuffer(description, 0, &buffer);
}

// The game writes its options to user.scr. Ours have a file already, see settings.cpp.
static void __fastcall hkSaveValues(void **options)
{
	if (*options != gDescription || !gDescription)
		return orgSaveValues(options);

	pfnGatherValues(options);
	pfnWriteToConfig(gDescription);
}

bool GameOptions::Install()
{
	const Fixes::Module gameui(M::GetGameUI());

	// The call that makes the "Advanced" page. It is somewhere else in other builds.
	static constexpr BYTE c_call[] = { 0xE8, 0x1D, 0xCA, 0xFF, 0xFF, 0x89, 0x45, 0xCC };
	if (memcmp(gameui.At(0x4FC1E), c_call, sizeof(c_call)))
		return false;

	pfnNew = gameui.At<std::remove_pointer_t<decltype(pfnNew)>>(0xAD5F9);
	pfnPage = gameui.At<std::remove_pointer_t<decltype(pfnPage)>>(0x4C640);
	pfnAddPage = gameui.At<std::remove_pointer_t<decltype(pfnAddPage)>>(0x8C9DD);
	pfnGetSheet = gameui.At<std::remove_pointer_t<decltype(pfnGetSheet)>>(0x8C9A4);
	pfnSetTabWidth = gameui.At<std::remove_pointer_t<decltype(pfnSetTabWidth)>>(0xA952B);
	pfnReadFromBuffer = gameui.At<std::remove_pointer_t<decltype(pfnReadFromBuffer)>>(0x3AAC2);
	pfnGatherValues = gameui.At<std::remove_pointer_t<decltype(pfnGatherValues)>>(0x4CA0A);
	pfnWriteToConfig = gameui.At<std::remove_pointer_t<decltype(pfnWriteToConfig)>>(0x3AF5F);
	pfnFindChild = gameui.At<std::remove_pointer_t<decltype(pfnFindChild)>>(0x5ED82);
	pfnSetVisible = gameui.At<std::remove_pointer_t<decltype(pfnSetVisible)>>(0x5E262);
	pfnSetBounds = gameui.At<std::remove_pointer_t<decltype(pfnSetBounds)>>(0x5E17F);

	return gameui.Hook(0x4D3E4, hkInitFromFile, &orgInitFromFile)
		&& gameui.Hook(0x4D126, hkSaveValues, &orgSaveValues)
		&& gameui.Hook(0x4FA60, hkDialog, &orgDialog);
}
