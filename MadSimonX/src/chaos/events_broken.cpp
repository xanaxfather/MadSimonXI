#include "events.hpp"

#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <deque>

using namespace Chaos;
using namespace U::Gfx;

//
// The game pretends to be broken. Nothing here is real: no file is touched, no
// setting is changed, and the name of the event is told as soon as it is over.
//

// Something that looks random but is the same for the same time
static float Wobble(float t) { return sinf(t * 2.1f) + sinf(t * 5.3f + 1.0f) * 0.7f + sinf(t * 11.7f + 2.0f) * 0.4f; }

static std::string Format(const char *format, ...)
{
	char text[256];
	va_list args;
	va_start(args, format);
	vsnprintf(text, sizeof(text), format, args);
	va_end(args);
	return text;
}

static void Black(float a = 1.0f) { Rect(0.0f, 0.0f, Width(), Height, Color(0, 0, 0), std::clamp(a, 0.0f, 1.0f)); }

static void Centered(const char *text, float y, int size, const Color &color, bool smear = false)
{
	const float x = (Width() - TextWidth(text, size)) / 2.0f;
	smear ? SmearText(x, y, text, size, color) : Text(x, y, text, size, color);
}

// A gray window like the ones of the system
static void Window(float x, float y, float w, float h, const char *title)
{
	Rect(x, y, w, h, Color(236, 236, 236), 1.0f);
	Rect(x, y, w, 26.0f, Color(58, 64, 78), 1.0f);
	Outline(x, y, w, h, Color(40, 40, 46), 1.0f);
	Text(x + 10.0f, y + 5.0f, title, 14, Color(240, 240, 240));
	Text(x + w - 20.0f, y + 5.0f, "x", 14, Color(240, 240, 240));
}

static void Progress(float x, float y, float w, float part, const Color &color)
{
	Rect(x, y, w, 16.0f, Color(200, 200, 200), 1.0f);
	Rect(x, y, w * std::clamp(part, 0.0f, 1.0f), 16.0f, color, 1.0f);
	Outline(x, y, w, 16.0f, Color(120, 120, 120), 1.0f);
}

// Saved games

static void DrawSaves(const Run_t &r)
{
	Black(0.96f);
	Centered("CRY OF FEAR", 60.0f, 46, White, true);

	const float x = Width() / 2.0f - 300.0f;
	Panel(x, 160.0f, 600.0f, 380.0f);
	SmearText(x + 24.0f, 178.0f, r.v == 0 ? "CHECKING SAVED GAMES" : r.v == 1 ? "DELETING SAVED GAMES" : "SAVING", 22, r.v == 1 ? Red : White);

	const int done = static_cast<int>(r.t / 0.9f);
	for (int i = 0; i < 6; i++)
	{
		const float y = 226.0f + i * 44.0f;
		Slot(x + 20.0f, y, 560.0f, 38.0f);
		Text(x + 34.0f, y + 10.0f, Format("SAVE %02d", i + 1).c_str(), 16, Normal);

		if (i > done)
			continue;
		const char *state = i == done && r.t < 5.4f ? "..." : r.v == 0 ? (i == 2 ? "Not yours" : "Corrupted") : r.v == 1 ? "Deleted" : "Overwritten with nothing";
		Text(x + 560.0f - TextWidth(state, 16), y + 10.0f, state, 16, Color(225, 60, 45));
	}

	if (r.t > 5.6f)
		Centered(r.v == 2 ? "Progress saved." : "No saved games were found.", 570.0f, 20, White);
}

// Connection

static std::deque<std::pair<float, Vector>> gTrack;

static void DrawConnection(const Run_t &r)
{
	static const char *const c_left[] = { "Simon left the game", "Sophie left the game", "The doctor left the game (timed out)", "Monster #4 left the game (ragequit)", "The person behind you joined the game", "Everybody else left the game" };

	if (r.v == 2)
	{
		for (int i = 0; i < min(static_cast<int>(r.t / 2.2f), 6); i++)
			Text(28.0f, 420.0f + i * 22.0f, c_left[i], 15, i == 4 ? Color(236, 60, 50) : Color(230, 180, 60));
		return;
	}

	const float left = r.duration - r.t - 1.5f;
	if (left > 0.0f)
	{
		const float x = Width() - 330.0f;
		Text(x, 60.0f, "WARNING: Connection Problem", 16, Color(255, 120, 30));
		Text(x, 82.0f, Format("Auto-disconnect in %.1f seconds", left).c_str(), 16, Color(255, 120, 30));
	}
	else
	{
		Black();
		Centered("Disconnected", 300.0f, 26, Normal);
		Centered("Reason: nobody is on the other side", 340.0f, 16, Dim);
	}
}

