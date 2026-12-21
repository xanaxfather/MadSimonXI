#include "fun_internal.hpp"

#include <cstdio>

using namespace Chaos;
using namespace U::Gfx;
using namespace Chaos::Fun;

//
// Small games inside the game, and a few odd ones. Nothing here touches a file
// or a setting.
//

template <typename T, size_t N>
static const T &Pick(const T (&list)[N], unsigned index) { return list[index % N]; }

static void Card(float x, float y, float w, float h, const Color &color, float a = 0.88f)
{
	Rect(x, y, w, h, color, a);
	Outline(x, y, w, h, Color(0, 0, 0), 0.6f);
}

static float FlatDistance(const Vector &a, const Vector &b) { return Vector(a.x - b.x, a.y - b.y, 0.0f).Length(); }

// A point on the floor somewhere around Simon, not inside a wall
static Vector FloorSpot(float low, float high)
{
	const Vector from = Me()->v.origin;
	const float angle = Random(0.0f, 6.2832f);
	const Vector to = Trace(from, from + Vector(cosf(angle), sinf(angle), 0.0f) * Random(low, high));
	const Vector back = to - (to - from).Normalize() * 24.0f;
	return Vector(back.x, back.y, FloorBelow(back) + 2.0f);
}

// Minefield

static constexpr int c_maxMines = 20;
static Vector s_mines[c_maxMines];
static bool s_live[c_maxMines];

static void DrawMines(const Run_t &r)
{
	const float close = Clamp01(1.0f - r.f[0] / 260.0f);
	const float x = Width() - 250.0f, y = 120.0f;
	Card(x, y, 220.0f, 56.0f, Color(20, 30, 20));
	Text(x + 12.0f, y + 6.0f, "MINE DETECTOR", 14, Color(150, 240, 150));
	Rect(x + 12.0f, y + 30.0f, 196.0f, 12.0f, Color(0, 0, 0), 0.8f);
	Rect(x + 12.0f, y + 30.0f, 196.0f * close, 12.0f, Color(static_cast<int>(80 + 175 * close), static_cast<int>(230 - 170 * close), 60), 1.0f);

	char text[32];
	snprintf(text, sizeof(text), "%d mines left", r.i[0]);
	Text(x + 12.0f, y + 62.0f, text, 14, Dim);
}

// Fishing

struct Fish_t
{
	const char *name;
	float health;
};

static const Fish_t c_pond[] = { { "a sardine", 3 }, { "an old boot", 0 }, { "a trout", 6 }, { "a note from mom", 0 }, { "a golden carp", 15 }, { "a sock", 0 } };
static const Fish_t c_sea[] = { { "a tuna", 10 }, { "an anglerfish", 8 }, { "a small kraken", 20 }, { "a rubber duck", 0 }, { "a shark (baby)", 12 }, { "a message in a bottle", 0 } };

static void DrawFishing(const Run_t &r)
{
	const float w = 300.0f, x = (Width() - w) / 2.0f, y = Height - 200.0f;
	Card(x, y, w, 90.0f, r.v ? Color(10, 30, 70) : Color(20, 60, 80));

	// The float bobs, and goes under when a fish bites.
	const bool bite = r.i[0] == 1;
	const float bob = bite ? 14.0f : sinf(r.t * 3.0f) * 3.0f;
	const float bx = x + w / 2.0f;
	Rect(x + 10.0f, y + 50.0f, w - 20.0f, 2.0f, Color(120, 180, 220), 0.8f);
	Rect(bx - 6.0f, y + 38.0f + bob, 12.0f, 8.0f, Color(230, 40, 40), 1.0f);
	Rect(bx - 6.0f, y + 46.0f + bob, 12.0f, 6.0f, White, 1.0f);
	Rect(bx - 1.0f, y + 14.0f, 2.0f, 24.0f + bob, Color(200, 200, 200), 0.6f);

	if (bite)
		Centered("!  PRESS E  !", y - 34.0f, 26, Color(255, 220, 60), true);
	else if (r.i[0] == 0)
		Centered("Waiting for a bite... (don't press E yet)", y + 66.0f, 13, Dim);

	char text[32];
	snprintf(text, sizeof(text), "Caught: %d", r.i[1]);
	Text(x + 10.0f, y + 6.0f, text, 14, White);
}

