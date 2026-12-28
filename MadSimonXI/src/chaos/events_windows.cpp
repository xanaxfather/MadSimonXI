#include "fake_windows.hpp"
#include "fun_internal.hpp"
#include "utils/file_utils.hpp"

#include <Windows.h>

#include <cstdio>

using namespace Chaos;
using namespace Chaos::Fun;
using Fake::Label;
using Fake::Px;

//
// The PC pretends to be broken: Windows, the graphics card, the monitor. These should be
// believed, so they say what Windows says, in its own look, and the game stops like it does
// in a real crash. What gives them away is that they end, and then their name is told.
// Like in events_broken.cpp nothing is touched. No window can be clicked, and none is waited for.
//

// In 720 of the screen, as what covers all of it has no fixed size
static int Big(float units) { return max(static_cast<int>(units / Px()), 8); }

static std::string Say(const char *format, ...)
{
	char text[512];
	va_list args;
	va_start(args, format);
	vsnprintf(text, sizeof(text), format, args);
	va_end(args);
	return text;
}

// The picture and the sound get stuck, both at once
static void Stall()
{
	UseShader("slideshow", 100.0f);
	gFrame.strength = 2.0f;
	gFrame.mix.stuck = 2;
	Freeze();
	gFrame.timescale = 0.1f;
}

static void Whole(const Color &color, float a = 1.0f) { Rect(0.0f, 0.0f, Width(), Height, color, a); }

// Blue screen

static void DrawCode(float x, float y, float cell, int seed, const Color &color)
{
	Rect(x - cell, y - cell, 27.0f * cell, 27.0f * cell, White, 1.0f);
	const auto corner = [](int i, int j) { return max(abs(i - 3), abs(j - 3)); };
	for (int i = 0; i < 25; i++)
		for (int j = 0; j < 25; j++)
		{
			const int ring = min(min(corner(i, j), corner(24 - i, j)), corner(i, 24 - j));
			const bool on = ring <= 4 ? ring == 3 || ring <= 1 : i == 6 || j == 6 ? (i + j) % 2 == 0 : (Hash(i * 31 + j, seed) >> 7) & 1;
			if (on)
				Rect(x + i * cell, y + j * cell, cell, cell, color, 1.0f);
		}
}

static void DrawBlue(const Run_t &r)
{
	if (r.t < 0.9f)
		return;
	const bool simon = r.v == 1;

	// It starts again: nothing at all, the monitor finds no picture
	if (r.t > 6.3f)
		return Whole(Color(0, 0, 0), Clamp01(r.Left() * 3.0f));

	// Fast at first, then stuck, then done at once
	const float t = r.t - 1.3f;
	const int percent = t < 0.0f ? 0 : t < 1.7f ? static_cast<int>(t / 1.7f * 7.0f) * 5 : t < 3.4f ? 35 : min(35 + static_cast<int>((t - 3.4f) / 0.8f * 13.0f) * 5, 100);
	struct Code_t { const char *name, *number; bool is_driver; };
	static const Code_t c_codes[] = { { "VIDEO_TDR_FAILURE", "0x116", true }, { "DPC_WATCHDOG_VIOLATION", "0x133", false }, { "SYSTEM_THREAD_EXCEPTION_NOT_HANDLED", "0x7E", true }, { "KERNEL_SECURITY_CHECK_FAILURE", "0x139", false } };
	const Code_t &code = c_codes[(r.seed & 0xFFFF) % std::size(c_codes)];

	if (Fake::IsNewWindows() && !simon)
	{
		Whole(Color(0, 0, 0));
		Fake::Middle(300.0f, "Your device ran into a problem and needs to restart.", Big(24.0f), White);
		Fake::Middle(348.0f, Say("%d%% complete", percent).c_str(), Big(24.0f), White);
		Fake::Middle(610.0f, Say("Stop code: %s (%s)", code.name, code.number).c_str(), Big(13.0f), Color(200, 200, 200));
		if (code.is_driver)
			Fake::Middle(632.0f, Say("What failed: %s", Fake::Driver()).c_str(), Big(13.0f), Color(200, 200, 200));
		return;
	}

	const Color blue(0, 120, 215);
	const float x = Width() * 0.105f;
	Whole(blue);
	Label(x - 6.0f, 66.0f, ":(", Big(122.0f), White, FACE_SYSTEM_LIGHT);
	Label(x, 252.0f, simon ? "Simon ran into a problem and needs to restart. We're just" : "Your PC ran into a problem and needs to restart. We're just", Big(25.0f), White);
	Label(x, 285.0f, simon ? "collecting some of his feelings, and then we'll restart for you." : "collecting some error info, and then we'll restart for you.", Big(25.0f), White);
	Label(x, 340.0f, Say("%d%% complete", percent).c_str(), Big(25.0f), White);

	DrawCode(x + 3.0f, 418.0f, 3.2f, r.seed, blue);
	const float tx = x + 104.0f;
	Label(tx, 412.0f, "For more information about this issue and possible fixes, visit https://www.windows.com/stopcode", Big(12.0f), White);
	Label(tx, 454.0f, "If you call a support person, give them this info:", Big(10.0f), White);
	Label(tx, 472.0f, Say("Stop code: %s", simon ? "SIMON_HAS_NO_FRIENDS" : code.name).c_str(), Big(10.0f), White);
	if (code.is_driver && !simon)
		Label(tx, 487.0f, Say("What failed: %s", Fake::Driver()).c_str(), Big(10.0f), White);
}

