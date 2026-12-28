//
// The launcher of Mad Simon XI: picks the picture and the window, and starts the game. The
// pictures behind it are the ones of the game's own menu, read from its folder.
//

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <Windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <objidl.h>
using std::max;
using std::min;
#include <gdiplus.h>

#include "game.hpp"
#include "unlocks.hpp"

using namespace Gdiplus;

constexpr int WIDTH = 960, HEIGHT = 560;
constexpr float LEFT = 64.0f, VALUE = 300.0f, ROW_TOP = 218.0f, ROW = 42.0f, ROW_WIDTH = 500.0f;
constexpr UINT WM_SAY = WM_APP + 1, WM_STARTED = WM_APP + 2, WM_DONE = WM_APP + 3;

enum { GRAPHICS, WINDOW, UNLOCKS, RESET, PLAY, QUIT, COUNT, NONE = -1 };

struct Row_t
{
	const wchar_t *label;
	std::vector<const wchar_t *> values;
	std::vector<const wchar_t *> help;
};

static const Row_t c_rows[] =
{
	{ L"Graphics", { L"As in the game", L"Low", L"Medium", L"High", L"Ultra", L"Maximum" },
		{ L"Leaves your picture options alone. They are in the menu of the tool, under Setup.",
		L"For slow computers. No reflections, light shafts or shadows of the flashlight.",
		L"All of the light, water and fog, without antialiasing in hardware.",
		L"Medium with smooth edges, wet ground and shiny materials.",
		L"High, drawn twice as wide and high. For strong graphics cards.",
		L"Everything at its highest, for this session only. Your own options come back when you quit." } },
	{ L"Window", { L"As in the game", L"Borderless", L"Full screen", L"Window" },
		{ L"The size and the window that you had the last time.",
		L"Fills your main screen. Switching to other programs is quick.",
		L"The original full screen, at the size of your main screen.",
		L"A normal window with the last size." } },
	{ L"Unlockables", { L"Your progress", L"All, this session" },
		{ L"What you have unlocked yourself.",
		L"All 34 items and modes until you quit. Then your own progress comes back." } },
	{ L"Reset unlockables", {}, { L"Locks all items and modes again. Asks first, and keeps a copy of the file." } },
};

static HWND gWindow;
static Choice_t gChoice;
static int gHover = PLAY;
static bool gIsBusy, gIsAsking;
static std::wstring gStatus;
static bool gIsError;
static float gScale = 1.0f;
static std::unique_ptr<Bitmap> gBack, gLogo;

static int &Value(int row)
{
	return row == GRAPHICS ? gChoice.graphics : row == WINDOW ? gChoice.window : gChoice.unlocks;
}

// Pictures of the game

// Uncompressed ones and ones with runs, as the game has both
static std::unique_ptr<Bitmap> ReadTga(const wchar_t *path)
{
	std::ifstream file(path, std::ios::binary);
	const std::vector<BYTE> data(std::istreambuf_iterator<char>(file), {});
	if (data.size() < 18 || (data[2] != 2 && data[2] != 10) || (data[16] != 24 && data[16] != 32))
		return nullptr;

	const int w = data[12] | data[13] << 8, h = data[14] | data[15] << 8, size = data[16] / 8;
	if (w <= 0 || h <= 0 || w > 4096 || h > 4096)
		return nullptr;

	std::vector<BYTE> pixels;
	pixels.reserve(w * h * size);
	size_t at = 18 + data[0];
	const size_t wanted = static_cast<size_t>(w) * h * size;
	while (pixels.size() < wanted)
	{
		if (data[2] == 2)
		{
			if (at + wanted > data.size())
				return nullptr;
			pixels.assign(data.begin() + at, data.begin() + at + wanted);
			break;
		}
		if (at >= data.size())
			return nullptr;
		const int head = data[at++], count = (head & 127) + 1, bytes = head & 128 ? size : count * size;
		if (at + bytes > data.size())
			return nullptr;
		for (int i = 0; i < (head & 128 ? count : 1); i++)
			pixels.insert(pixels.end(), data.begin() + at, data.begin() + at + bytes);
		at += bytes;
	}

	auto bitmap = std::make_unique<Bitmap>(w, h, PixelFormat32bppARGB);
	BitmapData lock;
	Rect all(0, 0, w, h);
	if (bitmap->LockBits(&all, ImageLockModeWrite, PixelFormat32bppARGB, &lock) != Ok)
		return nullptr;
	for (int y = 0; y < h; y++)
	{
		const BYTE *from = &pixels[static_cast<size_t>(data[17] & 0x20 ? y : h - 1 - y) * w * size];
		auto to = reinterpret_cast<DWORD *>(static_cast<BYTE *>(lock.Scan0) + y * lock.Stride);
		for (int x = 0; x < w; x++, from += size)
			to[x] = (size == 4 ? from[3] : 255) << 24 | from[2] << 16 | from[1] << 8 | from[0];
	}
	bitmap->UnlockBits(&lock);
	return bitmap;
}