// Scratch card

static const char *const c_symbols[] = { "+", "$", "7", "?" };
static constexpr int c_cells = 6;

static int Symbol(const Run_t &r, int cell)
{
	if (r.v == 0)
		return Hash(cell, r.seed) % 4;
	// Rigged: two of everything, never three
	static const int c_rigged[c_cells] = { 2, 1, 2, 0, 1, 3 };
	return c_rigged[cell];
}

static void DrawScratch(const Run_t &r)
{
	const float cell = 70.0f, gap = 10.0f, w = 3 * cell + 4 * gap, h = 2 * cell + 3 * gap + 50.0f;
	const float x = (Width() - w) / 2.0f, y = 170.0f;
	Card(x, y, w, h, Color(230, 200, 60), 0.97f);
	Centered("SCRATCH & WIN", y + 10.0f, 20, Color(90, 20, 20), true);

	for (int i = 0; i < c_cells; i++)
	{
		const float cx = x + gap + (i % 3) * (cell + gap), cy = y + 50.0f + (i / 3) * (cell + gap);
		const float shown = Clamp01(r.f[0] - i);
		Rect(cx, cy, cell, cell, White, 1.0f);
		const char *symbol = c_symbols[Symbol(r, i)];
		Text(cx + (cell - TextWidth(symbol, 40)) / 2.0f, cy + 12.0f, symbol, 40, Color(40, 40, 40));
		// The grey coat comes off from the top
		Rect(cx, cy + cell * shown, cell, cell * (1.0f - shown), Color(170, 170, 175), 1.0f);
		if (shown < 0.3f)
			Text(cx + 8.0f, cy + cell / 2.0f - 7.0f, "SCRATCH", 12, Color(90, 90, 95));
	}
	if (r.f[0] < c_cells)
		Centered("Move the mouse to scratch", y + h + 8.0f, 15, White);
	else
		Centered("Three of a kind wins: + heals, $ heals, 7 heals all", y + h + 8.0f, 13, Dim);
}

// Microsleep

static void DrawLids(const Run_t &r)
{
	const float closed = r.f[1];
	if (closed <= 0.0f)
		return;

	// The lids are a bit round: the middle closes first.
	const float half = Height / 2.0f * closed;
	for (int i = 0; i < 8; i++)
	{
		const float edge = 1.0f - (i / 8.0f) * (i / 8.0f) * 0.25f;
		const float w = Width() / 16.0f;
		for (float sx : { Width() / 2.0f + i * w, Width() / 2.0f - (i + 1) * w })
		{
			Rect(sx, 0.0f, w + 1.0f, half * edge, Color(0, 0, 0), 1.0f);
			Rect(sx, Height - half * edge, w + 1.0f, half * edge, Color(0, 0, 0), 1.0f);
		}
	}
	if (closed > 0.98f && r.v == 1)
		Centered("Zzz...", Height / 2.0f - 12.0f, 24, Dim);
}

// Memory game

static const int c_moveKeys[] = { IN_FORWARD, IN_MOVELEFT, IN_BACK, IN_MOVERIGHT };
static const char *const c_moveNames[] = { "W", "A", "S", "D" };

static int SequenceLength(const Run_t &r) { return (r.v ? 5 : 3) + r.i[0]; }
static int Step(const Run_t &r, int k) { return Hash(r.i[0] * 16 + k, r.seed) % 4; }
static constexpr float c_showStep = 0.7f;

