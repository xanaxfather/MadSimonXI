#include "fun_internal.hpp"

#include <cstdio>

using namespace Chaos;
using namespace U::Gfx;
using namespace Chaos::Fun;

//
// Events that turn the game into a show: a boss fight, a broadcast, a quiz and
// so on. Nothing here touches a file or a setting.
//

template <typename T, size_t N>
static const T &Pick(const T (&list)[N], unsigned index) { return list[index % N]; }

static float Wrap180(float angle)
{
	while (angle > 180.0f)
		angle -= 360.0f;
	while (angle < -180.0f)
		angle += 360.0f;
	return angle;
}

static void Panel2(float x, float y, float w, float h, const Color &color, float a = 0.85f)
{
	Rect(x, y, w, h, color, a);
	Outline(x, y, w, h, Color(0, 0, 0), 0.6f);
}

static bool Hit(int pressed, TraceResult &tr)
{
	return (Shots() || (pressed & IN_ATTACK)) && Aim(&tr) && tr.pHit && IsMonster(tr.pHit) && (Shots() || (tr.vecEndPos - Eyes()).Length() < 100.0f);
}

// Boss fight

static const char *const c_bossNames[][2] = {
	{ "GARY", "Destroyer of Hallways" },
	{ "THE FINAL BOSS", "(probably)" },
	{ "some guy", "he was just standing there" },
};

static void DrawBossBar(const Run_t &r)
{
	const float in = Clamp01(r.t * 2.0f);
	const float w = r.v == 2 ? 160.0f : 560.0f, x = (Width() - w) / 2.0f, y = 40.0f - (1.0f - in) * 80.0f;
	const int size = r.v == 2 ? 14 : 22;
	Centered(c_bossNames[r.v][0], y, size, Color(240, 220, 200), r.v != 2);
	Centered(c_bossNames[r.v][1], y + size + 4.0f, 13, Dim);

	const float bar = y + size + 24.0f;
	Rect(x, bar, w, 12.0f, Color(0, 0, 0), 0.7f);
	Rect(x + 1.0f, bar + 1.0f, (w - 2.0f) * Clamp01(r.f[1]), 10.0f, r.i[1] ? Color(230, 120, 30) : Color(190, 20, 20), 1.0f);
	Outline(x, bar, w, 12.0f, Color(150, 120, 90), 0.8f);
}

// Camera crew

static const char *const c_nature[] = {
	"Here we see the Simon, in his natural habitat.",
	"The Simon is shy. He rarely makes friends.",
	"Observe: he is looking for health. Fascinating.",
	"When startled, the Simon will scream. Loudly.",
	"His predator draws near. Nature is cruel.",
	"The Simon marks his territory with blood.",
};

static const char *const c_confess[] = {
	"I'm not here to make friends.",
	"Honestly? I think the monsters are fake.",
	"I came here to win. And to survive.",
	"Did anyone see where I left my phone?",
	"If I go home this week, I go home with dignity.",
};

