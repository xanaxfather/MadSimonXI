#include <Windows.h>

#include <CommCtrl.h>
#include <Uxtheme.h>
#include <dwmapi.h>
#include <shellapi.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

//
// The window after a crash or while the game stands still. After a crash the game has ended, and Windows calls this from a program of
// its own: rundll32.exe CrashRpt.dll,ShowCrash <report>
//
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(linker, "/EXPORT:ShowCrash=_ShowCrash@16")

namespace
{
	enum Button_t
	{
		RESTART = 100,
		CLOSE = IDCANCEL,
		COPY = 101,
		FOLDER = 102,
		REPORT = 103,
		END = 104, // Only after a freeze
	};

	struct Fact_t
	{
		std::string name, value;
		RECT place = {};
	};

	struct Colors_t
	{
		COLORREF back, bar, text, quiet, title, tip, line, field;
	};

	constexpr Colors_t LIGHT = { 0xFFFFFF, 0xF3F3F3, 0x1A1A1A, 0x606060, 0x993300, 0xFBF3E9, 0xE0E0E0, 0xFAFAFA };
	constexpr Colors_t DARK = { 0x202020, 0x2B2B2B, 0xF0F0F0, 0xA8A8A8, 0xFFCD60, 0x3A3026, 0x3D3D3D, 0x191919 };

	std::string gText, gPath, gHead, gTip;
	std::vector<Fact_t> gFacts;
	RECT gHeadPlace, gTipPlace;
	int gBarTop, gLabelTop;

	Colors_t gColors;
	bool gIsDark;
	int gDpi = 96;
	HFONT gFont, gTitleFont, gBoldFont, gFixedFont;
	HBRUSH gFieldBrush;
	HWND gEdit;
	HICON gIcon;

	// After a freeze the game is still there. It can go on or end while this window is open.
	HANDLE gFrozen, gAwake;
	constexpr UINT_PTR LOOK = 2;

	void FindFrozenGame()
	{
		char text[32];
		if (!GetEnvironmentVariableA("SMN_FROZEN_GAME", text, sizeof(text)))
			return;
		gFrozen = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, FALSE, strtoul(text, nullptr, 10));
		SetEnvironmentVariableA("SMN_FROZEN_GAME", nullptr); // Not for the game that this window starts