static void LoadPictures()
{
	gLogo = ReadTga(L"cryoffear\\gfx\\vgui\\menu_logo.tga");

	auto back = std::make_unique<Bitmap>(1024, 768, PixelFormat32bppRGB);
	Graphics draw(back.get());
	draw.Clear(Color(8, 8, 9));
	for (int row = 0; row < 3; row++)
		for (int column = 0; column < 4; column++)
		{
			wchar_t path[96];
			swprintf_s(path, L"cryoffear\\resource\\background\\1024_%d_%c_loaded.tga", row + 1, L'a' + column);
			if (const auto part = ReadTga(path))
				draw.DrawImage(part.get(), column * 256, row * 256, part->GetWidth(), part->GetHeight());
		}
	gBack = std::move(back);
}

// Drawing

static const Color c_white(255, 235, 235, 235), c_normal(255, 178, 178, 178), c_dim(255, 122, 122, 122), c_red(255, 246, 57, 48);

static void Text(Graphics &draw, const wchar_t *text, float size, const Color &color, float x, float y, bool is_bold = false, float width = 900.0f)
{
	const Font font(L"Arial", size, is_bold ? FontStyleBold : FontStyleRegular, UnitPixel);
	const SolidBrush brush(color);
	draw.DrawString(text, -1, &font, RectF(x, y, width, 60.0f), StringFormat::GenericTypographic(), &brush);
}

// The game smears its headings sideways.
static void SmearText(Graphics &draw, const wchar_t *text, float size, const Color &color, float x, float y)
{
	for (int i = 1; i <= 7; i++)
	{
		const Color faint(static_cast<BYTE>(34 - i * 4), color.GetR(), color.GetG(), color.GetB());
		Text(draw, text, size, faint, x - i * 2.0f, y, true);
		Text(draw, text, size, faint, x + i * 2.0f, y, true);
	}
	Text(draw, text, size, color, x, y, true);
}

static RectF Place(int row)
{
	if (row == PLAY)
		return RectF(LEFT, 418.0f, 210.0f, 52.0f);
	if (row == QUIT)
		return RectF(LEFT + 230.0f, 418.0f, 110.0f, 52.0f);
	return RectF(LEFT, ROW_TOP + ROW * row, ROW_WIDTH, ROW - 4.0f);
}

