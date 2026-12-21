#include "fun_internal.hpp"

#include <cstdio>
#include <ctime>

using namespace Chaos;
using namespace U::Gfx;
using namespace Chaos::Fun;

//
// More silly events. Some pretend that the game or the PC broke, some are small
// games of their own. Nothing here touches a file or a setting.
//

template <typename T, size_t N>
static const T &Pick(const T (&list)[N], unsigned index) { return list[index % N]; }

static void Box(float x, float y, float w, float h, const Color &color, float a = 0.85f)
{
	Rect(x, y, w, h, color, a);
	Outline(x, y, w, h, Color(0, 0, 0), 0.6f);
}

// Lag spike

static Vector s_trail[40]; // Where Simon was, one each 0.05 seconds

static void DrawLag(const Run_t &r)
{
	const bool bad = r.t < r.f[2] + 0.8f;
	char text[48];
	snprintf(text, sizeof(text), "ping %d ms", bad ? r.i[1] : 28 + static_cast<int>(Hash(static_cast<int>(r.t * 3.0f)) % 20));

	const float x = Width() - 200.0f;
	Rect(x - 10.0f, 14.0f, 190.0f, 54.0f, Color(0, 0, 0), 0.55f);
	Text(x, 18.0f, text, 18, bad ? Color(255, 70, 60) : Color(110, 230, 110));
	Text(x, 44.0f, bad ? (r.v ? "Packet loss 87%" : "Connection problem") : "loss 0%  choke 0%", 14, bad ? Color(255, 200, 80) : Dim);
}

// Low battery

static void DrawBattery(const Run_t &r)
{
	if (r.t > 12.0f && r.t < 13.5f)
	{
		Rect(0.0f, 0.0f, Width(), Height, Color(0, 0, 0), 1.0f);
		return;
	}

	const bool charging = r.t >= 13.5f;
	const int percent = charging ? 1 : max(1, 5 - static_cast<int>(r.t / 2.6f));
	if (charging && r.t > 16.5f)
		return;

	const float w = 330.0f, x = Width() - w - 24.0f, y = Height - 150.0f;
	Box(x, y, w, 84.0f, Color(32, 32, 36), 0.95f);

	// The battery
	Outline(x + 16.0f, y + 24.0f, 44.0f, 22.0f, White, 1.0f);
	Rect(x + 60.0f, y + 30.0f, 4.0f, 10.0f, White, 1.0f);
	Rect(x + 18.0f, y + 26.0f, 40.0f * percent / 100.0f + 2.0f, 18.0f, charging ? Color(90, 220, 90) : Color(230, 40, 40), 1.0f);

	char text[64];
	snprintf(text, sizeof(text), charging ? "Plugged in, charging (%d%%)" : "Battery low: %d%% left", percent);
	Text(x + 78.0f, y + 16.0f, text, 16, White);
	Text(x + 78.0f, y + 44.0f, charging ? "Phew." : percent > 2 ? "Plug in your PC soon." : "Plug it in. NOW.", 14, Dim);
}

// Hot potato

static void DrawPotato(const Run_t &r)
{
	const bool mine = r.refs.empty();
	const float w = 360.0f, x = (Width() - w) / 2.0f, y = Height - 150.0f;
	const float fuse = Clamp01(r.f[0] / 15.0f);
	const bool blink = r.f[0] < 4.0f && fmodf(r.t, 0.3f) < 0.15f;

	Box(x, y, w, 64.0f, Color(40, 20, 10));
	Centered(mine ? "YOU HAVE THE HOT POTATO" : "A MONSTER HAS THE POTATO", y + 8.0f, 18, mine ? (blink ? White : Color(255, 120, 40)) : Color(140, 230, 120));
	Rect(x + 14.0f, y + 38.0f, w - 28.0f, 12.0f, Color(0, 0, 0), 0.7f);
	Rect(x + 14.0f, y + 38.0f, (w - 28.0f) * fuse, 12.0f, Hue(fuse * 0.3f), 1.0f);
	if (mine)
		Centered("Hit a monster to pass it on", y + 70.0f, 14, Dim);
}

// Screensaver

static void DrawSaver(const Run_t &r)
{
	const float shown = r.f[1];
	if (shown <= 0.0f)
		return;

	Rect(0.0f, 0.0f, Width(), Height, Color(0, 0, 0), 0.97f * shown);
	SetOpacity(shown);
	const float cx = Width() / 2.0f, cy = Height / 2.0f;

	if (r.v == 0)
	{
		// Stars that fly by
		for (int i = 0; i < 140; i++)
		{
			const unsigned h = Hash(i, 7);
			const float angle = (h % 6283) / 1000.0f;
			const float z = fmodf(r.t * 0.3f + (h >> 13) % 1000 / 1000.0f, 1.0f);
			const float d = z * z * 760.0f;
			const float size = 1.0f + z * 3.0f;
			Rect(cx + cosf(angle) * d, cy + sinf(angle) * d * 0.8f, size, size, White, z);
		}
	}
	else
	{
		// A logo that bounces off the edges and changes its color each time
		const char *logo = "CRY OF FEAR";
		const float w = TextWidth(logo, 40), h = 46.0f;
		const float x = Triangle(r.t, 4.3f) * (Width() - w), y = Triangle(r.t, 3.1f) * (Height - h);
		const int bounces = static_cast<int>(r.t / 4.3f) + static_cast<int>(r.t / 3.1f);
		Text(x, y, logo, 40, Hue(bounces * 0.17f));
	}

	Centered("Simon is away. Move to wake him up.", Height - 60.0f, 16, Dim);
	SetOpacity(1.0f);
}

// Ad break

static const char *const c_ads[][3] = {
	{ "DOWNLOAD MORE HEALTH", "Doctors hate this one weird syringe.", "Free download. No monsters included." },
	{ "MONSTERS IN YOUR AREA", "...want to meet you. They are very close.", "Turn around to say hello." },
	{ "BACKPACK PREMIUM", "Carry 7 things instead of 6!", "Only $49.99 a month." },
	{ "TIRED OF RUNNING?", "Try walking. 9 out of 10 doctors agree.", "Results may vary." },
	{ "IS YOUR FLASHLIGHT SLOW?", "Flashlight Pro: now with light.", "Batteries not included." },
	{ "LONELY TONIGHT?", "Talk to a mannequin. They listen.", "Call 1-800-SCREAM." },
	{ "LEARN TO SWIM IN 3 DAYS", "Simon never could. You can.", "Sign up today." },
};
static constexpr float c_adLength = 8.0f;