// Menu

static void DrawMenu(const Run_t &r)
{
	static const char *const c_items[] = { "Resume", "New game", "Load game", "Options", "Quit" };

	Black(0.9f);
	SmearText(90.0f, 120.0f, "CRY OF FEAR", 64, White);

	// Somebody else has the mouse.
	const float part = std::clamp((r.t - 1.2f) / 2.2f, 0.0f, 1.0f), eased = part * part * (3.0f - 2.0f * part);
	const int target = r.v ? 4 : 1;
	const float mx = 620.0f + (170.0f - 620.0f) * eased, my = 560.0f + (292.0f + target * 46.0f - 560.0f) * eased;

	for (int i = 0; i < 5; i++)
	{
		const float y = 280.0f + i * 46.0f;
		const bool hovered = my > y - 4.0f && my < y + 34.0f && mx < 330.0f;
		SmearText(96.0f, y, c_items[i], 28, hovered ? Red : Normal);
	}

	if (r.t > 4.0f)
	{
		const float x = Width() / 2.0f - 40.0f;
		Panel(x - 20.0f, 300.0f, 520.0f, 150.0f);
		SmearText(x, 318.0f, r.v ? "LEAVING ALREADY?" : "NEW GAME", 22, White);
		Text(x, 356.0f, r.v ? "Everything you did today will be forgotten." : "All of your progress will be deleted.", 16, Normal);
		Text(x, 400.0f, r.t > 5.6f ? "> Yes" : "  Yes", 18, r.t > 5.6f ? Red : White);
		Text(x + 120.0f, 400.0f, "  No", 18, Dim);
	}
	Cursor(mx, my);
}

// Files

static void DrawFiles(const Run_t &r)
{
	static const char *const c_files[] = { "models\\player.mdl", "maps\\c_start.bsp", "sound\\subtitles\\mom.wav", "save\\save01.sav", "models\\sophie.mdl", "maps\\c_ending1.bsp", "sound\\ambience\\new_chapter.wav",
		"models\\weapons\\glock\\v_glock.mdl", "gfx\\env\\black.tga", "maps\\c_nightmare1.bsp", "models\\slower.mdl", "cl_dlls\\client.dll", "sound\\phone\\phone_ringing.wav", "simon.exe" };
	static const char *const c_titles[] = { "Uninstall Cry of Fear", "Disk Cleanup", "Moving to trash" };
	static const char *const c_actions[] = { "Removing", "Shredding", "Throwing away" };
	static const char *const c_ends[] = { "One file could not be removed: you.", "You will free up 1 life.", "The trash is full of fear." };

	const float x = Width() / 2.0f - 250.0f, y = 250.0f, part = min(r.t / (r.duration - 3.0f), 1.0f);
	Window(x, y, 500.0f, 190.0f, c_titles[r.v]);

	if (part < 1.0f)
	{
		Text(x + 20.0f, y + 46.0f, Format("%s %s", c_actions[r.v], c_files[static_cast<int>(r.t * 6.0f) % std::size(c_files)]).c_str(), 14, Color(40, 40, 40));
		Text(x + 20.0f, y + 112.0f, Format("%d%% complete, %d files left", static_cast<int>(part * 100.0f), static_cast<int>((1.0f - part) * 6641.0f)).c_str(), 13, Color(90, 90, 90));
	}
	else
		Text(x + 20.0f, y + 46.0f, c_ends[r.v], 14, Color(150, 20, 20));

	Progress(x + 20.0f, y + 80.0f, 460.0f, part, Color(40, 150, 60));
	Rect(x + 380.0f, y + 146.0f, 100.0f, 28.0f, Color(214, 214, 214), 1.0f);
	Outline(x + 380.0f, y + 146.0f, 100.0f, 28.0f, Color(130, 130, 130), 1.0f);
	Text(x + 406.0f, y + 152.0f, "Cancel", 14, Color(150, 150, 150));
}

