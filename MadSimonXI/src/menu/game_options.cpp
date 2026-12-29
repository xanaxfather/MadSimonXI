#include "game_options.hpp"

#include "fixes/patch.hpp"

#include <cmath>
#include <type_traits>

// The tab shows the current values of the variables, not the ones written here.
static const char c_options[] =
	"VERSION 1.0 DESCRIPTION INFO_OPTIONS {"
	"\"smn_hud_size\" { \"HUD size\" { LIST \"Original\" \"1\" \"Automatic\" \"0\" \"125%\" \"1.25\" \"150%\" \"1.5\" \"175%\" \"1.75\" \"200%\" \"2\" \"250%\" \"2.5\" \"300%\" \"3\" } { \"1\" } }"
	"\"m_rawinput\" { \"Raw mouse input\" { BOOL } { \"0\" } }"
	"\"smn_ambient_occlusion\" { \"Ambient occlusion\" { LIST \"Off\" \"0\" \"Weak\" \"50\" \"Normal\" \"100\" \"Strong\" \"200\" \"Very strong\" \"300\" } { \"100\" } }"
	"\"smn_better_light\" { \"Better lighting\" { BOOL } { \"1\" } }"
	"\"smn_better_flashlight\" { \"Better flashlight\" { BOOL } { \"1\" } }"
	"\"smn_flashlight_shadows\" { \"Flashlight shadows\" { BOOL } { \"1\" } }"
	"\"smn_lamp_shadows\" { \"Shadows of lamps\" { BOOL } { \"1\" } }"
	"\"smn_better_water\" { \"Better water and reflections\" { BOOL } { \"1\" } }"
	"\"smn_soft_smoke\" { \"Soft smoke and fog\" { BOOL } { \"1\" } }"
	"\"smn_smooth_monsters\" { \"Smooth monsters and doors\" { BOOL } { \"1\" } }"
	"\"smn_antialiasing\" { \"Smooth edges (antialiasing)\" { BOOL } { \"1\" } }"
	"\"smn_wet_surfaces\" { \"Wet ground in rain and snow\" { LIST \"Off\" \"0\" \"Weak\" \"0.5\" \"Normal\" \"1\" \"Strong\" \"1.6\" } { \"1\" } }"
	"\"smn_shiny_materials\" { \"Shiny materials and wet blood\" { BOOL } { \"1\" } }"
	"\"smn_better_rain\" { \"Better rain\" { BOOL } { \"1\" } }"
	"\"smn_rain_drops\" { \"Rain drops on the screen\" { BOOL } { \"1\" } }"
	"\"smn_eyes\" { \"Eyes in the dark\" { LIST \"Off\" \"0\" \"Weak\" \"0.5\" \"Normal\" \"1\" \"Strong\" \"2\" } { \"1\" } }"
	"\"smn_smooth_sky\" { \"Smooth sky above\" { BOOL } { \"1\" } }"
	"\"smn_light_shafts\" { \"Light shafts\" { LIST \"Off\" \"0\" \"Weak\" \"0.5\" \"Normal\" \"1\" \"Strong\" \"2\" } { \"1\" } }"
	"\"smn_better_fog\" { \"Better fog\" { LIST \"Off\" \"0\" \"Weak\" \"0.5\" \"Normal\" \"1\" \"Strong\" \"2\" } { \"1\" } }"
	"\"smn_better_fire\" { \"Better muzzle flashes and fire\" { BOOL } { \"1\" } }"
	"\"smn_smooth_gradients\" { \"Smooth dark gradients\" { BOOL } { \"1\" } }"
	"\"smn_bloom\" { \"Bloom\" { LIST \"Off\" \"0\" \"Weak\" \"0.5\" \"Normal\" \"1\" \"Strong\" \"2\" } { \"1\" } }"
	"\"smn_contrast\" { \"Better contrast\" { LIST \"Off\" \"0\" \"Weak\" \"0.5\" \"Normal\" \"1\" \"Strong\" \"2\" } { \"1\" } }"
	"\"smn_more_decals\" { \"Blood and bullet holes\" { LIST \"Original\" \"0\" \"More\" \"1\" \"A lot\" \"2\" } { \"1\" } }"
	"\"smn_motion_blur\" { \"Motion blur\" { LIST \"Off\" \"0\" \"Weak\" \"0.5\" \"Normal\" \"1\" \"Strong\" \"2\" } { \"0\" } }"
	"\"smn_depth_of_field\" { \"Depth of field\" { LIST \"Off\" \"0\" \"Weak\" \"1\" \"Normal\" \"1.5\" \"Strong\" \"2.5\" } { \"0\" } }"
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
	"\"smn_room_echo\" { \"Room echo\" { LIST \"Off\" \"0\" \"Weak\" \"0.5\" \"Normal\" \"1\" \"Strong\" \"1.6\" } { \"1\" } }"
	"\"smn_muffled_sounds\" { \"Muffled sounds behind walls\" { LIST \"Off\" \"0\" \"Weak\" \"0.6\" \"Normal\" \"1\" \"Strong\" \"1.4\" } { \"1\" } }"
	"\"smn_footsteps\" { \"Enhanced footsteps\" { BOOL } { \"1\" } }"
	"\"smn_step_reflections\" { \"Footstep reflections\" { BOOL } { \"1\" } }"
	"\"smn_hit_feedback\" { \"Hit feedback\" { LIST \"Off\" \"0\" \"Weak\" \"1\" \"Normal\" \"2\" \"Strong\" \"3\" } { \"2\" } }"
	"\"smn_input_buffer\" { \"Keep buttons that were pressed too early\" { BOOL } { \"1\" } }"
	"\"smn_ghost\" { \"Race against your ghost\" { BOOL } { \"0\" } }"
	"\"smn_pad\" { \"Controller\" { BOOL } { \"1\" } }"
	"\"smn_pad_speed\" { \"Controller: turning speed\" { LIST \"Slowest\" \"0.5\" \"Slow\" \"0.75\" \"Normal\" \"1\" \"Fast\" \"1.35\" \"Fastest\" \"1.8\" } { \"1\" } }"
	"\"smn_pad_invert\" { \"Controller: up and down swapped\" { BOOL } { \"0\" } }"
	"\"smn_pad_aim_help\" { \"Controller: slower over enemies\" { BOOL } { \"1\" } }"
	"\"smn_pad_rumble\" { \"Controller: vibration\" { LIST \"Off\" \"0\" \"Weak\" \"0.5\" \"Normal\" \"1\" \"Strong\" \"1.6\" } { \"1\" } }"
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
static void(__fastcall *pfnEnableApply)(void *dialog, int, bool is_enabled);
static void *(__fastcall *pfnFindChild)(void *panel, int, const char *name, bool is_recursive);
static void(__fastcall *pfnSetVisible)(void *panel, int, bool is_visible);
static void(__fastcall *pfnSetBounds)(void *panel, int, int x, int y, int w, int h);

