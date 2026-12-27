#include "fake.hpp"
#include "fun_internal.hpp"

#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <deque>

using namespace Chaos;
using namespace Chaos::Fun;

//
// The game pretends to be broken. Nothing here is real: no file is touched, no
// setting is changed, and the name of the event is told as soon as it is over.
//
// Most of it is meant to be believed, with the screens and the words of the game and its
// engine. Only a few are silly. What Windows and the PC do is in events_windows.cpp.
//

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

// Saved games

static void DrawSaves(const Run_t &r)
{
	// The screen of the game with the saved games of the player, only what happens on it is not true
	static std::vector<std::string> s_slots;
	if (r.t < 0.1f || s_slots.empty())
		s_slots = Fake::Slots();

	Black(0.8f);
	const float unit = 1.0f / Scale(), x = roundf((Width() - 640.0f * unit) / 2.0f), y = roundf((Height - 480.0f * unit) / 2.0f);
	Picture("gfx/vgui/save_load.tga", x, y, 480.0f * unit);

	static const float c_rows[] = { 154.0f, 190.0f, 226.0f, 262.0f, 296.0f };
	const int done = static_cast<int>((r.t - 1.8f) / 0.8f + 1.0f) - 1;
	for (int i = 0; i < 5; i++)
	{
		std::string text = s_slots[i];
		if (r.t > 1.8f && i <= done)
			text = r.v == 0 ? (text.empty() ? "" : "Saved game is corrupted") : r.v == 1 ? "" : s_slots[4].empty() ? "c_start" : s_slots[4];
		const bool is_bad = r.v == 0 && r.t > 1.8f && i <= done;
		PlainText(x + 97.0f * unit, y + (c_rows[i] + 5.0f) * unit, text.c_str(), 16, is_bad ? Color(200, 60, 50) : White, FACE_GAME);
	}
	Fake::Pointer(Width() / 2.0f + 40.0f, Height / 2.0f + 90.0f);
}

// Connection

static std::deque<std::pair<float, Vector>> gTrack;

// A window of the engine, in the gray of the game
static Fake::Box_t GameWindow(const char *title, const std::vector<const char *> &lines, const std::vector<const char *> &buttons, int hot)
{
	const float px = 1.0f / Scale(), w = 384.0f * px, h = (104.0f + lines.size() * 18.0f) * px;
	Fake::Box_t box{};
	box.x = roundf((Width() - w) / 2.0f);
	box.y = roundf((Height - h) / 2.0f);
	Rect(box.x, box.y, w, h, Color(40, 40, 40), 0.92f);
	Outline(box.x, box.y, w, h, Color(112, 112, 112), 1.0f);
	PlainText(box.x + 14.0f * px, box.y + 9.0f * px, title, 15, White, FACE_MENU);
	for (size_t i = 0; i < lines.size(); i++)
		PlainText(box.x + 22.0f * px, box.y + (42.0f + i * 18.0f) * px, lines[i], 14, Color(200, 200, 200), FACE_MENU);
	for (size_t i = 0; i < buttons.size() && i < 3; i++)
	{
		const float bw = 92.0f * px, bh = 24.0f * px, x = box.x + w - (buttons.size() - i) * 102.0f * px - 6.0f * px, y = box.y + h - 38.0f * px;
		const bool is_hot = hot == static_cast<int>(i);
		Rect(x, y, bw, bh, is_hot ? Color(90, 90, 90) : Color(56, 56, 56), 1.0f);
		Outline(x, y, bw, bh, Color(130, 130, 130), 1.0f);
		PlainText(x + 10.0f * px, y + 4.0f * px, buttons[i], 14, is_hot ? White : Color(200, 200, 200), FACE_MENU);
		box.buttons[i] = Vector(x + bw * 0.5f, y + bh * 0.5f, 0.0f);
	}
	return box;
}