static void DrawMemory(const Run_t &r)
{
	const float w = 420.0f, x = (Width() - w) / 2.0f, y = 150.0f;
	Card(x, y, w, 130.0f, Color(30, 20, 50));
	char title[32];
	snprintf(title, sizeof(title), "MEMORY GAME  -  ROUND %d/3", r.i[0] + 1);
	Centered(title, y + 10.0f, 18, Color(220, 190, 255));

	const int length = SequenceLength(r);
	const float lt = r.t - r.f[0];
	if (r.i[1] == 0)
	{
		const int k = static_cast<int>(lt / c_showStep);
		if (k < length && fmodf(lt, c_showStep) < c_showStep * 0.75f)
			Centered(c_moveNames[Step(r, k)], y + 44.0f, 56, White, true);
		Centered("Remember the keys", y + 108.0f, 14, Dim);
	}
	else if (r.i[1] == 1)
	{
		for (int k = 0; k < length; k++)
			Rect(x + w / 2.0f - length * 14.0f + k * 28.0f, y + 70.0f, 20.0f, 20.0f, k < r.i[2] ? Color(120, 220, 120) : Color(80, 70, 100), 1.0f);
		Centered("Now press them in the same order", y + 108.0f, 14, Dim);
	}
	else
		Centered(r.i[3] ? "CORRECT!" : "WRONG!", y + 54.0f, 34, r.i[3] ? Color(120, 230, 120) : Color(240, 70, 70), true);
}

// Wrong game

static void DrawWrongGame(const Run_t &r)
{
	const Vector v = Me()->v.velocity;
	if (r.v == 0)
	{
		// A racing game, bottom right, away from the health bars
		const int speed = static_cast<int>(Vector(v.x, v.y, 0.0f).Length() * 0.09f);
		const float x = Width() - 230.0f, y = Height - 170.0f;
		Card(x, y, 200.0f, 120.0f, Color(10, 10, 10), 0.7f);
		char text[32];
		snprintf(text, sizeof(text), "%d", speed);
		Text(x + 190.0f - TextWidth(text, 48), y + 10.0f, text, 48, Color(255, 200, 40));
		Text(x + 150.0f, y + 66.0f, "KM/H", 14, White);
		snprintf(text, sizeof(text), "LAP %d/3", 1 + min(2, static_cast<int>(r.f[0] / 2000.0f)));
		Text(x + 12.0f, y + 92.0f, text, 15, White);

		const int place = std::clamp(8 - static_cast<int>(r.f[0] / 700.0f), 1, 8);
		static const char *const c_place[] = { "", "1st", "2nd", "3rd", "4th", "5th", "6th", "7th", "8th" };
		SmearText(30.0f, 30.0f, c_place[place], 40, place == 1 ? Color(255, 215, 60) : White);
		Text(30.0f, 76.0f, "POSITION", 13, Dim);
		if (Me()->v.button & IN_BACK)
			Centered("WRONG WAY", 200.0f, 36, Color(240, 50, 40), true);
	}
	else
	{
		// A flight simulator: a horizon that follows the view, and an altimeter
		const float cx = Width() / 2.0f, cy = Height / 2.0f;
		const float pitch = Me()->v.v_angle.x;
		for (int i = -12; i <= 12; i++)
			Rect(cx + i * 16.0f - 5.0f, cy + pitch * 4.0f, 10.0f, 2.0f, Color(120, 255, 140), 0.8f);
		Rect(cx - 30.0f, cy - 1.0f, 20.0f, 2.0f, Color(255, 200, 40), 1.0f);
		Rect(cx + 10.0f, cy - 1.0f, 20.0f, 2.0f, Color(255, 200, 40), 1.0f);

		char text[48];
		snprintf(text, sizeof(text), "ALT %05d FT", static_cast<int>((Me()->v.origin.z + 4000.0f) * 0.25f));
		Text(Width() - 220.0f, 140.0f, text, 18, Color(120, 255, 140));
		snprintf(text, sizeof(text), "SPD %03d KT", static_cast<int>(v.Length() * 0.05f));
		Text(Width() - 220.0f, 166.0f, text, 18, Color(120, 255, 140));
		if (v.z < -250.0f && fmodf(r.t, 0.5f) < 0.3f)
			Centered("PULL UP", 200.0f, 36, Color(240, 50, 40), true);
	}
}

// Rock paper scissors

static const char *const c_hands[] = { "ROCK", "PAPER", "SCISSORS" };
static const char *const c_handKeys[] = { "[W] ROCK", "[A] PAPER", "[D] SCISSORS" };
static constexpr float c_rpsRound = 5.0f;