static void DrawUpdate(const Run_t &r)
{
	Rect(0.0f, 0.0f, Width(), Height, r.v ? Color(20, 20, 24) : Color(0, 90, 158), 1.0f);

	// Dots that go around
	for (int i = 0; i < 6; i++)
	{
		const float a = r.t * 3.4f - i * 0.32f + 0.6f * sinf(r.t * 1.7f - i * 0.3f);
		Rect(Width() / 2.0f + cosf(a) * 26.0f - 3.0f, 290.0f + sinf(a) * 26.0f - 3.0f, 6.0f, 6.0f, Color(255, 255, 255), 0.95f);
	}

	const float part = r.v ? 1.0f - r.t / r.duration : r.t / r.duration;
	Centered(Format(r.v ? "Undoing everything you did  %d%%" : "Working on updates  %d%% complete", static_cast<int>(part * 100.0f)).c_str(), 350.0f, 22, White);
	Centered(r.v ? "Do not turn around." : "Please keep your fear turned on. This will take a while.", 384.0f, 18, White);
}

// Demo

static void DrawDemo(const Run_t &r)
{
	if (r.v == 0)
	{
		Text(Width() - 330.0f, 600.0f, "Activate Cry of Fear", 24, Color(210, 210, 210));
		Text(Width() - 330.0f, 632.0f, "Go to the basement to activate Simon.", 15, Color(190, 190, 190));
		return;
	}

	const float left = r.duration - 6.0f - r.t;
	if (left > 0.0f)
	{
		SmearText(Width() - 320.0f, 40.0f, "DEMO VERSION", 22, White);
		Text(Width() - 320.0f, 70.0f, Format("Time left  00:%02d", static_cast<int>(ceilf(left))).c_str(), 18, left < 5.0f ? Red : Normal);
		return;
	}

	Black();
	Centered("THANK YOU FOR PLAYING", 250.0f, 46, White, true);
	Centered("The full game has more doors, more stairs and a way out.", 330.0f, 18, Normal);
	if (left < -2.5f)
		Centered("Your progress was not saved.", 366.0f, 16, Red);
}

static void DrawCredits(const Run_t &r)
{
	static const char *const c_good[18] = { "THE END", "", "Simon", "as himself", "", "The person behind you", "as nobody", "", "Stairs", "too many", "", "Doors that were locked", "all of them", "", "No monsters were harmed", "because you missed", "", "Based on a true nightmare" };
	static const char *const c_bad[18] = { "THE WORST ENDING", "", "Everybody", "went home without you", "", "The phone", "nobody called back", "", "Battery", "1%", "", "The door", "was open all the time", "", "Everything you saved", "did not matter", "", "See you tomorrow" };
	const auto &lines = r.v ? c_bad : c_good;

	Black(r.t * 1.5f);
	for (int i = 0; i < 18; i++)
	{
		const float y = 700.0f - r.t * 92.0f + i * 34.0f;
		if (y < -60.0f || y > Height)
			continue;
		Centered(lines[i], y, i ? 20 : 48, i % 3 == 2 ? Dim : White, !i);
	}
}

// Monitor

static void DrawNoSignal(const Run_t &r)
{
	// The cable comes loose and is put back again.
	if (r.v == 1 && Wobble(r.t) > 0.0f)
		return;

	Black();

	constexpr float w = 250.0f, h = 84.0f;
	const float px = fabsf(fmodf(r.t * 90.0f, (Width() - w) * 2.0f) - (Width() - w)), py = fabsf(fmodf(r.t * 62.0f + 100.0f, (Height - h) * 2.0f) - (Height - h));
	Rect(px, py, w, h, Color(16, 24, 120), 1.0f);
	Outline(px, py, w, h, Color(200, 200, 220), 1.0f);
	const char *text = r.v == 2 ? "POWER SAVING" : "NO SIGNAL";
	Text(px + (w - TextWidth(text, 24)) / 2.0f, py + 18.0f, text, 24, White);
	const char *small_text = r.v == 2 ? "Move to wake it up" : "Check the cable";
	Text(px + (w - TextWidth(small_text, 13)) / 2.0f, py + 54.0f, small_text, 13, Color(190, 190, 210));
}

// Console

