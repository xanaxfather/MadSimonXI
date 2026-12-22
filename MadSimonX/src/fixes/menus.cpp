#include "fixes.hpp"

#include "core/global.hpp"

#include "patch.hpp"

//
// Options in the main menu of the game opens a window of the engine's own menu, which
// comes up with it and stayed behind when the window closed: two main menus on top of
// each other. It goes away with the window now. (B397)
//

static void *gGameUI;
static DWORD gShown;
static bool gHidesWithDialog;

static bool(__fastcall *pfnIsActive)(void *);
static void(__fastcall *pfnHide)(void *);

static int(__fastcall *orgActivate)(void *);

static int __fastcall hkActivate(void *gameui)
{
	if (!pfnIsActive(gameui))
	{
		gShown = GetTickCount();
		gHidesWithDialog = false;
	}
	return orgActivate(gameui);
}

// Only the main menu of the game opens windows this way, right after the engine's menu.
static void(__fastcall *orgOpenDialog)(void *, int, int);

static void __fastcall hkOpenDialog(void *gameui, int, int dialog)
{
	constexpr int OPTIONS = 2;

	gGameUI = gameui;
	gHidesWithDialog = dialog == OPTIONS && GetTickCount() - gShown < 100;
	orgOpenDialog(gameui, 0, dialog);
}

static void(__fastcall *orgCloseOptions)(void *);

static void __fastcall hkCloseOptions(void *dialog)
{
	orgCloseOptions(dialog);

	if (gHidesWithDialog && gGameUI)
		pfnHide(gGameUI);
	gHidesWithDialog = false;
}

bool Fixes::InstallMenus()
{
	const Module gameui(M::GetGameUI());

	if (memcmp(gameui.At<BYTE>(0x31434), "\x55\x8B\xEC\x51\x89\x4D\xFC\x8B\x45\xFC\x33\xC9", 12) || memcmp(gameui.At<BYTE>(0x31509), "\x55\x8B\xEC\x83\xEC\x08\x89\x4D\xF8\xA1", 10)
		|| memcmp(gameui.At<BYTE>(0x31388), "\x55\x8B\xEC\x83\xEC\x08\x89\x4D\xFC", 9) || memcmp(gameui.At<BYTE>(0x31463), "\x55\x8B\xEC\x51\x89\x4D\xFC", 7)
		|| memcmp(gameui.At<BYTE>(0x4FD94), "\x55\x8B\xEC\x51\x89\x4D\xFC", 7))
		return false;

	pfnIsActive = reinterpret_cast<decltype(pfnIsActive)>(gameui.At<BYTE>(0x31434));
	pfnHide = reinterpret_cast<decltype(pfnHide)>(gameui.At<BYTE>(0x31509));

	return gameui.Hook(0x31463, hkActivate, &orgActivate) && gameui.Hook(0x31388, hkOpenDialog, &orgOpenDialog)
		&& gameui.Hook(0x4FD94, hkCloseOptions, &orgCloseOptions);
}