// Not responding

static void DrawFrozen(const Run_t &r)
{
	if (r.t > 6.6f)
		return;

	// Windows puts a pale copy over a window that does not answer
	Whole(Color(255, 255, 255), 0.42f * Clamp01((r.t - 1.4f) * 5.0f));
	const float px = Px(), w = 432.0f * px, h = 210.0f * px, x = roundf((Width() - w) / 2.0f), y = roundf((Height - h) / 2.0f);
	const Vector start(Width() * 0.5f, Height * 0.56f, 0.0f), close(x + 150.0f * px, y + 131.0f * px, 0.0f), wait(x + 190.0f * px, y + 172.0f * px, 0.0f);
	if (r.t < 2.3f)
		return Fake::Pointer(start.x, start.y, r.t > 1.4f);

	const Vector mouse = r.t < 4.6f ? Fake::Glide(start, close, (r.t - 2.9f) / 0.9f) : Fake::Glide(close, wait, (r.t - 4.9f) / 0.6f);
	const auto choice = [&](float top, const char *text)
	{
		const bool hot = mouse.y > top && mouse.y < top + 40.0f * px && mouse.x > x + 10.0f * px && mouse.x < x + w - 10.0f * px;
		if (hot)
		{
			Rect(x + 10.0f * px, top, w - 20.0f * px, 40.0f * px, Color(229, 241, 251), 1.0f);
			Outline(x + 10.0f * px, top, w - 20.0f * px, 40.0f * px, Color(153, 209, 255), 1.0f);
		}
		// The arrow in front of it
		Rect(x + 24.0f * px, top + 19.0f * px, 14.0f * px, 2.0f * px, Color(0, 103, 192), 1.0f);
		for (int i = 0; i < 6; i++)
			for (int side : { -1, 1 })
				Rect(x + (37.0f - i) * px, top + (19.0f + side * i) * px, 2.0f * px, 2.0f * px, Color(0, 103, 192), 1.0f);
		Label(x + 50.0f * px, top + 9.0f * px, text, 16, Color(0, 51, 153));
	};

	for (int i = 6; i > 0; i--)
		Fake::Round(x - i * px, y - i * px + 4.0f * px, w + 2.0f * i * px, h + 2.0f * i * px, 8.0f * px + i * px, Color(0, 0, 0), 0.05f);
	const float corner = Fake::IsNewWindows() ? 8.0f * px : 0.0f;
	Fake::Round(x - px, y - px, w + 2.0f * px, h + 2.0f * px, corner + px, Color(120, 120, 120), 0.8f);
	Fake::Round(x, y, w, h, corner, White);
	Label(x + 10.0f * px, y + 8.0f * px, "Microsoft Windows", 12, Color(0, 0, 0));
	Label(x + 12.0f * px, y + 40.0f * px, Say("%s is not responding", Fake::Exe()).c_str(), 16, Color(0, 51, 153));
	Label(x + 12.0f * px, y + 72.0f * px, "If you close the program, you might lose information.", 12, Color(0, 0, 0));
	choice(y + 110.0f * px, "Close the program");
	choice(y + 152.0f * px, "Wait for the program to respond");
	Fake::Pointer(mouse.x, mouse.y);
}

// A crash

static void DrawCrash(const Run_t &r)
{
	if (r.v == 0 || r.t < 1.2f)
		return;
	if (r.Left() < 0.5f)
		return Whole(Color(0, 0, 0)); // As if it had been closed

	Fake::Box_t box;
	const Vector start(Width() * 0.58f, Height * 0.66f, 0.0f);
	const float at = r.duration - 2.3f; // The hand needs a moment to believe it
	const int hot = r.t > at + 0.8f ? 0 : -1;
	if (r.v == 1)
	{
		const unsigned where = 0x01D00000u + (Hash(r.seed) & 0xFFFFF);
		box = Fake::Message(Say("%s - Application Error", Fake::Exe()).c_str(), Fake::ICON_ERROR,
			{ Say("The instruction at 0x%08X referenced memory at 0x%08X. The memory could not be", where, 0x1Cu + (r.seed & 7) * 4), "read.", "", "Click on OK to terminate the program" }, { "OK" }, hot);
	}
	else
		box = Fake::Message("Microsoft Visual C++ Runtime Library", Fake::ICON_ERROR,
			{ "Runtime Error!", "", Say("Program: %s", Fake::Path(Fake::Exe()).c_str()), "", "This application has requested the Runtime to terminate it in an unusual way.", "Please contact the application's support team for more information." }, { "OK" }, hot);
	const Vector mouse = Fake::Glide(start, box.buttons[0], (r.t - at) / 0.9f);
	Fake::Pointer(mouse.x, mouse.y);
}

// The desktop

