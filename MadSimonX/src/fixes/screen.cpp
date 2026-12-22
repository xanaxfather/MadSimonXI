#include "fixes.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <format>
#include <vector>

#include "core/global.hpp"
#include "core/quality.hpp"
#include "utils/gfx.hpp"
#include "utils/rendering.hpp"

#include "patch.hpp"

using Fixes::Member;

//
// A new screen size or window mode closed the whole engine and started it again, which
// could also crash. The window and everything that is loaded can stay: only the size of
// the window changes, and what the game laid out for the old size is made again. The way
// is the one of ReCoF (B307).
//

static BYTE *gEngine, *gClient;

template <typename T, typename... Args>
static T Virtual(void *object, int index, Args... args)
{
	return reinterpret_cast<T(__thiscall *)(void *, Args...)>((*static_cast<void ***>(object))[index])(object, args...);
}

struct Mode_t
{
	int width, height, bits;
};

// The engine's object for the screen
constexpr uintptr_t MODES = 0x4, MODE_COUNT = 0x190, MODE_NOW = 0x194, IS_WINDOWED = 0x1B8;

// The registry of the engine
constexpr int READ_NUMBER = 2, WRITE_NUMBER = 3;

static int ReadNumber(const char *name)
{
	return Virtual<int>(*reinterpret_cast<void **>(gEngine + 0x1C5E40), READ_NUMBER, name, 0);
}

static void WriteNumber(const char *name, int value)
{
	Virtual<void>(*reinterpret_cast<void **>(gEngine + 0x1C5E40), WRITE_NUMBER, name, value);
}

// A window without a frame. The engine only knows windows and the full screen.
static bool gIsBorderless, gWantsBorderless;

static void Say(const char *text)
{
	G::Engine.Con_Printf("%s\n", text);
	G::Engine.pfnCenterPrint(text);
}

static void SetMode(void *screen, int mode, bool is_windowed)
{
	const HWND window = P::game->GetMainWindow();

	// Back to the size of the desktop
	if (!Member<bool>(screen, IS_WINDOWED) && is_windowed)
		ChangeDisplaySettingsA(nullptr, 0);

	Member<int>(screen, MODE_NOW) = mode;
	Member<bool>(screen, IS_WINDOWED) = is_windowed;

	LONG style = GetWindowLongA(window, GWL_STYLE) & ~WS_OVERLAPPEDWINDOW;
	if (is_windowed && !gWantsBorderless)
		style |= WS_OVERLAPPEDWINDOW & ~(WS_THICKFRAME | WS_MAXIMIZEBOX);
	SetWindowLongA(window, GWL_STYLE, style);
	SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);

	// What the engine does as well when the player comes back with Alt+Tab
	reinterpret_cast<void(__thiscall *)(void *)>(gEngine + 0xF64B4)(screen);

	const auto video = reinterpret_cast<int *>(gEngine + 0xAFC380);
	video[14] = video[7]; // The console has the size of the picture.
	video[15] = video[8];
	video[11] = 1; // The view has to be measured again.
}