static void DrawConsole(const Run_t &r)
{
	static const char *const c_typed[] = { "god off", "sv_fear 9999", "ent_create monster_behind_you", "lights 0", "say hello simon", "lock doors", "quit" };
	static const char *const c_answers[] = { "godmode was never on", "\"sv_fear\" changed to \"9999\"", "created 1 entity, 2 meters away", "all lights will go out now", "he does not answer", "37 doors locked", "you can not leave" };
	static const char *const c_log[] = { "SV_StartSound: ambience/scream.wav not precached", "Warning: player is still here", "ED_Alloc: no free edicts", "Simon stuck in wall", "Entity 'sophie' not found", "Host_Error: bad fear index",
		"leak: monster outside of map", "PM Got a NaN velocity on simon", "Too many regrets in queue", "Tried to save in a bad dream", "c_home.bsp: file not found", "Memory of last summer: freed" };
	static const char *const c_cheats[] = { "Unknown command: courage", "Cheat detected: looking away", "Cheat detected: breathing", "Removing 3 saves...", "Calling your mother...", "Achievements disabled", "Hope disabled", "Please do not resist" };

	const float h = 330.0f * std::clamp(min(r.t, r.Left()) * 4.0f, 0.0f, 1.0f);
	Rect(0.0f, h - 330.0f, Width(), 330.0f, Color(8, 8, 10), 0.93f);
	Rect(0.0f, h - 1.0f, Width(), 2.0f, Color(150, 60, 30), 1.0f);

	float y = h - 46.0f;
	auto line = [&](const std::string &text, const Color &color)
		{
			if (y > h - 325.0f && y > 0.0f)
				Text(16.0f, y, text.c_str(), 15, color);
			y -= 21.0f;
		};

	if (r.v == 0)
	{
		const float part = r.t / 2.6f;
		const int now = static_cast<int>(part);
		const std::string typed = now < 7 ? c_typed[now] : "";
		const auto length = static_cast<size_t>(std::clamp((part - now) * 1.5f, 0.0f, 1.0f) * typed.size());
		line("] " + typed.substr(0, length) + (fmodf(r.t, 0.6f) < 0.3f ? "_" : ""), White);
		for (int i = min(now, 7) - 1; i >= 0; i--)
		{
			line(c_answers[i], Color(200, 170, 110));
			line(std::string("] ") + c_typed[i], Normal);
		}
		return;
	}

	const int count = static_cast<int>(r.t * (r.v == 1 ? 7.0f : 1.1f));
	for (int i = r.v == 1 ? count : min(count, 7); i >= max(count - 15, 0); i--)
	{
		if (r.v == 1)
			line(c_log[(i * 7 + r.seed) % 12], i % 5 ? Color(190, 186, 180) : Color(230, 70, 50));
		else
			line(c_cheats[i], Color(236, 70, 50));
	}
}

// A new chapter

static void DrawChapter(const Run_t &r)
{
	static const char *const c_small[] = { "CHAPTER ONE", "THE LAST CHAPTER", "CHAPTER 404" };
	static const char *const c_big[] = { "ALL OVER AGAIN", "YOU ARE TOO LATE", "CHAPTER NOT FOUND" };

	Black();
	if (r.t < 2.8f)
	{
		Text(60.0f, 610.0f, "LOADING...", 26, Normal);
		Rect(60.0f, 650.0f, Width() - 120.0f, 3.0f, Color(70, 68, 64), 1.0f);
		Rect(60.0f, 650.0f, (Width() - 120.0f) * min(r.t / 2.4f, 1.0f), 3.0f, Color(200, 196, 188), 1.0f);
		return;
	}

	SetOpacity(std::clamp(min((r.t - 3.0f) * 0.9f, r.Left() * 1.2f), 0.0f, 1.0f));
	Centered(c_small[r.v], 280.0f, 20, Dim);
	Centered(c_big[r.v], 312.0f, 54, White, true);
	SetOpacity(1.0f);
}

// Votes

