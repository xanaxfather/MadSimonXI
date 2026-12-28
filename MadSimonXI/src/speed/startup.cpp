#include "speed_internal.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

#include <mmsystem.h>

#include "common/settings.hpp"

#pragma comment(lib, "winmm.lib")

//
// The game plays its intro and paints the loading picture before it loads this DLL.
// Both are slow to look at: the window hangs as long as the videos play, and the
// picture is painted one pixel at a time (B257), which takes seconds on a big screen.
//
// What it plays and paints stands in two text files. This leaves them empty for the
// game, keeps the real ones next to them and does the work itself a moment later.
// Without the option the files are put back.
//

namespace fs = std::filesystem;

static constexpr char STUB[] = "// MadSimonX"; // Files of the old name have to be known as well.

struct File_t
{
	const char *name, *original;
};

static constexpr File_t VIDEOS = { "media/StartupVids.txt", "media/StartupVids.original.txt" };
static constexpr File_t PICTURE = { "resource/BackgroundLoadingLayout.txt", "resource/BackgroundLoadingLayout.original.txt" };

static cvar_t *gQuickStart;
static HWND gScreen;
static HBITMAP gPicture;
static bool gWantsToClose;
static WNDPROC orgMainProc;

// The folder "cryoffear". The engine is not ready to tell it yet.
static const fs::path &GameFolder()
{
	static const fs::path folder = []
	{
		HMODULE self = nullptr;
		wchar_t path[MAX_PATH] = {};

		GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCWSTR>(&GameFolder), &self);
		GetModuleFileNameW(self, path, MAX_PATH);
		return fs::path(path).parent_path().parent_path();
	}();

	return folder;
}

static std::string Read(const char *name)
{
	std::ifstream file(GameFolder() / name, std::ios::binary);
	return { std::istreambuf_iterator<char>(file), {} };
}

static bool IsStub(const std::string &text)
{
	return text.starts_with(STUB);
}

static bool SetStub(const File_t &file, bool is_stub)
{
	std::error_code error;
	const auto name = GameFolder() / file.name, original = GameFolder() / file.original;
	const std::string text = Read(file.name);

	if (IsStub(text) == is_stub || (is_stub && text.empty()))
		return true;

	if (!is_stub)
	{
		if (!fs::copy_file(original, name, fs::copy_options::overwrite_existing, error))
			return false;

		fs::remove(original, error);
		return true;
	}

	if (!fs::copy_file(name, original, fs::copy_options::overwrite_existing, error) || Read(file.original) != text)
		return false;

	std::ofstream out(name, std::ios::binary);
	out << STUB << "I: \"Quick start\" does this now, the real file is " << original.filename().string() << ".\r\n";
	out.close();

	if (out.good())
		return true;

	fs::copy_file(original, name, fs::copy_options::overwrite_existing, error);
	return false;
}

static bool HasArgument(const char *name)
{
	std::istringstream line(GetCommandLineA());
	std::string word;

	while (line >> word)
		if (!_stricmp(word.c_str(), name))
			return true;
	return false;
}

//
// The window for both, on top of the one of the game until its first own frame.
//

static LRESULT CALLBACK ScreenProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	switch (message)
	{
	case WM_MOUSEACTIVATE:
		// The click that brings the game back to the front is not one to skip.
		if (GetForegroundWindow() != GetAncestor(window, GA_ROOT))
			return MA_ACTIVATEANDEAT;
		break;

	case WM_SETCURSOR:
		SetCursor(nullptr);
		return TRUE;

	case WM_PAINT:
	{
		PAINTSTRUCT paint;
		const HDC dc = BeginPaint(window, &paint);

		if (gPicture)
		{
			BITMAP info;
			GetObjectA(gPicture, sizeof(info), &info);

			const HDC from = CreateCompatibleDC(dc);
			const auto old = SelectObject(from, gPicture);
			BitBlt(dc, 0, 0, info.bmWidth, info.bmHeight, from, 0, 0, SRCCOPY);
			SelectObject(from, old);
			DeleteDC(from);
		}

		EndPaint(window, &paint);
		return 0;
	}
	}

	return DefWindowProcA(window, message, wparam, lparam);
}

static void OpenScreen(HWND parent, const RECT &size)
{
	WNDCLASSA type = {};
	type.lpfnWndProc = ScreenProc;
	type.hInstance = GetModuleHandleA(nullptr);
	type.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
	type.lpszClassName = "MadSimonXIStart";
	RegisterClassA(&type);

	gScreen = CreateWindowExA(0, type.lpszClassName, "", WS_CHILD | WS_VISIBLE, 0, 0, size.right, size.bottom,
		parent, nullptr, type.hInstance, nullptr);
}