		char name[64];
		sprintf_s(name, "MadSimonAwake%s", text);
		gAwake = OpenEventA(SYNCHRONIZE, FALSE, name);
	}

	bool IsOver()
	{
		return gFrozen && (WaitForSingleObject(gFrozen, 0) != WAIT_TIMEOUT || (gAwake && WaitForSingleObject(gAwake, 0) == WAIT_OBJECT_0));
	}

	void EndFrozenGame()
	{
		if (!gFrozen || IsOver())
			return;
		TerminateProcess(gFrozen, 1);
		WaitForSingleObject(gFrozen, 5000);
	}

	int S(int pixels)
	{
		return MulDiv(pixels, gDpi, 96);
	}

	std::string Trim(std::string text)
	{
		while (!text.empty() && (text.back() == '\r' || text.back() == ' '))
			text.pop_back();
		return text;
	}

	// The report starts with a title, and then "  Name            What it is" for each fact.
	bool Read(const char *path)
	{
		const HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
		if (file == INVALID_HANDLE_VALUE)
			return false;
		gText.resize(min(GetFileSize(file, nullptr), 200000u));
		DWORD read = 0;
		ReadFile(file, gText.data(), gText.size(), &read, nullptr);
		CloseHandle(file);
		gText.resize(read);

		size_t at = 0;
		bool has_facts = false;
		for (int line = 0; at < gText.size() && line < 30; line++)
		{
			const size_t end = min(gText.find('\n', at), gText.size());
			const auto text = Trim(gText.substr(at, end - at));
			at = end + 1;

			if (!line)
				gHead = text;
			else if (text.size() > 18 && text.starts_with("  ") && text[2] != ' ')
			{
				has_facts = true;
				const auto name = Trim(text.substr(2, 16)), value = text.substr(18);
				if (name == "What may help")
					gTip = value;
				else
					gFacts.push_back({ name, value });
			}
			else if (has_facts)
				break;
		}
		return !gHead.empty();
	}

	HFONT MakeFont(int points, int weight, const char *name)
	{
		return CreateFontA(-MulDiv(points, gDpi, 72), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, name);
	}

	void MakeFonts()
	{
		for (const HFONT font : { gFont, gTitleFont, gBoldFont, gFixedFont })
			if (font)
				DeleteObject(font);
		gFont = MakeFont(9, FW_NORMAL, "Segoe UI");
		gBoldFont = MakeFont(9, FW_SEMIBOLD, "Segoe UI");
		gTitleFont = MakeFont(15, FW_SEMIBOLD, "Segoe UI");
		gFixedFont = MakeFont(9, FW_NORMAL, "Consolas");
	}

	int HeightOf(HDC dc, HFONT font, const std::string &text, int width)
	{
		RECT place = { 0, 0, width, 0 };
		SelectObject(dc, font);
		DrawTextA(dc, text.c_str(), -1, &place, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL);
		return place.bottom;
	}

	// Where everything goes. Returns how high the window has to be for all of it.
	int Arrange(HWND window, bool is_moving)
	{
		RECT client;
		GetClientRect(window, &client);
		const HDC dc = GetDC(window);
		const int left = S(24), right = client.right - S(24), values = left + S(118);

		int y = S(22);
		const int head = HeightOf(dc, gTitleFont, gHead, right - left - S(48));
		gHeadPlace = { left + S(48), y + max(0, (S(32) - head) / 2), right, 0 };
		gHeadPlace.bottom = gHeadPlace.top + head;
		y += max(S(32), head) + S(16);

		for (auto &fact : gFacts)
		{
			const int height = HeightOf(dc, gFont, fact.value, right - values);
			fact.place = { values, y, right, y + height };
			y += height + S(6);
		}

		y += S(8);
		const int tip = HeightOf(dc, gFont, gTip, right - left - S(28));
		const int line = HeightOf(dc, gBoldFont, "Tip", right);
		gTipPlace = { left, y, right, y + line + tip + S(22) };
		y = gTipPlace.bottom + S(16);

		gLabelTop = y;
		y += line + S(6);
		gBarTop = client.bottom - S(58);
		ReleaseDC(window, dc);

		if (is_moving)
		{
			const auto place = [&](int id, int x, int width)
				{
					SetWindowPos(GetDlgItem(window, id), nullptr, x, gBarTop + S(14), width, S(30), SWP_NOZORDER | SWP_NOACTIVATE);
				};
			SetWindowPos(gEdit, nullptr, left + 1, y + 1, right - left - 2, max(S(40), gBarTop - S(16) - y - 2), SWP_NOZORDER | SWP_NOACTIVATE);
			place(FOLDER, left, S(gFrozen ? 92 : 118));
			place(COPY, left + S(gFrozen ? 100 : 126), S(gFrozen ? 92 : 118));
			if (gFrozen)
			{
				place(CLOSE, right - S(104), S(104));
				place(END, right - S(104 + 8 + 104), S(104));
				place(RESTART, right - S(104 + 8 + 104 + 8 + 120), S(120));
			}
			else
			{
				place(CLOSE, right - S(92), S(92));
				place(RESTART, right - S(92 + 8 + 128), S(128));
			}
		}
		return y + S(150) + S(16) + S(58);
	}

	void Paint(HWND window)
	{
		PAINTSTRUCT paint;
		const HDC screen = BeginPaint(window, &paint);
		RECT client;
		GetClientRect(window, &client);

		const HDC dc = CreateCompatibleDC(screen);
		const HBITMAP picture = CreateCompatibleBitmap(screen, client.right, client.bottom);
		const auto old = SelectObject(dc, picture);
		SetBkMode(dc, TRANSPARENT);

		const auto fill = [&](RECT place, COLORREF color)
			{
				SetDCBrushColor(dc, color);
				FillRect(dc, &place, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
			};
		const auto write = [&](HFONT font, COLORREF color, const std::string &text, RECT place)
			{
				SelectObject(dc, font);
				SetTextColor(dc, color);
				DrawTextA(dc, text.c_str(), -1, &place, DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL);
			};

		fill(client, gColors.back);
		fill({ 0, gBarTop, client.right, client.bottom }, gColors.bar);
		fill({ 0, gBarTop, client.right, gBarTop + 1 }, gColors.line);

		DrawIconEx(dc, S(24), S(22), gIcon, S(32), S(32), 0, nullptr, DI_NORMAL);
		write(gTitleFont, gColors.title, gHead, gHeadPlace);

		for (const auto &fact : gFacts)
		{
			write(gFont, gColors.quiet, fact.name, { S(24), fact.place.top, fact.place.left, fact.place.bottom });
			write(gFont, gColors.text, fact.value, fact.place);
		}

		// The tip, in a box with a bar at its side
		fill(gTipPlace, gColors.tip);
		fill({ gTipPlace.left, gTipPlace.top, gTipPlace.left + S(3), gTipPlace.bottom }, gColors.title);
		RECT tip = { gTipPlace.left + S(16), gTipPlace.top + S(10), gTipPlace.right - S(12), gTipPlace.bottom };
		write(gBoldFont, gColors.text, "What may help", tip);
		tip.top += HeightOf(dc, gBoldFont, "Tip", 1000) + S(2);
		write(gFont, gColors.text, gTip, tip);

		write(gBoldFont, gColors.text, "Full report", { S(24), gLabelTop, client.right, gLabelTop + S(40) });

		// A line around the report
		RECT edit;
		GetWindowRect(gEdit, &edit);
		MapWindowPoints(nullptr, window, reinterpret_cast<POINT *>(&edit), 2);
		InflateRect(&edit, 1, 1);
		SetDCBrushColor(dc, gColors.line);
		FrameRect(dc, &edit, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));

		BitBlt(screen, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
		SelectObject(dc, old);
		DeleteObject(picture);
		DeleteDC(dc);
		EndPaint(window, &paint);
	}

	void CopyReport(HWND window)
	{
		if (!OpenClipboard(window))
			return;
		EmptyClipboard();
		if (const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, gText.size() + 1))
		{
			memcpy(GlobalLock(memory), gText.c_str(), gText.size() + 1);
			GlobalUnlock(memory);
			SetClipboardData(CF_TEXT, memory);
		}
		CloseClipboard();

		SetWindowTextA(GetDlgItem(window, COPY), "Copied");
		SetTimer(window, 1, 1500, nullptr);
	}

	void OpenFolder()
	{
		char command[MAX_PATH + 32];
		sprintf_s(command, "/select,\"%s\"", gPath.c_str());
		ShellExecuteA(nullptr, "open", "explorer.exe", command, nullptr, SW_SHOWNORMAL);
	}

	// With everything the game was started with. This program was started by the game, so it
	// has the folder and the variables that Steam gave.
	void Restart()
	{
		static char command[4096];
		if (!GetEnvironmentVariableA("SMN_CRASH_COMMAND", command, sizeof(command)))
			return;

		STARTUPINFOA start = { sizeof(start) };
		PROCESS_INFORMATION process = {};
		if (CreateProcessA(nullptr, command, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process))
		{
			CloseHandle(process.hThread);
			CloseHandle(process.hProcess);
		}
	}

	void ChooseColors(HWND window)
	{
		DWORD is_light = 1, size = sizeof(is_light);
		RegGetValueA(HKEY_CURRENT_USER, "Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", "AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &is_light, &size);
		if (const DWORD length = GetEnvironmentVariableA("SMN_CRASH_LIGHT", nullptr, 0))
			is_light = 1;

		gIsDark = !is_light;
		gColors = gIsDark ? DARK : LIGHT;
		if (gFieldBrush)
			DeleteObject(gFieldBrush);
		gFieldBrush = CreateSolidBrush(gColors.field);

		const BOOL dark = gIsDark;
		DwmSetWindowAttribute(window, 20, &dark, sizeof(dark)); // DWMWA_USE_IMMERSIVE_DARK_MODE
		for (const HWND child : { gEdit, GetDlgItem(window, RESTART), GetDlgItem(window, CLOSE), GetDlgItem(window, COPY), GetDlgItem(window, FOLDER), GetDlgItem(window, END) })
			SetWindowTheme(child, gIsDark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
	}

	void SetFonts(HWND window)
	{
		MakeFonts();
		SendMessageA(gEdit, WM_SETFONT, reinterpret_cast<WPARAM>(gFixedFont), TRUE);
		for (const int id : { RESTART, CLOSE, COPY, FOLDER, END })
			SendDlgItemMessageA(window, id, WM_SETFONT, reinterpret_cast<WPARAM>(gFont), TRUE);
	}

	LRESULT CALLBACK OnMessage(HWND window, UINT msg, WPARAM wParam, LPARAM lParam)
	{
		switch (msg)
		{
		case WM_CREATE:
		{
			const auto button = [&](int id, const char *text, DWORD style)
				{
					CreateWindowA("BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, 0, 0, 0, 0, window, reinterpret_cast<HMENU>(id), nullptr, nullptr);
				};
			gEdit = CreateWindowA("EDIT", gText.c_str(), WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | WS_TABSTOP | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL,
				0, 0, 0, 0, window, reinterpret_cast<HMENU>(REPORT), nullptr, nullptr);
			SendMessageA(gEdit, EM_SETLIMITTEXT, 0, 0);
			SetWindowTextA(gEdit, gText.c_str());

			char command[8];
			button(FOLDER, "Open &folder", BS_PUSHBUTTON);
			button(COPY, "&Copy report", BS_PUSHBUTTON);
			button(RESTART, gFrozen ? "&End and restart" : "&Restart the game", BS_DEFPUSHBUTTON | (GetEnvironmentVariableA("SMN_CRASH_COMMAND", command, sizeof(command)) ? 0 : WS_DISABLED));
			button(CLOSE, gFrozen ? "&Keep waiting" : "Close", BS_PUSHBUTTON);
			if (gFrozen)
			{
				button(END, "End the &game", BS_PUSHBUTTON);
				SetTimer(window, LOOK, 500, nullptr);
			}
			SetFonts(window);
			ChooseColors(window);
			return 0;
		}
		case WM_SIZE:
			Arrange(window, true);
			InvalidateRect(window, nullptr, FALSE);
			return 0;
		case WM_GETMINMAXINFO:
			reinterpret_cast<MINMAXINFO *>(lParam)->ptMinTrackSize = { S(gFrozen ? 610 : 520), S(480) };
			return 0;
		case WM_DPICHANGED:
		{
			gDpi = HIWORD(wParam);
			SetFonts(window);
			const auto place = reinterpret_cast<const RECT *>(lParam);
			SetWindowPos(window, nullptr, place->left, place->top, place->right - place->left, place->bottom - place->top, SWP_NOZORDER | SWP_NOACTIVATE);
			return 0;
		}
		case WM_SETTINGCHANGE:
			ChooseColors(window);
			InvalidateRect(window, nullptr, FALSE);
			return 0;
		case WM_ERASEBKGND:
			return 1;
		case WM_PAINT:
			Paint(window);
			return 0;
		case WM_CTLCOLORSTATIC: // An edit field that cannot be written into
			SetTextColor(reinterpret_cast<HDC>(wParam), gColors.text);
			SetBkColor(reinterpret_cast<HDC>(wParam), gColors.field);
			return reinterpret_cast<LRESULT>(gFieldBrush);
		case WM_CTLCOLORBTN:
			SetDCBrushColor(reinterpret_cast<HDC>(wParam), gColors.bar);
			return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
		case WM_TIMER:
			if (wParam == LOOK)
			{
				if (IsOver())
					DestroyWindow(window);
				return 0;
			}
			KillTimer(window, 1);
			SetWindowTextA(GetDlgItem(window, COPY), "&Copy report");
			return 0;
		case WM_COMMAND:
			switch (LOWORD(wParam))
			{
			case COPY: CopyReport(window); break;
			case FOLDER: OpenFolder(); break;
			case RESTART: EndFrozenGame(); Restart(); DestroyWindow(window); break;
			case END: EndFrozenGame(); DestroyWindow(window); break;
			case CLOSE: DestroyWindow(window); break;
			}
			return 0;
		case WM_DESTROY:
			PostQuitMessage(0);
			return 0;
		}
		return DefWindowProcA(window, msg, wParam, lParam);
	}
}

extern "C" void CALLBACK ShowCrash(HWND, HINSTANCE, LPSTR line, int)
{
	gPath = Trim(line ? line : "");
	FindFrozenGame();
	if (!Read(gPath.c_str()) || IsOver())
		return;

	// Sharp on screens with large text, and with buttons of today
	const auto user = GetModuleHandleA("user32.dll");
	if (const auto set = reinterpret_cast<HANDLE(WINAPI *)(HANDLE)>(GetProcAddress(user, "SetThreadDpiAwarenessContext")))
		set(reinterpret_cast<HANDLE>(-4)); // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
	if (const auto get = reinterpret_cast<UINT(WINAPI *)()>(GetProcAddress(user, "GetDpiForSystem")))
		gDpi = get();

	HMODULE self = nullptr;
	GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(&OnMessage), &self);
	char path[MAX_PATH];
	GetModuleFileNameA(self, path, sizeof(path));

	ACTCTXA context = { sizeof(context) };
	context.dwFlags = ACTCTX_FLAG_HMODULE_VALID | ACTCTX_FLAG_RESOURCE_NAME_VALID;
	context.lpSource = path;
	context.lpResourceName = MAKEINTRESOURCEA(3);
	context.hModule = self;
	const HANDLE themes = CreateActCtxA(&context);
	ULONG_PTR cookie = 0;
	if (themes != INVALID_HANDLE_VALUE)
		ActivateActCtx(themes, &cookie);
	INITCOMMONCONTROLSEX controls = { sizeof(controls), ICC_STANDARD_CLASSES };
	InitCommonControlsEx(&controls);

	SHSTOCKICONINFO icon = { sizeof(icon) };
	if (SUCCEEDED(SHGetStockIconInfo(SIID_ERROR, SHGSI_ICON | SHGSI_LARGEICON, &icon)))
		gIcon = icon.hIcon;

	WNDCLASSEXA type = { sizeof(type) };
	type.lpfnWndProc = OnMessage;
	type.hInstance = self;
	type.hIcon = gIcon;
	type.hCursor = LoadCursorA(nullptr, reinterpret_cast<LPCSTR>(IDC_ARROW));
	type.lpszClassName = "MadSimonCrash";
	RegisterClassExA(&type);

	// In the middle of the screen, as high as the text needs
	RECT area;
	SystemParametersInfoA(SPI_GETWORKAREA, 0, &area, 0);
	const HWND window = CreateWindowExA(0, type.lpszClassName, "Cry of Fear", WS_OVERLAPPEDWINDOW & ~WS_MINIMIZEBOX, 0, 0, S(640), S(600), nullptr, nullptr, self, nullptr);
	RECT outer, client;
	GetWindowRect(window, &outer);
	GetClientRect(window, &client);
	const int width = outer.right - outer.left;
	const int height = min(Arrange(window, false) + (outer.bottom - outer.top) - client.bottom, area.bottom - area.top);

	// The tests must not take the keyboard from whoever is using the computer.
	char quiet[4];
	const bool is_quiet = GetEnvironmentVariableA("SMN_CRASH_QUIET", quiet, sizeof(quiet)) != 0;
	SetWindowPos(window, is_quiet ? HWND_BOTTOM : HWND_TOP, (area.left + area.right - width) / 2, (area.top + area.bottom - height) / 2, width, height, SWP_NOACTIVATE);
	ShowWindow(window, is_quiet ? SW_SHOWNOACTIVATE : SW_SHOWNORMAL);
	if (!is_quiet)
	{
		SetForegroundWindow(window);
		SetFocus(GetDlgItem(window, gFrozen ? CLOSE : RESTART)); // A frozen game may still go on
	}

	MSG msg;
	while (GetMessageA(&msg, nullptr, 0, 0) > 0)
	{
		if (IsDialogMessageA(window, &msg))
			continue;
		TranslateMessage(&msg);
		DispatchMessageA(&msg);
	}
}