static void RebuildClient()
{
	constexpr int SET_VISIBLE = 9, IS_VISIBLE = 10, SET_PARENT = 16, REMOVE_CHILD = 19;

	const auto info = reinterpret_cast<SCREENINFO *>(gClient + 0x18F42C);
	info->iSize = sizeof(*info);
	G::Engine.pfnGetScreenInfo(info);
	U::Draw::OnNewSize();

	// The panels of the game take their places when they are made. The old ones are only
	// hidden, as the library keeps pointers to the one with the mouse.
	const auto root = reinterpret_cast<void *(__cdecl *)()>(gClient + 0x988E0)();
	auto &viewport = *reinterpret_cast<void **>(gClient + 0x1B2600);
	if (root && viewport)
	{
		constexpr uintptr_t GAME_OVER = 0x1474, MAP_TO_RESTART = 0xDC, MAP_SIZE = 256;
		void *old_game_over = Member<void *>(viewport, GAME_OVER);
		const bool is_game_over = old_game_over && Virtual<bool>(old_game_over, IS_VISIBLE);

		Virtual<void>(root, REMOVE_CHILD, viewport);
		Virtual<void>(viewport, SET_VISIBLE, false);

		const auto memory = reinterpret_cast<void *(__cdecl *)(size_t)>(gClient + 0xA4DC0)(0x14A8);
		viewport = reinterpret_cast<void *(__thiscall *)(void *, int, int, int, int)>(gClient + 0xA4010)(memory, 0, 0, info->iWidth, info->iHeight);
		Virtual<void>(viewport, SET_PARENT, root);
		reinterpret_cast<void(__thiscall *)(void *)>(gClient + 0xA91B0)(viewport);

		// The game shows this menu only once, when Simon dies.
		if (void *game_over = Member<void *>(viewport, GAME_OVER); game_over && old_game_over)
		{
			memcpy(&Member<char>(game_over, MAP_TO_RESTART), &Member<char>(old_game_over, MAP_TO_RESTART), MAP_SIZE);

			if (is_game_over)
			{
				// Its music plays already.
				int &is_silent = *reinterpret_cast<int *>(gClient + 0x5593C4);
				const int before = is_silent;
				is_silent = 1;
				Virtual<void>(game_over, SET_VISIBLE, true);
				is_silent = before;
			}
		}
	}

	// The copy of the picture for the effects of the game
	const int copy = *reinterpret_cast<int *>(gClient + 0x4CD4FC);
	if (copy && U::Gfx::IsReady() && reinterpret_cast<int(__cdecl *)()>(gClient + 0x5E710)())
	{
		constexpr GLenum RECTANGLE = 0x84F5;
		U::Gfx::gl.PushAttrib(GL_TEXTURE_BIT);
		U::Gfx::gl.BindTexture(RECTANGLE, copy);
		U::Gfx::gl.TexImage2D(RECTANGLE, 0, 3, info->iWidth, info->iHeight, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
		U::Gfx::gl.PopAttrib();
	}

	// And the ones for its water
	if (reinterpret_cast<bool(__thiscall *)(void *)>(gClient + 0x89830)(gClient + 0x545118)
		&& reinterpret_cast<bool(__thiscall *)(void *)>(gClient + 0x86570)(gClient + 0x545050))
		reinterpret_cast<void(__thiscall *)(void *)>(gClient + 0x86890)(gClient + 0x545078);
}

// The new panels know nothing about the game in progress. The restart saved and loaded it,
// and so does this, but only if it may be saved: an older quick save is never loaded.
static void ReloadGame()
{
	auto &may_save = *reinterpret_cast<int *>(gEngine + 0x6C9F1C);

	const int before = may_save;
	may_save = 1;
	if (reinterpret_cast<int(__cdecl *)()>(gEngine + 0x822E7)())
		G::Engine.pfnClientCmd(const_cast<char *>("save quick\nload quick\n"));
	else
		may_save = before;
}

// The engine takes only modes of these shapes, and forgets any other one when it starts.
static bool IsKnownToEngine(int w, int h)
{
	return w * 9 == h * 16 || w * 3 == h * 4 || w * 4 == h * 5 || w * 5 == h * 8;
}

constexpr int MAX_MODES = 32;

// Every size that the graphics card offers, 21:9 and 1366x768 as well. (B245, B556)
static void ListModes(void *screen)
{
	const auto modes = &Member<Mode_t>(screen, MODES);
	int &count = Member<int>(screen, MODE_COUNT), &current = Member<int>(screen, MODE_NOW);
	if (count <= 0 || count > MAX_MODES || current < 0 || current >= count)
		return;

	const Mode_t now = modes[current];
	std::vector<Mode_t> all(modes, modes + count);

	const auto add = [&](int w, int h)
	{
		if (w >= 640 && h >= 480 && std::none_of(all.begin(), all.end(), [&](const Mode_t &m) { return m.width == w && m.height == h; }))
			all.push_back({ w, h, now.bits });
	};

	DEVMODEA mode = {};
	mode.dmSize = sizeof(mode);
	for (int i = 0; EnumDisplaySettingsA(nullptr, i, &mode); i++)
	{
		if (mode.dmBitsPerPel == 32)
			add(mode.dmPelsWidth, mode.dmPelsHeight);
	}
	if (EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &mode))
		add(mode.dmPelsWidth, mode.dmPelsHeight);

	std::sort(all.begin(), all.end(), [](const Mode_t &a, const Mode_t &b) { return a.width != b.width ? a.width < b.width : a.height < b.height; });

	const auto is_now = [&](const Mode_t &m) { return m.width == now.width && m.height == now.height; };

	// There is no room for more. The small ones are missed the least.
	for (size_t i = 0; all.size() > MAX_MODES; )
	{
		if (is_now(all[i]))
			i++;
		else
			all.erase(all.begin() + i);
	}

	std::copy(all.begin(), all.end(), modes);
	count = static_cast<int>(all.size());
	current = static_cast<int>(std::find_if(all.begin(), all.end(), is_now) - all.begin());
}