static void Draw(Graphics &draw)
{
	draw.SetInterpolationMode(InterpolationModeHighQualityBicubic);
	draw.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
	draw.SetSmoothingMode(SmoothingModeAntiAlias);

	if (gBack)
		draw.DrawImage(gBack.get(), RectF(0, 0, WIDTH, WIDTH * 0.75f), 0, 0, 1024, 768, UnitPixel);
	const LinearGradientBrush shade(PointF(0, 0), PointF(WIDTH, 0), Color(170, 0, 0, 0), Color(20, 0, 0, 0));
	draw.FillRectangle(&shade, 0, 0, WIDTH, HEIGHT);

	if (gLogo)
		draw.DrawImage(gLogo.get(), RectF(LEFT - 6.0f, 72.0f, 460.0f, 460.0f * gLogo->GetHeight() / gLogo->GetWidth()));
	else
		SmearText(draw, L"CRY OF FEAR", 44.0f, c_white, LEFT, 74.0f);
	Text(draw, L"Mad Simon XI", 15.0f, c_red, LEFT, 146.0f, true);

	const Pen edge(Color(70, 255, 255, 255));
	for (int i = 0; i < int(std::size(c_rows)); i++)
	{
		const auto &row = c_rows[i];
		const auto place = Place(i);
		const bool is_on = i == gHover && !gIsBusy;
		if (is_on)
		{
			const LinearGradientBrush bar(PointF(place.X - 14.0f, 0), PointF(place.GetRight(), 0), Color(150, 90, 14, 12), Color(0, 90, 14, 12));
			draw.FillRectangle(&bar, RectF(place.X - 12.0f, place.Y, place.Width, place.Height));
		}
		Text(draw, row.label, 17.0f, is_on ? c_white : c_normal, place.X, place.Y + 9.0f);
		if (row.values.empty())
			continue;
		const Color color = is_on ? c_white : c_normal;
		Text(draw, L"<", 17.0f, is_on ? c_red : c_dim, VALUE - 24.0f, place.Y + 9.0f, true);
		Text(draw, row.values[Value(i)], 17.0f, color, VALUE, place.Y + 9.0f);
		Text(draw, L">", 17.0f, is_on ? c_red : c_dim, VALUE + 170.0f, place.Y + 9.0f, true);
	}

	for (const int i : { PLAY, QUIT })
	{
		const auto place = Place(i);
		const bool is_on = i == gHover && !gIsBusy;
		const SolidBrush fill(i == PLAY ? is_on ? Color(235, 160, 24, 20) : Color(200, 96, 16, 14) : is_on ? Color(190, 60, 60, 60) : Color(150, 26, 26, 26));
		draw.FillRectangle(&fill, place);
		draw.DrawRectangle(&edge, place);
		SmearText(draw, i == PLAY ? L"Play" : L"Quit", 21.0f, gIsBusy ? c_dim : c_white, place.X + (i == PLAY ? 82.0f : 34.0f), place.Y + 14.0f);
	}

	const wchar_t *help = gHover >= 0 && gHover < int(std::size(c_rows)) ? c_rows[gHover].help[c_rows[gHover].values.empty() ? 0 : Value(gHover)] : L"";
	if (!gStatus.empty())
		Text(draw, gStatus.c_str(), 14.0f, gIsError ? c_red : c_white, LEFT, 494.0f, false, 830.0f);
	else
		Text(draw, help, 14.0f, c_dim, LEFT, 494.0f, false, 830.0f);
}

static void Paint(HDC dc)
{
	Bitmap picture(static_cast<int>(WIDTH * gScale), static_cast<int>(HEIGHT * gScale), PixelFormat32bppRGB);
	Graphics draw(&picture);
	draw.ScaleTransform(gScale, gScale);
	Draw(draw);
	Graphics(dc).DrawImage(&picture, 0, 0, picture.GetWidth(), picture.GetHeight());
}

// Input

static void Say(const std::wstring &text, bool is_error)
{
	gStatus = text;
	gIsError = is_error;
	InvalidateRect(gWindow, nullptr, FALSE);
}

static void Play()
{
	Game::Save(gChoice);
	gIsBusy = true;
	Say(L"Starting...", false);

	std::thread([choice = gChoice]
	{
		std::wstring error;
		Game::Play(choice, [](const wchar_t *text) { SendMessageW(gWindow, WM_SAY, 0, reinterpret_cast<LPARAM>(text)); },
			[] { PostMessageW(gWindow, WM_STARTED, 0, 0); }, error);
		SendMessageW(gWindow, WM_DONE, 0, reinterpret_cast<LPARAM>(error.c_str()));
	}).detach();
}