static void DrawDesktop(const Run_t &r)
{
	if (r.t < 1.1f)
		return;
	const float px = Px();
	if (r.t > 7.0f)
		return Whole(Color(0, 0, 0), Clamp01(r.Left() * 2.5f)); // The game starts again

	if (!Fake::Wallpaper())
	{
		const COLORREF own = GetSysColor(COLOR_DESKTOP); // A plain color
		Whole(Color(GetRValue(own), GetGValue(own), GetBValue(own)));
	}

	// The icons on the left, the game is one of them
	const float left = 12.0f * px, step = 100.0f * px;
	const auto icon = [&](int place, Fake::Icon_t what, const char *name, bool is_picked)
	{
		const float y = 10.0f * px + place * step, w = 76.0f * px;
		if (is_picked)
			Rect(left, y - 2.0f * px, w, 92.0f * px, Color(170, 200, 230), 0.35f);
		Fake::Icon(what, left + 14.0f * px, y + 4.0f * px, 48.0f * px);
		const float tx = left + (w - Fake::LabelWidth(name, 12)) / 2.0f;
		Label(tx + px, y + 59.0f * px, name, 12, Color(0, 0, 0));
		Label(tx, y + 58.0f * px, name, 12, White);
	};
	const bool is_picked = r.t > 5.35f;
	icon(0, Fake::ICON_BIN, "Recycle Bin", false);
	icon(1, Fake::ICON_PC, "This PC", false);
	icon(2, Fake::ICON_FOLDER, "New folder", false);
	icon(3, Fake::ICON_GAME, "Cry of Fear", is_picked);

	// The taskbar
	const bool is_light = Fake::IsLight();
	const float bar = 48.0f * px, top = Height - bar;
	const Color ink = is_light ? Color(20, 20, 20) : White;
	Rect(0.0f, top, Width(), bar, is_light ? Color(238, 238, 238) : Color(32, 32, 32), 0.96f);
	Rect(0.0f, top, Width(), px, is_light ? Color(210, 210, 210) : Color(60, 60, 60), 1.0f);
	const float middle = Fake::IsNewWindows() ? Width() / 2.0f - 66.0f * px : 10.0f * px;
	for (int i = 0; i < 4; i++)
		Rect(middle + (i % 2) * 12.0f * px, top + (13.0f + (i / 2) * 12.0f) * px, 11.0f * px, 11.0f * px, Color(0, 145, 234), 1.0f);
	Fake::Icon(Fake::ICON_FOLDER, middle + 48.0f * px, top + 12.0f * px, 24.0f * px);
	const bool is_open = r.t < 4.3f || r.t > 5.9f;
	if (is_open)
	{
		Fake::Icon(Fake::ICON_GAME, middle + 96.0f * px, top + 12.0f * px, 24.0f * px);
		Rect(middle + 100.0f * px, top + 43.0f * px, 16.0f * px, 3.0f * px, Color(0, 120, 215), 1.0f);
	}
	const std::string hours = Fake::Clock(false), day = Fake::Clock(true);
	Label(Width() - 16.0f * px - Fake::LabelWidth(hours.c_str(), 12), top + 8.0f * px, hours.c_str(), 12, ink);
	Label(Width() - 16.0f * px - Fake::LabelWidth(day.c_str(), 12), top + 24.0f * px, day.c_str(), 12, ink);

	const Vector start(Width() * 0.62f, Height * 0.7f, 0.0f), game(left + 40.0f * px, 10.0f * px + 3.3f * step, 0.0f);
	Vector mouse = start;
	if (r.t > 1.6f && r.t < 4.3f)
	{
		const auto box = Fake::Message(Say("%s - Application Error", Fake::Exe()).c_str(), Fake::ICON_ERROR,
			{ Say("The exception unknown software exception (0xc0000409) occurred in the application at"), Say("location 0x%08X.", 0x01D00000u + (Hash(r.seed) & 0xFFFFF)), "", "Click on OK to terminate the program" }, { "OK" }, r.t > 3.9f ? 0 : -1);
		mouse = Fake::Glide(start, box.buttons[0], (r.t - 2.9f) / 1.0f);
	}
	else if (r.t >= 4.3f)
		mouse = Fake::Glide(Vector(Width() * 0.62f, Height * 0.58f, 0.0f), game, (r.t - 4.4f) / 0.9f);
	Fake::Pointer(mouse.x, mouse.y, r.t > 5.9f);
}

// Memory

static void DrawMemory(const Run_t &r)
{
	if (r.t < 6.0f || r.Left() < 1.2f)
		return;
	const float at = r.duration - 3.2f;
	const auto box = Fake::Message("Microsoft Windows", Fake::ICON_WARNING,
		{ "Close programs to prevent information loss", "", "Your computer is low on memory. Save your files and close these programs:", Say("    %s", Fake::Exe()) }, { "OK" }, r.t > at + 0.8f ? 0 : -1, 420.0f);
	if (r.t < at - 0.4f)
		return;
	const Vector mouse = Fake::Glide(Vector(Width() * 0.55f, Height * 0.7f, 0.0f), box.buttons[0], (r.t - at) / 0.9f);
	Fake::Pointer(mouse.x, mouse.y);
}

// Files that go away

static const std::vector<std::string> &Files()
{
	// The real names of what is there
	static std::vector<std::string> s_names;
	if (s_names.empty())
	{
		for (const char *part : { "maps\\*.bsp", "models\\*.mdl", "sound\\ambience\\*.wav" })
		{
			WIN32_FIND_DATAA found;
			const std::string where = part;
			const HANDLE search = FindFirstFileA((U::File::InMod(where)).c_str(), &found);
			if (search == INVALID_HANDLE_VALUE)
				continue;
			do
				s_names.push_back(where.substr(0, where.find('*')) + found.cFileName);
			while (s_names.size() < 900 && FindNextFileA(search, &found));
			FindClose(search);
		}
		if (s_names.empty())
			s_names.push_back("maps\\c_start.bsp");
	}
	return s_names;
}

