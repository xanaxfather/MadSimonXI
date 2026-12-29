#include "main_menu.hpp"

#include "common/settings.hpp"
#include "core/global.hpp"
#include "fixes/patch.hpp"

//
// "Statistics" and "Co-op with bots" in the menu of the engine, which the game also shows when it is paused, and the
// Unlockables over the 3D menu instead of over a black picture.
//

using Fixes::Member;
using Fixes::Virtual;

namespace
{
	constexpr int SetVisible = 9, IsVisible = 10;
	constexpr uintptr_t EngineMenu = 0xB4; // CTaskbar::m_pGameMenu

	cvar_t *gStatistics, *gBackground, *gBots;
	BYTE *gClient, *gGameUI;

	MainMenu::Page gWanted;
	DWORD gWantedSince;

	void *Panel(uintptr_t offset)
	{
		const auto viewport = gClient ? *reinterpret_cast<void **>(gClient + 0x1B2600) : nullptr;
		return viewport ? Member<void *>(viewport, offset) : nullptr;
	}

	int &MenuMode() { return *reinterpret_cast<int *>(gClient + 0x542A68); } // 2 brings the pages back to the 3D menu

	void(__cdecl *orgUnlockables)();

	void Go(MainMenu::Page page)
	{
		gWanted = page;
		gWantedSince = GetTickCount();
		// As the game does it. Alone, "disconnect" would leave a window with an error behind.
		G::Engine.pfnClientCmd(G::Engine.GetMaxClients() > 1 ? "disconnect;maxplayers 1;deathmatch 0;map c_game_menu1" : "map c_game_menu1");
		MenuMode() = 2;
	}

	void __cdecl hkUnlockables()
	{
		if (gBackground->value > 0.0f)
			Go(MainMenu::PAGE_UNLOCKABLES);
		else
			orgUnlockables();
	}

	void Statistics_f()
	{
		if (gClient)
			Go(MainMenu::PAGE_STATISTICS);
	}

	// The game fills the screen around the page with black.
	void(__fastcall *orgShowUnlockables)(void *, int, bool);
	void(__thiscall *pfnPaintBackground)(void *, bool);

	void __fastcall hkShowUnlockables(void *page, int, bool is_shown)
	{
		if (is_shown)
			pfnPaintBackground(page, gBackground->value <= 0.0f || !MainMenu::Menu());
		orgShowUnlockables(page, 0, is_shown);
	}

	// The menu of the engine is made from GameMenu.res. The file stays as it is.
	int gEntries = -1; // Which ones it has
	int WantedEntries() { return (gStatistics->value > 0.0f ? 1 : 0) | (gBots->value > 0.0f ? 2 : 0); }

	void *(__fastcall *orgLoadMenu)(void *, int, void *);
	void(__fastcall *orgUpdateMenus)(void *);

	template <typename Result_t = void, typename... Args_t>
	Result_t Call(uintptr_t offset, void *object, Args_t... args)
	{
		return reinterpret_cast<Result_t(__thiscall *)(void *, Args_t...)>(gGameUI + offset)(object, args...);
	}

	void *__fastcall hkLoadMenu(void *taskbar, int, void *file)
	{
		gEntries = gStatistics && gBots ? WantedEntries() : 0;
		for (auto item = gEntries ? Call<void *>(0x735C4, file) : nullptr; item; item = Call<void *>(0x735D5, item))
		{
			const char *command = Call<const char *>(0x7383D, item, "command", "");
			if (!command || strcmp(command, "engine unlockablescmd"))
				continue;
			const auto add = [&](const char *label, const char *command)
				{
					if (const auto ours = Call<void *>(0x74077, item))
					{
						Call(0x73DAB, ours, "label", label);
						Call(0x73DAB, ours, "command", command);
						Call(0x7353E, ours, Call<void *>(0x735D5, item));
						Call(0x7353E, item, ours);
					}
				};
			if (gEntries & 1)
				add("Statistics (discard progress)", "engine smn_page_statistics");
			if (gEntries & 2)
				add("Co-op with bots", "engine smn_bots_menu");
			break;
		}
		return orgLoadMenu(taskbar, 0, file);
	}

	// The engine makes its menu before this is loaded, so it is made again, also when the option changes.
	void __fastcall hkUpdateMenus(void *taskbar)
	{
		if (gStatistics && gBots && gEntries != WantedEntries())
		{
			const auto old = Member<void *>(taskbar, EngineMenu);
			Call(0x3D157, taskbar);
			if (old && old != Member<void *>(taskbar, EngineMenu))
			{
				Call(0x5E262, old, false);
				Call(0x6097C, old);
			}
		}
		orgUpdateMenus(taskbar);
	}