static void ScreenMode_f()
{
	const auto screen = *reinterpret_cast<void **>(gEngine + 0x79A848);
	if (!screen)
		return;

	// "start <width> <height> <borderless>": what the engine could not do by itself.
	const bool is_start = G::Engine.Cmd_Argc() == 5;

	const bool is_windowed = ReadNumber("ScreenWindowed") != 0;
	int width = is_start ? atoi(G::Engine.Cmd_Argv(2)) : ReadNumber("ScreenWidth");
	int height = is_start ? atoi(G::Engine.Cmd_Argv(3)) : ReadNumber("ScreenHeight");
	if (is_start)
		gWantsBorderless = atoi(G::Engine.Cmd_Argv(4)) != 0;
	gWantsBorderless = gWantsBorderless && is_windowed;

	// As at the start: a window is never larger than the desktop.
	if (is_windowed)
	{
		width = min(width, GetSystemMetrics(SM_CXSCREEN));
		height = min(height, GetSystemMetrics(SM_CYSCREEN));
	}

	const auto modes = &Member<Mode_t>(screen, MODES);
	const Mode_t &now = modes[Member<int>(screen, MODE_NOW)];
	if (now.width == width && now.height == height && Member<bool>(screen, IS_WINDOWED) == is_windowed && gIsBorderless == gWantsBorderless)
		return;

	if (Quality::IsOn())
	{
		Say("Max Quality always uses the size of your screen.");
		return;
	}

	int &count = Member<int>(screen, MODE_COUNT);
	int mode = static_cast<int>(std::find_if(modes, modes + count, [&](const Mode_t &m) { return m.width == width && m.height == height; }) - modes);
	if (mode == count && is_windowed && width >= 640 && height >= 480)
	{
		// A window can have any size.
		mode = count < MAX_MODES ? count++ : 0;
		modes[mode] = { width, height, 32 };
	}
	if (mode == count)
	{
		Say("The new screen mode is saved. Start the game again to use it.");
		return;
	}

	SetMode(screen, mode, is_windowed);
	gIsBorderless = gWantsBorderless;

	// For the next start. Names of our own, so that the game works without us as well.
	const bool is_special = gIsBorderless || !IsKnownToEngine(width, height);
	WriteNumber("MadSimonWidth", is_special ? width : 0);
	WriteNumber("MadSimonHeight", is_special ? height : 0);
	WriteNumber("MadSimonBorderless", gIsBorderless);

	RebuildClient();
	if (!is_start)
		ReloadGame();
}

// The Video page writes the new mode with commands that still wait at this point, and
// then calls this. So the change waits in the same line.
static void(__cdecl *orgRestart)();

static void __cdecl hkRestart()
{
	G::Engine.pfnClientCmd(const_cast<char *>("smn_screen_mode\n"));
}

//
// The page compares with the mode it was opened with, so it ignored the way back. And its
// window could be outside of a smaller screen.
//

constexpr uintptr_t WINDOW_LIST = 0x1E8;

static BYTE *gPages;