static void *(__fastcall *orgDialog)(void *, int, void *);
static bool(__fastcall *orgInitFromFile)(void *, int, char *);
static void(__fastcall *orgSaveValues)(void **);

static bool gIsOurPage; // While our page is being made
static void *gDescription; // The list of options of our page
static void *gDialog;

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
		gDialog = dialog;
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

	// The function of the game takes the value of a list for the number of a row, and saved
	// another one or nothing.
	using Fixes::Member;
	for (auto option = Member<BYTE *>(gDescription, 4); option; option = Member<BYTE *>(option, 0x2CC))
		G::Engine.Cvar_SetValue(&Member<char>(option, 0x74), Member<float>(option, 0x2C4));
}

// A page has to say that something was changed, and this kind never does: "Apply" stayed
// gray. It can always be clicked now.
static void(__fastcall *orgActivate)(void *);
static void(__fastcall *orgOnCommand)(void *, int, const char *);

static void __fastcall hkActivate(void *dialog)
{
	orgActivate(dialog);
	if (dialog == gDialog)
		pfnEnableApply(dialog, 0, true);
}

static void __fastcall hkOnCommand(void *dialog, int, const char *command)
{
	orgOnCommand(dialog, 0, command);
	if (dialog == gDialog && !_stricmp(command, "Apply"))
		pfnEnableApply(dialog, 0, true);
}