static void Change(int row, int way)
{
	gIsAsking = false;
	gStatus.clear();
	if (row == PLAY)
		return Play();
	if (row == QUIT)
		return static_cast<void>(PostMessageW(gWindow, WM_CLOSE, 0, 0));
	if (row != RESET)
	{
		const int count = static_cast<int>(c_rows[row].values.size());
		Value(row) = (Value(row) + way + count) % count;
		return;
	}

	std::wstring error;
	gIsAsking = true;
	const int answer = MessageBoxW(gWindow, L"Lock all items and modes again?\n\nA copy of the file is kept in the folder cryoffear.", L"Reset unlockables", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
	gIsAsking = false;
	if (answer != IDYES)
		return;
	if (Game::IsRunning())
		Say(L"Close Cry of Fear first.", true);
	else if (Unlocks::Restore(error) && Unlocks::Clear(error))
		Say(L"All items and modes are locked again.", false);
	else
		Say(error, true);
}

static int RowAt(LPARAM where)
{
	const float x = GET_X_LPARAM(where) / gScale, y = GET_Y_LPARAM(where) / gScale;
	for (int i = 0; i < COUNT; i++)
		if (Place(i).Contains(x, y))
			return i;
	return NONE;
}

static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM w, LPARAM l)
{
	switch (message)
	{
	case WM_ERASEBKGND:
		return 1;

	case WM_PAINT:
	{
		PAINTSTRUCT paint;
		Paint(BeginPaint(window, &paint));
		EndPaint(window, &paint);
		return 0;
	}

	case WM_MOUSEMOVE:
	{
		// Windows repeats the place of a mouse that rests here. It must not take the row from the keys.
		static LPARAM last = -1;
		const bool has_moved = last != -1 && l != last;
		last = l;
		if (!has_moved)
			return 0;
		if (const int row = RowAt(l); !gIsBusy && row != NONE && row != gHover)
		{
			gHover = row;
			InvalidateRect(window, nullptr, FALSE);
		}
		return 0;
	}

	case WM_LBUTTONDOWN:
		if (const int row = RowAt(l); !gIsBusy && row != NONE)
		{
			gHover = row;
			Change(row, GET_X_LPARAM(l) / gScale < VALUE && GET_X_LPARAM(l) / gScale > VALUE - 40.0f ? -1 : 1);
			InvalidateRect(window, nullptr, FALSE);
		}
		return 0;

	case WM_MOUSEWHEEL:
		if (!gIsBusy && gHover >= 0 && gHover < RESET)
			Change(gHover, GET_WHEEL_DELTA_WPARAM(w) > 0 ? 1 : -1);
		InvalidateRect(window, nullptr, FALSE);
		return 0;

	case WM_KEYDOWN:
		if (gIsBusy)
			return 0;
		if (w == VK_UP || w == VK_DOWN)
			gHover = (gHover + (w == VK_UP ? COUNT - 1 : 1)) % COUNT;
		else if ((w == VK_LEFT || w == VK_RIGHT) && gHover < RESET)
			Change(gHover, w == VK_LEFT ? -1 : 1);
		else if (w == VK_RETURN || w == VK_SPACE)
			Change(gHover, 1);
		else if (w == VK_ESCAPE)
			PostMessageW(window, WM_CLOSE, 0, 0);
		InvalidateRect(window, nullptr, FALSE);
		return 0;

	case WM_SAY:
		Say(reinterpret_cast<const wchar_t *>(l), false);
		return 0;

	case WM_STARTED:
		// It stays in the background, as it puts things back when the game closes.
		ShowWindow(window, SW_HIDE);
		return 0;

	case WM_DONE:
		gIsBusy = false;
		if (const std::wstring error = reinterpret_cast<const wchar_t *>(l); error.empty())
			DestroyWindow(window);
		else
		{
			Say(error, true);
			ShowWindow(window, SW_SHOW);
		}
		return 0;

	case WM_CLOSE:
		if (!gIsBusy)
			DestroyWindow(window);
		return 0;

	case WM_DESTROY:
		PostQuitMessage(0);
		return 0;
	}
	return DefWindowProcW(window, message, w, l);
}