static void DrawFiles(const Run_t &r)
{
	const float part = Clamp01((r.t - 0.8f) / (r.duration - 1.6f));
	if (r.t < 0.4f || part >= 1.0f)
		return;

	const float px = Px(), w = 450.0f * px, h = (r.v == 1 ? 170.0f : 214.0f) * px, x = roundf(Width() * 0.5f - w * 0.5f), y = roundf(Height * 0.32f);
	const float corner = Fake::IsNewWindows() ? 8.0f * px : 0.0f;
	for (int i = 6; i > 0; i--)
		Fake::Round(x - i * px, y - i * px + 4.0f * px, w + 2.0f * i * px, h + 2.0f * i * px, corner + i * px, Color(0, 0, 0), 0.05f);
	Fake::Round(x - px, y - px, w + 2.0f * px, h + 2.0f * px, corner + px, Color(120, 120, 120), 0.8f);
	Fake::Round(x, y, w, h, corner, White);

	// It is never even: small files go in a row, big ones hold it up
	const float real = Clamp01(part + 0.03f * sinf(part * 40.0f) * (1.0f - part) * part * 4.0f);
	const Color ink(0, 0, 0), dim(96, 96, 96);
	if (r.v == 1)
	{
		static const char *const c_what[] = { "Temporary files", "Thumbnails", "DirectX Shader Cache", "Previous game saves", "Cry of Fear saved games" };
		Label(x + 10.0f * px, y + 8.0f * px, "Disk Cleanup", 12, ink);
		Label(x + 16.0f * px, y + 44.0f * px, "Disk Cleanup is removing unnecessary files on your machine.", 12, ink);
		Label(x + 16.0f * px, y + 74.0f * px, "Cleaning up drive (C:).", 12, ink);
		Label(x + 16.0f * px, y + 126.0f * px, Say("Cleaning: %s", c_what[min(static_cast<int>(part * 5.0f), 4)]).c_str(), 12, ink);
		Rect(x + 16.0f * px, y + 98.0f * px, w - 32.0f * px, 16.0f * px, Color(230, 230, 230), 1.0f);
		Rect(x + 16.0f * px, y + 98.0f * px, (w - 32.0f * px) * real, 16.0f * px, Color(6, 176, 37), 1.0f);
		Outline(x + 16.0f * px, y + 98.0f * px, w - 32.0f * px, 16.0f * px, Color(188, 188, 188), 1.0f);
		return;
	}

	const auto &files = Files();
	const bool is_bin = r.v == 2;
	const int count = is_bin ? 5 : 6641, left = static_cast<int>(ceilf((1.0f - real) * count));
	const int percent = static_cast<int>(real * 100.0f);
	const std::string name = is_bin ? Say("saveinfo%d.cof", 6 - max(left, 1)) : files[static_cast<size_t>(real * 6640.0f) % files.size()];
	const float gigabytes = 3.42f * (1.0f - real);
	const int seconds = max(static_cast<int>((1.0f - part) * r.duration / 5.0f) * 5 + 5, 5);

	Label(x + 10.0f * px, y + 8.0f * px, Say("%d%% complete", percent).c_str(), 12, ink);
	const std::string deleting = Say("Deleting %s items from ", is_bin ? "5" : "6,641");
	Label(x + 18.0f * px, y + 42.0f * px, deleting.c_str(), 12, dim);
	Label(x + 18.0f * px + Fake::LabelWidth(deleting.c_str(), 12), y + 42.0f * px, is_bin ? "Recycle Bin" : "cryoffear", 12, Color(0, 102, 204));
	Label(x + 18.0f * px, y + 62.0f * px, Say("%d%% complete", percent).c_str(), 16, ink);
	Rect(x + 18.0f * px, y + 94.0f * px, w - 36.0f * px, 14.0f * px, Color(230, 230, 230), 1.0f);
	Rect(x + 18.0f * px, y + 94.0f * px, (w - 36.0f * px) * real, 14.0f * px, Color(6, 176, 37), 1.0f);
	Outline(x + 18.0f * px, y + 94.0f * px, w - 36.0f * px, 14.0f * px, Color(188, 188, 188), 1.0f);
	Label(x + 18.0f * px, y + 122.0f * px, Say("Name:  %s", name.c_str()).c_str(), 12, dim);
	Label(x + 18.0f * px, y + 142.0f * px, Say("Time remaining:  %s", part < 0.12f ? "Calculating..." : Say("About %d seconds", seconds).c_str()).c_str(), 12, dim);
	Label(x + 18.0f * px, y + 162.0f * px, is_bin ? Say("Items remaining:  %d (%.1f KB)", left, left * 1.2f).c_str() : Say("Items remaining:  %d (%.2f GB)", left, gigabytes).c_str(), 12, dim);
	Label(x + 18.0f * px, y + 188.0f * px, "Fewer details", 12, Color(60, 60, 60));
}

// Update