static void DrawAd(const Run_t &r)
{
	const int ad = static_cast<int>(r.t / c_adLength);
	if (ad > 1)
		return;

	const float lt = r.t - ad * c_adLength;
	const auto &text = Pick(c_ads, Hash(r.seed, ad) % 977);
	const float w = 760.0f, h = 420.0f, x = (Width() - w) / 2.0f, y = 130.0f;

	Rect(x, y, w, h, Hue((Hash(r.seed, ad) % 100) / 100.0f, 0.55f), 0.97f);
	Outline(x, y, w, h, White, 0.8f);

	// The headline gets bigger with a bounce, like every ad.
	const float pop = 1.0f + 0.12f * sinf(Clamp01(lt * 2.0f) * 3.14159f);
	const int size = static_cast<int>(40.0f * pop);
	Centered(text[0], y + 110.0f - size / 2.0f, size, White, true);
	Centered(text[1], y + 190.0f, 22, White);
	Centered(text[2], y + 230.0f, 15, Color(230, 230, 230));

	Rect(x + 12.0f, y + 12.0f, 34.0f, 20.0f, Color(250, 200, 30), 1.0f);
	Text(x + 18.0f, y + 14.0f, "Ad", 14, Color(0, 0, 0));
	char line[48];
	snprintf(line, sizeof(line), "Ad %d of 2", ad + 1);
	Text(x + 54.0f, y + 14.0f, line, 14, White);

	// Progress and the skip button
	Rect(x, y + h - 6.0f, w * Clamp01(lt / c_adLength), 6.0f, Color(250, 200, 30), 1.0f);
	const float bx = x + w - 170.0f, by = y + h - 64.0f;
	Rect(bx, by, 150.0f, 40.0f, Color(0, 0, 0), 0.75f);
	if (lt < 5.0f)
		snprintf(line, sizeof(line), "Skip ad in %d", 5 - static_cast<int>(lt));
	else
		snprintf(line, sizeof(line), "Skip Ad  >|");
	Text(bx + (150.0f - TextWidth(line, 16)) / 2.0f, by + 10.0f, line, 16, White);

	// The mouse goes for the button as soon as it can.
	if (lt > 4.6f && lt < 6.8f)
	{
		const float k = (lt - 4.6f) / 1.4f;
		Cursor(Toward(Width() * 0.7f, bx + 75.0f, k), Toward(Height - 60.0f, by + 20.0f, k));
	}
}

// Chat

struct ChatLine_t
{
	float at;
	int user;
	char text[96];
};

static ChatLine_t s_chat[9];
static int s_chatCount;

static const char *const c_users[] = { "xX_Sawer_Xx", "BookSimon", "not_a_monster", "taller_fan", "purnell_md", "mom", "speedrun99", "lurker", "SophieOfficial", "carcass_enjoyer" };

static void Say(float now, const char *text)
{
	if (s_chatCount == static_cast<int>(std::size(s_chat)))
	{
		std::move(s_chat + 1, s_chat + s_chatCount, s_chat);
		s_chatCount--;
	}
	auto &line = s_chat[s_chatCount++];
	line.at = now;
	line.user = RandomInt(0, static_cast<int>(std::size(c_users)) - 1);
	snprintf(line.text, sizeof(line.text), "%s", text);
}

static void DrawChat(const Run_t &r)
{
	Rect(20.0f, 20.0f, 52.0f, 22.0f, Color(220, 30, 30), 1.0f);
	Text(28.0f, 23.0f, "LIVE", 14, White);
	char viewers[48];
	snprintf(viewers, sizeof(viewers), "%d watching", 3 + static_cast<int>(r.t / 4.0f));
	Text(82.0f, 23.0f, viewers, 14, White);

	float y = 470.0f;
	for (int i = s_chatCount - 1; i >= 0 && y > 260.0f; i--, y -= 24.0f)
	{
		const auto &line = s_chat[i];
		const float age = r.t - line.at;
		SetOpacity(Clamp01(min(age * 5.0f, (12.0f - age) / 2.0f)));
		const char *user = c_users[line.user];
		Rect(16.0f, y - 2.0f, 30.0f + TextWidth(user, 15) + TextWidth(line.text, 15), 22.0f, Color(0, 0, 0), 0.45f);
		Text(22.0f, y, user, 15, Hue(line.user * 0.13f));
		Text(30.0f + TextWidth(user, 15), y, line.text, 15, White);
	}
	SetOpacity(1.0f);
}

// Slot machine

static const char *const c_prizes[] = { "+25 HEALTH", "-10 HEALTH", "2 MORE EVENTS", "NOTHING", "FULL HEALTH", "NEXT EVENT SOONER" };
static constexpr float c_spinTime = 4.5f;

static constexpr float c_settle = c_spinTime + 0.35f; // The reel bumps past the prize and falls back

static float ReelPosition(const Run_t &r)
{
	const float target = std::size(c_prizes) * 5.0f + r.i[0];
	const float k = Clamp01(r.t / c_spinTime);
	const float bump = Clamp01((r.t - c_spinTime * 0.85f) / (c_settle - c_spinTime * 0.85f));
	return target * (1.0f - powf(1.0f - k, 3.0f)) + 0.3f * sinf(bump * 3.14159f);
}

static void DrawSlots(const Run_t &r)
{
	const float w = 360.0f, row = 48.0f, h = 3 * row, x = (Width() - w) / 2.0f, y = 230.0f;
	const Color gold(235, 190, 80), ink(50, 22, 22);
	const bool stopped = r.t > c_settle, won = r.i[0] != 1 && r.i[0] != 3;

	// The cabinet, with lamps that chase around while it spins and blink when it stops
	Rect(x - 22.0f, y - 80.0f, w + 44.0f, h + 124.0f, Color(62, 8, 16), 0.96f);
	Outline(x - 22.0f, y - 80.0f, w + 44.0f, h + 124.0f, gold, 1.0f);
	Outline(x - 18.0f, y - 76.0f, w + 36.0f, h + 116.0f, gold, 0.3f);
	for (int i = 0; i < 16; i++)
	{
		const bool lit = stopped ? fmodf(r.t, 0.5f) < 0.25f : (i + static_cast<int>(r.t * 12.0f)) % 4 == 0;
		Rect(x + 4.0f + i * (w - 16.0f) / 15.0f, y - 68.0f, 8.0f, 8.0f, lit ? Color(255, 232, 150) : Color(105, 64, 30), 1.0f);
	}
	Centered("SLOT MACHINE", y - 50.0f, 22, gold, true);

	// The reel: rows fade toward the edges, and smear a little while they are fast
	Rect(x, y, w, h, Color(250, 246, 235), 1.0f);
	Run_t later = r;
	later.t += 0.03f;
	const float pos = ReelPosition(r), blur = Clamp01((ReelPosition(later) - pos) / 0.03f / 25.0f);
	const int top = static_cast<int>(floorf(pos));
	const int count = static_cast<int>(std::size(c_prizes));
	for (int k = -1; k <= 2; k++)
	{
		const float ty = y + (k + 1) * row - (pos - top) * row;
		const float d = (ty + row / 2.0f - (y + h / 2.0f)) / row;
		if (fabsf(d) > 1.45f)
			continue;

		const char *prize = c_prizes[((top + k) % count + count) % count];
		const int size = fabsf(d) < 0.5f ? 22 : 18;
		const float fade = Clamp01(1.25f - fabsf(d) * 0.75f), ly = ty + (row - size) / 2.0f;
		SetOpacity(fade * (1.0f - 0.5f * blur));
		Centered(prize, ly, size, ink);
		if (blur > 0.05f)
		{
			SetOpacity(fade * 0.22f * blur);
			Centered(prize, ly - 9.0f, size, ink);
			Centered(prize, ly + 9.0f, size, ink);
		}
	}
	SetOpacity(1.0f);

	// Shade at the edges, so it looks like a drum
	for (int i = 0; i < 6; i++)
	{
		const float a = 0.3f * (1.0f - i / 6.0f);
		Rect(x, y + i * 6.0f, w, 6.0f, Color(0, 0, 0), a);
		Rect(x, y + h - (i + 1) * 6.0f, w, 6.0f, Color(0, 0, 0), a);
	}

	// The pay line
	if (stopped)
		Rect(x, y + row, w, row, won ? gold : Color(120, 120, 120), 0.12f + 0.1f * sinf(r.t * 9.0f));
	Rect(x, y + row - 1.0f, w, 2.0f, Color(200, 40, 40), 0.85f);
	Rect(x, y + 2 * row - 1.0f, w, 2.0f, Color(200, 40, 40), 0.85f);
	Text(x - 16.0f, y + row + 12.0f, ">", 22, gold);
	Text(x + w + 5.0f, y + row + 12.0f, "<", 22, gold);
	Outline(x, y, w, h, gold, 1.0f);

	if (stopped)
		Centered(r.i[0] == 3 ? "Better luck next time" : r.i[0] == 1 ? "The house wins" : "WINNER!", y + h + 14.0f, 18, won ? gold : White);
}