void Speed::CloseStartScreen()
{
	if (!gScreen)
		return;

	DestroyWindow(gScreen);
	gScreen = nullptr;

	DeleteObject(gPicture);
	gPicture = nullptr;
}

//
// Intro
//

// The engine is not ready to be closed yet.
static LRESULT CALLBACK MainProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	if (message == WM_CLOSE)
	{
		gWantsToClose = true;
		return 0;
	}

	return CallWindowProcA(orgMainProc, window, message, wparam, lparam);
}

static bool IsSkipKey(const MSG &message)
{
	// Held since before the video.
	if (message.lParam & (1 << 30))
		return false;

	const auto key = message.wParam;
	return key != VK_SHIFT && key != VK_CONTROL && key != VK_LWIN && key != VK_RWIN && key != VK_SNAPSHOT
		&& (key < VK_BROWSER_BACK || key > VK_LAUNCH_APP2);
}

// Keeps the window alive. Tells whether the player has had enough.
static bool HandleMessages()
{
	bool is_done = false;
	MSG message;

	while (PeekMessageA(&message, nullptr, 0, 0, PM_REMOVE))
	{
		const auto id = message.message;

		if (id == WM_QUIT)
		{
			PostQuitMessage(static_cast<int>(message.wParam));
			return true;
		}

		if (id == WM_KEYDOWN)
			is_done |= IsSkipKey(message);
		else if (id == WM_LBUTTONDOWN || id == WM_RBUTTONDOWN || id == WM_MBUTTONDOWN)
			is_done = true;
		else if (id == WM_SYSKEYDOWN)
			DefWindowProcA(message.hwnd, id, message.wParam, message.lParam); // Alt+F4

		// The engine is not ready for keys and the mouse yet.
		if ((id >= WM_KEYFIRST && id <= WM_KEYLAST) || (id >= WM_MOUSEFIRST && id <= WM_MOUSELAST))
			continue;

		DispatchMessageA(&message);
	}

	return is_done || gWantsToClose;
}

static bool Mci(const std::string &command, char *answer = nullptr, UINT size = 0)
{
	return mciSendStringA(command.c_str(), answer, size, nullptr) == 0;
}

// False if the rest should not be played.
static bool PlayVideo(const std::string &file, const RECT &size)
{
	if (!Mci("open \"" + file + "\" type AVIVideo alias smnintro wait"))
		return true;

	bool goes_on = true;

	if (Mci("window smnintro handle " + std::to_string(reinterpret_cast<uintptr_t>(gScreen)) + " wait")
		&& Mci("put smnintro destination at 0 0 " + std::to_string(size.right) + " " + std::to_string(size.bottom) + " wait")
		&& Mci("play smnintro"))
	{
		char mode[64] = {};

		while (goes_on && Mci("status smnintro mode wait", mode, sizeof(mode)) && strcmp(mode, "stopped"))
		{
			goes_on = !HandleMessages();

			if (goes_on)
				MsgWaitForMultipleObjects(0, nullptr, FALSE, 15, QS_ALLINPUT);
		}

		Mci("stop smnintro wait");
	}

	Mci("close smnintro wait");
	return goes_on;
}

static void PlayIntro(HWND window, const RECT &size)
{
	std::istringstream list(Read(VIDEOS.original));
	std::string file;

	orgMainProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrA(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(MainProc)));
	ShowCursor(FALSE);

	// Clicks and keys from before.
	HandleMessages();

	while (!gWantsToClose && list >> std::quoted(file) && PlayVideo(file, size));

	ShowCursor(TRUE);
	SetWindowLongPtrA(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(orgMainProc));

	// The engine crashes when it is closed while it starts. Nothing is open or changed yet.
	if (gWantsToClose)
		TerminateProcess(GetCurrentProcess(), 0);
}

//
// Loading picture
//

struct Tile_t
{
	int width = 0, height = 0;
	std::vector<DWORD> pixels;
};