// The game shows the row whose number is the value of the option. That fits its own lists,
// "Off" 0 and "On" 1, but it called "Automatic" 0 "Original", and OK then saved that.
struct Choice_t
{
	char text[128], value[256];
	Choice_t *next;
};

static void(__fastcall *orgReadValues)(void *, int, const char *);

static void __fastcall hkReadValues(void *description, int, const char *file)
{
	using Fixes::Member;
	constexpr int LIST = 3;

	orgReadValues(description, 0, file);
	if (description != gDescription || !gDescription)
		return;

	for (auto option = Member<BYTE *>(description, 4); option; option = Member<BYTE *>(option, 0x2CC))
	{
		if (Member<int>(option, 0x70) != LIST)
			continue;

		int row = 0;
		const float value = Member<float>(option, 0x2C4);
		auto last = &Member<Choice_t *>(option, 0x1B4);
		auto choice = *last;
		for (; choice && fabsf(static_cast<float>(atof(choice->value)) - value) > 0.001f; choice = choice->next)
		{
			last = &choice->next;
			row++;
		}

		// One from the console gets a row of its own, or the game would save the first row.
		if (!choice && (*last = static_cast<Choice_t *>(pfnNew(sizeof(Choice_t)))))
		{
			**last = {};
			sprintf_s((*last)->text, "%g", value);
			strcpy_s((*last)->value, (*last)->text);
		}
		Member<float>(option, 0x240) = static_cast<float>(row);
	}
}

// One notch of the mouse wheel moved the list by half a row.
static void(__fastcall *orgOnWheel)(void *, int, int);

static void __fastcall hkOnWheel(void *list, int, int notches)
{
	orgOnWheel(list, 0, notches * 5);
}

// The game rounds down to whole notches, and a wheel that scrolls finely never made one.
bool GameOptions::ProcessWheel(UINT msg, WPARAM &wParam)
{
	static int rest;

	if (msg != WM_MOUSEWHEEL)
		return false;

	const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
	if ((delta < 0) != (rest < 0))
		rest = 0;
	rest += delta;

	const int notches = rest / WHEEL_DELTA;
	rest -= notches * WHEEL_DELTA;
	wParam = MAKEWPARAM(LOWORD(wParam), static_cast<WORD>(static_cast<short>(notches * WHEEL_DELTA)));
	return notches == 0;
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
	pfnEnableApply = gameui.At<std::remove_pointer_t<decltype(pfnEnableApply)>>(0x8CE6B);
	pfnFindChild = gameui.At<std::remove_pointer_t<decltype(pfnFindChild)>>(0x5ED82);
	pfnSetVisible = gameui.At<std::remove_pointer_t<decltype(pfnSetVisible)>>(0x5E262);
	pfnSetBounds = gameui.At<std::remove_pointer_t<decltype(pfnSetBounds)>>(0x5E17F);

	if (!memcmp(gameui.At(0x47452), "\x55\x8B\xEC\x83\xEC\x08\x89\x4D\xF8", 9))
		gameui.Hook(0x47452, hkOnWheel, &orgOnWheel);
	if (!memcmp(gameui.At(0x3AFF8), "\x55\x8B\xEC\x81\xEC\x0C\x04\x00\x00", 9))
		gameui.Hook(0x3AFF8, hkReadValues, &orgReadValues);

	if (!memcmp(gameui.At(0x4FD49), "\x55\x8B\xEC\x51\x89\x4D\xFC", 7) && !memcmp(gameui.At(0x8CB68), "\x55\x8B\xEC\x51\x89\x4D\xFC", 7))
	{
		gameui.Hook(0x4FD49, hkActivate, &orgActivate);
		gameui.Hook(0x8CB68, hkOnCommand, &orgOnCommand);
	}

	return gameui.Hook(0x4D3E4, hkInitFromFile, &orgInitFromFile)
		&& gameui.Hook(0x4D126, hkSaveValues, &orgSaveValues)
		&& gameui.Hook(0x4FA60, hkDialog, &orgDialog);
}