// Self-destruct

static void DrawDestruct(const Run_t &r)
{
	if (r.t >= 10.0f)
	{
		Rect(0.0f, 0.0f, Width(), Height, White, Clamp01(1.0f - (r.t - 10.0f)));
		return;
	}

	char text[48];
	snprintf(text, sizeof(text), "SELF-DESTRUCT IN %d", 10 - static_cast<int>(r.t));
	const bool on = fmodf(r.t, 1.0f) < 0.6f;
	Centered(text, 150.0f, 44, on ? Color(255, 40, 30) : Color(120, 10, 10), true);
	Centered("All personnel please leave the Simon.", 210.0f, 18, White);

	if (r.v == 1)
	{
		const bool denied = r.t - r.f[0] < 1.0f;
		Centered(denied ? (r.i[1] >= 3 ? "ABORT ABORTED" : "ACCESS DENIED") : "Press [E] to abort", 250.0f, 20, denied ? Color(255, 200, 40) : Dim);
	}
}

// Wind-up Simon

static void DrawWindUp(const Run_t &r)
{
	const float spring = r.f[0];
	const float x = Width() - 70.0f, y = 220.0f, h = 220.0f;
	Box(x - 10.0f, y - 40.0f, 50.0f, h + 70.0f, Color(30, 30, 30), 0.7f);
	Text(x - 2.0f, y - 32.0f, "KEY", 14, White);
	Rect(x, y, 30.0f, h, Color(0, 0, 0), 0.6f);
	Rect(x, y + h * (1.0f - spring), 30.0f, h * spring, spring < 0.2f ? Color(230, 60, 40) : Color(220, 180, 60), 1.0f);
	if (spring < 0.25f && fmodf(r.t, 0.6f) < 0.4f)
		Centered("Simon needs winding! Spin around!", 560.0f, 20, Color(255, 200, 60));
}

// Low FPS

static float FakeFps(float t)
{
	if (t < 2.0f)
		return 144.0f;
	if (t < 6.0f)
		return 144.0f - (t - 2.0f) / 4.0f * 136.0f;
	if (t < 7.5f)
		return 1.0f;
	if (t < 11.0f)
		return 999.0f;
	return 60.0f;
}

static void DrawFps(const Run_t &r)
{
	const float fps = FakeFps(r.t);
	char text[48];
	snprintf(text, sizeof(text), "%d FPS", static_cast<int>(fps));
	Rect(14.0f, 14.0f, 120.0f, 30.0f, Color(0, 0, 0), 0.6f);
	Text(22.0f, 18.0f, text, 20, fps < 20.0f ? Color(255, 60, 50) : fps < 60.0f ? Color(250, 200, 40) : Color(120, 255, 120));

	if (r.t > 6.5f && r.t < 7.5f)
		Centered("Lowering the graphics to help...", 200.0f, 22, White);
	if (r.t > 7.5f && r.t < 11.0f)
		Text(22.0f, 50.0f, "Graphics: Potato", 16, Color(250, 200, 40));
}

// Crash to desktop

static void Icon(float x, float y, const char *label, const Color &color, bool selected)
{
	if (selected)
		Rect(x - 14.0f, y - 6.0f, 76.0f, 82.0f, Color(80, 140, 230), 0.45f);
	Rect(x + 4.0f, y, 40.0f, 40.0f, color, 1.0f);
	Outline(x + 4.0f, y, 40.0f, 40.0f, Color(0, 0, 0), 0.5f);
	Text(x + 24.0f - TextWidth(label, 13) / 2.0f, y + 48.0f, label, 13, White);
}

static void DrawDesktop(const Run_t &r)
{
	if (r.t < 0.7f)
		return;

	if (r.t > 5.2f)
	{
		// The game starts again, the slow way.
		Rect(0.0f, 0.0f, Width(), Height, Color(0, 0, 0), r.t > 8.6f ? Clamp01((r.duration - r.t) / 1.2f) : 1.0f);
		if (r.t < 8.6f)
		{
			SetOpacity(Clamp01((r.t - 5.6f) * 2.0f));
			Centered("CRY OF FEAR", 300.0f, 48, Color(170, 170, 170), true);
			Centered(r.t < 7.4f ? "Loading..." : "Loading your progress... (all of it, hopefully)", 380.0f, 16, Dim);
			SetOpacity(1.0f);
		}
		return;
	}

	// The desktop
	Rect(0.0f, 0.0f, Width(), Height, Color(0, 80, 130), 1.0f);
	Rect(0.0f, Height * 0.55f, Width(), Height * 0.45f, Color(0, 100, 150), 1.0f);
	const bool picked = r.t > 4.7f;
	Icon(30.0f, 30.0f, "Recycle Bin", Color(170, 190, 200), false);
	Icon(30.0f, 125.0f, "This PC", Color(90, 160, 230), false);
	Icon(30.0f, 220.0f, "Cry of Fear", Color(120, 20, 20), picked);
	Icon(30.0f, 315.0f, "homework", Color(240, 200, 80), false);

	Rect(0.0f, Height - 40.0f, Width(), 40.0f, Color(25, 25, 30), 0.97f);
	Rect(8.0f, Height - 34.0f, 28.0f, 28.0f, Color(0, 120, 215), 1.0f);
	char clock[16];
	const time_t now = time(nullptr);
	tm local {};
	localtime_s(&local, &now);
	strftime(clock, sizeof(clock), "%H:%M", &local);
	Text(Width() - 70.0f, Height - 30.0f, clock, 15, White);

	// The error, and the mouse that closes it and starts the game again
	const float w = 450.0f, h = 170.0f, x = (Width() - w) / 2.0f, y = 220.0f;
	if (r.t > 1.0f && r.t < 3.1f)
	{
		SystemWindow(x, y, w, h, "hl.exe");
		Text(x + 22.0f, y + 50.0f, "hl.exe has stopped working", 18, Color(30, 60, 150));
		Text(x + 22.0f, y + 82.0f, "A problem caused the program to stop working correctly.", 13, Color(20, 20, 20));
		Button(x + w - 160.0f, y + h - 44.0f, 140.0f, "Close program", r.t > 2.8f);
	}

	float cx, cy;
	if (r.t < 3.1f)
	{
		const float k = (r.t - 1.6f) / 1.3f;
		cx = Toward(Width() * 0.75f, x + w - 90.0f, k);
		cy = Toward(Height * 0.8f, y + h - 30.0f, k);
	}
	else
	{
		const float k = (r.t - 3.3f) / 1.2f;
		cx = Toward(x + w - 90.0f, 52.0f, k);
		cy = Toward(y + h - 30.0f, 240.0f, k);
	}
	Cursor(cx, cy);
}