static void DrawUpdate(const Run_t &r)
{
	if (r.t < 0.5f || r.Left() < 0.4f)
		return Whole(Color(0, 0, 0));
	Whole(Fake::IsNewWindows() ? Color(0, 0, 0) : Color(0, 90, 158));
	Fake::Spinner(Width() / 2.0f, 296.0f, 19.0f, r.t, 4.2f);

	// Most of the time it stands still
	const float part = r.t / r.duration;
	const int percent = part < 0.3f ? static_cast<int>(part * 90.0f) : part < 0.7f ? 27 : min(27 + static_cast<int>((part - 0.7f) * 130.0f), 100);
	Fake::Middle(346.0f, r.v ? "Undoing changes made to your computer" : Say("Working on updates  %d%% complete", percent).c_str(), Big(17.0f), White);
	Fake::Middle(370.0f, r.v ? Say("%d%% complete", percent).c_str() : "Please keep your computer on.", Big(17.0f), White);
	if (r.v)
		Fake::Middle(394.0f, "Please keep your computer on.", Big(17.0f), White);
}

// Not activated

static void DrawActivate(const Run_t &r)
{
	const float px = Px(), a = Clamp01(r.t * 0.5f);
	SetOpacity(0.55f * a);
	Label(Width() - 330.0f * px, Height - 126.0f * px, "Activate Windows", 20, White);
	Label(Width() - 330.0f * px, Height - 98.0f * px, "Go to Settings to activate Windows.", 14, White);
	SetOpacity(1.0f);
}

// The monitor

static float Wobble(float t) { return sinf(t * 2.1f) + sinf(t * 5.3f + 1.0f) * 0.7f + sinf(t * 11.7f + 2.0f) * 0.4f; }

static void DrawNoSignal(const Run_t &r)
{
	// A loose cable: the picture comes and goes, and each time the monitor has to find it again
	if (r.v == 1)
	{
		if (Wobble(r.t * 0.8f + r.seed % 7) > -0.2f || r.Left() < 0.5f)
			return;
		return Whole(Color(0, 0, 0));
	}

	Whole(Color(0, 0, 0));
	if (r.t < 1.3f || r.Left() < 1.2f)
		return;

	const float w = 300.0f, h = 92.0f, x = (Width() - w) / 2.0f, y = (Height - h) / 2.0f;
	Rect(x, y, w, h, Color(34, 36, 42), 1.0f);
	Rect(x, y, w, 24.0f, Color(50, 54, 64), 1.0f);
	Label(x + 12.0f, y + 5.0f, "DisplayPort", Big(12.0f), Color(210, 214, 220), FACE_GAME);
	const char *text = r.v == 2 && r.t > 4.0f ? "Entering power save mode" : "No signal";
	Label(x + (w - Fake::LabelWidth(text, Big(19.0f), FACE_GAME)) / 2.0f, y + 44.0f, text, Big(19.0f), White, FACE_GAME);
}

// The volume

static void DrawVolume(const Run_t &r)
{
	// Only while it is touched
	if (r.t - r.f[1] > 1.8f)
		return;
	const float px = Px(), w = 192.0f * px, h = 46.0f * px, x = roundf((Width() - w) / 2.0f), y = Height - 108.0f * px;
	const float in = Clamp01((1.8f - (r.t - r.f[1])) / 0.25f), slide = (1.0f - in) * 30.0f * px;
	const bool is_light = Fake::IsLight();
	const Color ink = is_light ? Color(26, 26, 26) : White, accent = is_light ? Color(0, 103, 192) : Color(76, 194, 255);
	SetOpacity(in);
	Fake::Round(x - px, y - px + slide, w + 2.0f * px, h + 2.0f * px, 9.0f * px, is_light ? Color(200, 200, 200) : Color(20, 20, 20), 0.9f);
	Fake::Round(x, y + slide, w, h, 8.0f * px, is_light ? Color(243, 243, 243) : Color(44, 44, 44), 0.97f);

	// A loudspeaker
	const float cx = x + 18.0f * px, cy = y + slide + h / 2.0f;
	Rect(cx - 6.0f * px, cy - 3.0f * px, 4.0f * px, 6.0f * px, ink, 1.0f);
	for (int i = 0; i < 6; i++)
		Rect(cx - 2.0f * px + i * px, cy - (3.0f + i) * px, px, (6.0f + 2.0f * i) * px, ink, 1.0f);
	const int waves = r.f[0] <= 0.005f ? 0 : r.f[0] < 0.34f ? 1 : r.f[0] < 0.67f ? 2 : 3;
	for (int i = 0; i < waves; i++)
		Rect(cx + (7.0f + i * 3.0f) * px, cy - (2.0f + i * 1.5f) * px, px, (4.0f + i * 3.0f) * px, ink, 0.9f);

	const float bar_x = x + 40.0f * px, bar_w = 108.0f * px, value = r.f[0];
	Fake::Round(bar_x, cy - 2.0f * px, bar_w, 4.0f * px, 2.0f * px, is_light ? Color(140, 140, 140) : Color(158, 158, 158));
	Fake::Round(bar_x, cy - 2.0f * px, max(bar_w * value, 4.0f * px), 4.0f * px, 2.0f * px, accent);
	const std::string number = Say("%d", static_cast<int>(value * 100.0f + 0.5f));
	Label(x + w - 32.0f * px, cy - 9.0f * px, number.c_str(), 14, ink);
	SetOpacity(1.0f);
}

// USB

static void DrawUsb(const Run_t &r)
{
	Fake::Toast(r, 3.2f, 9.0f, Fake::ICON_PC, "Windows", "USB device not recognized", "The last USB device you connected to this computer malfunctioned, and Windows does not recognize it.");
}