static void DrawCrew(const Run_t &r)
{
	if (r.v == 0)
	{
		// The look of a home camera
		if (fmodf(r.t, 1.0f) < 0.6f)
			Rect(40.0f, 40.0f, 14.0f, 14.0f, Color(230, 30, 30), 1.0f);
		Text(62.0f, 38.0f, "REC", 18, White);
		char clock[32];
		const int s = static_cast<int>(r.t) + 3727;
		snprintf(clock, sizeof(clock), "%02d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
		Text(Width() - 140.0f, 38.0f, clock, 18, White);
		Text(Width() - 140.0f, Height - 60.0f, "BATTERY LOW", 14, Color(255, 200, 60));
		const float c = 30.0f;
		for (float cx : { 24.0f, Width() - 24.0f - c })
			for (float cy : { 24.0f, Height - 24.0f - c })
			{
				Rect(cx, cy, c, 2.0f, White, 0.8f);
				Rect(cx + (cx < 100.0f ? 0.0f : c - 2.0f), cy, 2.0f, c, White, 0.8f);
			}
	}
	else if (r.v == 2 && fmodf(r.t, 6.0f) > 4.0f)
	{
		// A confession, with the black bars of the show
		Rect(0.0f, 0.0f, Width(), 90.0f, Color(0, 0, 0), 1.0f);
		Rect(0.0f, Height - 90.0f, Width(), 90.0f, Color(0, 0, 0), 1.0f);
		Panel2(60.0f, Height - 190.0f, 380.0f, 70.0f, Color(220, 40, 120), 0.9f);
		Text(76.0f, Height - 182.0f, "SIMON", 22, White);
		Text(76.0f, Height - 152.0f, "Contestant, still alive", 14, White);
		Centered(Pick(c_confess, Hash(static_cast<int>(r.t / 6.0f), r.seed)), Height - 70.0f, 20, White);
	}
}

// Tax season

static void DrawTax(const Run_t &r)
{
	const float w = 250.0f, x = Width() - w - 30.0f, y = 150.0f;
	const int lines = min(r.i[0], 8);
	Panel2(x, y, w, 70.0f + lines * 22.0f + 34.0f, Color(245, 242, 230), 0.97f);
	Text(x + 14.0f, y + 10.0f, r.v == 1 ? "HEALTH AUDIT" : "HEALTH TAX RECEIPT", 16, Color(30, 30, 30));
	Rect(x + 14.0f, y + 34.0f, w - 28.0f, 1.0f, Color(120, 120, 120), 1.0f);

	static const char *const c_items[] = { "Breathing fee", "Flashlight use", "Screaming (loud)", "Darkness tax", "Running permit", "Fear surcharge", "Monster insurance", "Existing" };
	for (int i = 0; i < lines; i++)
	{
		const int item = r.i[0] - lines + i;
		Text(x + 14.0f, y + 44.0f + i * 22.0f, Pick(c_items, Hash(item, r.seed)), 14, Color(50, 50, 50));
		Text(x + w - 44.0f, y + 44.0f + i * 22.0f, r.v == 2 ? "+2" : "-3", 14, r.v == 2 ? Color(30, 140, 50) : Color(190, 30, 30));
	}

	char total[48];
	snprintf(total, sizeof(total), "TOTAL: %s%d health", r.v == 2 ? "+" : "-", r.i[1]);
	Text(x + 14.0f, y + 52.0f + lines * 22.0f, total, 16, Color(30, 30, 30));
}

// Stealth mission

static void DrawStealth(const Run_t &r)
{
	const float x = 30.0f, y = 120.0f, w = 220.0f;
	const float level = Clamp01(r.f[0]);
	Panel2(x, y, w, 52.0f, Color(10, 20, 15), 0.8f);
	Text(x + 12.0f, y + 6.0f, level > 0.7f ? "DETECTION  (!)" : "DETECTION", 14, level > 0.7f ? Color(255, 80, 60) : Color(150, 230, 170));
	Rect(x + 12.0f, y + 28.0f, w - 24.0f, 12.0f, Color(0, 0, 0), 0.8f);
	Rect(x + 12.0f, y + 28.0f, (w - 24.0f) * level, 12.0f, Color(static_cast<int>(80 + 175 * level), static_cast<int>(220 - 160 * level), 60), 1.0f);

	if (r.t - r.f[1] < 1.2f)
		Centered("!", 170.0f, 90, Color(255, 50, 40), true);
	char text[48];
	snprintf(text, sizeof(text), "Spotted: %d", r.i[0]);
	Text(x + 12.0f, y + 58.0f, text, 14, Dim);
}

// Rhythm game

static float NoteTime(const Run_t &r, int n) { return 2.0f + n * (r.v ? 0.55f : 0.9f); }
static int NoteKey(const Run_t &r, int n) { return Hash(n, r.seed) % 3 ? IN_JUMP : IN_USE; }

static void DrawRhythm(const Run_t &r)
{
	const float w = 560.0f, x = (Width() - w) / 2.0f, y = Height - 170.0f, zone = x + 70.0f, speed = 300.0f;
	Panel2(x, y, w, 60.0f, Color(20, 10, 40), 0.85f);
	Rect(zone - 3.0f, y + 4.0f, 6.0f, 52.0f, Color(255, 255, 255), 0.6f + 0.4f * (r.t - r.f[0] < 0.1f));

	for (int n = r.i[2]; n < r.i[2] + 12; n++)
	{
		const float nx = zone + (NoteTime(r, n) - r.t) * speed;
		if (nx > x + w - 20.0f || NoteTime(r, n) > r.duration - 1.0f)
			break;
		const bool jump = NoteKey(r, n) == IN_JUMP;
		Rect(nx - 30.0f, y + 14.0f, 60.0f, 32.0f, jump ? Color(80, 170, 255) : Color(255, 140, 60), 1.0f);
		const char *label = jump ? "SPACE" : "E";
		Text(nx - TextWidth(label, 14) / 2.0f, y + 21.0f, label, 14, Color(10, 10, 20));
	}

	static const char *const c_judge[] = { "MISS", "GOOD", "PERFECT" };
	static const Color c_judgeColor[] = { Color(230, 60, 60), Color(120, 220, 120), Color(255, 220, 80) };
	if (r.t - r.f[0] < 0.6f)
		Centered(c_judge[r.i[3]], y - 34.0f, 22, c_judgeColor[r.i[3]], true);

	char text[48];
	snprintf(text, sizeof(text), "%d   combo x%d", r.i[0], r.i[1]);
	Text(x + w - TextWidth(text, 16) - 10.0f, y - 22.0f, text, 16, White);
}

// Health stocks

static float s_stock[60];

static void DrawStocks(const Run_t &r)
{
	const float w = 300.0f, h = 140.0f, x = Width() - w - 30.0f, y = 120.0f;
	Panel2(x, y, w, h + 50.0f, Color(12, 16, 24), 0.9f);

	const int count = min(r.i[0], static_cast<int>(std::size(s_stock)));
	float low = 1e9f, high = -1e9f;
	for (int i = 0; i < count; i++)
	{
		low = min(low, s_stock[i]);
		high = max(high, s_stock[i]);
	}
	high = max(high, low + 10.0f);

	const float step = (w - 20.0f) / (std::size(s_stock) - 1);
	for (int i = 1; i < count; i++)
	{
		const float a = y + 40.0f + (high - s_stock[i - 1]) / (high - low) * (h - 10.0f);
		const float b = y + 40.0f + (high - s_stock[i]) / (high - low) * (h - 10.0f);
		const bool up = s_stock[i] >= s_stock[i - 1];
		Rect(x + 10.0f + i * step - 1.0f, min(a, b), 3.0f, max(fabsf(b - a), 2.0f), up ? Color(60, 220, 110) : Color(240, 70, 70), 1.0f);
	}

	const float now = count ? s_stock[count - 1] : 0.0f, first = count ? s_stock[0] : 0.0f;
	const float change = first > 0.0f ? (now - first) / first * 100.0f : 0.0f;
	char text[64];
	snprintf(text, sizeof(text), "$SMN  %.2f  %s %+.1f%%", now, change >= 0.0f ? "^" : "v", change);
	Text(x + 10.0f, y + 10.0f, text, 16, change >= 0.0f ? Color(60, 220, 110) : Color(240, 70, 70));
	Text(x + 10.0f, y + h + 26.0f, r.v == 2 ? "Not financial advice. Not health advice." : "Simon Health Inc.", 13, Dim);
}

// Weather report

static const char *const c_forecast[] = { "rain", "snow", "a little blood" };

static void DrawForecast(const Run_t &r)
{
	if (r.t > 9.0f)
		return;

	SetOpacity(Clamp01(min(r.t * 3.0f, (9.0f - r.t) * 2.0f)));
	const float x = 40.0f, y = Height - 340.0f; // Above the health and stamina bars
	Panel2(x, y, 460.0f, 34.0f, Color(20, 70, 160), 0.95f);
	Text(x + 12.0f, y + 7.0f, "WEATHER REPORT  -  LIVE", 18, White);
	Panel2(x, y + 34.0f, 460.0f, 60.0f, Color(240, 240, 240), 0.95f);
	char text[96];
	snprintf(text, sizeof(text), "Tonight: 90%% chance of monsters, with %s.", c_forecast[r.v]);
	Text(x + 12.0f, y + 44.0f, text, 15, Color(20, 20, 20));
	Text(x + 12.0f, y + 68.0f, "Indoors too. Especially indoors.", 13, Color(90, 90, 90));

	// The news crawl at the bottom
	const char *crawl = "BREAKING: Local man still screaming  ---  Doctors confirm: the dark is dark  ---  Town reports zero friends  ---  ";
	const float cw = TextWidth(crawl, 15);
	Rect(0.0f, Height - 34.0f, Width(), 28.0f, Color(160, 20, 20), 0.95f);
	const float off = fmodf(r.t * 120.0f, cw);
	for (float cx = -off; cx < Width(); cx += cw)
		Text(cx, Height - 30.0f, crawl, 15, White);
	SetOpacity(1.0f);
}

// Photo mode

static const char *const c_filters[] = { "Sepia", "Noir", "Vaporwave" };

static void DrawPhoto(const Run_t &r)
{
	if (r.t > 6.0f)
	{
		Rect(0.0f, 0.0f, Width(), Height, White, Clamp01(1.0f - (r.t - 6.0f) * 1.5f));
		return;
	}

	const float c = 40.0f, m = 30.0f;
	for (float cx : { m, Width() - m - c })
		for (float cy : { m, Height - m - c })
		{
			Rect(cx, cy, c, 2.0f, White, 0.9f);
			Rect(cx + (cx < 100.0f ? 0.0f : c - 2.0f), cy, 2.0f, c, White, 0.9f);
		}

	Panel2(60.0f, 200.0f, 230.0f, 150.0f, Color(0, 0, 0), 0.6f);
	Text(76.0f, 212.0f, "PHOTO MODE", 20, White);
	char text[48];
	snprintf(text, sizeof(text), "Filter: %s", c_filters[r.v]);
	Text(76.0f, 248.0f, text, 15, White);
	Text(76.0f, 272.0f, "Pose: Scared", 15, White);
	Text(76.0f, 296.0f, "Monsters: Paused (mostly)", 15, White);
	Text(76.0f, 322.0f, "[F12] Take photo", 14, Dim);
}

// Sports commentary

static void DrawScore(const Run_t &r)
{
	const float x = 30.0f, y = 30.0f;
	char text[64];
	const int s = static_cast<int>(r.t);
	if (r.v == 0)
		snprintf(text, sizeof(text), "SIMON %d - %d MONSTERS   %d:%02d", r.i[0], r.i[1], s / 60, s % 60);
	else
		snprintf(text, sizeof(text), "HOLE 7   PAR 3   SIMON +%d", r.i[1]);
	Panel2(x, y, TextWidth(text, 16) + 24.0f, 30.0f, r.v ? Color(20, 80, 40) : Color(20, 30, 90), 0.92f);
	Text(x + 12.0f, y + 6.0f, text, 16, White);
}

// Game show

struct Question_t
{
	const char *question, *right, *wrong;
};

static const Question_t c_easy[] = {
	{ "How many legs does Simon have?", "Two", "Seven" },
	{ "What do you do with a syringe?", "Heal", "Eat it" },
	{ "What is the opposite of up?", "Down", "Pancake" },
	{ "What makes light?", "A flashlight", "A rock" },
	{ "What do monsters want?", "To hurt you", "A hug" },
	{ "Where is the exit?", "Somewhere", "Nowhere" },
};

static const Question_t c_hard[] = {
	{ "What number am I thinking of?", "Purple", "4" },
	{ "How many friends does Simon have?", "-1", "0" },
	{ "What is the meaning of the dark?", "Soup", "Yes" },
	{ "Which way is left?", "Right", "Left" },
	{ "How long is this event?", "No", "30 seconds" },
};

static constexpr float c_round = 9.0f;

static const Question_t &Question(const Run_t &r, int round)
{
	return r.v ? Pick(c_hard, Hash(round, r.seed)) : Pick(c_easy, Hash(round, r.seed));
}

static bool RightIsLeft(const Run_t &r, int round) { return Hash(round + 17, r.seed) & 1; }

static void DrawShow(const Run_t &r)
{
	const int round = static_cast<int>(r.t / c_round);
	if (round > 2)
		return;

	const float lt = r.t - round * c_round;
	const auto &q = Question(r, round);
	const bool left = RightIsLeft(r, round);
	const char *a = left ? q.right : q.wrong, *b = left ? q.wrong : q.right;

	Centered("WHO WANTS TO BE ALIVE", 50.0f, 20, Color(255, 210, 80), true);
	Panel2((Width() - 640.0f) / 2.0f, 90.0f, 640.0f, 54.0f, Color(20, 20, 80), 0.92f);
	Centered(q.question, 106.0f, 20, White);

	const int choice = r.i[0];
	auto answer = [&](float x, const char *text, const char *hint, int side)
	{
		const bool picked = choice == side;
		const bool reveal = choice != 0;
		const bool correct = (side == 1) == left;
		const Color color = reveal && correct ? Color(30, 150, 60) : picked ? Color(170, 30, 30) : Color(30, 30, 100);
		Panel2(x, 300.0f, 220.0f, 60.0f, color, 0.92f);
		Text(x + (220.0f - TextWidth(text, 20)) / 2.0f, 318.0f, text, 20, White);
		Text(x + (220.0f - TextWidth(hint, 13)) / 2.0f, 368.0f, hint, 13, Dim);
	};
	answer(40.0f, a, "<  look left", 1);
	answer(Width() - 260.0f, b, "look right  >", 2);

	if (!choice)
		Rect((Width() - 300.0f) / 2.0f, 160.0f, 300.0f * Clamp01(1.0f - lt / 6.0f), 6.0f, Color(255, 210, 80), 1.0f);
}

void Chaos::AddShowEvents()
{
	auto add = [](Event_t &&e) { Events().push_back(std::move(e)); };

	add({ "bossbar", "Boss Fight", CAT_MONSTER, 35.0f, USES_HUD | NEEDS_MONSTER, { "Gary", "The final boss", "Some guy" },
		[](Run_t &r)
		{
			if (r.first)
			{
				const auto close = Monsters(1500.0f);
				if (close.empty())
				{
					r.duration = r.t;
					return;
				}
				r.refs = { Ref_t(close[0]) };
				r.f[0] = max(close[0]->v.health, 1.0f);
				Sound("ambience/new_chapter.wav", 0.8f);
			}

			edict_t *boss = r.refs.empty() ? nullptr : r.refs[0].Get();
			if (!boss)
			{
				r.duration = r.t;
				return;
			}

			// Dead monsters keep half of their health as a body, so half is empty.
			r.f[1] = (boss->v.health - r.f[0] * 0.5f) / (r.f[0] * 0.5f);
			if (r.f[1] < 0.5f && !r.i[1]++)
			{
				Caption("PHASE 2", 2.0f, 40);
				Shake(6.0f, 1.0f);
			}
			if (boss->v.deadflag != DEAD_NO)
			{
				Caption(r.v == 2 ? "Some guy was defeated. Was he even a boss?" : "BOSS DEFEATED. +15 health", 3.0f, 26);
				Heal(15.0f);
				Sound("weapons/item_get.wav", 1.0f);
				r.duration = r.t;
			}
			Glow(0, "sprites/glow01.spr", boss->v.origin + Vector(0.0f, 0.0f, boss->v.maxs.z + 10.0f), 0.15f, r.i[1] ? Color(255, 140, 30) : Color(255, 40, 40));
			Draw2D(DrawBossBar, r);
		} });

	add({ "cameracrew", "Camera Crew", CAT_CAMERA, 25.0f, USES_VIEW | USES_FOV | USES_TINT | USES_TIME | USES_KEYS | USES_HUD, { "Found footage", "Nature documentary", "Reality show" },
		[](Run_t &r)
		{
			if (r.v == 0)
			{
				// A shaky hand that zooms now and then
				gFrame.roll = sinf(r.t * 1.7f) * 2.5f + sinf(r.t * 5.3f) * 0.8f;
				gFrame.pitch = sinf(r.t * 2.3f) * 1.5f;
				gFrame.yaw = sinf(r.t * 1.1f) * 2.0f;
				gFrame.fov = 90.0f - 25.0f * Clamp01(sinf(r.t * 0.6f) * 2.0f - 1.0f);
				gFrame.has_tint = true;
				gFrame.saturation = 0.6f;
				gFrame.hide_hud = true;
			}
			else if (r.v == 1)
			{
				gFrame.thirdperson = true;
				gFrame.distance = 150.0f + 40.0f * sinf(r.t * 0.3f);
				gFrame.orbit = 70.0f + r.t * 3.0f;
				gFrame.tilt = 8.0f;
				gFrame.has_tint = true;
				gFrame.gamma = 0.7f; // They filmed in the sewers, and there was nothing to be seen
				if (r.Every(5.0f))
					Caption(Pick(c_nature, r.seed + static_cast<int>(r.t / 5.0f)), 4.0f, 18);
			}
			else if (fmodf(r.t, 6.0f) > 4.0f)
			{
				gFrame.timescale = 0.2f;
				gFrame.hide_hud = true;
				gFrame.forward_scale = gFrame.side_scale = 0.0f;
			}
			Draw2D(DrawCrew, r);
		} });

	add({ "tax", "Tax Season", CAT_HEALTH, 22.0f, 0, { "Health tax", "Audit", "Refund" },
		[](Run_t &r)
		{
			if (r.v == 1)
			{
				// An audit finds everything, then gives it all back.
				if (r.t > 2.0f && r.Every(1.5f) && r.t < 12.0f)
				{
					r.i[0]++;
					r.i[1] += 3;
					Hurt(3.0f);
					Sound("ui/buttonclick.wav", 0.7f);
				}
				if (r.t > 16.0f && !r.i[2]++)
				{
					Heal(static_cast<float>(r.i[1]) + 10.0f);
					Caption("Audit error. Everything refunded, plus 10 for the trouble.", 3.0f);
					Sound("weapons/item_get.wav", 1.0f);
				}
			}
			else if (r.Every(r.v ? 2.0f : 4.0f) && r.t > 1.0f)
			{
				r.i[0]++;
				r.i[1] += r.v ? 2 : 3;
				r.v ? Heal(2.0f) : Hurt(3.0f);
				Sound(r.v ? "items/smallmedkit1.wav" : "common/wpn_denyselect.wav", 0.7f);
			}
			if (r.v == 0 && r.Left() < 1.0f && !r.i[2]++)
			{
				Heal(r.i[1] * 0.5f);
				Caption("Tax return: half of it came back.", 2.5f);
			}
			Draw2D(DrawTax, r);
		} });

	add({ "stealth", "Stealth Mission", CAT_SCARE, 30.0f, 0, { "Sneak", "Hard mode" },
		[](Run_t &r)
		{
			static int s_buttons;
			const int pressed = Pressed(s_buttons);
			if (r.first)
			{
				r.f[1] = -10.0f;
				Caption("Stealth mission: don't be seen. Crouch, walk slowly.", 3.5f);
			}

			const float hard = r.v ? 1.8f : 1.0f;
			const float speed = Me()->v.velocity.Length();
			const bool crouched = Me()->v.flags & FL_DUCKING;
			float &level = r.f[0];
			if (speed > 150.0f)
				level += 0.35f * hard * r.dt;
			else
				level -= (crouched ? 0.5f : 0.2f) * r.dt;
			level += Shots() * 0.35f * hard + (pressed & IN_JUMP ? 0.15f * hard : 0.0f);
			level = max(level, 0.0f);

			if (level >= 1.0f)
			{
				level = 0.0f;
				r.f[1] = r.t;
				r.i[0]++;
				Sound("common/wpn_denyselect.wav", 1.0f, 60);
				Shake(5.0f, 0.5f);
				if (r.v)
					Hurt(5.0f);
			}

			if (r.Left() < 1.0f && !r.i[1]++)
			{
				if (!r.i[0])
				{
					Caption("Mission complete. Never seen. +15 health", 3.0f);
					Heal(15.0f);
				}
				else
					Caption(r.i[0] > 3 ? "Mission complete. Rank: Loud" : "Mission complete. Rank: Almost a ninja", 3.0f);
			}
			Draw2D(DrawStealth, r);
		} });

	add({ "rhythm", "Rhythm Game", CAT_SCARE, 24.0f, 0, { "Easy", "Hard" },
		[](Run_t &r)
		{
			static int s_buttons;
			const int pressed = Pressed(s_buttons);
			if (r.first)
				Caption("Press SPACE or E when the notes hit the line!", 2.5f);

			constexpr float window = 0.2f;
			const float due = NoteTime(r, r.i[2]);
			if (due > r.duration - 1.0f)
				; // The song is over
			else if (pressed & (IN_JUMP | IN_USE) && fabsf(r.t - due) < window && (pressed & NoteKey(r, r.i[2])))
			{
				const bool perfect = fabsf(r.t - due) < window * 0.4f;
				r.i[3] = perfect ? 2 : 1;
				r.i[0] += perfect ? 300 : 100;
				r.i[1]++;
				r.i[2]++;
				r.f[0] = r.t;
				Sound("ui/buttonclick.wav", 0.7f, perfect ? 130 : 110);
				if (r.i[1] % 5 == 0)
					Heal(2.0f);
			}
			else if (r.t > due + window)
			{
				r.i[3] = 0;
				r.i[1] = 0;
				r.i[2]++;
				r.f[0] = r.t;
				Hurt(1.0f);
			}
			Draw2D(DrawRhythm, r);
		} });

	add({ "stocks", "Health Stocks", CAT_HEALTH, 25.0f, 0, { "Bull market", "Bear market", "Meme stock" },
		[](Run_t &r)
		{
			if (r.first)
			{
				r.i[0] = 0;
				r.f[1] = 0.0f;
			}
			if (!r.Every(0.4f))
			{
				Draw2D(DrawStocks, r);
				return;
			}

			// Health follows the market, in whole points.
			static const float c_drift[] = { 0.7f, -0.6f, 0.0f };
			float change = c_drift[r.v] + Random(-2.0f, 2.0f) * (r.v == 2 ? 3.0f : 1.0f);
			if (r.v == 2 && RandomInt(0, 20) == 0)
			{
				change = RandomInt(0, 1) ? 15.0f : -10.0f;
				Caption(change > 0.0f ? "TO THE MOON" : "Market crash!", 1.5f, 28);
			}
			if (Me()->v.health + change < 20.0f)
				change = fabsf(change);

			r.f[1] += change;
			const float whole = truncf(r.f[1]);
			r.f[1] -= whole;
			if (whole > 0.0f)
				Heal(whole);
			else if (whole < 0.0f)
				Hurt(-whole);

			if (r.i[0] >= static_cast<int>(std::size(s_stock)))
				std::move(s_stock + 1, s_stock + std::size(s_stock), s_stock);
			s_stock[min(r.i[0], static_cast<int>(std::size(s_stock)) - 1)] = Me()->v.health;
			r.i[0]++;
			Draw2D(DrawStocks, r);
		} });

	add({ "forecast", "Weather Report", CAT_WORLD, 35.0f, 0, { "Rain", "Snow", "Blood rain" },
		[](Run_t &r)
		{
			if (r.first)
				Sound("common/votekick/votekick_notify.wav", 0.8f);
			if (r.t > 6.0f)
			{
				gFrame.weather = r.v + 1;
				gFrame.weather_strength = Clamp01(min(r.t - 6.0f, r.Left()) * 0.5f);
			}
			Draw2D(DrawForecast, r);
		} });

	add({ "photomode", "Photo Mode", CAT_CAMERA, 8.0f, USES_VIEW | USES_TINT | USES_TIME | USES_KEYS | USES_HUD | IS_SOLO, { "Sepia", "Noir", "Vaporwave" },
		[](Run_t &r)
		{
			if (r.t < 6.0f)
			{
				gFrame.timescale = 0.02f;
				gFrame.hide_hud = true;
				gFrame.forward_scale = gFrame.side_scale = 0.0f;
				gFrame.thirdperson = true;
				gFrame.distance = 110.0f * Clamp01(r.t * 2.0f);
				gFrame.orbit = 30.0f + r.t * 25.0f;
				gFrame.tilt = 10.0f;

				static const float c_tint[][4] = { { 1.1f, 0.95f, 0.75f, 0.2f }, { 1.0f, 1.0f, 1.0f, 0.0f }, { 1.15f, 0.8f, 1.2f, 1.3f } };
				Tint(c_tint[r.v][0], c_tint[r.v][1], c_tint[r.v][2]);
				gFrame.saturation = c_tint[r.v][3];
			}
			if (r.t > 6.0f && !r.i[0]++)
			{
				Sound("ui/buttonclick.wav", 1.0f, 80);
				Caption("Photo saved to: nowhere.", 2.0f);
			}
			Draw2D(DrawPhoto, r);
		} });

	add({ "commentary", "Sports Commentary", CAT_SCARE, 30.0f, 0, { "Football", "Golf" },
		[](Run_t &r)
		{
			static int s_buttons;
			const int pressed = Pressed(s_buttons);
			if (r.first)
			{
				r.f[1] = Me()->v.health;
				r.f[0] = 1.0f;
			}

			const bool golf = r.v == 1;
			const int size = golf ? 16 : 26;
			const char *line = nullptr;
			if (Me()->v.health < r.f[1] - 2.0f)
			{
				r.i[1]++;
				line = golf ? "...a bogey. Unfortunate." : "OH! That's gotta hurt! One for the monsters!";
			}
			else if (Shots() && r.t > r.f[0])
			{
				r.i[0]++;
				line = golf ? "...and he takes the shot. Lovely form." : "HE SHOOTS! WHAT A STRIKE!";
			}
			else if ((pressed & IN_JUMP) && r.t > r.f[0])
				line = golf ? "...an unusual approach." : "WHAT A LEAP, JIM!";
			else if (r.t > r.f[0] + 3.0f)
			{
				static const char *const c_football[] = { "He's thinking about it, Jim.", "The crowd is silent. Because there is no crowd.", "A bold strategy. Let's see if it pays off.", "You love to see it.", "And the monsters are pressing high now!" };
				static const char *const c_golf[] = { "...he reads the green carefully.", "...the wind is picking up. Or that's breathing.", "...a quiet crowd today. Very quiet.", "...he is one with the course." };
				line = golf ? Pick(c_golf, RandomInt(0, 99)) : Pick(c_football, RandomInt(0, 99));
			}

			r.f[1] = Me()->v.health;
			if (line)
			{
				Caption(line, 2.5f, size);
				r.f[0] = r.t + 2.5f;
			}
			Draw2D(DrawScore, r);
		} });

	add({ "gameshow", "Game Show", CAT_SCARE, 27.0f, 0, { "Easy questions", "Impossible questions" },
		[](Run_t &r)
		{
			const int round = static_cast<int>(r.t / c_round);
			const float lt = r.t - round * c_round;
			if (round != r.i[1] || r.first)
			{
				// A new question: the answers are left and right of where Simon looks now.
				r.i[1] = round;
				r.i[0] = 0;
				r.f[0] = Yaw();
				Sound("common/survival_timeplus.wav", 0.8f);
			}
			if (round > 2)
				return;

			const float turned = Wrap180(Yaw() - r.f[0]);
			if (!r.i[0] && lt < 6.0f && fabsf(turned) > 40.0f)
			{
				r.i[0] = turned > 0.0f ? 1 : 2;
				const bool right = (r.i[0] == 1) == RightIsLeft(r, round);
				Caption(right ? "CORRECT! +8 health" : "WRONG! -4 health", 2.0f, 30);
				right ? Heal(8.0f) : Hurt(4.0f);
				Sound(right ? "weapons/item_get.wav" : "common/wpn_denyselect.wav", 1.0f);
			}
			else if (!r.i[0] && lt >= 6.0f)
			{
				r.i[0] = 3;
				Caption("Time's up! The answer was obvious.", 2.0f, 26);
			}
			Draw2D(DrawShow, r);
		} });
}