// Are you a robot

static const char *const c_steps[] = {
	"Prove that you are human: JUMP 3 times",
	"Verifying...",
	"Too fast. Humans are slower. CROUCH 2 times",
	"Verifying...",
	"Verified. Welcome back, human.",
};

static void DrawRobot(const Run_t &r)
{
	const int step = r.i[0];
	const float w = 520.0f, h = 150.0f, x = (Width() - w) / 2.0f, y = 200.0f;
	Rect(x, y, w, h, Color(249, 249, 249), 1.0f);
	Outline(x, y, w, h, Color(200, 200, 200), 1.0f);

	Rect(x + 22.0f, y + 26.0f, 30.0f, 30.0f, White, 1.0f);
	Outline(x + 22.0f, y + 26.0f, 30.0f, 30.0f, Color(150, 150, 150), 1.0f);
	if (step == 4)
		Text(x + 28.0f, y + 25.0f, "v", 26, Color(30, 150, 60));
	else if (step == 1 || step == 3)
		for (int i = 0; i < 3; i++)
			Rect(x + 27.0f + i * 8.0f, y + 38.0f + (static_cast<int>(r.t * 6.0f) % 3 == i ? -4.0f : 0.0f), 5.0f, 5.0f, Color(70, 130, 230), 1.0f);

	Text(x + 68.0f, y + 31.0f, "I'm not a robot", 18, Color(30, 30, 30));
	Text(x + 22.0f, y + 82.0f, c_steps[step], 16, step == 2 ? Color(200, 60, 40) : Color(40, 40, 40));

	if (step == 0 || step == 2)
	{
		char text[32];
		snprintf(text, sizeof(text), "%d / %d", r.i[1], step == 0 ? 3 : 2);
		Text(x + 22.0f, y + 112.0f, text, 15, Color(110, 110, 110));
	}
	Text(x + w - 118.0f, y + h - 24.0f, "notCAPTCHA", 13, Color(140, 140, 140));
}

// Chapter complete

static void DrawChapter(const Run_t &r)
{
	Rect(0.0f, 0.0f, Width(), Height, Color(0, 0, 0), 0.88f * Clamp01(min(r.t * 2.0f, (r.duration - r.t) * 1.5f)));
	if (r.t < 0.6f || r.t > 8.9f)
		return;

	Centered("CHAPTER COMPLETE", 110.0f, 40, Color(220, 200, 150), true);

	char lines[6][64];
	snprintf(lines[0], 64, "Time: %02d:%02d", static_cast<int>(r.f[0]) / 60, static_cast<int>(r.f[0]) % 60);
	snprintf(lines[1], 64, "Monsters nearby: %d", r.i[0]);
	snprintf(lines[2], 64, "Friends made: 0");
	snprintf(lines[3], 64, "Times screamed: %d", r.i[1]);
	snprintf(lines[4], 64, "Secrets found: 0 / 1");
	snprintf(lines[5], 64, "Hugs given: 0");
	for (int i = 0; i < 6; i++)
		if (r.t > 1.4f + i * 0.6f)
			Centered(lines[i], 190.0f + i * 34.0f, 20, White);

	if (r.t > 5.2f)
		Centered(r.v ? "RANK: S+ (for participation)" : "RANK: F", 410.0f, 34, r.v ? Color(255, 215, 80) : Color(230, 50, 40), true);
	if (r.t > 6.6f)
		Centered(r.t < 7.8f ? "Loading the next chapter..." : "Just kidding. Same chapter.", 500.0f, 18, Dim);
}

// Navigation

static const char *const c_gps[] = {
	"Recalculating...",
	"Make a U-turn when possible.",
	"Turn around. No, the other around.",
	"Continue straight for 3 meters, then cry.",
	"You are on the wrong side of the hallway.",
	"Toll road ahead. Have your soul ready.",
	"In 200 meters, there is a monster. Keep left.",
};

static float Bearing(const Run_t &r)
{
	const Vector to = r.p[0] - Me()->v.origin;
	float rel = atan2f(to.y, to.x) * 180.0f / 3.14159f - Yaw();
	while (rel > 180.0f)
		rel -= 360.0f;
	while (rel < -180.0f)
		rel += 360.0f;
	return rel;
}

static void DrawGps(const Run_t &r)
{
	const float rel = Bearing(r);
	const Vector to = r.p[0] - Me()->v.origin;
	const int meters = max(1, static_cast<int>(Vector(to.x, to.y, 0.0f).Length() / 40.0f));

	const char *arrow = fabsf(rel) < 25.0f ? "^" : fabsf(rel) > 150.0f ? "v" : rel > 0.0f ? "<" : ">";
	const char *turn = fabsf(rel) < 25.0f ? "continue straight" : fabsf(rel) > 150.0f ? "make a U-turn" : rel > 0.0f ? "turn left" : "turn right";
	char text[64];
	snprintf(text, sizeof(text), "In %d m, %s", meters, turn);

	const float w = 340.0f, x = (Width() - w) / 2.0f, y = 70.0f;
	Box(x, y, w, 64.0f, Color(20, 110, 60), 0.92f);
	Text(x + 16.0f, y + 6.0f, arrow, 40, White);
	Text(x + 70.0f, y + 12.0f, text, 18, White);
	Text(x + 70.0f, y + 38.0f, "Arrival: never", 13, Color(200, 240, 210));
}

// Hotfix

