#include <Windows.h>

#include "global.hpp"
#include "hooks.hpp"
#include "quality.hpp"

#include "common/console_commands.hpp"
#include "player/raw_input.hpp"

#include "utils/mem_utils.hpp"

// The crash report shows its window in another program, which only needs that.
static bool gIsGame;

static void EntryMain(HINSTANCE hinstDLL, LPVOID lpReserved)
{
	//
	// When loading MadSimon using the CrashRpt.dll method, most data
	// is not yet ready.
	//
	// Therefore, during the loading stage we obtain the main available information
	// and set up deferred initialization via the HUD_Frame callback,
	// which is invoked when all data becomes available.
	//

	if (!InitCoreGlobals())
	{
		// B279: after one failed start the game always starts without the graphics card, where it can't work.
		// The next start uses it again.
		if (GetModuleHandleA("sw.dll"))
			RegSetKeyValueA(HKEY_CURRENT_USER, "Software\\Valve\\Cry of Fear\\Settings", "EngineDLL", REG_SZ, "hw.dll", sizeof("hw.dll"));

		OutputDebugStringA("Mad Simon XI: unknown hw.dll build, staying inactive.\n");
		return;
	}

	gIsGame = true;
	Quality::Init();
	ApplyCoreHooks();
}

BOOL APIENTRY DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved)
{
	switch (fdwReason)
	{
	case DLL_PROCESS_ATTACH:
		EntryMain(hinstDLL, lpReserved);
		break;

	case DLL_PROCESS_DETACH:
		if (gIsGame)
			RestoreHooks();
		break;
	}

	return TRUE;
}