static void DrawVoting(const Run_t &r)
{
	constexpr float x = 30.0f, y = 250.0f;
	const int yes = min(static_cast<int>(r.t / 1.1f), 7);

	Panel(x, y, 320.0f, 150.0f);
	Text(x + 18.0f, y + 14.0f, "Vote called by: the one behind you", 13, Dim);
	SmearText(x + 18.0f, y + 36.0f, r.v ? "CHANGE THE MAP TO: HOME" : "KICK PLAYER: SIMON", 20, White);
	Text(x + 18.0f, y + 74.0f, Format("Yes  %d", yes).c_str(), 17, Color(120, 190, 90));
	Text(x + 18.0f, y + 98.0f, "No   0", 17, Color(210, 80, 60));
	for (int i = 0; i < 8; i++)
		Outline(x + 110.0f + i * 22.0f, y + 78.0f, 16.0f, 16.0f, Color(140, 136, 128), 0.7f);
	for (int i = 0; i < yes; i++)
		Rect(x + 113.0f + i * 22.0f, y + 81.0f, 10.0f, 10.0f, Color(120, 190, 90), 1.0f);

	if (r.t < 8.2f)
		return;

	if (r.v)
		Centered("Vote passed. There is no map with this name.", 200.0f, 22, White, true);
	else
	{
		Black();
		Centered("You have been kicked from the game", 300.0f, 26, Normal);
		Centered("Reason: too scared", 340.0f, 16, Dim);
	}
}

static void DrawDifficulty(const Run_t &r)
{
	static const char *const c_names[] = { "NIGHTMARE", "PERMADEATH", "BABY MODE" };
	static const char *const c_notes[] = { "Monsters are stronger. Saving is turned off. This can not be changed back.", "If you die now, your saved games will be deleted.", "Monsters will ask before they bite." };

	SetOpacity(std::clamp(min(r.t * 2.0f, r.Left()), 0.0f, 1.0f));
	Fade(Width() / 2.0f, 180.0f, 480.0f, 150.0f, Color(0, 0, 0), 0.8f);
	FadeIn(Width() / 2.0f - 480.0f, 180.0f, 480.0f, 150.0f, Color(0, 0, 0), 0.8f);
	Centered("The difficulty was changed to", 196.0f, 16, Dim);
	Centered(c_names[r.v], 220.0f, 54, r.v == 2 ? Color(240, 170, 200) : Red, true);
	Centered(c_notes[r.v], 292.0f, 16, White);
	SetOpacity(1.0f);
}

static void DrawHealth(const Run_t &r)
{
	static const char *const c_glitch[] = { "-2147483648", "NaN", "ERR", "0x0000F3A2", "-1", "9.99e+37" };

	const int i = static_cast<int>(r.t * 9.0f) + r.seed;
	const std::string value = r.v == 0 ? c_glitch[i % 6] : Format("%d", static_cast<int>(100.0f - powf(r.t, 2.4f)));
	const float shake = fmodf(r.t, 0.9f) < 0.15f ? Random(-6.0f, 6.0f) : 0.0f;

	SmearText(44.0f + shake, 560.0f, "HEALTH", 18, Dim);
	SmearText(44.0f - shake, 582.0f, value.c_str(), 46, Red);
	if (r.v == 1 && r.t > 8.0f)
		SmearText(44.0f, 640.0f, "How are you still standing?", 16, Normal);
}

static void DrawPaused(const Run_t &r)
{
	if (r.v == 0 || fmodf(r.t, 1.0f) < 0.7f)
		Centered("PAUSED", 300.0f, 64, White, true);
	if (r.t > 6.0f)
		Centered(r.v ? "Not for them" : "Press any key to continue pretending", 380.0f, 16, Dim);
}

static void DrawDriver(const Run_t &r)
{
	if (r.Left() > 3.0f)
		return;

	// The picture is gone for a moment, then a small window tells why.
	if (r.Left() > 2.0f)
	{
		Black();
		return;
	}

	const float x = Width() - 390.0f;
	constexpr float y = 590.0f;
	Rect(x, y, 360.0f, 84.0f, Color(40, 42, 50), 0.97f);
	Outline(x, y, 360.0f, 84.0f, Color(90, 94, 106), 1.0f);
	Text(x + 16.0f, y + 14.0f, "Display driver stopped responding", 15, White);
	Text(x + 16.0f, y + 38.0f, "and has recovered. It saw something", 13, Color(190, 190, 196));
	Text(x + 16.0f, y + 55.0f, "that it does not want to draw again.", 13, Color(190, 190, 196));
}