static void DrawConnection(const Run_t &r)
{
	const float px = 1.0f / Scale();
	const float left = r.duration - r.t - 2.6f;
	if (r.v == 2 ? r.t < 2.0f : left > 0.0f)
	{
		if (r.v == 2)
			return;
		// The words, the color and the place of the engine
		const float x = Width() / 2.0f - 10.0f * px;
		PlainText(x, 48.0f * px, "WARNING:  Connection Problem", 15, Color(255, 127, 0), FACE_MENU);
		PlainText(x, 66.0f * px, Format("Auto-disconnect in %.1f seconds", left).c_str(), 15, Color(255, 127, 0), FACE_MENU);
		return;
	}

	Black();
	const float since = r.v == 2 ? r.t - 2.0f : -left;
	if (since < 0.5f)
		return;
	const auto box = r.v == 2 ? GameWindow("Disconnected", { "You have been disconnected from the server.", "Reason: Server shutting down" }, { "Close" }, r.Left() < 0.5f ? 0 : -1) :
		GameWindow("Disconnected", { "You have been disconnected from the server.", "Reason: Connection to server timed out." }, { "Close" }, r.Left() < 0.5f ? 0 : -1);
	const Vector mouse = Fake::Glide(Vector(Width() * 0.5f, Height * 0.7f, 0.0f), box.buttons[0], (r.duration - 1.4f - r.t) / -0.8f);
	Fake::Pointer(mouse.x, mouse.y);
}

// Menu

