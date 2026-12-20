#include "events.hpp"

#include "utils/gfx.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

using namespace Chaos;
using namespace U::Gfx;

//
// Silly events, and some that only pretend to break the game. Like the ones of
// events_broken.cpp, nothing here touches a file or a setting.
//

static float Clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

static void Centered(const char *text, float y, int size, const Color &color, bool smear = false)
{
	const float x = (Width() - TextWidth(text, size)) / 2.0f;
	smear ? SmearText(x, y, text, size, color) : Text(x, y, text, size, color);
}

// The same number for the same input, to pick things in the drawing functions.
static unsigned Hash(int a, int b = 0) { return (static_cast<unsigned>(a) * 2654435761u) ^ (static_cast<unsigned>(b) * 40503u + 0x9E37u); }

// Buttons that went down since the last frame. Only one event of a kind runs at once.
static int Pressed(int &previous)
{
	const int now = Me()->v.button;
	const int down = now & ~previous;
	previous = now;
	return down;
}

static void Freeze()
{
	gFrame.forward_scale = gFrame.side_scale = 0.0f;
	gFrame.yaw_scale = gFrame.pitch_scale = 0.0f;
}

static void Button(float x, float y, float w, const char *text, bool hot)
{
	Rect(x, y, w, 28.0f, hot ? Color(205, 225, 247) : Color(225, 225, 225), 1.0f);
	Outline(x, y, w, 28.0f, hot ? Color(0, 120, 215) : Color(170, 170, 170), 1.0f);
	Text(x + (w - TextWidth(text, 14)) / 2.0f, y + 6.0f, text, 14, Color(20, 20, 20));
}

static void SystemWindow(float x, float y, float w, float h, const char *title)
{
	Rect(x, y, w, h, Color(240, 240, 240), 1.0f);
	Rect(x, y, w, 30.0f, Color(255, 255, 255), 1.0f);
	Outline(x, y, w, h, Color(110, 110, 110), 1.0f);
	Text(x + 12.0f, y + 7.0f, title, 14, Color(20, 20, 20));
	Text(x + w - 22.0f, y + 6.0f, "x", 15, Color(60, 60, 60));
}

// A point that moves smoothly from one place to the next
static float Toward(float from, float to, float part)
{
	part = Clamp01(part);
	part = part * part * (3.0f - 2.0f * part);
	return from + (to - from) * part;
}

// Blue screen

static void DrawBlue(const Run_t &r)
{
	if (r.t < 0.8f)
		return;

	if (r.t > 5.9f)
	{
		Rect(0.0f, 0.0f, Width(), Height, Color(0, 0, 0), Clamp01((r.duration - r.t) * 2.5f));
		if (r.t < 7.0f)
		{
			// The dots of a computer that starts again
			for (int i = 0; i < 5; i++)
			{
				const float a = r.t * 5.0f - i * 0.45f;
				Rect(Width() / 2.0f + cosf(a) * 22.0f - 2.0f, 470.0f + sinf(a) * 22.0f - 2.0f, 5.0f, 5.0f, White, 1.0f);
			}
			Centered("Restarting", 520.0f, 18, White);
		}
		return;
	}

	const float x = Width() * 0.12f;
	Rect(0.0f, 0.0f, Width(), Height, Color(0, 120, 215), 1.0f);
	Text(x, 110.0f, ":(", 110, White);

	const bool simon = r.v == 1;
	Text(x, 270.0f, simon ? "Simon ran into a problem and needs to restart. We are just" : "Your PC ran into a problem and needs to restart. We are just", 24, White);
	Text(x, 304.0f, simon ? "collecting some of his feelings, and then we will restart for you." : "collecting some error info, and then we will restart for you.", 24, White);

	// Fast at first, then stuck, then done at once like the real one.
	const float t = r.t - 0.8f;
	const int percent = t < 1.7f ? static_cast<int>(t / 1.7f * 35.0f) : t < 3.4f ? 35 : t < 4.3f ? 35 + static_cast<int>((t - 3.4f) / 0.9f * 65.0f) : 100;
	char text[64];
	snprintf(text, sizeof(text), "%d%% complete", min(percent, 100));
	Text(x, 370.0f, text, 24, White);

	// Something that looks like a QR code
	const float qx = x, qy = 440.0f, cell = 5.0f;
	Rect(qx - 6.0f, qy - 6.0f, 21 * cell + 12.0f, 21 * cell + 12.0f, White, 1.0f);
	for (int i = 0; i < 21; i++)
		for (int j = 0; j < 21; j++)
		{
			const bool finder = (i < 7 && j < 7) || (i > 13 && j < 7) || (i < 7 && j > 13);
			const bool on = finder ? (i % 14 == 0 || i % 14 == 6 || j % 14 == 0 || j % 14 == 6 || (i % 14 > 1 && i % 14 < 5 && j % 14 > 1 && j % 14 < 5)) : (Hash(i * 31 + j, r.seed) >> 7) & 1;
			if (on)
				Rect(qx + i * cell, qy + j * cell, cell, cell, Color(0, 120, 215), 1.0f);
		}

	const float tx = qx + 21 * cell + 30.0f;
	Text(tx, 446.0f, "For more information about this issue, visit nothing.", 15, White);
	Text(tx, 480.0f, "If you call a support person, give them this info:", 15, White);
	Text(tx, 502.0f, simon ? "Stop code: SIMON_HAS_NO_FRIENDS" : "Stop code: CRY_OF_FEAR_NOT_FOUND", 15, White);
}