static void DrawBattery(const Run_t &r)
{
	const int left = max(static_cast<int>(9.0f - 9.0f * r.t / (r.duration - 2.0f)), 0);
	const float x = Width() - 150.0f;
	constexpr float y = 40.0f;
	Outline(x, y, 70.0f, 32.0f, White, 1.0f);
	Rect(x + 70.0f, y + 9.0f, 5.0f, 14.0f, White, 1.0f);
	if (fmodf(r.t, 0.8f) < 0.5f)
		Rect(x + 4.0f, y + 4.0f, max(62.0f * left / 30.0f, 3.0f), 24.0f, Red, 1.0f);
	Text(x - 56.0f, y + 6.0f, Format("%d%%", left).c_str(), 20, White);
	if (left <= 2)
		Centered("Please plug in your computer", 600.0f, 18, Normal);
}

static void DrawMemory(const Run_t &r)
{
	if (r.Left() < 2.2f)
		Text(28.0f, 660.0f, "Memory was freed. You will not remember.", 15, Normal);
	else if (r.t > 4.0f)
		Text(28.0f, 660.0f, Format("Low memory: %d KB left", max(static_cast<int>(4096.0f * (1.0f - r.t / r.duration)), 12)).c_str(), 15, Color(230, 120, 50));
}

static void DrawEmpty(const Run_t &r)
{
	if (r.t < 6.0f)
		Centered(r.v ? "Weapons are not allowed on this map." : "Your inventory could not be loaded.", 560.0f, 20, White, true);
	if (r.t > 2.5f && r.t < 6.0f)
		Centered(r.v ? "They were given to somebody else." : "0 of 9 items were restored.", 590.0f, 15, Dim);
}