static bool WantsBorderless(void *page)
{
	constexpr int GET_TEXT = 137;

	char text[256] = "";
	if (void *list = Member<void *>(page, WINDOW_LIST))
		Virtual<void>(list, GET_TEXT, static_cast<char *>(text), 256);
	return !strcmp(text, "Borderless window");
}

// The list has "Run in a window" and "Full screen".
static void(__fastcall *orgShowWindowMode)(void *);

static void __fastcall hkShowWindowMode(void *page)
{
	void *list = Member<void *>(page, WINDOW_LIST);

	if (list && reinterpret_cast<int(__thiscall *)(void *)>(gPages + 0x7B84B)(list) == 2)
	{
		reinterpret_cast<int(__thiscall *)(void *, const char *, void *)>(gPages + 0x7B46E)(list, "Borderless window", nullptr);
		reinterpret_cast<void(__thiscall *)(void *, int)>(gPages + 0x7B443)(list, 3);
	}

	orgShowWindowMode(page);

	if (list && gIsBorderless)
		reinterpret_cast<void(__thiscall *)(void *, int)>(gPages + 0x7B89B)(list, 2);
}

// Both kinds of windows are the same for the page, so it did not turn on Apply.
static void(__fastcall *orgTextChanged)(void *, int, void *, const char *);

static void __fastcall hkTextChanged(void *page, int, void *panel, const char *text)
{
	orgTextChanged(page, 0, panel, text);

	if (panel && panel == Member<void *>(page, WINDOW_LIST) && WantsBorderless(page) != gIsBorderless)
		reinterpret_cast<void(__thiscall *)(void *)>(gPages + 0x57671)(page);
}

// Only 16:9 and 16:10 were wide, and 21:9 was in neither of the two lists.
static bool(__cdecl *orgIsWide)(int, int);

static bool __cdecl hkIsWide(int width, int height)
{
	return width * 10 > height * 14;
}

static void(__fastcall *orgApply)(void *, int, bool);

static void __fastcall hkApply(void *page, int, bool always)
{
	constexpr uintptr_t OLD = 0xB8, NEW = 0x148, SIZE_OF_BOTH = 0x90;
	constexpr int SET_POS = 2, GET_POS = 3, GET_SIZE = 5, GET_PARENT = 19, IS_POPUP = 23;

	gWantsBorderless = WantsBorderless(page);
	orgApply(page, 0, always || gWantsBorderless != gIsBorderless);
	memcpy(&Member<BYTE>(page, OLD), &Member<BYTE>(page, NEW), SIZE_OF_BOTH);

	if (Quality::IsOn())
		return;

	const auto create = reinterpret_cast<void *(*)(const char *, int *)>(GetProcAddress(GetModuleHandleA("vgui2.dll"), "CreateInterface"));
	const auto panels = create ? create("VGUI_Panel007", nullptr) : nullptr;
	if (!panels)
		return;

	auto window = Virtual<unsigned>(page, 0);
	while (window && !Virtual<bool>(panels, IS_POPUP, window))
		window = Virtual<unsigned>(panels, GET_PARENT, window);
	if (!window)
		return;

	const Mode_t &mode = Member<Mode_t>(page, NEW);
	int x = 0, y = 0, w = 0, h = 0;
	Virtual<void>(panels, GET_POS, window, &x, &y);
	Virtual<void>(panels, GET_SIZE, window, &w, &h);
	if (x + w > mode.width || y + h > mode.height)
		Virtual<void>(panels, SET_POS, window, max(0, (mode.width - w) / 2), max(0, (mode.height - h) / 2));
}

// "Note: changing video options will cause the game to exit and restart."
static void(__fastcall *orgResetPage)(void *);

static void __fastcall hkResetPage(void *page)
{
	orgResetPage(page);

	const auto gameui = reinterpret_cast<BYTE *>(GetModuleHandleA("GameUI.dll"));
	if (void *note = reinterpret_cast<void *(__thiscall *)(void *, const char *, bool)>(gameui + 0x5ED82)(page, "Label5", false))
		reinterpret_cast<void(__thiscall *)(void *, bool)>(gameui + 0x5E262)(note, false);
}