static void DrawRps(const Run_t &r)
{
	const float w = 520.0f, x = (Width() - w) / 2.0f, y = 140.0f;
	Card(x, y, w, 150.0f, Color(40, 20, 20));
	char text[64];
	snprintf(text, sizeof(text), "YOU %d  -  %d MONSTER", r.i[1], r.i[2]);
	Centered(text, y + 10.0f, 20, White);

	if (r.i[3] < 0)
	{
		for (int i = 0; i < 3; i++)
			Text(x + 30.0f + i * 165.0f, y + 70.0f, c_handKeys[i], 18, Color(255, 210, 120));
		Rect(x + 20.0f, y + 120.0f, (w - 40.0f) * Clamp01(1.0f - (r.t - r.f[0]) / 4.0f), 6.0f, Color(255, 210, 120), 1.0f);
	}
	else
	{
		SmearText(x + 30.0f, y + 64.0f, c_hands[r.i[3]], 30, White);
		Text(x + w / 2.0f - 12.0f, y + 70.0f, "vs", 20, Dim);
		SmearText(x + w - 30.0f - TextWidth(c_hands[r.i[0]], 30), y + 64.0f, c_hands[r.i[0]], 30, Color(255, 120, 100));
	}
}

// Daily quests

struct Quest_t
{
	const char *text;
	float goal;
};

static const Quest_t c_easyQuests[] = { { "Jump 5 times", 5 }, { "Walk 20 meters", 800 }, { "Crouch for 3 seconds", 3 }, { "Look at the ceiling", 1 } };
static const Quest_t c_weirdQuests[] = { { "Stand still for 5 seconds", 5 }, { "Spin around 3 times", 1080 }, { "Walk backwards 5 meters", 200 }, { "Look at your feet", 1 } };

static const Quest_t &Quest(const Run_t &r, int i) { return r.v ? c_weirdQuests[i] : c_easyQuests[i]; }

static float s_progress[4];

static void DrawQuests(const Run_t &r)
{
	const float w = 290.0f, x = Width() - w - 24.0f, y = 120.0f;
	Card(x, y, w, 40.0f + 4 * 34.0f, Color(25, 25, 35));
	Text(x + 12.0f, y + 8.0f, "DAILY QUESTS", 16, Color(255, 210, 90));
	for (int i = 0; i < 4; i++)
	{
		const auto &q = Quest(r, i);
		const float done = Clamp01(s_progress[i] / q.goal);
		const float qy = y + 36.0f + i * 34.0f;
		Text(x + 12.0f, qy, q.text, 14, done >= 1.0f ? Color(120, 220, 120) : White);
		Rect(x + 12.0f, qy + 19.0f, w - 24.0f, 5.0f, Color(0, 0, 0), 0.8f);
		Rect(x + 12.0f, qy + 19.0f, (w - 24.0f) * done, 5.0f, done >= 1.0f ? Color(120, 220, 120) : Color(255, 210, 90), 1.0f);
	}
}