	bool InstallEntry()
	{
		const Fixes::Module gameui(M::GetGameUI());
		const auto is = [&](uintptr_t offset, const char *bytes, size_t size) { return !memcmp(gameui.At<BYTE>(offset), bytes, size); };
		if (!is(0x3D824, "\x55\x8B\xEC\x83\xEC\x20\x89\x4D\xE4\x68\xF8", 11) || !is(0x3D1D7, "\x55\x8B\xEC\x83\xEC\x1C\x56\x89\x4D\xE8", 10)
			|| !is(0x3D157, "\x55\x8B\xEC\x83\xEC\x10\x89\x4D\xF4\x6A\x18", 11))
			return false;
		for (uintptr_t offset : { 0x735C4, 0x735D5, 0x7383D, 0x74077, 0x73DAB, 0x7353E, 0x5E262, 0x6097C })
			if (!is(offset, "\x55\x8B\xEC", 3))
				return false;
		gGameUI = gameui.At<BYTE>(0);
		return gameui.Hook(0x3D824, hkLoadMenu, &orgLoadMenu) && gameui.Hook(0x3D1D7, hkUpdateMenus, &orgUpdateMenus);
	}
}

void MainMenu::Register()
{
	gBackground = Settings::Register("smn_menu_background", "1");
	gBots = Settings::Register("smn_menu_bots", "1");
	G::Engine.pfnAddCommand(const_cast<char *>("smn_page_statistics"), Statistics_f);
}

bool MainMenu::Install()
{
	const Fixes::Module client(M::GetClient());
	pfnPaintBackground = reinterpret_cast<decltype(pfnPaintBackground)>(GetProcAddress(GetModuleHandleA("vgui.dll"), "?setPaintBackgroundEnabled@Panel@vgui@@UAEX_N@Z"));
	gStatistics = G::Engine.pfnGetCvarPointer("smn_menu_statistics");
	if (!pfnPaintBackground || !gStatistics || !gBackground
		|| memcmp(client.At<BYTE>(0x35B60), "\x55\x8B\xEC\x80\x7D\x08\x00\x56\x8B\xF1", 10) || memcmp(client.At<BYTE>(0x35950), "\x55\x8B\xEC\x56\x8B\x75\x08\x57", 8)
		|| memcmp(client.At<BYTE>(0x2D8D0), "\x55\x8B\xEC", 3) || memcmp(client.At<BYTE>(0x6E3B6), "\x83\xF8\x01\x7E\x0F\x68", 6))
		return false;
	gClient = client.At<BYTE>(0);
	return client.Hook(0x35B60, hkShowUnlockables, &orgShowUnlockables) && client.Hook(0x6E3B0, hkUnlockables, &orgUnlockables) && InstallEntry();
}

void *MainMenu::Menu()
{
	if (!P::cstate || *P::cstate != ca_active)
		return nullptr;
	const auto level = G::Engine.pfnGetLevelName();
	return level && strstr(level, "c_game_menu") ? Panel(0x1468) : nullptr;
}

void *MainMenu::Unlockables()
{
	if (!P::cstate || *P::cstate != ca_active)
		return nullptr;
	const auto page = Panel(0x1490);
	return page && Virtual<bool>(page, IsVisible) ? page : nullptr;
}

void MainMenu::CloseUnlockables()
{
	const auto page = Unlockables();
	if (!page)
		return;
	if (!Menu())
	{
		G::Engine.pfnClientCmd("disconnect");
		return;
	}
	// In the 3D menu there is only one way back. The game forgets it when the map was started otherwise.
	if (!MenuMode())
		MenuMode() = 2;
	reinterpret_cast<void(__thiscall *)(void *, int)>(gClient + 0x35950)(page, 50);
}

bool MainMenu::CloseBook()
{
	if (!P::cstate || *P::cstate != ca_active)
		return false;
	const auto book = Panel(0x1494);
	const auto signal = gClient + 0x1F060; // CBookMenu::ActionSignal
	if (!book || !Virtual<bool>(book, IsVisible) || memcmp(signal, "\x55\x8B\xEC\x8B\x45\x08\x83\xE8\x01", 9))
		return false;
	reinterpret_cast<void(__thiscall *)(void *, int)>(signal)(book, 3); // Its button with the cross
	return true;
}

bool MainMenu::IsWaiting(Page page)
{
	// The level is still the old one right after the command.
	if (gWanted != page || GetTickCount() - gWantedSince < 300 || !Menu() || P::gameui->IsGameUIActive())
		return false;
	gWanted = PAGE_NONE;
	return true;
}

void MainMenu::Frame()
{
	if (gWanted == PAGE_NONE)
		return;
	if (GetTickCount() - gWantedSince > 60000) // The map did not start
		gWanted = PAGE_NONE;
	const auto menu = Menu();
	if (menu && Virtual<bool>(menu, IsVisible) && IsWaiting(PAGE_UNLOCKABLES))
		reinterpret_cast<void(__thiscall *)(void *, int)>(gClient + 0x2D8D0)(menu, 7);
}