bool Fixes::InstallScreen()
{
	const Module engine(M::GetEngine()), client(M::GetClient()), gameui(M::GetGameUI());
	gEngine = engine.At<BYTE>(0);
	gClient = client.At<BYTE>(0);
	gPages = gameui.At<BYTE>(0);

	const auto is = [](const BYTE *at, std::initializer_list<BYTE> bytes) { return std::equal(bytes.begin(), bytes.end(), at); };

	// Everything that is called from here has to be what it should be.
	if (!is(gEngine + 0x806EA, { 0x55, 0x8B, 0xEC, 0xC7, 0x05 }) || !is(gEngine + 0xF64B4, { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x1C, 0x89, 0x4D, 0xE4 })
		|| !is(gClient + 0xA4010, { 0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68 }) || !is(gClient + 0xA91B0, { 0x53, 0x56, 0x8B, 0xF1, 0x57, 0x8B, 0x8E, 0xE0, 0x13 })
		|| !is(gClient + 0xA4DC0, { 0x55, 0x8B, 0xEC, 0x57, 0xFF, 0x75, 0x08 }) || !is(gClient + 0x86890, { 0x55, 0x8B, 0xEC, 0xB8, 0x08, 0x00, 0x02 })
		|| !is(gClient + 0x86570, { 0x8A, 0x41, 0x10, 0xC3 }) || !is(gClient + 0x89830, { 0xFF, 0x15 }) || !is(gClient + 0x988E0, { 0xFF, 0x25 })
		|| !is(gClient + 0x5E710, { 0x83, 0x3D }) || !is(gameui.At<BYTE>(0x572A9), { 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x14, 0x03 })
		|| !is(gameui.At<BYTE>(0x56FFD), { 0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC })
		|| !is(gPages + 0x5703C, { 0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC }) || !is(gPages + 0x574E7, { 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x08, 0x02 })
		|| !is(gPages + 0x57671, { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C }) || !is(gPages + 0x579F0, { 0x55, 0x8B, 0xEC, 0x51, 0x8B, 0x45, 0x08, 0x6B, 0xC0, 0x09 })
		|| !is(gPages + 0x7B46E, { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C }) || !is(gPages + 0x7B443, { 0x55, 0x8B, 0xEC, 0x51 })
		|| !is(gPages + 0x7B84B, { 0x55, 0x8B, 0xEC, 0x51 }) || !is(gPages + 0x7B89B, { 0x55, 0x8B, 0xEC, 0x51 }))
		return false;

	G::Engine.pfnAddCommand("smn_screen_mode", ScreenMode_f);

	if (const auto screen = *reinterpret_cast<void **>(gEngine + 0x79A848); screen && !Quality::IsOn())
	{
		ListModes(screen);

		// The start options come first, as in the engine.
		const auto number = [](const char *a, const char *b)
		{
			char *value = nullptr;
			return (G::Engine.CheckParm(const_cast<char *>(a), &value) || G::Engine.CheckParm(const_cast<char *>(b), &value)) && value ? atoi(value) : 0;
		};
		int width = number("-w", "-width"), height = number("-h", "-height");
		const bool is_given = width > 0 && height > 0;
		if (!is_given)
			width = ReadNumber("MadSimonWidth"), height = ReadNumber("MadSimonHeight");

		// Another program or the game alone may have changed the kind of window since.
		const bool is_borderless = !is_given && ReadNumber("MadSimonBorderless");

		if (width > 0 && height > 0 && (!is_borderless || ReadNumber("ScreenWindowed")))
			G::Engine.pfnClientCmd(std::format("smn_screen_mode start {} {} {}\n", width, height, is_borderless ? 1 : 0).data());
	}

	return gameui.Hook(0x5703C, hkShowWindowMode, &orgShowWindowMode) && gameui.Hook(0x574E7, hkTextChanged, &orgTextChanged)
		&& gameui.Hook(0x579F0, hkIsWide, &orgIsWide) && engine.Hook(0x806EA, hkRestart, &orgRestart) && gameui.Hook(0x572A9, hkApply, &orgApply) && gameui.Hook(0x56FFD, hkResetPage, &orgResetPage);
}