static void DrawBattery(const Run_t &r)
{
	Fake::Toast(r, 0.6f, 6.6f, Fake::ICON_WARNING, "Battery saver", "Your battery is running low (7%)", "You might want to plug in your PC.");
	Fake::Toast(r, 9.0f, 12.0f, Fake::ICON_WARNING, "Battery saver", "Battery level is critical (3%)", "Your PC will go to sleep soon.");
	if (r.t > 12.0f && r.t < 14.2f)
		Whole(Color(0, 0, 0));
}

static void DrawSaver(const Run_t &r)
{
	if (r.v)
		Fake::Toast(r, 1.0f, 7.0f, Fake::ICON_WARNING, "Battery saver", "Battery saver is on", "Some graphics features are turned off to save power.");
}

// Keys

static void DrawSticky(const Run_t &r)
{
	if (r.t < 0.7f || r.t > 5.2f)
		return;
	const bool is_filter = r.v == 1;
	const auto box = Fake::Message(is_filter ? "Filter Keys" : "Sticky Keys", Fake::ICON_COUNT, is_filter ?
		std::vector<std::string>{ "Do you want to turn on Filter Keys?", "", "Filter Keys lets you tell the keyboard to ignore brief or repeated keystrokes. The keyboard", "shortcut to turn on Filter Keys is to hold down the right SHIFT key for 8 seconds." } :
		std::vector<std::string>{ "Do you want to turn on Sticky Keys?", "", "Sticky Keys lets you use the SHIFT, CTRL, ALT, and Windows Logo keys by pressing one key at", "a time. The keyboard shortcut to turn on Sticky Keys is to press the SHIFT key 5 times." },
		{ "Yes", "No" }, r.t > 4.1f ? 0 : -1);
	// It wants to click "No", and slips
	const Vector start(Width() * 0.5f, Height * 0.68f, 0.0f);
	const Vector mouse = r.t < 3.5f ? Fake::Glide(start, box.buttons[1], (r.t - 2.0f) / 1.2f) : Fake::Glide(box.buttons[1], box.buttons[0], (r.t - 3.7f) / 0.4f);
	Fake::Pointer(mouse.x, mouse.y);
}