// "-picture file.png" draws the window into a file, for the documentation and the tests.
static bool SavePicture(const std::wstring &path)
{
	UINT count = 0, size = 0;
	GetImageEncodersSize(&count, &size);
	std::vector<BYTE> room(size);
	const auto codecs = reinterpret_cast<ImageCodecInfo *>(room.data());
	GetImageEncoders(count, size, codecs);

	Bitmap picture(WIDTH, HEIGHT, PixelFormat32bppRGB);
	Graphics draw(&picture);
	Draw(draw);
	for (UINT i = 0; i < count; i++)
		if (!wcscmp(codecs[i].MimeType, L"image/png"))
			return picture.Save(path.c_str(), &codecs[i].Clsid) == Ok;
	return false;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR line, int)
{
	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);

	// A second one shows the first one.
	const HANDLE only = CreateMutexW(nullptr, FALSE, L"MadSimonXI launcher");
	const bool is_second = GetLastError() == ERROR_ALREADY_EXISTS;

	ULONG_PTR token;
	const GdiplusStartupInput input;
	GdiplusStartup(&token, &input, nullptr);

	std::wstring error;
	const bool has_game = Game::Find(error);
	LoadPictures();
	gChoice = Game::Load();

	const std::wstring options = line;
	if (const auto at = options.find(L"-picture "); at != std::wstring::npos)
	{
		gHover = GRAPHICS;
		return SavePicture(options.substr(at + 9)) ? 0 : 1;
	}
	if (is_second)
	{
		if (const HWND other = FindWindowW(L"MadSimonXILauncher", nullptr); other && IsWindowVisible(other))
			SetForegroundWindow(other);
		else
			MessageBoxW(nullptr, L"The launcher is already running, it waits until you quit Cry of Fear.", L"Cry of Fear", MB_ICONINFORMATION);
		return 0;
	}

	// After a crash or a power cut
	if (has_game && Unlocks::HasSession() && !Game::IsRunning())
		Unlocks::Restore(error);

	WNDCLASSEXW info = { sizeof(info) };
	info.lpfnWndProc = WindowProc;
	info.hInstance = instance;
	info.hCursor = LoadCursorW(nullptr, IDC_ARROW);
	info.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
	info.lpszClassName = L"MadSimonXILauncher";
	RegisterClassExW(&info);

	const UINT dpi = GetDpiForSystem();
	gScale = dpi / 96.0f;
	constexpr DWORD STYLE = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
	RECT size = { 0, 0, static_cast<LONG>(WIDTH * gScale), static_cast<LONG>(HEIGHT * gScale) };
	AdjustWindowRectExForDpi(&size, STYLE, FALSE, 0, dpi);
	const int w = size.right - size.left, h = size.bottom - size.top;
	gWindow = CreateWindowExW(0, info.lpszClassName, L"Cry of Fear - Mad Simon XI", STYLE,
		(GetSystemMetrics(SM_CXSCREEN) - w) / 2, (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h, nullptr, nullptr, instance, nullptr);
	const BOOL is_dark = TRUE;
	DwmSetWindowAttribute(gWindow, 20, &is_dark, sizeof(is_dark)); // USE_IMMERSIVE_DARK_MODE

	if (!error.empty())
		Say(error, true);
	const bool plays_at_once = has_game && options.find(L"-play") != std::wstring::npos;
	ShowWindow(gWindow, SW_SHOW);
	if (!has_game)
		gIsBusy = true;
	else if (plays_at_once)
		Play();

	MSG message;
	while (GetMessageW(&message, nullptr, 0, 0) > 0)
	{
		TranslateMessage(&message);
		DispatchMessageW(&message);
	}
	CloseHandle(only);
	return 0;
}