static const char *const c_patch[] = {
	"Fixed Simon being sad. He is still sad.",
	"Doors now open 2% faster.",
	"Removed friends.",
	"Monsters are now 5% more polite.",
	"Fixed a crash that never happened.",
	"The train is now on time.",
	"Added more darkness.",
	"Notes are now easier to read (they are not).",
	"Fixed a bug where the game was fun.",
};

static const char *const c_change[] = {
	"Gravity is now 30% (Simon asked for it).",
	"Monsters are half as big (too scary).",
	"The game runs 30% faster (you are too slow).",
};

static void DrawHotfix(const Run_t &r)
{
	if (r.t > 8.0f)
		return;

	SetOpacity(Clamp01(min(r.t * 3.0f, (8.0f - r.t) * 2.0f)));
	const float x = 40.0f, y = 130.0f;
	Box(x, y, 470.0f, 190.0f, Color(20, 24, 30), 0.92f);
	char title[48];
	snprintf(title, sizeof(title), "Hotfix 1.6.%d is live!", 10 + r.seed % 90);
	Text(x + 16.0f, y + 12.0f, title, 20, Color(110, 190, 255));

	const char *lines[4] = { c_change[r.v], Pick(c_patch, r.seed), Pick(c_patch, r.seed + 3), Pick(c_patch, r.seed + 6) };
	for (int i = 0; i < 4; i++)
		if (r.t > 0.6f + i * 0.5f)
			Text(x + 16.0f, y + 52.0f + i * 32.0f, (std::string("- ") + lines[i]).c_str(), 15, i == 0 ? Color(255, 220, 120) : White);
	SetOpacity(1.0f);
}