void Chaos::AddWindowsEvents()
{
	auto add = [](Event_t &&e) { Events().push_back(std::move(e)); };

	add({ "bluescreen", "Blue Screen", CAT_BROKEN, 7.5f, USES_SCREEN | USES_HUD | USES_KEYS | USES_TIME | USES_SOUND | IS_NASTY | IS_PRANK | IS_SOLO,
		{ "Your PC ran into a problem", "Simon ran into a problem" },
		[](Run_t &r)
		{
			gFrame.hide_hud = true;
			if (r.t < 0.9f)
				Stall();
			else if (r.t < 6.9f)
			{
				// A PC that is gone makes no sound
				HoldVar("volume", 0.0f);
				Freeze();
				gFrame.timescale = 0.1f;
			}
			Draw2D(DrawBlue, r);
		} });

	add({ "notresponding", "Not Responding", CAT_BROKEN, 7.0f, USES_SCREEN | USES_HUD | USES_TIME | USES_SOUND | USES_KEYS | IS_NASTY | IS_PRANK,
		{ "Close or wait" },
		[](Run_t &r)
		{
			if (r.t < 6.6f)
				Stall();
			Draw2D(DrawFrozen, r);
			if (r.t > 2.3f && !r.i[0]++)
				Fake::WindowsSound("Windows Exclamation");
		} });

	add({ "fakecrash", "It Is Not a Bug", CAT_BROKEN, 5.5f, USES_SCREEN | USES_HUD | USES_SOUND | USES_TIME | USES_KEYS | IS_NASTY | IS_PRANK | IS_SOLO, { "Frozen", "Application error", "Runtime error" },
		[](Run_t &r)
		{
			// Without a window it stands still and goes on as if nothing was
			if (r.v || r.Left() > 0.3f)
				Stall();
			if (r.v && r.t > 1.2f && !r.i[0]++)
				Fake::WindowsSound("Windows Critical Stop");
			gFrame.hide_hud = r.v && r.Left() < 0.5f;
			Draw2D(DrawCrash, r);
		} });

	add({ "desktop", "Crash to Desktop", CAT_BROKEN, 9.0f, USES_SCREEN | USES_HUD | USES_KEYS | USES_TIME | USES_SOUND | IS_NASTY | IS_PRANK | IS_SOLO, { "To the desktop" },
		[](Run_t &r)
		{
			if (r.first)
				Fake::LoadWallpaper();
			if (r.t < 1.1f)
				Stall();
			else if (r.t < 8.4f)
			{
				gFrame.hide_hud = true;
				HoldVar("volume", 0.0f);
				Freeze();
				gFrame.timescale = 0.1f;
			}
			if (r.t > 1.6f && !r.i[0]++)
				Fake::WindowsSound("Windows Critical Stop");
			Draw2D(DrawDesktop, r);
		} });

	add({ "graphicscard", "Dying Graphics Card", CAT_BROKEN, 18, USES_SCREEN | USES_HUD | USES_SOUND | IS_NASTY | IS_PRANK, { "Broken memory", "Melting", "Torn to pieces" },
		[](Run_t &r)
		{
			// Worse and worse, then the driver starts again: black, and all is well
			const float end = r.duration - 2.6f;
			if (r.t < end)
				UseShader("artifacts", static_cast<float>(r.v), powf(r.t / end, 1.5f));
			if (r.t > end - 0.9f && r.t < end)
			{
				UseShader("slideshow", 100.0f);
				gFrame.strength = 2.0f;
				gFrame.mix.stuck = 2;
			}
			const bool is_black = r.t >= end && r.t < end + 1.7f;
			gFrame.hide_hud = is_black;
			if (is_black)
				Draw2D([](const Run_t &) { Whole(Color(0, 0, 0)); }, r);
		} });

	add({ "memory", "Out of Memory", CAT_BROKEN, 18, USES_SOUND | USES_HUD | IS_NASTY | IS_PRANK, { "Slower and slower", "In fits and starts" },
		[](Run_t &r)
		{
			// Real pauses, like a PC that has to put its memory on the disk. Long enough to be
			// felt, but never so long that Simon runs on for half a second without anybody.
			const float part = r.t / (r.duration - 1.5f);
			if (part < 1.0f && r.t > r.f[0])
			{
				Fake::Hang(r.v ? Random(0.12f, 0.16f + 0.08f * part) : 0.04f + 0.1f * part);
				r.f[0] = r.t + (r.v ? Random(1.0f, 2.6f) : 0.55f - 0.42f * part);
			}
			if (r.t > 6.0f && !r.i[0]++)
				Fake::WindowsSound("Windows Exclamation");
			Draw2D(DrawMemory, r);
		} });

	add({ "uninstall", "Nothing Was Removed", CAT_BROKEN, 13, USES_HUD | IS_NASTY | IS_PRANK, { "The whole game", "Cleaning the disk", "Emptying the bin" },
		[](Run_t &r) { Draw2D(DrawFiles, r); } });

	add({ "update", "There Was No Update", CAT_BROKEN, 9, USES_HUD | USES_KEYS | USES_TIME | IS_NASTY | IS_PRANK | IS_SOLO, { "Working on updates", "Undoing changes" },
		[](Run_t &r)
		{
			gFrame.hide_hud = true;
			if (r.Left() > 0.4f)
			{
				HoldVar("volume", 0.0f);
				Freeze();
				gFrame.timescale = 0.1f;
			}
			Draw2D(DrawUpdate, r);
		} });

	add({ "activate", "Not Activated", CAT_BROKEN, 40, IS_PRANK, { "In the corner" },
		[](Run_t &r) { Draw2D(DrawActivate, r); } });

	add({ "nosignal", "No Signal", CAT_BROKEN, 8, USES_HUD | IS_NASTY | IS_PRANK, { "Nothing at all", "Loose cable", "Power saving" },
		[](Run_t &r)
		{
			gFrame.hide_hud = r.v != 1;
			Draw2D(DrawNoSignal, r);
		} });

	add({ "lowbattery", "Low Battery", CAT_BROKEN, 16.0f, USES_TINT | USES_HUD | IS_NASTY | IS_PRANK, { "It goes to sleep" },
		[](Run_t &r)
		{
			// The screen of a laptop gets darker at once, and it is black before anybody has found the cable
			const float light = r.t < 0.8f ? 1.0f : r.t < 9.0f ? 0.62f : r.t < 12.0f ? 0.4f : Clamp01(0.4f + (r.t - 14.4f));
			Tint(light, light, light);
			if (r.t > 12.0f && r.t < 14.2f)
				gFrame.hide_hud = true;
			if (r.t > 0.6f && !r.i[0]++)
				Fake::WindowsSound("Windows Background");
			if (r.t > 9.0f && !r.i[1]++)
				Fake::WindowsSound("Windows Battery Critical");
			Draw2D(DrawBattery, r);
		} });

	add({ "lowresolution", "Falling Resolution", CAT_BROKEN, 22, USES_SCREEN | USES_HUD | IS_PRANK, { "Smaller and smaller", "Battery saver" },
		[](Run_t &r)
		{
			// In steps, each with the pause of a new mode
			static const float c_sizes[] = { 1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 6.0f };
			const int step = r.Left() < 1.0f ? 0 : r.v ? (r.t < 1.0f ? 0 : 3) : min(static_cast<int>(r.t / 3.6f) + 1, 5);
			if (step != r.i[0])
			{
				r.i[0] = step;
				Fake::Hang(0.35f);
			}
			if (step)
				UseShader("lowres", c_sizes[step] * ScreenScale());
			if (r.v && r.t > 1.0f)
				Tint(0.72f, 0.72f, 0.72f);
			if (r.v && r.t > 1.0f && !r.i[1]++)
				Fake::WindowsSound("Windows Background");
			Draw2D(DrawSaver, r);
		} });

	add({ "dyingmonitor", "Dying Monitor", CAT_BROKEN, 24, USES_SCREEN | IS_PRANK | IS_NASTY, { "Lines", "The light behind it", "A crack in the panel", "Dead pixels", "Loose panel" },
		[](Run_t &r) { UseShader("monitor", static_cast<float>(r.v), min(r.t / (r.duration * 0.7f), 1.0f)); } });

	add({ "tearing", "Screen Tearing", CAT_BROKEN, 26, USES_SCREEN | IS_PRANK, { "One tear", "Torn everywhere" },
		[](Run_t &r)
		{
			// The part below shows an older picture, so nothing is torn while nobody turns
			const float yaw = Yaw();
			float turned = yaw - r.f[0];
			turned -= 360.0f * floorf((turned + 180.0f) / 360.0f);
			r.f[0] = yaw;
			if (r.first)
				turned = 0.0f;
			const float speed = std::clamp(turned / max(r.dt, 0.001f), -500.0f, 500.0f) / 60.0f;
			r.f[1] += (speed - r.f[1]) * min(r.dt * 25.0f, 1.0f);
			UseShader("tearing", static_cast<float>(r.v), r.f[1] * 0.011f);
		} });

	add({ "volumeknob", "Who Turned It Down?", CAT_BROKEN, 22, USES_SOUND | IS_PRANK, { "Down to nothing", "Up and down" },
		[](Run_t &r)
		{
			if (r.first)
			{
				r.f[0] = 0.62f;
				r.f[1] = -10.0f;
				r.f[2] = r.v ? 0.10f : 0.0f;
				r.f[3] = 1.0f;
			}
			// In steps of two, like the keys do it
			const bool is_moving = r.v ? fmodf(r.t, 5.0f) > 1.5f : r.t > 1.0f && fmodf(r.t, 6.0f) < 3.4f;
			const float target = r.v ? (static_cast<int>(r.t / 5.0f) % 2 ? 1.0f : 0.08f) : 0.0f;
			if (r.t > r.f[3] && is_moving && fabsf(r.f[0] - target) > 0.01f && r.Left() > 2.0f)
			{
				r.f[0] = std::clamp(r.f[0] + (target > r.f[0] ? 0.02f : -0.02f), 0.0f, 1.0f);
				r.f[1] = r.t;
				r.f[3] = r.t + 0.06f;
			}
			// Never louder than the player has it
			if (r.Left() > 0.5f)
				HoldVar("volume", OwnValue("volume") * std::clamp(r.f[0] / 0.62f, 0.0f, 1.0f));
			Draw2D(DrawVolume, r);
		} });

	add({ "usbtrouble", "Loose USB Cable", CAT_BROKEN, 16, USES_KEYS | IS_NASTY | IS_PRANK, { "The mouse", "The keyboard" },
		[](Run_t &r)
		{
			// Out, in, out again, and longer each time
			static const float c_out[][2] = { { 0.5f, 1.4f }, { 3.0f, 4.6f }, { 7.0f, 7.5f }, { 10.0f, 12.8f } };
			bool is_out = false;
			for (const auto &at : c_out)
				is_out |= r.t > at[0] && r.t < at[1];
			if (is_out != (r.i[0] != 0))
			{
				r.i[0] = is_out;
				Fake::WindowsSound(is_out ? "Windows Hardware Remove" : "Windows Hardware Insert");
			}
			if (is_out && r.v == 0)
			{
				gFrame.yaw_scale = gFrame.pitch_scale = 0.0f;
				gFrame.release = IN_ATTACK | IN_ATTACK2;
			}
			else if (is_out)
			{
				gFrame.forward_scale = gFrame.side_scale = 0.0f;
				gFrame.release = IN_JUMP | IN_DUCK | IN_RUN | IN_USE | IN_RELOAD;
			}
			Draw2D(DrawUsb, r);
		} });

	add({ "stickykeys", "Sticky Keys", CAT_BROKEN, 24, USES_KEYS | USES_HUD | IS_NASTY | IS_PRANK, { "They stick", "Short presses do not count" },
		[](Run_t &r)
		{
			if (r.t > 0.7f && !r.i[0]++)
				Fake::WindowsSound("Windows Ding");
			Draw2D(DrawSticky, r);
			if (r.t < 4.6f || r.Left() < 0.3f)
				return;

			static const int c_keys[] = { IN_JUMP, IN_DUCK, IN_ATTACK, IN_RUN };
			static float s_since[std::size(c_keys)], s_until[std::size(c_keys)];
			static float s_ahead, s_side, s_ahead_until, s_side_until;
			if (!r.i[1]++)
			{
				std::fill(std::begin(s_since), std::end(s_since), 0.0f);
				std::fill(std::begin(s_until), std::end(s_until), 0.0f);
				s_ahead_until = s_side_until = 0.0f;
			}

			// What the player holds. A key that only this event presses is not counted
			const int held = Me()->v.button & ~r.i[2];
			r.i[2] = 0;
			for (size_t i = 0; i < std::size(c_keys); i++)
			{
				if (held & c_keys[i])
				{
					s_since[i] += r.dt;
					s_until[i] = r.t + 1.1f;
					if (r.v && s_since[i] < 0.35f)
						gFrame.release |= c_keys[i];
				}
				else
				{
					s_since[i] = 0.0f;
					if (!r.v && r.t < s_until[i])
					{
						gFrame.press |= c_keys[i];
						r.i[2] |= c_keys[i];
					}
				}
			}
			if (r.v)
				return;

			// He walks on for a moment after the key was let go
			const float ahead = held & IN_FORWARD ? 1.0f : held & IN_BACK ? -1.0f : 0.0f, side = held & IN_MOVERIGHT ? 1.0f : held & IN_MOVELEFT ? -1.0f : 0.0f;
			if (ahead)
			{
				s_ahead = ahead;
				s_ahead_until = r.t + 0.9f;
			}
			else if (r.t < s_ahead_until)
				gFrame.add_forward = s_ahead * 180.0f;
			if (side)
			{
				s_side = side;
				s_side_until = r.t + 0.9f;
			}
			else if (r.t < s_side_until)
				gFrame.add_side = s_side * 180.0f;
		} });
}