static bool ReadTile(const std::string &name, Tile_t &tile)
{
	const std::string data = Read(name.c_str());
	const auto *bytes = reinterpret_cast<const BYTE *>(data.data());

	if (data.size() < 18)
		return false;

	const int type = bytes[2], depth = bytes[16] / 8;
	tile.width = bytes[12] | bytes[13] << 8;
	tile.height = bytes[14] | bytes[15] << 8;

	const size_t count = static_cast<size_t>(tile.width) * tile.height;
	if ((type != 2 && type != 10) || (depth != 3 && depth != 4) || !count || count > 4096 * 4096)
		return false;

	const BYTE *in = bytes + 18 + bytes[0], *end = bytes + data.size();
	const bool is_top_down = (bytes[17] & 0x20) != 0;

	for (size_t i = 0; i < count;)
	{
		size_t run = count;
		bool is_same = false;

		if (type == 10)
		{
			if (in >= end)
				return false;

			run = (*in & 0x7F) + 1;
			is_same = (*in++ & 0x80) != 0;
		}

		tile.pixels.resize(count);

		for (size_t j = 0; j < run && i < count; j++, i++)
		{
			if (end - in < depth)
				return false;

			// Windows wants the top line first here.
			const size_t line = i / tile.width;
			tile.pixels[(is_top_down ? line : tile.height - 1 - line) * tile.width + i % tile.width] = in[0] | in[1] << 8 | in[2] << 16;

			if (!is_same || j + 1 == run)
				in += depth;
		}
	}

	return true;
}

static void ShowPicture(const RECT &size)
{
	std::istringstream list(Read(PICTURE.original));
	std::string word;
	float base_x = 0.0f, base_y = 0.0f;

	const HDC dc = GetDC(gScreen);
	const HDC to = CreateCompatibleDC(dc);
	gPicture = CreateCompatibleBitmap(dc, size.right, size.bottom);
	const auto old = SelectObject(to, gPicture);
	PatBlt(to, 0, 0, size.right, size.bottom, BLACKNESS);
	SetStretchBltMode(to, COLORONCOLOR);

	while (list >> std::quoted(word))
	{
		if (!_stricmp(word.c_str(), "resolution"))
		{
			list >> base_x >> base_y;
			continue;
		}

		std::string mode;
		int x = 0, y = 0;
		Tile_t tile;

		if (!(list >> mode >> x >> y) || base_x <= 0.0f || base_y <= 0.0f || !ReadTile(word, tile))
			break;

		// The same places as in the engine.
		const float scale_x = size.right / base_x, scale_y = size.bottom / base_y;
		const bool is_scaled = !_stricmp(mode.c_str(), "scaled");
		const int left = static_cast<int>(ceilf(x * scale_x)), top = static_cast<int>(ceilf(y * scale_y));
		const int right = is_scaled ? static_cast<int>(ceilf((x + tile.width) * scale_x)) : left + tile.width;
		const int bottom = is_scaled ? static_cast<int>(ceilf((y + tile.height) * scale_y)) : top + tile.height;

		BITMAPINFO info = {};
		info.bmiHeader = { sizeof(BITMAPINFOHEADER), tile.width, -tile.height, 1, 32, BI_RGB };
		StretchDIBits(to, left, top, right - left, bottom - top, 0, 0, tile.width, tile.height,
			tile.pixels.data(), &info, DIB_RGB_COLORS, SRCCOPY);
	}

	SelectObject(to, old);
	DeleteDC(to);
	ReleaseDC(gScreen, dc);

	InvalidateRect(gScreen, nullptr, FALSE);
	UpdateWindow(gScreen);
}

void Speed::ShowStart(HWND window)
{
	static bool is_done;

	if (std::exchange(is_done, true) || !window)
		return;

	// The game has shown what is still in its own files.
	const bool has_intro = IsStub(Read(VIDEOS.name)) && !HasArgument("-novid") && !HasArgument("-dev");
	const bool has_picture = IsStub(Read(PICTURE.name));

	RECT size = {};
	GetClientRect(window, &size);

	if ((!has_intro && !has_picture) || size.right <= 0 || size.bottom <= 0)
		return;

	OpenScreen(window, size);
	if (!gScreen)
		return;

	if (has_intro)
		PlayIntro(window, size);
	if (has_picture)
		ShowPicture(size);
}

void Speed::RegisterStart()
{
	gQuickStart = Settings::Register("smn_quick_start", "1");
}

void Speed::UpdateStart()
{
	static float last = -1.0f;

	if (!gQuickStart || gQuickStart->value == last)
		return;

	last = gQuickStart->value;

	const bool videos = SetStub(VIDEOS, last > 0.0f), picture = SetStub(PICTURE, last > 0.0f);
	if (!videos || !picture)
		G::Engine.Con_Printf("Quick start: the files of the intro and the loading picture could not be changed.\n");
}