void Chaos::AddPartyEvents()
{
	auto add = [](Event_t &&e) { Events().push_back(std::move(e)); };

	add({ "lagspike", "Lag Spike", CAT_BROKEN, 16.0f, USES_SCREEN | USES_KEYS | USES_SOUND | IS_NASTY | IS_PRANK, { "Rubber band", "Packet loss" },
		[](Run_t &r)
		{
			if (r.first)
			{
				for (auto &at : s_trail)
					at = Me()->v.origin;
				r.f[1] = Random(1.5f, 3.0f);
				r.f[2] = -10.0f;
			}

			r.f[0] += r.dt;
			if (r.f[0] >= 0.05f)
			{
				r.f[0] = 0.0f;
				s_trail[r.i[0]++ % std::size(s_trail)] = Me()->v.origin;
			}

			if (r.t > r.f[1] && r.Left() > 1.0f)
			{
				// Back to where Simon was a second ago, like a server that did not hear him.
				if (r.v == 0 && Teleport(s_trail[(r.i[0] + std::size(s_trail) / 2) % std::size(s_trail)]))
					Me()->v.velocity = Vector(0.0f, 0.0f, 0.0f);
				r.f[1] = r.t + Random(1.8f, 3.5f);
				r.f[2] = r.t;
				r.i[1] = RandomInt(700, 2600);
			}

			if (r.t < r.f[2] + 0.45f)
			{
				UseShader("slideshow", 0.45f);
				gFrame.sound_mode = SOUND_STUTTER;
				if (r.v == 1)
					Freeze();
			}
			Draw2D(DrawLag, r);
		} });

	add({ "lowbattery", "Low Battery", CAT_BROKEN, 17.0f, USES_TINT | USES_HUD | IS_PRANK, { "Laptop mode" },
		[](Run_t &r)
		{
			// The picture gets darker with the battery, then the screen is off for a moment.
			const float light = r.t < 12.0f ? 1.0f - 0.6f * r.t / 12.0f : Clamp01((r.t - 13.5f) / 1.5f);
			Tint(light, light, light);
			if (r.t > 12.0f && r.t < 13.5f)
				gFrame.hide_hud = true;

			if (r.t < 12.0f && r.Every(3.0f))
				Sound("common/wpn_hudoff.wav", 0.9f);
			if (r.t > 12.0f && !r.i[0]++)
				Sound("items/flashlight1.wav", 1.0f);
			if (r.t > 13.5f && !r.i[1]++)
				Sound("common/wpn_hudon.wav", 1.0f);
			Draw2D(DrawBattery, r);
		} });

	add({ "hotpotato", "Hot Potato", CAT_MONSTER, 22.0f, NEEDS_MONSTER | IS_NASTY, { "Pass it on" },
		[](Run_t &r)
		{
			static int s_buttons;
			const int pressed = Pressed(s_buttons);
			if (r.first)
			{
				r.f[0] = 15.0f;
				r.refs.clear();
				Caption("You have the hot potato! Hit a monster to pass it on.", 3.5f);
			}

			edict_t *holder = r.refs.empty() ? nullptr : r.refs[0].Get();
			if (!r.refs.empty() && !holder)
			{
				r.refs.clear();
				Caption("It came back to you!", 2.0f);
			}

			TraceResult tr;
			if (!holder && (Shots() || (pressed & IN_ATTACK)) && Aim(&tr) && tr.pHit && IsMonster(tr.pHit) && (Shots() || (tr.vecEndPos - Eyes()).Length() < 100.0f))
			{
				holder = tr.pHit;
				r.refs = { Ref_t(holder) };
				r.f[1] = r.t;
				Sound("weapons/item_get.wav", 0.8f);
				Caption("Passed! Keep away from it.", 2.0f);
			}
			else if (holder && r.t - r.f[1] > 1.2f && (holder->v.origin - Me()->v.origin).Length() < 90.0f)
			{
				// Tag: it touched Simon, and gave it back.
				holder = nullptr;
				r.refs.clear();
				Caption("Tag! It is yours again.", 2.0f);
				Sound("common/wpn_denyselect.wav", 1.0f);
			}

			if (holder)
				Glow(0, "sprites/fire.spr", holder->v.origin + Vector(0.0f, 0.0f, holder->v.maxs.z + 14.0f), 0.4f, Color(255, 200, 120));

			// Ticks faster as it gets hotter
			r.f[0] -= r.dt;
			if (r.t >= r.f[2])
			{
				Sound("ui/buttonclick.wav", 0.7f, 150);
				r.f[2] = r.t + max(0.12f, r.f[0] / 12.0f);
			}

			if (r.f[0] <= 0.0f || (holder && holder->v.deadflag != DEAD_NO))
			{
				if (holder)
				{
					Explosion(holder->v.origin, 2.0f);
					HurtMonster(holder, IsBoss(holder) ? 60.0f : 500.0f);
					Caption("Boom. Not your problem.", 2.5f);
				}
				else
				{
					Explosion(Eyes() + FlatForward() * 40.0f, 1.5f);
					Hurt(15.0f);
					Push(Vector(0.0f, 0.0f, 260.0f) - FlatForward() * 200.0f);
					Shake(12.0f, 1.0f);
					Caption("You were holding the potato.", 2.5f);
				}
				r.duration = r.t;
			}
			Draw2D(DrawPotato, r);
		} });

	add({ "screensaver", "Screensaver", CAT_SCARE, 30.0f, USES_HUD, { "Starfield", "Bouncing logo" },
		[](Run_t &r)
		{
			// It comes when Simon stands still, and the monsters do not wait.
			constexpr int busy = IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT | IN_ATTACK | IN_JUMP | IN_DUCK | IN_USE;
			r.f[0] = Me()->v.button & busy ? 0.0f : r.f[0] + r.dt;
			r.f[1] = r.f[0] > 1.2f ? min(1.0f, r.f[1] + r.dt * 2.0f) : max(0.0f, r.f[1] - r.dt * 6.0f);
			if (r.f[1] > 0.5f)
				gFrame.hide_hud = true;
			if (r.first)
				Caption("Don't stand still.", 2.5f);
			Draw2D(DrawSaver, r);
		} });

	add({ "adbreak", "Ad Break", CAT_BROKEN, 16.5f, USES_TIME | USES_HUD, { "Two short ads" },
		[](Run_t &r)
		{
			gFrame.timescale = 0.6f;
			gFrame.hide_hud = true;
			const float lt = fmodf(r.t, c_adLength);
			if (r.Every(c_adLength))
				Sound("common/survival_timeplus.wav", 0.8f);
			if (lt > 6.8f && r.i[0] != static_cast<int>(r.t / c_adLength) + 1)
			{
				r.i[0] = static_cast<int>(r.t / c_adLength) + 1;
				Sound("ui/buttonclick.wav", 1.0f);
			}
			Draw2D(DrawAd, r);
		} });

	add({ "chat", "Chat Is Watching", CAT_SCARE, 35.0f, 0, { "Backseat gamers" },
		[](Run_t &r)
		{
			static int s_buttons;
			const int pressed = Pressed(s_buttons);
			if (r.first)
			{
				s_chatCount = 0;
				r.f[0] = 0.5f;
				r.f[1] = Random(7.0f, 10.0f);
			}

			static const char *const c_shot[] = { "MISSED", "nice shot", "aim for the head", "lol", "waste of ammo", "you could've meleed that" };
			static const char *const c_hurt[] = { "F", "he's dying chat", "HEAL", "use the syringe!!", "this is it", "rip" };
			static const char *const c_jump[] = { "bunny hop pls", "jump king", "why is he jumping", "weee", "parkour" };
			static const char *const c_idle[] = { "is he afk?", "hello??", "go left", "you missed an item", "boring", "he's scared lol" };
			static const char *const c_any[] = { "monster behind you", "first time?", "this game is easy", "I would have gone right", "Simon looks tired",
				"turn on the flashlight", "read the notes!!", "5 more minutes then I sleep", "chat is this real", "check that room", "pog", "he doesn't know" };

			const float health = Me()->v.health;
			if (Shots() && r.t > r.f[0] - 0.6f)
			{
				Say(r.t, Pick(c_shot, RandomInt(0, 99)));
				r.f[0] = r.t + Random(0.6f, 1.4f);
			}
			else if ((pressed & IN_JUMP) && r.t > r.f[0] - 0.6f)
			{
				Say(r.t, Pick(c_jump, RandomInt(0, 99)));
				r.f[0] = r.t + Random(0.6f, 1.4f);
			}
			else if (r.t > r.f[0])
			{
				const bool still = Me()->v.velocity.Length() < 10.0f;
				Say(r.t, health < 30.0f ? Pick(c_hurt, RandomInt(0, 99)) : still && RandomInt(0, 1) ? Pick(c_idle, RandomInt(0, 99)) : Pick(c_any, RandomInt(0, 99)));
				r.f[0] = r.t + Random(0.9f, 2.2f);
			}

			// A donation now and then, and it helps.
			if (r.t > r.f[1])
			{
				static const char *const c_tip[] = { "turn around", "have a medkit on me", "say hi to the monster", "buy yourself a friend" };
				char text[96];
				snprintf(text, sizeof(text), "donated $5: \"%s\" (+5 health)", Pick(c_tip, RandomInt(0, 99)));
				Say(r.t, text);
				Heal(5.0f);
				Sound("common/votekick/votekick_notify.wav", 0.8f);
				r.f[1] = r.t + Random(8.0f, 12.0f);
			}
			Draw2D(DrawChat, r);
		} });

	add({ "slots", "Slot Machine", CAT_SCARE, 7.0f, IS_SOLO, { "Feeling lucky" },
		[](Run_t &r)
		{
			if (r.first)
			{
				static const int c_odds[] = { 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 5 };
				r.i[0] = Pick(c_odds, RandomInt(0, 99));
				r.i[1] = -1;
				Sound("common/survival_timeplus.wav", 0.8f);
			}

			const int now = static_cast<int>(ReelPosition(r));
			if (now != r.i[1] && r.t < c_settle)
			{
				r.i[1] = now;
				Sound("ui/buttonclick.wav", 0.6f, 120);
			}

			if (r.t > c_settle && !r.i[2]++)
			{
				switch (r.i[0])
				{
				case 0: Heal(25.0f); break;
				case 1: Hurt(10.0f); break;
				case 2: QueueRandom(2); break;
				case 4: Heal(100.0f); break;
				case 5: Rush(4.0f); break;
				}
				Sound(r.i[0] == 1 || r.i[0] == 3 ? "common/wpn_denyselect.wav" : "weapons/item_get.wav", 1.0f);
			}
			Draw2D(DrawSlots, r);
		} });

	add({ "selfdestruct", "Self-Destruct", CAT_SCARE, 13.0f, USES_TINT | IS_FLASHING | IS_PRANK, { "No way out", "Abort button" },
		[](Run_t &r)
		{
			static int s_buttons;
			const int pressed = Pressed(s_buttons);
			if (r.t < 10.0f)
			{
				const float pulse = 0.75f + 0.25f * cosf(r.t * 6.2832f);
				Tint(1.0f, pulse, pulse);
				if (r.Every(1.0f))
					Sound("common/wpn_denyselect.wav", 1.0f, 100 + static_cast<int>(r.t) * 6);
				if (r.v == 1 && (pressed & IN_USE))
				{
					r.f[0] = r.t;
					r.i[1]++;
					Sound("common/wpn_denyselect.wav", 1.0f, 70);
				}
			}
			else if (!r.i[0]++)
			{
				Explosion(Eyes() + FlatForward() * 260.0f, 3.0f);
				Shake(15.0f, 1.5f);
				Caption("...this was only a test. Have a nice day.", 3.0f);
			}
			Draw2D(DrawDestruct, r);
		} });

	add({ "dejavu", "Deja Vu", CAT_MOVE, 15.0f, IS_PRANK, { "Haven't we been here before" },
		[](Run_t &r)
		{
			if (r.first)
			{
				r.p[0] = Me()->v.origin;
				r.p[1] = Me()->v.v_angle;
			}

			if (r.Left() < 0.1f && !r.i[0]++)
			{
				// Only back to a place that can still be seen, so no door or fall is skipped.
				const Vector eyes = r.p[0] + Me()->v.view_ofs;
				const bool seen = (Trace(Eyes(), eyes) - eyes).Length() < 2.0f && (eyes - Eyes()).Length() < 900.0f;
				if (seen && Me()->v.health > 0.0f && Teleport(r.p[0]))
				{
					Me()->v.velocity = Vector(0.0f, 0.0f, 0.0f);
					Me()->v.angles = r.p[1];
					Me()->v.fixangle = 1;
					Sound("player/heartbeat1.wav", 1.0f);
					Caption("Deja vu... haven't we been here before?", 3.0f);
				}
				else
					Caption("Deja vu... no, this is new.", 3.0f);
			}
		} });

	add({ "thisisfine", "This Is Fine", CAT_SCARE, 20.0f, USES_TINT | IS_NICE, { "Totally fine" },
		[](Run_t &r)
		{
			gFrame.weather = WEATHER_EMBERS;
			gFrame.weather_strength = Clamp01(min(r.t, r.Left()) * 0.5f);
			const float k = Clamp01(min(r.t, r.Left()));
			Tint(1.0f + 0.2f * k, 1.0f - 0.1f * k, 1.0f - 0.3f * k);
			if (r.Every(1.5f))
				Heal(1.0f);

			Draw2D([](const Run_t &r)
				{
					static const char *const c_status[] = { "Health: fine", "Monsters: friendly", "Fire: normal amount", "Simon: calm", "Everything: fine" };
					const float x = (Width() - 320.0f) / 2.0f, y = 90.0f;
					SetOpacity(Clamp01(min(r.t, r.Left()) * 2.0f));
					Box(x, y, 320.0f, 60.0f + 26.0f * std::size(c_status), Color(20, 90, 40), 0.85f);
					Centered("EVERYTHING IS FINE", y + 12.0f, 24, White);
					for (int i = 0; i < static_cast<int>(std::size(c_status)); i++)
						if (r.t > 0.8f + i * 0.7f)
							Text(x + 24.0f, y + 52.0f + i * 26.0f, c_status[i], 16, Color(190, 255, 190));
					SetOpacity(1.0f);
				},
				r);
		} });

	add({ "windup", "Wind-Up Simon", CAT_MOVE, 30.0f, USES_KEYS, { "Spin to wind" },
		[](Run_t &r)
		{
			if (r.first)
			{
				r.f[0] = 1.0f;
				r.f[1] = Yaw();
				Caption("Simon runs on a spring now. Spin around to wind him up.", 3.5f);
			}

			// Turning winds the spring, walking uses it up.
			float turned = Yaw() - r.f[1];
			while (turned > 180.0f)
				turned -= 360.0f;
			while (turned < -180.0f)
				turned += 360.0f;
			r.f[1] = Yaw();
			const float before = r.f[0];
			r.f[0] = min(1.0f, r.f[0] + fabsf(turned) / 900.0f);
			if (r.f[0] - before > 0.002f && r.Every(0.18f))
				Sound("items/padl_turn.wav", 0.6f, 140);

			if (Me()->v.velocity.Length() > 20.0f)
				r.f[0] = max(0.0f, r.f[0] - r.dt * 0.1f);

			const float scale = max(0.06f, Clamp01(r.f[0] * 2.5f));
			gFrame.forward_scale = gFrame.side_scale = scale;
			if (r.f[0] < 0.15f)
				gFrame.pitch = 10.0f * (1.0f - r.f[0] / 0.15f);
			Draw2D(DrawWindUp, r);
		} });

	add({ "lowfps", "Low FPS", CAT_BROKEN, 14.0f, USES_SCREEN | IS_PRANK, { "Potato PC" },
		[](Run_t &r)
		{
			const float fps = FakeFps(r.t);
			if (fps < 100.0f && r.t < 7.5f)
				UseShader("slideshow", 1.0f / fps);
			if (r.t > 7.5f && r.t < 11.0f)
				gFrame.wireframe = true;
			Draw2D(DrawFps, r);
		} });

	add({ "desktop", "Crash to Desktop", CAT_BROKEN, 10.0f, USES_SCREEN | USES_HUD | USES_KEYS | USES_TIME | USES_SOUND | IS_NASTY | IS_PRANK | IS_SOLO, { "hl.exe" },
		[](Run_t &r)
		{
			gFrame.hide_hud = true;
			if (r.t < 9.2f)
			{
				Freeze();
				gFrame.timescale = 0.1f;
			}
			if (r.t < 0.7f)
			{
				UseShader("slideshow", 100.0f);
				gFrame.sound_mode = SOUND_STUTTER;
			}

			static const float c_clicks[] = { 3.1f, 4.7f, 4.85f };
			if (r.i[0] < static_cast<int>(std::size(c_clicks)) && r.t > c_clicks[r.i[0]])
			{
				r.i[0]++;
				Sound("ui/buttonclick.wav", 1.0f);
			}
			if (r.t > 8.6f && !r.i[1]++)
				Sound("inventory/game_start.wav", 0.8f);
			Draw2D(DrawDesktop, r);
		} });

	add({ "robot", "Are You a Robot?", CAT_BROKEN, 20.0f, USES_HUD | USES_TIME | IS_PRANK, { "Verification" },
		[](Run_t &r)
		{
			static int s_buttons;
			const int pressed = Pressed(s_buttons);
			int &step = r.i[0];

			if (step < 4)
				gFrame.timescale = 0.35f;
			if (step == 0 || step == 2)
			{
				if (pressed & (step == 0 ? IN_JUMP : IN_DUCK))
				{
					Sound("ui/buttonclick.wav", 0.8f);
					if (++r.i[1] >= (step == 0 ? 3 : 2))
					{
						step++;
						r.f[0] = r.t;
					}
				}
			}
			else if (step < 4 && r.t - r.f[0] > 1.4f)
			{
				step++;
				r.i[1] = 0;
				r.f[0] = r.t;
				Sound(step == 4 ? "weapons/item_get.wav" : "common/wpn_denyselect.wav", 0.9f);
				if (step == 4)
					Heal(10.0f);
			}

			if (step == 4 && r.t - r.f[0] > 2.0f)
				r.duration = r.t;
			if (r.Left() < 0.05f && step < 4 && !r.i[2]++)
				Caption("Verification failed. You are a robot now. That's okay.", 3.0f);
			Draw2D(DrawRobot, r);
		} });

	add({ "pinata", "Pinata Monsters", CAT_MONSTER, 25.0f, USES_MODELS | NEEDS_MONSTER | IS_NICE, { "Full of candy" },
		[](Run_t &r)
		{
			static int s_buttons;
			const int pressed = Pressed(s_buttons);

			gFrame.has_models = true;
			gFrame.models.renderfx = kRenderFxGlowShell;
			gFrame.models.renderamt = 8;
			gFrame.models.color = Hue(r.t * 0.3f);

			TraceResult tr;
			if ((Shots() || (pressed & IN_ATTACK)) && Aim(&tr) && tr.pHit && IsMonster(tr.pHit) && (Shots() || (tr.vecEndPos - Eyes()).Length() < 100.0f))
			{
				for (int i = 0; i < 26; i++)
					Spark(tr.vecEndPos, RandomDir() * Random(80.0f, 260.0f) + Vector(0.0f, 0.0f, 120.0f), Hue(Random(0.0f, 1.0f)), Random(1.0f, 2.0f), true);
				SoundAt("children/child_alert10.wav", tr.vecEndPos, 0.7f);
				if (++r.i[0] % 3 == 0)
				{
					Heal(4.0f);
					Caption("Candy! +4 health", 1.5f);
				}
			}
		} });

	add({ "chapterdone", "Chapter Complete", CAT_BROKEN, 9.5f, USES_HUD | USES_KEYS | USES_TIME | IS_PRANK | IS_SOLO, { "Rank F", "Rank S+" },
		[](Run_t &r)
		{
			if (r.first)
			{
				r.f[0] = Now();
				r.i[0] = static_cast<int>(Monsters(3000.0f).size());
				r.i[1] = RandomInt(40, 99);
				Sound("ambience/new_chapter.wav", 0.8f);
			}
			gFrame.hide_hud = true;
			gFrame.timescale = 0.05f;
			Freeze();

			const int shown = static_cast<int>((r.t - 1.4f) / 0.6f) + 1;
			if (r.t > 1.4f && shown <= 6 && shown > r.i[2])
			{
				r.i[2] = shown;
				Sound("ui/buttonclick.wav", 0.7f);
			}
			if (r.t > 5.2f && !r.i[3]++)
				Sound(r.v ? "weapons/item_get.wav" : "common/wpn_denyselect.wav", 1.0f);
			Draw2D(DrawChapter, r);
		} });

	add({ "gps", "Navigation", CAT_SCARE, 35.0f, IS_NICE, { "Recalculating" },
		[](Run_t &r)
		{
			// A place somewhere around, that the voice leads to in its own way
			const float dist = (r.p[0] - Me()->v.origin).Length();
			if (r.first || dist < 70.0f)
			{
				if (!r.first)
				{
					Caption("You have arrived at: nothing. Here is 10 health.", 2.5f);
					Heal(10.0f);
					Sound("weapons/item_get.wav", 0.8f);
				}
				const Vector from = Me()->v.origin;
				const Vector to = Trace(from, from + Vector(RandomDir().x, RandomDir().y, 0.0f).Normalize() * Random(300.0f, 700.0f));
				r.p[0] = to - (to - from).Normalize() * 32.0f;
				r.f[0] = r.t + 4.0f;
			}

			if (r.t > r.f[0])
			{
				Caption(Pick(c_gps, RandomInt(0, 99)), 2.5f);
				Sound("common/wpn_moveselect.wav", 0.8f);
				r.f[0] = r.t + Random(5.0f, 8.0f);
			}
			Draw2D(DrawGps, r);
		} });

	add({ "sneeze", "Sneeze", CAT_CAMERA, 15.0f, USES_VIEW, { "Bless you", "Allergic to monsters" },
		[](Run_t &r)
		{
			constexpr float period = 5.0f, build = 2.6f;
			const float p = fmodf(r.t, period);
			const int round = static_cast<int>(r.t / period);
			const bool fake = r.v == 0 && round == 2; // The last one never comes

			if (p < build)
			{
				gFrame.pitch = -9.0f * (p / build);
				static const char *const c_ah[] = { "Ah...", "Ah... ah...", "AH... AH..." };
				const int part = static_cast<int>(p / build * 3.0f);
				if (part != r.i[0])
				{
					r.i[0] = part;
					Caption(c_ah[part], 0.9f, 26);
					if (part == 0)
						Sound("player/breathe1.wav", 0.8f);
				}
			}
			else if (r.i[1] <= round)
			{
				r.i[1] = round + 1;
				r.i[0] = -1;
				if (fake)
				{
					Caption("...never mind.", 1.5f, 26);
					return;
				}

				Caption("ACHOO!", 1.2f, 44);
				Punch(16.0f, Random(-6.0f, 6.0f), 0.0f);
				Shake(6.0f, 0.6f);
				Push(Vector(0.0f, 0.0f, 90.0f) - FlatForward() * 260.0f);
				Sound("player/pl_fallpain.wav", 1.0f, 140);
				if (r.v == 1)
					for (auto *monster : Monsters(320.0f))
					{
						Vector away = monster->v.origin - Me()->v.origin;
						away.z = 0.0f;
						monster->v.velocity = monster->v.velocity + away.Normalize() * 500.0f + Vector(0.0f, 0.0f, 200.0f);
					}
			}
		} });

	add({ "tankcontrols", "Tank Controls", CAT_MOVE, 25.0f, USES_KEYS | USES_AIM | USES_VIEW, { "Classic", "Fixed camera" },
		[](Run_t &r)
		{
			// Left and right turn, like in an old horror game.
			const int buttons = Me()->v.button;
			const float turn = (buttons & IN_MOVELEFT ? 1.0f : 0.0f) - (buttons & IN_MOVERIGHT ? 1.0f : 0.0f);
			gFrame.side_scale = 0.0f;
			gFrame.yaw_scale = 0.05f;
			gFrame.add_yaw = turn * 130.0f * r.dt;
			if (buttons & IN_BACK)
				gFrame.forward_scale = 0.5f;

			if (r.v == 1)
			{
				// The camera stays in one direction, and cuts when Simon walks too far.
				if (r.first || (Me()->v.origin - r.p[0]).Length() > 380.0f)
				{
					r.p[0] = Me()->v.origin;
					r.f[0] = Yaw() + Random(110.0f, 250.0f);
				}
				gFrame.thirdperson = true;
				gFrame.distance = 230.0f;
				gFrame.tilt = 30.0f;
				gFrame.orbit = r.f[0] - Yaw();
			}
		} });

	add({ "hotfix", "Hotfix", CAT_BROKEN, 25.0f, USES_GRAVITY | USES_MODELS | USES_TIME, { "Low gravity", "Small monsters", "Faster game" },
		[](Run_t &r)
		{
			switch (r.v)
			{
			case 0: HoldVar("sv_gravity", 240.0f); break;
			case 1:
				gFrame.has_models = true;
				gFrame.models.x = gFrame.models.y = gFrame.models.z = 0.5f;
				break;
			case 2: gFrame.timescale = 1.3f; break;
			}
			if (r.first)
				Sound("common/votekick/votekick_notify.wav", 0.8f);
			if (r.Left() < 1.0f && !r.i[0]++)
				Caption("The hotfix was rolled back.", 2.0f);
			Draw2D(DrawHotfix, r);
		} });
}