// Not responding

static void DrawFrozen(const Run_t &r)
{
	if (r.t > 6.1f)
		return;

	Rect(0.0f, 0.0f, Width(), Height, Color(255, 255, 255), 0.35f * Clamp01(r.t * 1.5f));
	if (r.t < 1.6f)
		return;

	const float w = 470.0f, h = 210.0f, x = (Width() - w) / 2.0f, y = 240.0f;
	SystemWindow(x, y, w, h, "Cry of Fear (Not Responding)");
	Text(x + 22.0f, y + 52.0f, "Cry of Fear is not responding", 20, Color(30, 60, 150));
	Text(x + 22.0f, y + 86.0f, "If you close the program, you might lose information.", 14, Color(20, 20, 20));

	const float bx = x + 22.0f, by = y + 126.0f, bw = w - 44.0f;
	const float cx0 = Width() - 140.0f, cy0 = 640.0f;
	const Vector close(bx + bw / 2.0f, by + 14.0f, 0.0f), wait(bx + bw / 2.0f, by + 52.0f, 0.0f);

	// The mouse goes for "Close" first, and changes its mind at the last moment.
	float mx, my;
	if (r.t < 3.8f)
	{
		mx = Toward(cx0, close.x, (r.t - 2.0f) / 1.8f);
		my = Toward(cy0, close.y, (r.t - 2.0f) / 1.8f);
	}
	else
	{
		mx = Toward(close.x, wait.x, (r.t - 4.7f) / 0.4f);
		my = Toward(close.y, wait.y, (r.t - 4.7f) / 0.4f);
	}

	Button(bx, by, bw, "Close the program", fabsf(my - close.y) < 14.0f && fabsf(mx - close.x) < bw / 2.0f);
	Button(bx, by + 38.0f, bw, "Wait for the program to respond", fabsf(my - wait.y) < 14.0f && fabsf(mx - wait.x) < bw / 2.0f);
	Cursor(mx, my);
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

static void DrawLoading(const Run_t &r)
{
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
	"Mod_NumForName: models/simon_happy.mdl not found",
	"S_LoadSound: couldn't load sound/simon/whistle.wav",
	"Texture 'sky_sunny' not found, using 'sky_sad'",
	"Host_Error: Can't find map maps/c_beach.bsp",
	"WARNING: Simon has no legs",
	"R_DrawSprite: no sprite for 'hope'",
	"ED_Alloc: no free edicts, removing friends",
	"Mod_LoadTextures: face.bmp is too ugly",
	"LoadLibrary failed: motivation.dll",
	"CL_ParseServerMessage: bad message from the doctor",
	"Cache_Alloc: out of memories",
	"PF_precache_sound: sound/laugh_track.wav not precached",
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
	const auto &list = r.v ? c_null : c_missing;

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

// Insert disc

static void DrawDisc(const Run_t &r)
{
	Rect(0.0f, 0.0f, Width(), Height, Color(0, 0, 0), 0.8f * Clamp01(min(r.t * 4.0f, r.Left() * 3.0f)));
	if (r.Left() < 0.4f)
		return;

	const float w = 500.0f, h = 200.0f, x = (Width() - w) / 2.0f, y = 250.0f;
	const Color ink(20, 20, 20);

	if (r.v == 0)
	{
		SystemWindow(x, y, w, h, "Cry of Fear");
		const char *line1 = r.t < 2.6f ? "Please insert Disc 2 of 7 to continue." : r.t < 5.0f ? "Disc 2 not found. Did you mean Disc 3?" : "Disc 2 was found under the couch.";
		const char *line2 = r.t < 2.6f ? "" : r.t < 5.0f ? "Please insert Disc 2 of 7 to continue." : "Thank you for your patience.";
		Text(x + 24.0f, y + 56.0f, line1, 17, ink);
		Text(x + 24.0f, y + 84.0f, line2, 17, ink);
		Button(x + w - 250.0f, y + h - 48.0f, 110.0f, "Retry", fmodf(r.t, 2.4f) > 1.9f);
		Button(x + w - 130.0f, y + h - 48.0f, 110.0f, "Cancel", false);
		Cursor(x + w - 195.0f + sinf(r.t * 3.0f) * 6.0f, y + h - 34.0f + cosf(r.t * 2.0f) * 4.0f);
		return;
	}

	SystemWindow(x, y, w, h, "Cry of Fear Activation");
	if (r.t < 2.8f)
	{
		Text(x + 24.0f, y + 50.0f, "Your free trial of Cry of Fear has ended.", 17, ink);
		Text(x + 24.0f, y + 78.0f, "Cry of Fear is free. Please pay $0.00 to continue.", 17, ink);
		Button(x + w - 250.0f, y + h - 48.0f, 110.0f, "Pay $0.00", r.t > 2.2f);
		Button(x + w - 130.0f, y + h - 48.0f, 110.0f, "Cry", false);
		Cursor(Toward(x + w - 60.0f, x + w - 195.0f, (r.t - 1.2f) / 0.9f), y + h - 34.0f);
	}
	else if (r.t < 6.0f)
	{
		Text(x + 24.0f, y + 56.0f, "Processing payment...", 17, ink);
		const float bw = w - 48.0f;
		Rect(x + 24.0f, y + 96.0f, bw, 16.0f, Color(200, 200, 200), 1.0f);
		Rect(x + 24.0f, y + 96.0f, bw * Clamp01((r.t - 2.8f) / 3.0f), 16.0f, Color(0, 160, 60), 1.0f);
		Text(x + 24.0f, y + 126.0f, r.t < 4.4f ? "Asking your bank..." : "Your bank is laughing.", 14, Color(90, 90, 90));
	}
	else
	{
		Text(x + 24.0f, y + 56.0f, "Thank you for your purchase!", 17, ink);
		Text(x + 24.0f, y + 84.0f, "Your receipt: $0.00. Keep it somewhere safe.", 17, ink);
	}
}

// Simon says

enum { SAY_JUMP, SAY_CROUCH, SAY_UP, SAY_DOWN, SAY_USE, SAY_SPIN, SAY_COUNT };
static const char *const c_says[] = { "Jump!", "Crouch!", "Look up!", "Look at your feet!", "Press E!", "Spin around!" };
static constexpr float c_sayWindow = 3.2f, c_sayRound = 4.5f;

static void DrawSays(const Run_t &r)
{
	// i[1] the command, i[2] whether Simon said it, i[3] 0 while waiting, f[0] start of the round
	if (r.i[3] != 0 || r.t < r.f[0])
		return;

	char text[96];
	snprintf(text, sizeof(text), "%s%s", r.i[2] ? "Simon says: " : "", c_says[r.i[1]]);
	Centered(text, 150.0f, 36, White, true);

	const float left = 1.0f - Clamp01((r.t - r.f[0]) / c_sayWindow), w = 300.0f;
	Rect((Width() - w) / 2.0f, 205.0f, w * left, 6.0f, Color(200, 30, 20), 0.9f);
}

// Quick time events

struct Qte_t
{
	const char *text, *key;
	int button;
};

static const Qte_t c_qte[] = {
	{ "TO HUG THE MONSTER", "E", IN_USE },
	{ "TO JUMP OVER NOTHING", "SPACE", IN_JUMP },
	{ "TO DODGE THE CHAIR", "CTRL", IN_DUCK },
	{ "TO REMEMBER YOUR CHILDHOOD", "E", IN_USE },
	{ "TO STAY AWAKE", "SPACE", IN_JUMP },
	{ "TO DUCK UNDER YOUR PROBLEMS", "CTRL", IN_DUCK },
	{ "TO PAY RESPECTS", "E", IN_USE },
	{ "TO BELIEVE IN YOURSELF", "SPACE", IN_JUMP },
};
static constexpr float c_qteWindow = 1.6f, c_qteRound = 2.3f;

static void DrawQte(const Run_t &r)
{
	if (r.i[2] != 0 || r.t < r.f[0])
		return;

	const auto &qte = c_qte[r.i[1]];
	const float part = Clamp01((r.t - r.f[0]) / c_qteWindow);
	const float size = 92.0f, x = (Width() - size) / 2.0f, y = 220.0f;
	const float pulse = 1.0f + sinf(r.t * 18.0f) * 0.04f;

	Rect(x, y, size, size, Color(20, 20, 20), 0.85f);
	Outline(x, y, size, size, White, 1.0f);
	const float ring = size * (1.0f + (1.0f - part) * 1.2f) * pulse;
	Outline((Width() - ring) / 2.0f, y + (size - ring) / 2.0f, ring, ring, Color(230, 40, 30), 1.0f - part * 0.5f);

	const int keySize = strlen(qte.key) > 1 ? 20 : 44;
	Text((Width() - TextWidth(qte.key, keySize)) / 2.0f, y + (size - keySize) / 2.0f - 2.0f, qte.key, keySize, White);

	char text[96];
	snprintf(text, sizeof(text), "PRESS [%s] %s", qte.key, qte.text);
	Centered(text, y + size + 26.0f, 22, White, true);
}

// DVD logo

static float Triangle(float t, float period)
{
	const float u = fmodf(t / period, 2.0f);
	return u > 1.0f ? 2.0f - u : u;
}

static void DvdPeriods(const Run_t &r, float &px, float &py)
{
	// The second variation is made to hit the corners: 3 and 2 meet every 6 seconds.
	px = r.v ? 3.0f : 2.9f;
	py = r.v ? 2.0f : 2.17f;
}

static void DrawDvd(const Run_t &r)
{
	float px, py;
	DvdPeriods(r, px, py);

	const float w = 150.0f, h = 76.0f;
	const float x = (Width() - w) * Triangle(r.t, px), y = (Height - h) * Triangle(r.t, py);
	const int bounces = static_cast<int>(r.t / px) + static_cast<int>(r.t / py);
	const Color c = Hue(bounces * 0.17f + 0.05f);

	SetOpacity(0.9f * Clamp01(min(r.t * 3.0f, r.Left() * 2.0f)));
	Rect(x, y, w, h, c, 0.9f);
	Text(x + (w - TextWidth("DVD", 46)) / 2.0f, y + 6.0f, "DVD", 46, Color(255, 255, 255));
	Text(x + (w - TextWidth("V I D E O", 12)) / 2.0f, y + 56.0f, "V I D E O", 12, Color(255, 255, 255));
	SetOpacity(1.0f);

	if (r.i[2] > 0)
	{
		char text[32];
		snprintf(text, sizeof(text), "Corners: %d", r.i[2]);
		Text(Width() - 130.0f, 20.0f, text, 16, White);
	}
}

// Subtitles

static const char *const c_subtitles[] = {
	"[ominous chair noises]",
	"[Simon breathes in Swedish]",
	"[a monster thinks about its life choices]",
	"[distant tax return]",
	"[the music stops being scary]",
	"SIMON: I should have stayed in bed.",
	"SIMON: Is that a monster or my reflection?",
	"[footsteps, but sad]",
	"[a door creaks sarcastically]",
	"[the doctor laughs somewhere]",
	"[silence intensifies]",
	"MONSTER: Hey Simon. Nice jacket.",
	"[loud incorrect buzzer]",
	"[somebody eats crisps nearby]",
	"[Simon's knees crack]",
	"[a baby cries in Morse code]",
	"[dramatic music for no reason]",
	"SIMON: (thinking) I left the oven on.",
	"[wet noises]",
	"[the walls are listening]",
};

static const char *const c_describing[] = {
	"[Simon stands there menacingly]",
	"[Simon walks loudly]",
	"[boing]",
	"[gun noises]",
	"[monster breathing heavily]",
	"[Simon is fine. Definitely fine.]",
	"[Simon looks at the ceiling for answers]",
	"[Simon looks at the floor in shame]",
	"[crouching intensifies]",
};

static void DrawSubtitle(const Run_t &r)
{
	const char *text = r.v ? c_describing[r.i[0]] : c_subtitles[r.i[0]];
	const float part = fmodf(r.t, 3.2f), a = Clamp01(min(part * 6.0f, (3.0f - part) * 6.0f));
	const float w = TextWidth(text, 21) + 28.0f, x = (Width() - w) / 2.0f, y = 610.0f;

	SetOpacity(a);
	Rect(x, y, w, 36.0f, Color(0, 0, 0), 0.65f);
	Text(x + 14.0f, y + 7.0f, text, 21, Color(250, 236, 120));
	SetOpacity(1.0f);
}

// Tutorial

enum { NEED_TIME, NEED_FORWARD, NEED_UP, NEED_DOWN, NEED_JUMP, NEED_DUCK };

struct Step_t
{
	const char *text;
	int need;
};

static const Step_t c_steps[] = {
	{ "Welcome to Cry of Fear! Let us learn the basics.", NEED_TIME },
	{ "Press W to walk forward.", NEED_FORWARD },
	{ "Great job! You are a natural. Press W again, just to be sure.", NEED_FORWARD },
	{ "Look up. That is the ceiling.", NEED_UP },
	{ "Now look down. Those are your feet. You have two.", NEED_DOWN },
	{ "Press SPACE to jump. Not too high.", NEED_JUMP },
	{ "Press CTRL to crouch and feel small.", NEED_DUCK },
	{ "Monsters are bad. Do not hug them.", NEED_TIME },
	{ "Tutorial complete! You unlocked: Walking.", NEED_TIME },
};

static void DrawTutorial(const Run_t &r)
{
	// i[0] the step, f[0] when it started, f[1] when it was done
	const float w = 640.0f, x = (Width() - w) / 2.0f, y = 170.0f; // Below the banner of the event
	Panel(x, y, w, 74.0f);
	Text(x + 18.0f, y + 10.0f, "TUTORIAL", 13, Dim);
	Text(x + 18.0f, y + 34.0f, c_steps[r.i[0]].text, 19, White);

	if (r.f[1] > 0.0f)
		Text(x + w - 60.0f, y + 30.0f, "OK!", 24, Color(120, 220, 90));
	else if (c_steps[r.i[0]].need != NEED_TIME)
		Text(x + w - 44.0f + sinf(r.t * 8.0f) * 5.0f, y + 30.0f, "<", 24, Color(230, 60, 40));
}

// Speedrun

static const char *const c_splits[] = { "Wake up", "Skip the cutscene", "Clip through a door", "Ignore the monsters", "Beat the game" };

static void FormatTime(char *text, size_t size, float t)
{
	const int cs = static_cast<int>(t * 100.0f);
	snprintf(text, size, "%d:%02d.%02d", cs / 6000, cs / 100 % 60, cs % 100);
}

static void DrawSpeedrun(const Run_t &r)
{
	const int count = static_cast<int>(std::size(c_splits));
	const float each = r.duration / count;
	const int current = min(static_cast<int>(r.t / each), count - 1);
	const float w = 270.0f, x = Width() - w - 20.0f, y = 150.0f;

	Rect(x, y, w, 72.0f + count * 26.0f + 60.0f, Color(0, 0, 0), 0.75f);
	Text(x + 12.0f, y + 10.0f, "Cry of Fear - Any% (No Sleep)", 14, White);
	char text[48];
	snprintf(text, sizeof(text), "Attempt #%u", 1000 + Hash(r.seed) % 9000);
	Text(x + 12.0f, y + 30.0f, text, 13, Dim);

	for (int i = 0; i < count; i++)
	{
		const float ly = y + 62.0f + i * 26.0f;
		if (i == current)
			Rect(x, ly - 3.0f, w, 24.0f, Color(40, 70, 130), 0.8f);
		Text(x + 12.0f, ly, c_splits[i], 15, White);
		if (i < current)
		{
			// Mostly ahead, sometimes a little behind
			const unsigned h = Hash(r.seed, i);
			const bool ahead = h % 4 != 0;
			const float delta = (h >> 4) % 900 / 100.0f + 0.1f;
			char d[24];
			snprintf(d, sizeof(d), "%c0:%05.2f", ahead ? '-' : '+', delta);
			Text(x + w - 12.0f - TextWidth(d, 15), ly, d, 15, ahead ? Color(70, 220, 90) : Color(230, 70, 60));
		}
	}

	FormatTime(text, sizeof(text), r.t);
	const float ty = y + 72.0f + count * 26.0f;
	Text(x + w - 14.0f - TextWidth(text, 34), ty, text, 34, Color(70, 220, 90));
}

// Unskippable cutscene

static const char *const c_story[] = {
	"Simon stands there.",
	"He thinks about the choices that led him here.",
	"Mostly bad ones.",
	"Somewhere, a monster is getting closer.",
	"Simon does nothing about it.",
	"What a guy.",
};

static void DrawCutscene(const Run_t &r)
{
	const float bars = 90.0f * Clamp01(min(r.t * 2.0f, r.Left() * 2.0f));
	Rect(0.0f, 0.0f, Width(), bars, Color(0, 0, 0), 1.0f);
	Rect(0.0f, Height - bars, Width(), bars, Color(0, 0, 0), 1.0f);
	if (r.Left() < 0.5f)
		return;

	const int line = min(static_cast<int>(r.t / 2.0f), static_cast<int>(std::size(c_story)) - 1);
	Centered(c_story[line], Height - 70.0f, 20, Color(235, 235, 235));

	// f[0] how long jump was held, f[1] when skipping was refused
	if (r.f[1] > 0.0f && r.t - r.f[1] < 2.0f)
		Text(Width() - 290.0f, 40.0f, "Skipping is not allowed.", 17, Color(230, 70, 60));
	else
	{
		Text(Width() - 230.0f, 40.0f, "Hold SPACE to skip", 15, Normal);
		Rect(Width() - 230.0f, 62.0f, 160.0f * Clamp01(r.f[0] / 1.5f), 4.0f, White, 0.9f);
	}
}

// Hitmarkers

static void DrawHitmarkers(const Run_t &r)
{
	// f[0] the last hit, i[0] the score, i[1] the combo
	const float since = r.t - r.f[0];
	if (r.f[0] > 0.0f && since < 0.35f)
	{
		const float cx = Width() / 2.0f, cy = Height / 2.0f, a = 1.0f - since / 0.35f;
		for (int arm = 0; arm < 4; arm++)
		{
			const float dx = arm & 1 ? 1.0f : -1.0f, dy = arm & 2 ? 1.0f : -1.0f;
			for (int k = 0; k < 7; k++)
				Rect(cx + dx * (7.0f + k * 2.0f) - 1.5f, cy + dy * (7.0f + k * 2.0f) - 1.5f, 3.0f, 3.0f, White, a);
		}

		char text[16];
		snprintf(text, sizeof(text), "+%d", r.i[1] > 1 ? 100 * r.i[1] : 100);
		Text(cx + 40.0f, cy - 30.0f - since * 60.0f, text, 20, Color(255, 220, 60));
	}

	char text[48];
	snprintf(text, sizeof(text), "SCORE %d", r.i[0]);
	Centered(text, 24.0f, 22, Color(255, 220, 60), true);
	if (r.i[1] > 1 && since < 1.5f)
	{
		snprintf(text, sizeof(text), "COMBO x%d", r.i[1]);
		Centered(text, 54.0f, 18, Color(255, 120, 40));
	}
}

void Chaos::AddFunEvents()
{
	auto add = [](Event_t &&e) { Events().push_back(std::move(e)); };

	add({ "bluescreen", "Blue Screen", CAT_BROKEN, 7.5f, USES_SCREEN | USES_HUD | USES_KEYS | USES_TIME | USES_SOUND | IS_NASTY | IS_PRANK | IS_SOLO,
		{ "Your PC ran into a problem", "Simon ran into a problem" },
		[](Run_t &r)
		{
			gFrame.hide_hud = true;
			if (r.t < 6.8f)
				Freeze();

			// The picture and the sound get stuck first, as in a real crash.
			if (r.t < 0.8f)
			{
				UseShader("slideshow", 100.0f);
				gFrame.sound_mode = SOUND_STUTTER;
			}
			else if (r.t < 6.4f)
				gFrame.timescale = 0.1f;

			if (r.first)
				Sound("ambience/elec2.wav", 0.7f);
			Draw2D(DrawBlue, r);
		} });

	add({ "notresponding", "Not Responding", CAT_BROKEN, 7.0f, USES_SCREEN | USES_HUD | USES_TIME | IS_NASTY | IS_PRANK,
		{ "Frozen picture" },
		[](Run_t &r)
		{
			if (r.t < 6.1f)
			{
				// Only the picture stops. The game, and Simon, go on slowly behind it.
				UseShader("slideshow", 100.0f);
				gFrame.timescale = 0.4f;
				gFrame.hide_hud = true;
			}
			if (r.t > 5.6f && !r.i[0]++)
				Sound("ui/buttonclick.wav", 1.0f);
			Draw2D(DrawFrozen, r);
		} });

	add({ "stuckloading", "Loading Forever", CAT_BROKEN, 12.0f, USES_HUD | USES_TIME | IS_NASTY | IS_PRANK,
		{ "With helpful tips" },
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

	add({ "insertdisc", "Please Insert Disc 2", CAT_BROKEN, 8.0f, USES_HUD | USES_KEYS | USES_TIME | IS_PRANK | IS_SOLO, { "Insert Disc 2", "Free trial" },
		[](Run_t &r)
		{
			gFrame.hide_hud = true;
			Freeze();
			gFrame.timescale = 0.15f;
			if (r.v == 0 && r.Every(2.4f) && r.t > 1.0f)
				Sound("save/save_no.wav", 0.8f);
			if (r.v == 1 && r.t > 2.2f && !r.i[0]++)
				Sound("ui/buttonclick.wav", 1.0f);
			if (r.t > (r.v ? 6.0f : 5.0f) && !r.i[1]++)
				Sound("save/save_yes.wav", 0.8f);
			Draw2D(DrawDisc, r);
		} });

	add({ "ragdoll", "Ragdoll", CAT_CAMERA, 5.0f, USES_VIEW | USES_KEYS | USES_TINT | IS_NASTY, { "Tripped", "Fainted" },
		[](Run_t &r)
		{
			// Down quickly, up slowly at the end
			const float down = r.v ? Clamp01(r.t / 1.2f) : Clamp01(r.t * 4.0f);
			const float k = min(down, Clamp01(r.Left() / 1.0f));
			gFrame.roll = (r.seed & 1 ? 82.0f : -82.0f) * k;
			gFrame.height = -50.0f * k;
			gFrame.pitch = 12.0f * k;
			if (r.Left() > 0.8f)
				Freeze();

			if (r.first)
			{
				if (r.v == 0)
					Push(FlatForward() * 160.0f + Vector(0.0f, 0.0f, 120.0f));
				Sound(r.v ? "player/heartbeat1.wav" : "player/pl_fallpain.wav", 1.0f);
			}
			if (r.v)
			{
				const float dim = 1.0f - 0.8f * min(Clamp01((r.t - 0.4f) / 1.0f), Clamp01((r.Left() - 0.5f) / 1.2f));
				Tint(dim, dim, dim);
			}
		} });

	add({ "simonsays", "Simon Says", CAT_SCARE, 27.0f, 0, { "Simon is watching" },
		[](Run_t &r)
		{
			static int s_buttons;
			const int pressed = Pressed(s_buttons);
			const float pitch = Me()->v.v_angle.x;

			// A new round
			if (r.first || (r.i[3] != 0 && r.t >= r.f[0] + c_sayRound))
			{
				if (r.Left() < c_sayRound - 0.5f)
				{
					r.i[3] = 2; // Over
					return Draw2D(DrawSays, r);
				}
				r.f[0] = r.first ? 0.6f : r.t;
				r.i[1] = RandomInt(0, SAY_COUNT - 1);
				r.i[2] = Random(0.0f, 1.0f) < 0.6f;
				r.i[3] = 0;
				r.f[2] = 0.0f;
				r.f[3] = Yaw();
			}

			if (r.i[3] == 0 && r.t >= r.f[0])
			{
				float turned = fabsf(Yaw() - r.f[3]);
				turned = min(turned, 360.0f - turned);
				r.f[2] += turned;
				r.f[3] = Yaw();

				bool done = false;
				switch (r.i[1])
				{
				case SAY_JUMP: done = pressed & IN_JUMP; break;
				case SAY_CROUCH: done = pressed & IN_DUCK; break;
				case SAY_UP: done = pitch < -45.0f; break;
				case SAY_DOWN: done = pitch > 45.0f; break;
				case SAY_USE: done = pressed & IN_USE; break;
				case SAY_SPIN: done = r.f[2] > 300.0f; break;
				}

				const bool timeout = r.t > r.f[0] + c_sayWindow;
				if (done || timeout)
				{
					r.i[3] = 1;
					r.f[0] = r.t + 0.8f - c_sayRound; // A short break before the next one
					if (done == static_cast<bool>(r.i[2]))
					{
						Caption(done ? "Good." : "Simon did not say that. Well resisted.", 1.6f);
						Heal(done ? 5.0f : 2.0f);
						Sound("weapons/item_get.wav", 0.6f);
					}
					else
					{
						Caption(done ? "Simon did not say that." : "Too slow.", 1.6f);
						Hurt(5.0f);
						Sound(done ? "common/wpn_denyselect.wav" : "player/vocal/pain/pain1.wav", 0.9f);
					}
				}
			}

			Draw2D(DrawSays, r);
		} });

	add({ "qte", "Quick Time Event", CAT_SCARE, 10.0f, 0, { "Press the button" },
		[](Run_t &r)
		{
			static int s_buttons;
			const int pressed = Pressed(s_buttons);

			// i[1] the prompt, i[2] 0 while it waits, i[3] the score, i[0] rounds
			if (r.first || (r.i[2] != 0 && r.t >= r.f[0] + c_qteRound))
			{
				if (r.Left() < c_qteRound)
				{
					if (r.i[2] != 2)
					{
						static const char *const c_end[] = { "QTE score: %d/%d. Simon is not an action hero.", "QTE score: %d/%d. Not bad.", "QTE score: %d/%d. Simon feels like an action hero." };
						char text[96];
						snprintf(text, sizeof(text), c_end[r.i[3] == r.i[0] ? 2 : r.i[3] * 2 >= r.i[0] ? 1 : 0], r.i[3], r.i[0]);
						Caption(text, 2.5f);
					}
					r.i[2] = 2;
					return;
				}
				r.f[0] = r.first ? 0.4f : r.t;
				int next;
				do
					next = RandomInt(0, static_cast<int>(std::size(c_qte)) - 1);
				while (!r.first && next == r.i[1]);
				r.i[1] = next;
				r.i[2] = 0;
				r.i[0]++;
			}

			if (r.i[2] == 0 && r.t >= r.f[0])
			{
				const auto &qte = c_qte[r.i[1]];
				if (pressed & qte.button)
				{
					r.i[2] = 1;
					r.i[3]++;
					Caption("Nice.", 1.0f);
					Sound("weapons/item_get.wav", 0.7f);
				}
				else if (r.t > r.f[0] + c_qteWindow)
				{
					r.i[2] = 1;
					Caption("Failed. Simon trips over his own feet.", 1.4f);
					Hurt(4.0f);
					Punch(10.0f, 0.0f, 6.0f);
					Sound("player/vocal/pain/pain5.wav", 0.9f);
				}
			}

			Draw2D(DrawQte, r);
		} });

	add({ "dvd", "DVD Logo", CAT_SCARE, 30.0f, 0, { "Almost a corner", "Perfect aim" },
		[](Run_t &r)
		{
			float px, py;
			DvdPeriods(r, px, py);
			const int kx = static_cast<int>(r.t / px), ky = static_cast<int>(r.t / py);

			// i[0], i[1] bounces so far, f[0], f[1] when the last ones were. i[2] corners.
			if (!r.first)
			{
				if (kx != r.i[0])
					r.f[0] = r.t;
				if (ky != r.i[1])
					r.f[1] = r.t;
				if ((kx != r.i[0] || ky != r.i[1]) && fabsf(r.f[0] - r.f[1]) < 0.12f)
				{
					r.i[2]++;
					r.f[0] = -10.0f;
					Caption("CORNER!", 2.0f, 40);
					Sound("weapons/item_get.wav", 1.0f);
					Sound("common/survival_timeplus.wav", 0.8f);
					Heal(15.0f);
				}
			}
			r.i[0] = kx;
			r.i[1] = ky;
			Draw2D(DrawDvd, r);
		} });

	add({ "subtitles", "Bad Subtitles", CAT_SCARE, 25.0f, 0, { "Wrong", "Describing everything" },
		[](Run_t &r)
		{
			if (!r.Every(3.2f))
				return Draw2D(DrawSubtitle, r);

			if (r.v == 0)
			{
				r.i[0] = (r.i[0] + RandomInt(1, static_cast<int>(std::size(c_subtitles)) - 1)) % std::size(c_subtitles);
				return Draw2D(DrawSubtitle, r);
			}

			// What Simon does right now
			const auto me = Me();
			const auto close = Monsters(500.0f);
			const float pitch = me->v.v_angle.x;
			int line = 0;
			if (!close.empty())
				line = 4;
			else if (me->v.health < 40.0f)
				line = 5;
			else if (!OnGround())
				line = 2;
			else if (me->v.button & IN_ATTACK)
				line = 3;
			else if (me->v.flags & FL_DUCKING)
				line = 8;
			else if (pitch < -40.0f)
				line = 6;
			else if (pitch > 40.0f)
				line = 7;
			else if (me->v.velocity.Length2D() > 40.0f)
				line = 1;
			r.i[0] = line;
			Draw2D(DrawSubtitle, r);
		} });

	add({ "tutorial", "Tutorial", CAT_SCARE, 45.0f, 0, { "For beginners" },
		[](Run_t &r)
		{
			static int s_buttons;
			const int pressed = Pressed(s_buttons);
			const int count = static_cast<int>(std::size(c_steps));
			const float pitch = Me()->v.v_angle.x, on = r.t - r.f[0];

			if (r.f[1] > 0.0f)
			{
				// A moment to enjoy the success
				if (r.t - r.f[1] > 1.0f)
				{
					if (r.i[0] == count - 1)
					{
						r.duration = r.t; // All done
						return;
					}
					r.i[0]++;
					r.f[0] = r.t;
					r.f[1] = 0.0f;
				}
				return Draw2D(DrawTutorial, r);
			}

			bool done = false;
			switch (c_steps[r.i[0]].need)
			{
			case NEED_TIME: done = on > 3.2f; break;
			case NEED_FORWARD: done = on > 0.6f && (pressed & IN_FORWARD); break;
			case NEED_UP: done = pitch < -45.0f; break;
			case NEED_DOWN: done = pitch > 45.0f; break;
			case NEED_JUMP: done = pressed & IN_JUMP; break;
			case NEED_DUCK: done = pressed & IN_DUCK; break;
			}

			if (!done && on > 7.0f)
			{
				Caption("Fine. Skip it then.", 1.4f);
				done = true;
			}
			if (done)
			{
				r.f[1] = r.t;
				Sound(r.i[0] == count - 1 ? "weapons/item_get.wav" : "ui/buttonclick.wav", 0.8f);
			}
			Draw2D(DrawTutorial, r);
		} });

	add({ "speedrun", "Speedrun", CAT_MOVE, 25.0f, USES_SPEED | IS_NICE, { "Any%" },
		[](Run_t &r)
		{
			HoldVar("sv_maxspeed", 2000.0f);
			auto held = [](int key) { return Me()->v.button & key ? 1.0f : 0.0f; };
			const Vector wish = FlatForward() * (held(IN_FORWARD) - held(IN_BACK)) + Right() * (held(IN_MOVERIGHT) - held(IN_MOVELEFT));
			auto &&v = Me()->v.velocity;

			if (OnGround() && wish.Length() > 0.5f)
			{
				const Vector dir = wish.Normalize();
				const float now = v.x * dir.x + v.y * dir.y;
				v = v + dir * std::clamp(440.0f - now, 0.0f, 3000.0f * r.dt);
			}

			const float each = r.duration / std::size(c_splits);
			if (r.t > each * (r.i[0] + 1) && r.i[0] < static_cast<int>(std::size(c_splits)) - 1)
			{
				r.i[0]++;
				Sound("ui/buttonclick.wav", 0.6f);
			}
			if (r.Left() < 1.0f && !r.i[1]++)
			{
				Caption("New personal best! Nobody saw it.", 2.5f);
				Sound("weapons/item_get.wav", 0.8f);
			}
			Draw2D(DrawSpeedrun, r);
		} });

	add({ "adorable", "Adorable Monsters", CAT_MONSTER, 25.0f, USES_MODELS | NEEDS_MONSTER | IS_NICE, { "Pink", "Every color" },
		[](Run_t &r)
		{
			gFrame.has_models = true;
			auto &look = gFrame.models;
			look.x = look.y = look.z = 0.65f;
			look.head = 1.9f;
			look.renderfx = kRenderFxGlowShell;
			look.renderamt = 6;
			look.color = r.v ? Hue(r.t * 0.25f) : Color(255, 120, 200);

			if (r.Every(Random(2.5f, 4.5f)))
			{
				const auto close = Monsters(900.0f);
				if (!close.empty())
				{
					static const char *const c_cute[] = { "saker/babylaugh12.wav", "baby/b_alert2.wav", "children/child_alert10.wav" };
					SoundAt(c_cute[RandomInt(0, static_cast<int>(std::size(c_cute)) - 1)], close[RandomInt(0, static_cast<int>(close.size()) - 1)]->v.origin, 0.8f);
				}
			}
		} });

	add({ "cutscene", "Unskippable Cutscene", CAT_CAMERA, 12.0f, USES_VIEW | USES_KEYS | USES_HUD | USES_TIME | IS_NASTY, { "Dramatic" },
		[](Run_t &r)
		{
			gFrame.thirdperson = true;
			gFrame.distance = 120.0f * Clamp01(r.t * 1.5f);
			gFrame.orbit = 35.0f + r.t * 14.0f;
			gFrame.tilt = 12.0f;
			gFrame.hide_hud = true;
			gFrame.timescale = 0.5f;
			Freeze();

			if (r.first)
				Sound("ambience/new_chapter.wav", 0.8f);

			// Holding jump fills the bar, which never helps.
			if (Me()->v.button & IN_JUMP)
				r.f[0] += r.dt;
			else
				r.f[0] = max(0.0f, r.f[0] - r.dt * 2.0f);
			if (r.f[0] >= 1.5f)
			{
				r.f[0] = 0.0f;
				r.f[1] = r.t;
				Sound("common/wpn_denyselect.wav", 1.0f);
			}
			Draw2D(DrawCutscene, r);
		} });

	add({ "hitmarkers", "Hitmarkers", CAT_WEAPON, 25.0f, 0, { "On hits", "On everything" },
		[](Run_t &r)
		{
			static int s_buttons;
			const int pressed = Pressed(s_buttons);

			bool hit = false;
			TraceResult tr;
			if ((Shots() || (pressed & IN_ATTACK)) && Aim(&tr) && tr.pHit && IsMonster(tr.pHit))
			{
				// A melee weapon only counts when it can reach.
				hit = Shots() || (tr.vecEndPos - Eyes()).Length() < 100.0f;
			}
			if (r.v == 1 && (Shots() || (pressed & (IN_ATTACK | IN_JUMP | IN_USE))))
				hit = true;

			if (hit)
			{
				r.i[1] = r.t - r.f[0] < 1.5f ? r.i[1] + 1 : 1;
				r.i[0] += 100 * r.i[1];
				r.f[0] = r.t;
				Sound("inventory/inventory_click.wav", 1.0f, 130);
				if (r.i[1] == 5)
					Caption("M-M-M-MONSTER KILL", 1.5f, 30);
			}

			if (r.Left() < 1.0f && !r.i[2]++)
			{
				char text[64];
				snprintf(text, sizeof(text), "Final score: %d. Mom would be proud.", r.i[0]);
				Caption(text, 2.5f);
			}
			Draw2D(DrawHitmarkers, r);
		} });
}