void Chaos::AddBrokenEvents()
{
	auto add = [](Event_t &&e) { Events().push_back(std::move(e)); };

	add({ "missingtextures", "Missing Textures", CAT_BROKEN, 22, USES_SCREEN | IS_PRANK, { "Purple and black", "Nothing is loaded", "The wrong ones", "Only some of them" },
		[](Run_t &r)
		{
			UseShader("missing", static_cast<float>(r.v));
			gFrame.strength = 2.0f;
		} });

	add({ "graphicscard", "Dying Graphics Card", CAT_BROKEN, 18, USES_SCREEN | IS_NASTY | IS_PRANK, { "Loose blocks", "Melting", "Torn to pieces" },
		[](Run_t &r)
		{
			if (r.Left() > 2.0f)
				UseShader("artifacts", static_cast<float>(r.v), min(r.t / (r.duration - 3.0f), 1.0f));
			if (r.Left() < 3.0f && !r.i[0]++)
				Sound("ambience/elec2.wav", 1.0f);
			Draw2D(DrawDriver, r);
		} });

	add({ "lowresolution", "Falling Resolution", CAT_BROKEN, 22, USES_SCREEN | IS_PRANK, { "Smaller and smaller", "The battery is low" },
		[](Run_t &r)
		{
			const float part = min(r.t / (r.duration - 2.0f), 1.0f);
			const float size = r.v ? 2.0f + floorf(part * 3.0f) * 2.0f : 2.0f + floorf(part * 8.0f) * 2.0f;
			if (r.Left() > 1.0f)
				UseShader("pixels", 0.0f, size * ScreenScale(), r.v ? 12.0f : 24.0f);
			if (r.v)
			{
				const float dim = 1.0f - part * 0.5f;
				Tint(dim, dim, dim);
				if (r.Every(4.0f))
					Sound("weapons/mobile/low_battery_warn.wav", 0.8f);
				Draw2D(DrawBattery, r);
			}
		} });

	add({ "memory", "Out of Memory", CAT_BROKEN, 18, USES_SCREEN | IS_NASTY | IS_PRANK, { "Slower and slower", "In fits and starts" },
		[](Run_t &r)
		{
			const float part = r.t / (r.duration - 2.5f);
			const float hold = r.v == 0 ? 0.03f + 0.5f * part * part : fmodf(r.t, 3.0f) < 1.6f * part + 0.3f ? 0.7f : 0.0f;
			if (part < 1.0f && hold > 0.0f)
			{
				UseShader("slideshow", hold);
				gFrame.strength = 2.0f;
			}
			Draw2D(DrawMemory, r);
		} });

	add({ "savedgames", "Your Saved Games Are Fine", CAT_BROKEN, 8, USES_HUD | IS_NASTY | IS_PRANK | IS_SOLO, { "Corrupted", "Deleted", "Overwritten" },
		[](Run_t &r)
		{
			gFrame.hide_hud = true;
			Draw2D(DrawSaves, r);
			if (r.t < 5.4f && r.Every(0.9f))
				Sound(r.v == 2 ? "save/save_yes.wav" : "save/save_no.wav", 1.0f);
		} });

	add({ "connection", "Connection Problem", CAT_BROKEN, 14, USES_HUD | IS_NASTY | IS_PRANK, { "Timed out", "Rubber band", "Everybody has left" },
		[](Run_t &r)
		{
			if (r.first)
				gTrack.clear();

			Draw2D(DrawConnection, r);
			gFrame.hide_hud = r.v == 0 && r.Left() < 1.5f; // Nothing but the message
			if (r.v != 1 || r.Left() < 1.5f)
				return;

			gTrack.push_back({ r.t, Me()->v.origin });
			while (gTrack.size() > 1 && gTrack.front().first < r.t - 1.1f)
				gTrack.pop_front();

			// Back to where the player was a moment ago.
			if (r.t > 2.0f && r.Every(Random(1.2f, 2.4f)))
			{
				Teleport(gTrack.front().second);
				gTrack.clear();
			}
		} });

	add({ "mainmenu", "Back to the Menu", CAT_BROKEN, 7.5f, USES_HUD | IS_NASTY | IS_PRANK | IS_SOLO, { "A new game", "Leaving already" },
		[](Run_t &r)
		{
			gFrame.hide_hud = true;
			Draw2D(DrawMenu, r);
			if ((r.t > 3.8f && r.i[0] == 0) || (r.t > 5.6f && r.i[0] == 1))
			{
				r.i[0]++;
				Sound("ui/buttonclick.wav", 1.0f);
			}
		} });

	add({ "uninstall", "Nothing Was Removed", CAT_BROKEN, 13, USES_HUD | IS_NASTY | IS_PRANK, { "Uninstalling", "Cleaning the disk", "Moving to trash" },
		[](Run_t &r) { Draw2D(DrawFiles, r); } });

	add({ "update", "There Was No Update", CAT_BROKEN, 7, USES_HUD | IS_NASTY | IS_PRANK | IS_SOLO, { "Working on updates", "Undoing changes" },
		[](Run_t &r)
		{
			gFrame.hide_hud = true;
			Draw2D(DrawUpdate, r);
		} });

	add({ "demo", "Demo Version", CAT_BROKEN, 24, USES_HUD | IS_PRANK, { "Not activated", "Time is up" },
		[](Run_t &r)
		{
			Draw2D(DrawDemo, r);
			const float left = r.duration - 6.0f - r.t;
			gFrame.hide_hud = r.v && left <= 0.0f;
			if (r.v && left > 0.0f && left < 5.0f && r.Every(1.0f))
				Sound("buttons/button9.wav", 0.5f);
		} });

	add({ "credits", "Not the End", CAT_BROKEN, 13, USES_HUD | IS_NASTY | IS_PRANK | IS_SOLO, { "The End", "The worst ending" },
		[](Run_t &r)
		{
			gFrame.hide_hud = true;
			Draw2D(DrawCredits, r);
			if (r.first)
				Sound(r.v ? "saker/horrormusic4.wav" : "ambience/ch1.wav", 0.8f);
		} });

	add({ "nosignal", "No Signal", CAT_BROKEN, 8, USES_HUD | IS_NASTY | IS_PRANK, { "Nothing at all", "Loose cable", "Power saving" },
		[](Run_t &r)
		{
			gFrame.hide_hud = r.v != 1;
			Draw2D(DrawNoSignal, r);
			if (r.first)
				Sound("ambience/elec1.wav", 1.0f);
		} });

	add({ "console", "Somebody Else Is Typing", CAT_BROKEN, 19, USES_HUD | IS_NASTY | IS_PRANK, { "Commands", "Nothing but errors", "Cheats detected" },
		[](Run_t &r)
		{
			Draw2D(DrawConsole, r);
			if (r.v)
				return;

			if (r.t < 18.0f && r.Every(2.6f))
				Sound("buttons/keyboard_type.wav", 0.6f);

			// Two of the commands work, at least for a moment.
			if (r.t > 7.8f && !r.i[0]++)
				SoundAt("slower/slower_alert10.wav", Eyes() - FlatForward() * 70.0f);
			if (r.t > 10.4f && r.t < 13.0f)
				HoldLight("b");
		} });

	add({ "newchapter", "Wrong Chapter", CAT_BROKEN, 8, USES_HUD | IS_NASTY | IS_PRANK | IS_SOLO, { "Chapter one", "The last chapter", "Chapter 404" },
		[](Run_t &r)
		{
			gFrame.hide_hud = true;
			Draw2D(DrawChapter, r);
			if (r.t > 2.8f && !r.i[0]++)
				Sound("ambience/new_chapter.wav", 1.0f);
		} });

	add({ "votekick", "Nobody Was Kicked", CAT_BROKEN, 11, USES_HUD | IS_PRANK, { "Kick Simon", "Change the map" },
		[](Run_t &r)
		{
			Draw2D(DrawVoting, r);
			gFrame.hide_hud = !r.v && r.t > 8.2f;
			if (r.t < 7.8f && r.Every(1.1f))
				Sound("common/votekick/votekick_notify.wav", 1.0f);
			if (r.t > 8.2f && !r.i[0]++)
				Sound(r.v ? "common/votekick/votekick_succeeded.wav" : "common/votekick/votekick_failed.wav", 1.0f);
		} });

	add({ "difficulty", "Only a Joke", CAT_BROKEN, 8, USES_HUD | IS_PRANK, { "Nightmare", "Permadeath", "Baby mode" },
		[](Run_t &r)
		{
			Draw2D(DrawDifficulty, r);
			if (r.first)
				Sound(r.v == 2 ? "saker/babylaugh12.wav" : "ambience/ctwist5.wav", 0.8f);
		} });

	add({ "wronghealth", "Integer Overflow", CAT_BROKEN, 16, USES_HUD | IS_PRANK, { "Not a number", "Going down" },
		[](Run_t &r) { Draw2D(DrawHealth, r); } });

	add({ "paused", "Paused", CAT_BROKEN, 12, USES_HUD | USES_KEYS | IS_NASTY | IS_PRANK, { "Only the sign", "Only you" },
		[](Run_t &r)
		{
			Draw2D(DrawPaused, r);
			if (r.v)
			{
				// They go on, the player nearly stops.
				gFrame.forward_scale = gFrame.side_scale = 0.15f;
				gFrame.yaw_scale = gFrame.pitch_scale = 0.35f;
				gFrame.release = IN_JUMP | IN_RUN;
			}
		} });

	add({ "fallingout", "Out of the World", CAT_BROKEN, 8, USES_VIEW | USES_KEYS | IS_NASTY | IS_PRANK, { "Through the floor", "Into the sky" },
		[](Run_t &r)
		{
			// Only the camera leaves, the player stays where he is.
			const float fall = r.Left() > 0.4f ? r.t : 0.0f;
			gFrame.through_walls = true;
			gFrame.shift = Vector(0.0f, 0.0f, (r.v ? 80.0f : -130.0f) * fall * fall);
			gFrame.pitch = r.v ? min(fall * 25.0f, 80.0f) : max(-fall * 25.0f, -75.0f);
			gFrame.roll = sinf(fall * 1.2f) * 12.0f;
			gFrame.force_move = true;
			gFrame.gun_down = 40.0f;
			if (r.first)
				Sound("ambience/wind1.wav", 0.9f);
		} });

	add({ "emptypockets", "Empty Pockets", CAT_BROKEN, 16, USES_WEAPON | IS_ALONE | IS_NASTY | IS_PRANK, { "Could not be loaded", "Not allowed here" },
		[](Run_t &r)
		{
			// The weapon is still there, the player only can not see or use it.
			gFrame.gun_down = 60.0f;
			gFrame.release = IN_ATTACK | IN_ATTACK2 | IN_RELOAD;
			Draw2D(DrawEmpty, r);
			if (r.first)
				Sound("common/wpn_denyselect.wav", 1.0f);
		} });

	add({ "animations", "Broken Animations", CAT_BROKEN, 30, USES_MODELS | NEEDS_MONSTER | IS_NASTY, { "Stuck", "Twitching", "The wrong ones" },
		[](Run_t &r)
		{
			gFrame.has_models = true;
			gFrame.models.anim = ANIM_STUCK + r.v;
		} });
}