static void DrawMenu(const Run_t &r)
{
	// The lines of GameMenu.res, in their place
	static const char *const c_items[] = { "Resume game", "New game", "Load game (discard progress)", "2D menu", "Options", "Quit" };
	const float px = 1.0f / Scale(), row = 32.0f * px, left = 76.0f * px, top = Height - 300.0f * px;
	const int target = r.v ? 5 : 1;

	if (r.v == 0 && r.t > 6.4f)
	{
		Black();
		PlainText(Width() - 150.0f * px, Height - 60.0f * px, "Loading...", 20, Color(200, 200, 200), FACE_MENU);
		return;
	}
	Black(0.55f);

	const Vector start(Width() * 0.5f, Height * 0.5f, 0.0f), item(left + 60.0f * px, top + (target + 0.45f) * row, 0.0f);
	Vector mouse = Fake::Glide(start, item, (r.t - 1.0f) / 1.1f);
	for (int i = 0; i < 6; i++)
	{
		const bool is_hot = r.t < 3.0f && mouse.y > top + i * row && mouse.y < top + (i + 1) * row && mouse.x < left + 260.0f * px;
		PlainText(left, top + i * row, c_items[i], 22, is_hot ? White : Color(200, 200, 200), FACE_MENU);
	}

	if (r.t > 2.6f)
	{
		const float at = r.v ? 4.6f : 4.4f;
		const int hot = r.t > at + 0.9f ? 0 : -1;
		const auto box = r.v ? GameWindow("Quit game", { "Do you wish to stop playing now?" }, { "Quit game", "Cancel" }, hot) :
			GameWindow("New Game", { "Starting a new game will exit", "the current game." }, { "OK", "Cancel" }, hot);
		mouse = Fake::Glide(item, box.buttons[0], (r.t - at) / 1.0f);
	}
	if (r.v && r.t > 6.6f)
		Black();
	else
		Fake::Pointer(mouse.x, mouse.y);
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

// Console

static void DrawConsole(const Run_t &r)
{
	struct Line_t { float at; const char *text; }; // A "]" in front was typed
	static const Line_t c_typed[] = {
		{ 1.0f, "]status" }, { 2.6f, "hostname:  Cry of Fear" }, { 2.6f, "version :  48/1.1.2.7/Stdio 7545 insecure  (70)" }, { 2.6f, "tcp/ip  :  127.0.0.1:27015" }, { 2.6f, "players :  2 active (1 max)" }, { 2.6f, "" },
		{ 2.6f, "#      name userid uniqueid frag time ping loss adr" }, { 2.6f, "# 1  \"Simon\"   1   STEAM_ID_LAN   0 41:07   5    0 loopback" }, { 2.6f, "# 2       \"\"   0   UNKNOWN        0 41:07   0    0" },
		{ 4.4f, "]god" }, { 5.4f, "godmode OFF" }, { 6.6f, "]ent_create monster_slower" }, { 9.2f, "]r_lights 0" }, { 13.6f, "]writesave 0" }, { 15.4f, "Can't open file SAVE\\saveinfo1.cof for writing" }, { 16.4f, "]" } };
	static const char *const c_log[] = { "S_StartSound: ambience/scream2.wav not precached", "SV_StartSound: npc/slower/slower_pain1.wav not precached (0)", "ED_Alloc: no free edicts", "PM Got a NaN velocity 1", "Host_Error: Bad entity number", "SZ_GetSpace: overflow on Server Datagram",
		"WARNING: monster_slower is stuck in the wall", "Error: could not load file models/player/simon/simon.mdl", "Can't open lights.rad", "Mod_LoadBrushModel: maps/c_home.bsp has wrong version number (0 should be 30)", "CL_ReadDemoMessage: read past end of file", "Tried to create a message with a bogus message type ( 0 )",
		"Texture load:  0.4ms", "SV_ReadClientMessage: badread", "Draw_CacheGet: failed to load gfx/hud/health.tga", "FATAL ERROR (shutting down): Cache_TryAlloc: 8241152 is greater then free hunk" };
	static const char *const c_cheats[] = { "\"sv_cheats\" changed to \"1\"", "Cheats have been used on this server.", "Achievements are disabled for this session.", "Unlockables are disabled for this session.", "Saving is disabled until the next chapter.", "\"skill\" changed to \"4\"" };

	if (r.t < 0.4f || r.Left() < 0.3f)
		return;

	// The console of the engine: a gray window with a line to type in
	const float px = 1.0f / Scale(), x = 80.0f * px, y = 70.0f * px, w = 640.0f * px, h = 430.0f * px;
	Rect(x, y, w, h, Color(40, 40, 40), 0.88f);
	Outline(x, y, w, h, Color(112, 112, 112), 1.0f);
	PlainText(x + 14.0f * px, y + 9.0f * px, "Console", 15, White, FACE_MENU);
	PlainText(x + w - 22.0f * px, y + 8.0f * px, "x", 15, Color(160, 160, 160), FACE_MENU);
	Rect(x + 12.0f * px, y + 34.0f * px, w - 24.0f * px, h - 76.0f * px, Color(20, 20, 20), 0.75f);
	Outline(x + 12.0f * px, y + 34.0f * px, w - 24.0f * px, h - 76.0f * px, Color(80, 80, 80), 1.0f);
	Rect(x + 12.0f * px, y + h - 34.0f * px, w - 110.0f * px, 24.0f * px, Color(20, 20, 20), 0.75f);
	Outline(x + 12.0f * px, y + h - 34.0f * px, w - 110.0f * px, 24.0f * px, Color(80, 80, 80), 1.0f);
	Rect(x + w - 90.0f * px, y + h - 34.0f * px, 78.0f * px, 24.0f * px, Color(56, 56, 56), 1.0f);
	Outline(x + w - 90.0f * px, y + h - 34.0f * px, 78.0f * px, 24.0f * px, Color(130, 130, 130), 1.0f);
	PlainText(x + w - 74.0f * px, y + h - 30.0f * px, "Submit", 14, Color(200, 200, 200), FACE_MENU);

	std::vector<std::pair<std::string, bool>> lines;
	std::string typing;
	if (r.v == 0)
	{
		for (const auto &line : c_typed)
		{
			const bool is_typed = line.text[0] == ']';
			const size_t length = is_typed ? strlen(line.text) - 1 : 0;
			// Somebody types, about nine letters in a second, and thinks before Enter
			const float needs = is_typed ? length / 9.0f + 0.35f : 0.0f;
			if (r.t < line.at)
				break;
			if (r.t < line.at + needs)
				typing = std::string(line.text + 1, min(static_cast<size_t>((r.t - line.at) * 9.0f), length));
			else if (!is_typed || length)
				lines.push_back({ is_typed ? "] " + std::string(line.text + 1) : line.text, is_typed });
		}
	}
	else if (r.v == 1)
		for (int i = 0; i < static_cast<int>(r.t * 6.0f); i++)
			lines.push_back({ c_log[(i * 7 + i / 5 + (r.seed & 0xFF)) % std::size(c_log)], false });
	else
		for (int i = 0; i < min(static_cast<int>((r.t - 0.4f) / 1.6f), 6); i++)
			lines.push_back({ c_cheats[i], false });

	const int fits = 20, first = max(static_cast<int>(lines.size()) - fits, 0);
	for (int i = first; i < static_cast<int>(lines.size()); i++)
		PlainText(x + 18.0f * px, y + (40.0f + (i - first) * 15.5f) * px, lines[i].first.c_str(), 12, lines[i].second ? White : Color(200, 200, 200), FACE_CONSOLE);
	PlainText(x + 18.0f * px, y + h - 28.0f * px, (typing + (fmodf(r.t, 1.0f) < 0.5f ? "|" : "")).c_str(), 12, White, FACE_CONSOLE);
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
	if (r.v && r.t > 6.0f)
		Centered(r.v ? "Not for them" : "Press P to continue", 380.0f, 16, Dim);
}

static void DrawEmpty(const Run_t &r)
{
	if (r.t < 6.0f)
		Centered(r.v ? "Weapons are not allowed on this map." : "Your inventory could not be loaded.", 560.0f, 20, White, true);
}

// Stuck loading

static const char *const c_tips[] = {
	"TIP: Monsters are dangerous. Try not to touch them.",
	"TIP: Doors open when you open them.",
	"TIP: Health is good for you. Try to keep some.",
	"TIP: Simon can not swim. Simon can not do most things.",
	"TIP: The doctor is not a real doctor.",
	"TIP: You can not die if you never finish loading.",
	"TIP: This loading screen is not a bug. It is a feature.",
	"TIP: Running away is also a strategy.",
	"TIP: Have you tried turning Simon off and on again?",
};

// The picture of the game while it loads, with its three moving squares
static void DrawDots(float t)
{
	Black();
	const float unit = 1.0f / Scale();
	for (int i = 0; i < 3; i++)
	{
		const float lit = 0.35f + 0.65f * std::clamp(1.0f - fabsf(fmodf(t * 1.6f, 3.0f) - i) , 0.0f, 1.0f);
		Rect(Width() / 2.0f + (i - 1) * 19.0f * unit - 8.0f * unit, Height / 2.0f - 8.0f * unit, 16.0f * unit, 16.0f * unit, Color(200, 200, 200), lit);
	}
}

static void DrawDeath(const Run_t &r)
{
	if (r.v)
		return DrawDots(r.t);

	// Red like in the game, and its pictures in their place
	Rect(0.0f, 0.0f, Width(), Height, Color(130, 6, 4), 0.55f * Clamp01(r.t * 1.6f));
	if (r.t < 1.2f)
		return;
	SetOpacity(Clamp01((r.t - 1.2f) * 1.5f));
	const float unit = 1.0f / Scale(), x = roundf((Width() - 457.0f * unit) / 2.0f), y = roundf((Height - 295.0f * unit) / 2.0f), middle = x + 78.5f * unit;
	Picture("gfx/vgui/game_over.tga", x, y, 295.0f * unit);
	Picture("gfx/vgui/game_over_load.tga", middle, y + 197.0f * unit, 50.0f * unit);
	Picture("gfx/vgui/game_over_exit.tga", middle, y + 247.0f * unit, 50.0f * unit);
	SetOpacity(1.0f);
	Fake::Pointer(Width() / 2.0f, Height / 2.0f + 30.0f);
}

static void DrawLoading(const Run_t &r)
{
	if (r.v)
		return DrawDots(r.t);
	const float fade = Clamp01(min(r.t * 4.0f, (r.duration - r.t) * 2.0f));
	Rect(0.0f, 0.0f, Width(), Height, Color(4, 4, 4), 0.93f * fade);
	SetOpacity(fade);

	const bool done = r.Left() < 1.6f;
	Centered("LOADING", 250.0f, 46, White, true);

	// Up to 99 quickly, then never again.
	const float part = done ? 1.0f : min(0.99f, 1.0f - expf(-r.t * 0.9f));
	const float w = 520.0f, x = (Width() - w) / 2.0f;
	Rect(x, 330.0f, w, 12.0f, Color(40, 40, 40), 1.0f);
	Rect(x, 330.0f, w * part, 12.0f, Color(160, 20, 14), 1.0f);
	Outline(x, 330.0f, w, 12.0f, Color(90, 90, 90), 1.0f);

	char text[64];
	snprintf(text, sizeof(text), "%d%%", static_cast<int>(part * 100.0f));
	Centered(text, 352.0f, 16, Normal);

	const unsigned i = Hash(r.seed, static_cast<int>(r.t / 3.0f)) % std::size(c_tips);
	Centered(done ? "Loading complete. Nothing was loaded." : c_tips[i], 470.0f, 17, done ? White : Dim);
	SetOpacity(1.0f);
}

// Error spam

static const char *const c_missing[] = {
	"Error: could not load file sound/ambience/drone4.wav",
	"Mod_NumForName: models/slower.mdl not found",
	"S_LoadSound: Couldn't load sound/player/pl_step3.wav",
	"ED_Alloc: no free edicts",
	"Warning: Could not load sprite sprites/blood.spr",
	"PF_precache_model_I: Bad string ''",
	"Hunk_Alloc: failed on 442368 bytes",
	"SV_ModelIndex: model models/w_glock.mdl not precached",
	"Host_WriteConfiguration: couldn't write config.cfg.",
	"Draw_MiptexTexture: Bad cached wad cof.wad",
	"R_StudioDrawPlayer: bad sequence 0",
	"CL_ParseServerMessage: Bad server message",
};

static const char *const c_null[] = {
	"NULL pointer in CHumanity::Feel()",
	"Segmentation fault in Simon::ThinkHappyThoughts()",
	"Assertion failed: doctor != nullptr",
	"Access violation reading 0x00000000 (hope)",
	"Stack overflow in Recursion::Recursion()",
	"Division by zero in health / friends",
	"Unhandled exception: SanityNotFound",
	"NaN in player.velocity, rounding to 'fast'",
	"Heap corruption detected near the fridge",
	"std::bad_alloc while allocating courage",
	"Undefined reference to 'sleep'",
	"Fatal: too many monsters in one room (limit is 0)",
};

static void DrawErrors(const Run_t &r)
{
	const int count = min(static_cast<int>(r.t / 0.13f), 400);
	const int shown = 24, first = max(0, count - shown);
	const auto &list = c_null;

	if (!r.v)
	{
		// The engine writes them into the upper left corner without a background
		const float px = 1.0f / Scale();
		for (int i = max(static_cast<int>(r.t * 5.0f) - 9, 0); i < static_cast<int>(r.t * 5.0f); i++)
			PlainText(8.0f * px, (6.0f + (i - max(static_cast<int>(r.t * 5.0f) - 9, 0)) * 15.0f) * px, c_missing[Hash(r.seed, i) % std::size(c_missing)], 13, Color(255, 180, 30), FACE_GAME);
		return;
	}
	Rect(0.0f, 0.0f, 640.0f, 16.0f + shown * 17.0f, Color(0, 0, 0), 0.55f);
	for (int i = first; i < count; i++)
	{
		const unsigned h = Hash(r.seed, i);
		const bool error = (h >> 3) % 3 == 0;
		char text[160];
		snprintf(text, sizeof(text), "%s%s", error ? "ERROR: " : "", list[h % std::size(list)]);
		Text(10.0f, 8.0f + (i - first) * 17.0f, text, 13, error ? Color(255, 80, 60) : Color(230, 210, 120));
	}

	if (r.Left() < 2.0f)
		Centered("Too many errors. Ignoring the rest.", 600.0f, 18, White);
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

	add({ "savedgames", "Your Saved Games Are Fine", CAT_BROKEN, 8, USES_HUD | IS_NASTY | IS_PRANK | IS_SOLO, { "Corrupted", "Deleted", "Overwritten" },
		[](Run_t &r)
		{
			gFrame.hide_hud = true;
			Draw2D(DrawSaves, r);
			if (r.t > 1.8f && r.t < 5.6f && r.Every(0.8f))
				Sound(r.v == 2 ? "save/save_yes.wav" : "save/save_no.wav", 1.0f);
		} });

	add({ "connection", "Connection Problem", CAT_BROKEN, 14, USES_HUD | IS_NASTY | IS_PRANK, { "Timed out", "Rubber band", "Server shut down" },
		[](Run_t &r)
		{
			if (r.first)
				gTrack.clear();

			Draw2D(DrawConnection, r);
			gFrame.hide_hud = r.v == 2 ? r.t > 2.0f : r.Left() < 2.6f; // Nothing but the message
			if (r.v != 1 || r.Left() < 2.6f)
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

	add({ "mainmenu", "Back to the Menu", CAT_BROKEN, 7.5f, USES_HUD | IS_NASTY | IS_PRANK | IS_SOLO, { "A new game", "Quit game" },
		[](Run_t &r)
		{
			gFrame.hide_hud = true;
			Draw2D(DrawMenu, r);
			if ((r.t > 2.5f && r.i[0] == 0) || (r.t > 5.9f && r.i[0] == 1))
			{
				r.i[0]++;
				Sound("ui/buttonclick.wav", 1.0f);
			}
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

	add({ "console", "Somebody Else Is Typing", CAT_BROKEN, 19, USES_HUD | IS_NASTY | IS_PRANK, { "Commands", "Nothing but errors", "Cheats detected" },
		[](Run_t &r)
		{
			Draw2D(DrawConsole, r);
			if (r.v)
				return;


			// Two of the commands work, at least for a moment.
			if (r.t > 9.6f && !r.i[0]++)
				SoundAt("slower/slower_alert10.wav", Eyes() - FlatForward() * 70.0f);
			if (r.t > 10.6f && r.t < 13.6f)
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

	add({ "stuckloading", "Loading Forever", CAT_BROKEN, 12.0f, USES_HUD | USES_TIME | IS_NASTY | IS_PRANK,
		{ "With helpful tips", "Without an end" },
		[](Run_t &r)
		{
			gFrame.hide_hud = true;
			gFrame.timescale = 0.6f;
			Draw2D(DrawLoading, r);
		} });

	add({ "errorspam", "Error Spam", CAT_BROKEN, 13.0f, IS_PRANK, { "Missing files", "Everything is null" },
		[](Run_t &r)
		{
			if (r.Every(2.6f))
			{
				Sound("common/wpn_denyselect.wav", 0.7f);
				Shake(2.0f, 0.3f);
			}
			Draw2D(DrawErrors, r);
		} });

	add({ "fakedeath", "Game Over", CAT_BROKEN, 5.5f, USES_HUD | USES_KEYS | IS_NASTY | IS_PRANK | IS_SOLO, { "Game over", "Loading" },
		[](Run_t &r)
		{
			if (r.first)
				Sound(r.v ? "inventory/server_click.wav" : "player/heartbeat_death.wav");
			gFrame.hide_hud = true;
			// He falls first, like he does when it is true
			if (r.v == 0)
			{
				gFrame.height = -46.0f * Clamp01(r.t * 1.6f);
				gFrame.roll = 80.0f * Clamp01(r.t * 1.3f);
			}
			if (r.Left() > 0.3f)
				Freeze();
			Draw2D(DrawDeath, r);
		} });
}