void Chaos::AddGameEvents()
{
	auto add = [](Event_t &&e) { Events().push_back(std::move(e)); };

	add({ "minefield", "Minefield", CAT_WORLD, 30.0f, IS_NASTY, { "A few mines", "Many mines", "Party poppers" },
		[](Run_t &r)
		{
			const int count = r.v == 1 ? c_maxMines : 10;
			if (r.first)
			{
				for (int i = 0; i < c_maxMines; i++)
				{
					s_live[i] = i < count;
					s_mines[i] = FloorSpot(160.0f, 800.0f);
				}
				r.i[0] = count;
				Caption("You are standing in a minefield. Listen to the detector.", 3.0f);
			}

			const Vector feet = Me()->v.origin + Vector(0.0f, 0.0f, Me()->v.mins.z);
			r.f[0] = 9999.0f;
			for (int i = 0; i < count; i++)
			{
				if (!s_live[i])
					continue;
				const float dist = FlatDistance(s_mines[i], feet);
				r.f[0] = min(r.f[0], dist);
				if (dist < 120.0f && fmodf(r.t * 2.0f, 1.0f) < 0.5f)
					Glow(i, "sprites/glow01.spr", s_mines[i] + Vector(0.0f, 0.0f, 3.0f), 0.06f, Color(255, 30, 30), 180);

				if (dist < 26.0f && fabsf(s_mines[i].z - feet.z) < 40.0f)
				{
					s_live[i] = false;
					r.i[0]--;
					if (r.v == 2)
					{
						for (int k = 0; k < 30; k++)
							Spark(s_mines[i] + Vector(0.0f, 0.0f, 10.0f), RandomDir() * Random(60.0f, 200.0f) + Vector(0.0f, 0.0f, 220.0f), Hue(Random(0.0f, 1.0f)), Random(1.0f, 2.0f), true);
						SoundAt("children/child_alert10.wav", s_mines[i], 0.8f);
						Heal(3.0f);
						Caption("Pop! +3 health", 1.5f);
					}
					else
					{
						Explosion(s_mines[i] + Vector(0.0f, 0.0f, 8.0f), 1.0f);
						Hurt(8.0f);
						Push(Vector(0.0f, 0.0f, 280.0f));
						Shake(8.0f, 0.8f);
					}
				}
			}

			// The detector beeps faster when a mine is close.
			if (r.f[0] < 260.0f && r.t > r.f[1])
			{
				Sound("ui/buttonclick.wav", 0.7f, 170);
				r.f[1] = r.t + 0.08f + r.f[0] / 300.0f;
			}
			if (r.Left() < 0.5f && !r.i[1]++)
				Caption(r.i[0] ? "The mines were removed. Most of them." : "All mines found. The hard way.", 2.5f);
			Draw2D(DrawMines, r);
		} });

	add({ "fishing", "Gone Fishing", CAT_SCARE, 30.0f, 0, { "Pond", "Deep sea" },
		[](Run_t &r)
		{
			static int s_buttons;
			const int pressed = Pressed(s_buttons);
			if (r.first)
			{
				r.f[0] = r.t + Random(2.0f, 4.0f);
				Caption("Fishing time. Press E when something bites.", 2.5f);
			}

			const float window = r.v ? 0.6f : 0.85f;
			switch (r.i[0])
			{
			case 0: // Waiting
				if (pressed & IN_USE)
				{
					Caption("Too early! The fish swam away.", 1.8f);
					r.f[0] = r.t + Random(2.0f, 4.5f);
				}
				else if (r.t > r.f[0])
				{
					r.i[0] = 1;
					r.f[0] = r.t + window;
					Sound("ui/buttonclick.wav", 1.0f, 70);
				}
				break;
			case 1: // A bite
				if (pressed & IN_USE)
				{
					const auto &fish = r.v ? Pick(c_sea, RandomInt(0, 99)) : Pick(c_pond, RandomInt(0, 99));
					char text[80];
					snprintf(text, sizeof(text), fish.health > 0.0f ? "You caught %s! +%.0f health" : "You caught %s.", fish.name, fish.health);
					Caption(text, 2.5f);
					if (fish.health > 0.0f)
						Heal(fish.health);
					Sound(fish.health > 0.0f ? "weapons/item_get.wav" : "common/wpn_denyselect.wav", 0.9f);
					r.i[1]++;
					r.i[0] = 0;
					r.f[0] = r.t + Random(2.5f, 5.0f);
				}
				else if (r.t > r.f[0])
				{
					Caption("It got away.", 1.5f);
					r.i[0] = 0;
					r.f[0] = r.t + Random(2.0f, 4.5f);
				}
				break;
			}
			Draw2D(DrawFishing, r);
		} });

	add({ "scratchcard", "Scratch Card", CAT_HEALTH, 14.0f, 0, { "Fair", "Rigged" },
		[](Run_t &r)
		{
			// Turning the view scratches, one cell for every 50 degrees.
			if (r.first)
			{
				r.p[0] = Me()->v.v_angle;
				Sound("common/survival_timeplus.wav", 0.8f);
			}
			const Vector now = Me()->v.v_angle;
			float moved = fabsf(now.x - r.p[0].x);
			float yaw = fabsf(now.y - r.p[0].y);
			if (yaw > 180.0f)
				yaw = 360.0f - yaw;
			moved += yaw;
			r.p[0] = now;

			const float before = r.f[0];
			r.f[0] = min(static_cast<float>(c_cells), r.f[0] + moved / 50.0f);
			if (static_cast<int>(r.f[0] * 4.0f) != static_cast<int>(before * 4.0f))
				Sound("ui/buttonclick.wav", 0.4f, 200);

			if (r.f[0] >= c_cells && !r.i[0]++)
			{
				int counts[4] = {};
				for (int i = 0; i < c_cells; i++)
					counts[Symbol(r, i)]++;
				const int best = static_cast<int>(std::max_element(counts, counts + 4) - counts);
				if (counts[best] >= 3 && best != 3)
				{
					static const float c_prize[] = { 25.0f, 10.0f, 100.0f };
					Heal(c_prize[best]);
					Caption(best == 2 ? "JACKPOT! Full health." : "Winner! Some health for you.", 2.5f, 26);
					Sound("weapons/item_get.wav", 1.0f);
				}
				else
				{
					Caption(r.v ? "So close! Two of everything. Funny how that works." : "No luck. Try again never.", 2.5f);
					Sound("common/wpn_denyselect.wav", 1.0f);
				}
				r.duration = r.t + 2.5f;
			}
			Draw2D(DrawScratch, r);
		} });

	add({ "firefly", "Firefly", CAT_ENTITY, 30.0f, IS_NICE, { "Friendly", "Shy" },
		[](Run_t &r)
		{
			if (r.first)
			{
				r.p[0] = Eyes() + FlatForward() * 80.0f;
				r.p[1] = r.p[0];
				Caption("A firefly. Stay close to it, it heals.", 2.5f);
			}

			// A new place now and then, or away from Simon when it is shy.
			const float dist = (r.p[0] - Eyes()).Length();
			if (r.Every(2.5f) || (r.v == 1 && dist < 90.0f && r.t > r.f[0]))
			{
				const Vector spot = FloorSpot(120.0f, 400.0f);
				r.p[1] = Trace(r.p[0], spot + Vector(0.0f, 0.0f, 50.0f + Random(0.0f, 30.0f)));
				r.f[0] = r.t + 1.0f;
			}

			const Vector to = r.p[1] - r.p[0];
			const float speed = r.v ? 200.0f : 110.0f;
			if (to.Length() > 2.0f)
				r.p[0] = r.p[0] + to.Normalize() * min(to.Length(), speed * r.dt);
			const Vector at = r.p[0] + Vector(sinf(r.t * 3.1f) * 6.0f, cosf(r.t * 2.3f) * 6.0f, sinf(r.t * 4.0f) * 4.0f);

			const float pulse = 0.7f + 0.3f * sinf(r.t * 5.0f);
			Glow(0, "sprites/glow01.spr", at, 0.18f * pulse, Color(200, 255, 120));
			Light(160, at, 140.0f * pulse, Color(170, 255, 110));

			if (dist < 170.0f && r.Every(1.0f))
				Heal(1.0f);
		} });

	add({ "microsleep", "Microsleep", CAT_SCREEN, 25.0f, 0, { "Tired", "Very tired" },
		[](Run_t &r)
		{
			// Blinks that get longer. f[1] is how far the eyes are closed.
			if (r.first)
				r.f[0] = r.t + Random(1.5f, 3.0f);

			const float shut = r.v ? Random(0.6f, 1.6f) : Random(0.25f, 0.7f);
			const float lt = r.t - r.f[0];
			if (r.t > r.f[0] && r.f[2] <= 0.0f)
			{
				r.f[2] = shut + r.t * 0.02f;
				if (RandomInt(0, 2) == 0)
					Caption("*yawn*", 1.2f, 20);
			}

			if (r.f[2] > 0.0f)
			{
				const float close = 0.35f, open = 0.3f;
				r.f[1] = lt < close ? lt / close : lt < close + r.f[2] ? 1.0f : 1.0f - (lt - close - r.f[2]) / open;
				if (lt > close + r.f[2] + open)
				{
					r.f[1] = 0.0f;
					r.f[2] = 0.0f;
					r.f[0] = r.t + Random(2.0f, r.v ? 3.5f : 5.0f);
				}
			}
			if (r.f[1] > 0.9f && r.v == 1 && r.Every(1.5f))
				Sound("player/breathe1.wav", 0.5f);
			Draw2D(DrawLids, r);
		} });

	add({ "memorygame", "Memory Game", CAT_SCARE, 45.0f, 0, { "Short", "Long" },
		[](Run_t &r)
		{
			static int s_buttons;
			const int pressed = Pressed(s_buttons);
			if (r.first)
				r.f[0] = r.t;

			const int length = SequenceLength(r);
			const float lt = r.t - r.f[0];
			auto next = [&](int phase)
			{
				r.i[1] = phase;
				r.i[2] = 0;
				r.f[0] = r.t;
			};

			if (r.i[1] == 0)
			{
				const int k = static_cast<int>(lt / c_showStep);
				if (k < length && k != r.i[2] - 1)
				{
					r.i[2] = k + 1;
					Sound("ui/buttonclick.wav", 0.7f, 90 + Step(r, k) * 20);
				}
				if (lt > length * c_showStep + 0.4f)
					next(1);
			}
			else if (r.i[1] == 1)
			{
				for (int key = 0; key < 4; key++)
				{
					if (!(pressed & c_moveKeys[key]))
						continue;
					if (key != Step(r, r.i[2]))
					{
						r.i[3] = 0;
						Hurt(3.0f);
						Sound("common/wpn_denyselect.wav", 1.0f);
						next(2);
						break;
					}
					Sound("ui/buttonclick.wav", 0.7f, 90 + key * 20);
					if (++r.i[2] == length)
					{
						r.i[3] = 1;
						Heal(6.0f);
						Sound("weapons/item_get.wav", 1.0f);
						next(2);
						break;
					}
				}
				if (r.i[1] == 1 && lt > 4.0f + length)
				{
					r.i[3] = 0;
					next(2);
				}
			}
			else if (lt > 1.5f)
			{
				if (++r.i[0] >= 3)
				{
					r.duration = r.t;
					return;
				}
				next(0);
			}
			Draw2D(DrawMemory, r);
		} });

	add({ "shrinkray", "Shrink Ray", CAT_MOVE, 22.0f, USES_VIEW | USES_KEYS | USES_SOUND, { "Tiny Simon", "Huge Simon" },
		[](Run_t &r)
		{
			const float k = Clamp01(min(r.t * 2.0f, r.Left() * 2.0f));
			if (r.first)
			{
				Caption(r.v ? "Zap! Simon is huge now." : "Zap! Simon is tiny now.", 2.0f, 26);
				Shake(5.0f, 0.5f);
				Sound("ambience/elec2.wav", 0.7f);
			}
			if (r.v == 0)
			{
				gFrame.height = -38.0f * k;
				gFrame.forward_scale = gFrame.side_scale = 1.0f - 0.4f * k;
				gFrame.sound_pitch = 1.0f + 0.45f * k;
			}
			else
			{
				gFrame.height = 34.0f * k;
				gFrame.sound_pitch = 1.0f - 0.3f * k;
				if (OnGround() && Me()->v.velocity.Length() > 100.0f && r.Every(0.55f))
					Shake(2.0f, 0.2f);
			}
		} });

	add({ "wronggame", "Wrong Game", CAT_SCARE, 25.0f, 0, { "Racing", "Flight simulator" },
		[](Run_t &r)
		{
			// Distance walked, for the laps and the place in the race
			r.f[0] += Vector(Me()->v.velocity.x, Me()->v.velocity.y, 0.0f).Length() * r.dt;
			if (r.first)
				Caption(r.v ? "Welcome aboard. Please fasten your seatbelt." : "3... 2... 1... GO!", 2.5f, 26);
			if (r.v == 0)
			{
				const int place = std::clamp(8 - static_cast<int>(r.f[0] / 700.0f), 1, 8);
				if (place < r.i[0] || !r.i[0])
				{
					if (r.i[0])
						Sound("ui/buttonclick.wav", 0.8f, 140);
					r.i[0] = place;
				}
			}
			Draw2D(DrawWrongGame, r);
		} });

	add({ "rps", "Rock Paper Scissors", CAT_SCARE, 16.0f, 0, { "Fair", "The monster cheats" },
		[](Run_t &r)
		{
			static int s_buttons;
			const int pressed = Pressed(s_buttons);
			// i[3] is Simon's hand, -1 while he picks. i[0] the monster's.
			if (r.first)
			{
				r.i[3] = -1;
				r.f[0] = r.t;
				Caption("Rock paper scissors against a monster. Best of three.", 2.5f);
			}

			const int round = r.i[1] + r.i[2] + static_cast<int>(r.f[1]);
			if (r.i[3] < 0)
			{
				static const int c_keys[] = { IN_FORWARD, IN_MOVELEFT, IN_MOVERIGHT };
				int hand = -1;
				for (int i = 0; i < 3; i++)
					if (pressed & c_keys[i])
						hand = i;
				if (hand < 0 && r.t - r.f[0] > 4.0f)
					hand = RandomInt(0, 2); // Too slow: the hand picks itself
				if (hand >= 0)
				{
					r.i[3] = hand;
					r.i[0] = r.v ? (hand + 1) % 3 : RandomInt(0, 2);
					const int result = (hand - r.i[0] + 3) % 3; // 1: Simon wins, 2: the monster
					if (result == 1)
						r.i[1]++;
					else if (result == 2)
						r.i[2]++;
					else
						r.f[1] += 1.0f;
					Sound(result == 1 ? "weapons/item_get.wav" : "common/wpn_denyselect.wav", 0.9f);
					r.f[0] = r.t;
				}
			}
			else if (r.t - r.f[0] > 1.6f)
			{
				if (r.i[1] >= 2 || r.i[2] >= 2 || round >= 5)
				{
					const bool won = r.i[1] > r.i[2];
					won ? Heal(12.0f) : Hurt(4.0f);
					Caption(won ? "You win! +12 health" : r.v ? "The monster cheated. It always does." : "The monster wins.", 2.5f, 24);
					r.duration = r.t;
					return;
				}
				r.i[3] = -1;
				r.f[0] = r.t;
			}
			Draw2D(DrawRps, r);
		} });

	add({ "quests", "Daily Quests", CAT_SCARE, 35.0f, 0, { "Easy quests", "Weird quests" },
		[](Run_t &r)
		{
			static int s_buttons;
			const int pressed = Pressed(s_buttons);
			if (r.first)
			{
				std::fill(std::begin(s_progress), std::end(s_progress), 0.0f);
				r.f[0] = Yaw();
				Sound("common/votekick/votekick_notify.wav", 0.8f);
			}

			const Vector v = Me()->v.velocity;
			const float flat = Vector(v.x, v.y, 0.0f).Length();
			float turned = Yaw() - r.f[0];
			while (turned > 180.0f)
				turned -= 360.0f;
			while (turned < -180.0f)
				turned += 360.0f;
			r.f[0] = Yaw();

			const float pitch = Me()->v.v_angle.x;
			if (r.v == 0)
			{
				s_progress[0] += (pressed & IN_JUMP) ? 1.0f : 0.0f;
				s_progress[1] += flat * r.dt;
				s_progress[2] = (Me()->v.flags & FL_DUCKING) ? s_progress[2] + r.dt : 0.0f;
				s_progress[3] = max(s_progress[3], pitch < -60.0f ? 1.0f : 0.0f);
			}
			else
			{
				s_progress[0] = flat < 5.0f ? s_progress[0] + r.dt : 0.0f;
				s_progress[1] += fabsf(turned);
				s_progress[2] += (Me()->v.button & IN_BACK) ? flat * r.dt : 0.0f;
				s_progress[3] = max(s_progress[3], pitch > 60.0f ? 1.0f : 0.0f);
			}

			// Each quest done pays once.
			for (int i = 0; i < 4; i++)
				if (!(r.i[0] & (1 << i)) && s_progress[i] >= Quest(r, i).goal)
				{
					r.i[0] |= 1 << i;
					Heal(4.0f);
					Sound("weapons/item_get.wav", 0.9f);
					char text[64];
					snprintf(text, sizeof(text), "Quest done: %s. +4 health", Quest(r, i).text);
					Caption(text, 2.0f);
				}
			if (r.i[0] == 15 && !r.i[1]++)
			{
				Caption("LEVEL UP! All quests done. +10 health", 2.5f, 26);
				Heal(10.0f);
			}
			Draw2D(DrawQuests, r);
		} });
}
