#include "odd_internal.hpp"

#include "utils/ent_utils.hpp"

using namespace Chaos;
using namespace U::Gfx;
using namespace Chaos::Fun;
using namespace Chaos::Odd;

//
// Things that make no sense at all: planets in the hallway, strings on your hands,
// a cloud that only rains on you.
//

static const Color Night(40, 60, 130), Warm(255, 200, 120);

static float NoiseAt(float t, int seed) { return sinf(t * 1.3f + seed) * 0.6f + sinf(t * 2.9f + seed * 2.1f) * 0.4f; }

// Submarine

static void DrawSubmarine(const Run_t &r)
{
	const float middle = Width() / 2.0f;
	char text[32];
	for (int i = -6; i <= 6; i++)
	{
		const float bearing = roundf(-Yaw() / 10.0f) * 10.0f + i * 10.0f;
		const float x = middle + (bearing + Yaw()) * 6.0f;
		if (fabsf(x - middle) > 240.0f)
			continue;
		Rect(x, 120.0f, 1.5f, 10.0f, Color(150, 255, 190), 0.8f);
		snprintf(text, sizeof(text), "%03d", (static_cast<int>(bearing) % 360 + 360) % 360);
		Text(x - TextWidth(text, 12) / 2.0f, 134.0f, text, 12, Color(150, 255, 190));
	}
	Rect(middle - 120.0f, Height / 2.0f, 240.0f, 1.0f, Color(150, 255, 190), 0.6f);
	Rect(middle, Height / 2.0f - 90.0f, 1.0f, 180.0f, Color(150, 255, 190), 0.6f);
	for (int i = -5; i <= 5; i++)
		Rect(middle + i * 22.0f, Height / 2.0f - 5.0f, 1.0f, 10.0f, Color(150, 255, 190), 0.6f);
	snprintf(text, sizeof(text), "DEPTH %.0f m", 40.0f + r.t * (r.v ? 9.0f : 1.5f));
	Centered(text, 470.0f, 16, r.v && fmodf(r.t, 1.0f) < 0.5f ? Red : Color(150, 255, 190));
}

// Prints of bare feet

struct Print_t
{
	Vector at, dir;
	float born;
};
static std::vector<Print_t> s_prints;

// Aquarium

static void DrawFish(const Vector &at, const Vector &dir, float size, const Color &color, float wag)
{
	const Vector side = CrossProduct(dir, Up);
	Ball(at, size, color, 0.95f);
	Ball(at - dir * (size * 0.9f), size * 0.7f, color, 0.95f);
	const Vector tail = at - dir * (size * 1.5f), tip = tail - dir * (size * 1.1f) + side * (wag * size * 0.7f);
	Strand(tail, tip + Up * (size * 0.8f), size * 0.35f, color);
	Strand(tail, tip - Up * (size * 0.8f), size * 0.35f, color);
	Ball(at + dir * (size * 0.4f) + Up * (size * 0.35f) + (Eyes() - at).Normalize() * (size * 0.9f), size * 0.2f, Color(10, 10, 10), 1.0f);
}

// Typewriter

static const char *const c_tales[] =
{
	"Simon walked. The street was empty, apart from everything that was in it. He had a feeling. It was the wrong feeling, but it was his. Behind him a door closed that had not been open. He did not turn around. We do not know why we are telling you this. You turned around, didn't you?",
	"Simon walked. Across the street stood a lamp, tall and quiet, and she flickered when he came. They had met before, in another chapter. He had no words, only batteries. She gave him light, he gave her none back. It could never work. But for eleven steps, it did.",
};

static void DrawTypewriter(const Run_t &r)
{
	const std::string tale = c_tales[r.v];
	const size_t written = min(static_cast<size_t>(r.f[0]), tale.size());
	const float w = 620.0f, x = (Width() - w) / 2.0f, y = 372.0f;
	Rect(x, y, w, 104.0f, Color(236, 230, 212), 0.94f);
	Outline(x, y, w, 104.0f, Color(120, 110, 90), 1.0f);

	// Only the last lines, broken between words
	std::vector<std::string> lines(1);
	size_t from = 0;
	while (from < written)
	{
		size_t to = min(tale.find(' ', from), written);
		const std::string word = tale.substr(from, to - from);
		if (lines.back().size() + word.size() > 62)
			lines.emplace_back();
		lines.back() += word + (to < written ? " " : "");
		from = to + 1;
	}
	const size_t skip = lines.size() > 4 ? lines.size() - 4 : 0;
	for (size_t i = skip; i < lines.size(); i++)
		Text(x + 18.0f, y + 10.0f + (i - skip) * 22.0f, lines[i].c_str(), 17, Color(40, 36, 30));
}

// Station

static void DrawBoard(const Run_t &r)
{
	static const char *const c_late[][4] =
	{
		{ "21:04  Central", "21:09  Kirkville", "21:11  Saxon Ave", "21:20  The forest" },
		{ "21:04  Nowhere", "21:04  Behind you", "00:00  Yesterday", "--:--  Home" },
	};
	static const char *const c_state[][4] = { { "+14 min", "+52 min", "+3 days", "+1 year" }, { "cancelled", "boarding", "left early", "cancelled" } };
	const float w = 420.0f, x = (Width() - w) / 2.0f, y = Toward(-160.0f, 100.0f, min(r.t, r.Left()) * 1.5f);
	Rect(x, y, w, 128.0f, Color(8, 10, 24), 0.95f);
	Outline(x, y, w, 128.0f, Color(90, 90, 100), 1.0f);
	for (int i = 0; i < 4; i++)
	{
		Text(x + 18.0f, y + 12.0f + i * 28.0f, c_late[r.v][i], 18, Color(255, 180, 40));
		Text(x + w - 18.0f - TextWidth(c_state[r.v][i], 18), y + 12.0f + i * 28.0f, c_state[r.v][i], 18, i == static_cast<int>(r.t) % 4 ? Red : Color(255, 180, 40));
	}
}

// Comic book

static void DrawComic(const Run_t &r)
{
	const float w = Width();
	for (float x : { 0.0f, w - 12.0f })
		Rect(x, 0.0f, 12.0f, Height, White, 1.0f);
	Rect(0.0f, 0.0f, w, 12.0f, White, 1.0f);
	Rect(0.0f, Height - 12.0f, w, 12.0f, White, 1.0f);
	Outline(12.0f, 12.0f, w - 24.0f, Height - 24.0f, Color(0, 0, 0), 1.0f);
	Outline(13.0f, 13.0f, w - 26.0f, Height - 26.0f, Color(0, 0, 0), 1.0f);

	static const char *const c_boxes[] = { "MEANWHILE, IN STOCKHOLM...", "LATER, IN THE SAME CORRIDOR...", "LITTLE DID HE KNOW...", "BUT THEN!", "SUDDENLY, NOTHING HAPPENED." };
	const char *box = Pick(c_boxes, static_cast<int>(r.t / 5.0f) + r.seed);
	const float wide = TextWidth(box, 17) + 24.0f;
	Rect(30.0f, 150.0f, wide, 34.0f, Color(255, 232, 120), 1.0f);
	Outline(30.0f, 150.0f, wide, 34.0f, Color(0, 0, 0), 1.0f);
	Text(42.0f, 158.0f, box, 17, Color(20, 20, 20));

	const float since = r.t - r.f[0];
	if (!r.i[0] || since > 0.55f)
		return;
	static const char *const c_booms[] = { "POW!", "BANG!", "KA-BLAM!", "THWACK!", "BOOM!", "ZOK!" };
	static const Color c_colors[] = { Color(255, 220, 40), Color(255, 120, 40), Color(90, 200, 255) };
	const char *boom = Pick(c_booms, Hash(r.i[0], r.seed) >> 4);
	const int size = 64;
	const float bw = TextWidth(boom, size), x = w * 0.5f - bw * 0.5f + NoiseAt(static_cast<float>(r.i[0]), 3) * 190.0f, y = 200.0f + NoiseAt(static_cast<float>(r.i[0]), 7) * 50.0f;
	for (float d : { 5.0f, 3.0f })
		Text(x + d, y + d, boom, size, Color(0, 0, 0));
	Text(x, y, boom, size, Pick(c_colors, r.i[0]));
}

// Sunglasses

static void DrawGlasses(const Run_t &r)
{
	const float w = Width(), on = Toward(-Height, 0.0f, min(r.t, r.Left()) * 2.5f);
	const Color rim = r.v ? Color(190, 40, 90) : Color(12, 12, 14);
	Rect(0.0f, on, w, 54.0f, rim, 1.0f);
	// The bridge, and the nose below it. The view stays free between them.
	RoundRect(w * 0.5f - 34.0f, on, 68.0f, 120.0f, 30.0f, rim, 1.0f);
	RoundRect(w * 0.5f - 90.0f, Height - 110.0f - on, 180.0f, 240.0f, 84.0f, rim, 1.0f);
	Rect(0.0f, on, 26.0f, Height, rim, 1.0f);
	Rect(w - 26.0f, on, 26.0f, Height, rim, 1.0f);
}

// Wipers

struct Drop_t
{
	float x, y, size, born;
};
static std::vector<Drop_t> s_drops;

static float WiperAngle(const Run_t &r)
{
	const float pace = r.v ? 4.2f : 1.9f;
	return -1.35f * cosf(r.t * pace); // From one side to the other
}

static void DrawWipers(const Run_t &r)
{
	for (auto &&d : s_drops)
	{
		const float age = r.t - d.born, y = d.y + age * d.size * 1.6f;
		RoundRect(d.x, y, d.size, d.size * 1.25f, d.size * 0.5f, Color(190, 210, 235), 0.34f);
		RoundRect(d.x + d.size * 0.2f, y + d.size * 0.2f, d.size * 0.3f, d.size * 0.3f, d.size * 0.15f, White, 0.6f);
	}
	// The blade is a row of small boxes: there is nothing to draw a slanted line with.
	const float a = WiperAngle(r), px = Width() * 0.5f, py = Height + 30.0f;
	for (int i = 6; i < 84; i++)
	{
		const float d = i * 8.0f;
		Rect(px + sinf(a) * d - 4.0f, py - cosf(a) * d - 4.0f, 9.0f, 9.0f, Color(12, 12, 14), 0.95f);
	}
}

// Flies on the screen

struct Fly_t
{
	float x, y, turn, stop, size;
	bool is_gone;
};
static std::vector<Fly_t> s_flies;

static void DrawFlies(const Run_t &r)
{
	for (auto &&f : s_flies)
	{
		const float s = f.size, x = f.x, y = f.y, c = cosf(f.turn), n = sinf(f.turn);
		const float walk = f.is_gone || r.t < f.stop ? 0.0f : sinf(r.t * 50.0f) * 2.0f;
		for (int i = -1; i <= 1; i++)
		{
			for (float side : { -1.0f, 1.0f })
				Rect(x + c * i * s * 0.35f - n * side * s * 0.6f - 1.5f + walk * i, y + n * i * s * 0.35f + c * side * s * 0.6f - 1.5f, s * 0.22f, s * 0.12f, Color(10, 10, 10), 0.9f);
		}
		RoundRect(x - s * 0.34f - c * s * 0.25f, y - s * 0.34f - n * s * 0.25f, s * 0.68f, s * 0.68f, s * 0.34f, Color(18, 18, 20), 1.0f);
		RoundRect(x - s * 0.22f + c * s * 0.36f, y - s * 0.22f + n * s * 0.36f, s * 0.44f, s * 0.44f, s * 0.22f, Color(90, 16, 12), 1.0f);
		for (float side : { -1.0f, 1.0f })
			RoundRect(x - c * s * 0.5f - n * side * s * 0.34f - s * 0.28f, y - n * s * 0.5f + c * side * s * 0.34f - s * 0.28f, s * 0.56f, s * 0.56f, s * 0.28f, Color(200, 210, 220), 0.4f);
	}
}

// Censored

static void DrawCensored(const Run_t &r)
{
	int n = 0;
	for (auto ent : KnownMonsters(1200.0f))
	{
		float top_x, top_y, x, y;
		if (n >= 6 || !IsSeen(ent) || !ToPage(Head(ent), top_x, top_y) || !ToPage(Vector(ent->v.origin.x, ent->v.origin.y, ent->v.absmin.z), x, y))
			continue;
		n++;
		const float h = max(y - top_y, 20.0f), w = h * 0.62f;
		if (r.v == 0)
		{
			Rect(top_x - w * 0.5f, top_y + h * 0.08f, w, h * 0.15f, Color(0, 0, 0), 1.0f);
			Rect(top_x - w * 0.5f, top_y + h * 0.45f, w, h * 0.17f, Color(0, 0, 0), 1.0f);
			const int size = std::clamp(static_cast<int>(h * 0.09f), 10, 30);
			Text(top_x - TextWidth("CENSORED", size) * 0.5f, top_y + h * 0.48f, "CENSORED", size, White);
			continue;
		}
		const float cell = w / 6.0f;
		for (int row = 0; row < 9; row++)
		{
			for (int column = 0; column < 6; column++)
			{
				const int tone = 50 + Hash(row * 6 + column, static_cast<int>(r.t * 5.0f)) / 16 % 110;
				Rect(top_x - w * 0.5f + column * cell, top_y + row * h / 9.0f, cell + 1.0f, h / 9.0f + 1.0f, Color(tone, tone * 4 / 5, tone * 7 / 10), 1.0f);
			}
		}
	}
}

// Tape measure

static void DrawTape(const Run_t &r)
{
	float x, y;
	char text[48];
	if (r.f[0] > 0.0f && ToPage(r.p[0], x, y))
	{
		if (r.v)
			snprintf(text, sizeof(text), "%.0f bananas", r.f[0] / 39.0f / 0.18f);
		else
			snprintf(text, sizeof(text), "%.2f m", r.f[0] / 39.0f);
		const float w = TextWidth(text, 22) + 20.0f;
		Rect(x + 16.0f, y - 18.0f, w, 34.0f, Color(255, 205, 30), 0.96f);
		Text(x + 26.0f, y - 12.0f, text, 22, Color(20, 20, 20));
	}
}

// Double or nothing

static void DrawToss(const Run_t &r)
{
	const float turn = r.t < 3.0f ? cosf(r.t * 16.0f) : 1.0f;
	const float h = max(fabsf(turn) * 130.0f, 8.0f), x = Width() * 0.5f - 65.0f, y = 215.0f - h * 0.5f - (r.t < 3.0f ? sinf(r.t / 3.0f * 3.14159f) * 110.0f : 0.0f);
	RoundRect(x, y, 130.0f, h, min(65.0f, h * 0.5f), Color(215, 160, 40), 1.0f);
	RoundRect(x + 8.0f, y + h * 0.06f, 114.0f, h * 0.88f, min(57.0f, h * 0.44f), Color(250, 205, 80), 1.0f);
	if (h > 90.0f)
	{
		const bool is_heads = r.t < 3.0f ? turn > 0.0f : r.i[0] != 0;
		Text(x + 65.0f - TextWidth(is_heads ? ":)" : ":(", 48) / 2.0f, y + h * 0.5f - 30.0f, is_heads ? ":)" : ":(", 48, Color(120, 80, 10));
	}
}

// Hydration

static void DrawWater(const Run_t &r)
{
	Meter("WATER", r.f[0], Color(70, 160, 255), r.f[0] < 0.3f ? "Thirsty! Find a bottle" : "Stay hydrated");
}

// Overheating, tightrope, tug of war, sprint

static void DrawHeat(const Run_t &r)
{
	Meter(r.i[0] ? "TOO HOT!" : "GUN HEAT", r.f[0], r.f[0] > 0.7f ? Red : Warm, r.i[0] ? "Let it cool down" : nullptr);
}

static void DrawBalance(const Run_t &r)
{
	const float w = 320.0f, x = (Width() - w) / 2.0f, y = 430.0f;
	Rect(x, y, w, 10.0f, Color(20, 20, 20), 0.85f);
	Rect(x, y, 30.0f, 10.0f, Red, 0.9f);
	Rect(x + w - 30.0f, y, 30.0f, 10.0f, Red, 0.9f);
	Rect(x + w * 0.5f + r.f[0] * (w * 0.5f - 6.0f) - 6.0f, y - 7.0f, 12.0f, 24.0f, White, 1.0f);
	Centered("Keep your balance with A and D", y + 24.0f, 15, Dim);
}

static void DrawTug(const Run_t &r)
{
	const float w = 420.0f, x = (Width() - w) / 2.0f, y = 430.0f;
	Rect(x, y, w, 8.0f, Color(150, 110, 60), 1.0f);
	Rect(x + w * 0.5f - 1.0f, y - 10.0f, 2.0f, 28.0f, White, 0.6f);
	Rect(x + w * 0.5f + r.f[0] * w * 0.5f - 7.0f, y - 9.0f, 14.0f, 26.0f, Color(210, 30, 30), 1.0f);
	Text(x, y + 20.0f, "YOU", 15, White);
	Text(x + w - TextWidth("IT", 15), y + 20.0f, "IT", 15, White);
	Centered("Tap E to pull", y + 20.0f, 15, Dim);
}

static void DrawSprint(const Run_t &r)
{
	if (r.t < 4.5f)
	{
		const char *text = r.t < 1.5f ? "ON YOUR MARKS" : r.t < 4.0f ? "SET..." : "GO!";
		Centered(text, 220.0f, 54, r.t < 4.0f ? White : Color(110, 235, 120), true);
		return;
	}
	char text[32];
	snprintf(text, sizeof(text), "%.1f of 60 metres", min(r.f[0], 60.0f));
	Meter("SPRINT", r.f[0] / 60.0f, Color(110, 235, 120), text);
}

// Chess

static void DrawChess(const Run_t &r)
{
	static const char *const c_rules[] = { "You are a ROOK: straight lines only", "You are a KING: one step at a time", "You are a BISHOP: diagonals only" };
	Centered(c_rules[r.v], 112.0f, 20, Color(235, 225, 200));
}

// Paintball

struct Splat_t
{
	Vector at, normal;
	float size;
	Color color;
};
static std::vector<Splat_t> s_splats;

static void AddRides()
{
	auto add = [](Event_t event) { Events().push_back(std::move(event)); };

	add({ "rollercoaster", "Roller Coaster", CAT_CAMERA, 27.0f, USES_VIEW | USES_SPEED, { "For beginners", "You must be this tall to ride" },
		[](Run_t &r)
		{
			// Up slowly, over the top, down, and a few turns. Nine seconds for each round.
			if (r.first)
				Caption("Please keep your arms inside the ride", 3.0f);
			const float lt = fmodf(r.t, 9.0f), in = Clamp01(min(r.t, r.Left()) * 1.5f), wild = r.v ? 1.5f : 0.9f;
			if (lt < 4.0f)
			{
				gFrame.pitch = -16.0f * in * Clamp01(lt);
				gFrame.height = fabsf(sinf(lt * 12.0f)) * 0.9f;
				gFrame.forward_scale = gFrame.side_scale = 0.5f;
				if (r.Every(0.26f))
					Sound("statue_puzzle/statue_switch.wav", 0.35f, 140);
				r.i[0] = 0;
				return;
			}
			const float down = lt - 4.0f;
			if (!r.i[0]++)
				Sound("ambience/screaminbase.wav", 0.35f, 130);
			gFrame.pitch = (down < 1.6f ? 24.0f * sinf(down / 1.6f * 3.14159f) : sinf(down * 3.0f) * 7.0f) * in * wild;
			gFrame.roll = sinf(down * 2.5f) * 20.0f * in * wild * Clamp01(5.0f - down);
			gFrame.fov = 90.0f + 14.0f * Clamp01(down) * Clamp01(5.0f - down) * wild;
			if (OnGround() && down < 4.0f)
				Push(FlatForward() * (1500.0f * wild * r.dt));
			Loop("ambience/vind2.wav", 0.5f, 130);
		} });

	add({ "submarine", "Submarine", CAT_CAMERA, 28.0f, USES_SCREEN | USES_SOUND, { "Up periscope", "Too deep" },
		[](Run_t &r)
		{
			Spot(0.5f, 0.5f, 0.34f, 0.97f);
			Tint(0.75f, 1.0f, 0.95f);
			gFrame.mix.muffle = 0.55f;
			gFrame.roll = sinf(r.t * 0.6f) * 2.0f;
			gFrame.height = sinf(r.t * 0.8f) * 2.0f;
			if (r.Every(4.0f))
				Sound("phone/tone_three.wav", 0.45f, 140);
			if (r.v)
			{
				if (r.t > 8.0f && !r.i[0]++)
					Caption("The captain says that this noise is normal", 3.0f);
				if (r.t > 6.0f && RandomInt(0, 400) < static_cast<int>(r.dt * 400.0f))
				{
					Sound("ambience/metallicrustle.wav", 0.6f, 60);
					Shake(4.0f, 0.6f);
				}
				Loop("ambience/waterstream.wav", Clamp01(r.t / 28.0f) * 0.5f);
			}
			Draw2D(DrawSubmarine, r);
		} });

	add({ "bobblehead", "Bobblehead", CAT_CAMERA, 28.0f, USES_VIEW, { "A loose neck", "On the dashboard of a truck" },
		[](Run_t &r)
		{
			// f[0] and f[1] are how far it leans, f[2] and f[3] how fast. A spring pulls it back.
			const Vector view = Me()->v.v_angle;
			if (r.first)
				r.p[0] = view;
			const float dt = min(r.dt, 0.03f);
			const float turned = remainderf(view.y - r.p[0].y, 360.0f), nodded = view.x - r.p[0].x;
			r.p[0] = view;
			r.f[2] += std::clamp(turned, -20.0f, 20.0f) * 2.6f;
			r.f[3] += std::clamp(nodded, -20.0f, 20.0f) * 1.4f;
			if (OnGround() && Speed() > 60.0f)
				r.f[3] += sinf(r.t * 11.0f) * 90.0f * dt;
			if (r.v)
			{
				r.f[2] += Random(-170.0f, 170.0f) * dt;
				r.f[3] += Random(-130.0f, 130.0f) * dt;
			}
			for (int i = 0; i < 2; i++)
			{
				r.f[2 + i] -= (r.f[i] * 75.0f + r.f[2 + i] * 2.2f) * dt;
				r.f[i] = std::clamp(r.f[i] + r.f[2 + i] * dt, -28.0f, 28.0f);
			}
			const float in = Clamp01(r.Left());
			gFrame.roll = r.f[0] * in;
			gFrame.pitch = r.f[1] * 0.6f * in;
			gFrame.shift = Right() * (r.f[0] * 0.3f * in);
			if (r.v)
				Loop("ambience/truckride_loop.wav", 0.35f);
		} });

	add({ "puppet", "Puppet Show", CAT_MOVE, 28.0f, USES_SPEED, { "Careful hands", "Clumsy hands" },
		[](Run_t &r)
		{
			// Strings on him and on them. Now and then somebody pulls.
			if (r.last)
				return;
			const Vector eyes = Eyes(), sky = Up * 260.0f;
			const float tug = Clamp01(1.0f - (r.t - r.f[0]) * 1.5f) * (r.i[0] ? 1.0f : 0.0f);
			for (float side : { -1.0f, 1.0f })
			{
				const Vector hand = eyes + FlatForward() * 20.0f + Right() * (side * 13.0f) - Up * (12.0f - tug * 9.0f);
				Strand(hand, hand + sky + Right() * (side * 20.0f), 0.5f, Color(230, 230, 225), 0.8f);
				Ball(hand, 1.1f, Color(230, 230, 225), 0.9f);
			}
			int n = 0;
			for (auto ent : KnownMonsters(1100.0f))
			{
				if (n++ >= 6)
					break;
				Strand(Head(ent) - Up * 6.0f, Head(ent) + sky, 0.6f, Color(230, 230, 225), 0.7f);
			}
			if (r.Every(r.v ? 2.2f : 4.2f) && r.t > 1.5f)
			{
				r.i[0]++;
				r.f[0] = r.t;
				const Vector dir = Right() * Random(-1.0f, 1.0f) + FlatForward() * Random(-0.6f, 1.0f);
				Push(dir * (r.v ? 330.0f : 190.0f) + Up * (r.v ? 260.0f : 200.0f));
				Punch(-5.0f, Random(-6.0f, 6.0f), Random(-8.0f, 8.0f));
				Sound("debris/wood3.wav", 0.4f, 170);
				if (r.v)
				{
					for (auto ent : KnownMonsters(900.0f))
					{
						if (!IsBoss(ent))
							Toss(ent, RandomDir() * 90.0f + Up * 250.0f);
					}
				}
			}
		} });

	add({ "tightrope", "Tightrope", CAT_MOVE, 26.0f, USES_VIEW | USES_SPEED, { "Low above the ground", "Very windy" },
		[](Run_t &r)
		{
			// f[0] is the balance from -1 to 1, f[1] how fast it changes
			const float dt = min(r.dt, 0.05f);
			const float lean = (IsHeld(IN_MOVERIGHT) ? 1.0f : 0.0f) - (IsHeld(IN_MOVELEFT) ? 1.0f : 0.0f);
			r.f[1] += (r.f[0] * 1.6f + NoiseAt(r.t, r.seed % 50) * (r.v ? 1.5f : 0.8f) + lean * 2.6f) * dt;
			r.f[1] *= 1.0f - 0.9f * dt;
			r.f[0] += r.f[1] * dt;
			if (r.t < 1.0f)
				r.f[0] = r.f[1] = 0.0f;
			gFrame.roll = r.f[0] * 32.0f;
			gFrame.side_scale = 0.0f;
			gFrame.forward_scale = 0.6f;
			const Vector feet = Feet(), dir = FlatForward();
			Strand(feet - dir * 60.0f + Up * 1.0f, feet + dir * 420.0f + Up * 1.0f, 2.2f, Color(150, 120, 80));
			if (fabsf(r.f[0]) >= 1.0f && !r.last)
			{
				Hurt(4.0f);
				Shake(7.0f, 0.5f);
				Punch(14.0f, 0.0f, r.f[0] * 30.0f);
				Sound("player/pl_fallpain.wav", 0.8f);
				Caption("The net was on holiday", 2.0f);
				r.f[0] = r.f[1] = 0.0f;
				r.i[0]++;
			}
			if (r.Left() < 0.3f && !r.i[1]++ && !r.i[0])
			{
				Heal(15.0f);
				Caption("The crowd cheers. +15 health", 2.5f);
			}
			Loop("ambience/vind3.wav", r.v ? 0.6f : 0.3f);
			Draw2D(DrawBalance, r);
		} });

	add({ "tugofwar", "Tug of War", CAT_MOVE, 20.0f, USES_SPEED, { "Against one", "Against a team" },
		[](Run_t &r)
		{
			// f[0] is where the ribbon is: -1 is won, 1 is lost. i[0] says that it is over.
			const int team = r.v ? 3 : 1;
			if (r.first)
			{
				r.p[0] = FloorAt(0.0f, 230.0f);
				r.i[1] = Buttons();
			}
			const int pressed = Pressed(r.i[1]);
			if (r.i[0] || r.last)
				return;
			if (r.t > 1.5f)
			{
				r.f[0] += r.dt * (r.v ? 0.24f : 0.16f);
				if (pressed & IN_USE)
				{
					r.f[0] -= 0.055f;
					Punch(-1.0f, 0.0f, Random(-1.0f, 1.0f));
				}
				r.f[0] = std::clamp(r.f[0], -1.0f, 1.0f);
				Vector to = r.p[0] - Feet();
				to.z = 0.0f;
				if (to.Length() > 60.0f && OnGround())
					Push(to.Normalize() * ((0.35f + r.f[0]) * 700.0f * r.dt));
			}
			static const char *const c_team[] = { "models/slower.mdl", "models/stranger.mdl", "models/faceless.mdl" };
			const Vector away = (r.p[0] - Feet()).Normalize();
			const float yaw = YawTo(r.p[0], Eyes());
			for (int i = 0; i < team; i++)
			{
				const Vector at = r.p[0] + Vector(away.x, away.y, 0.0f) * (i * 34.0f + r.f[0] * 20.0f);
				Phantom(i, c_team[i], Vector(at.x, at.y, r.p[0].z), Vector(-12.0f, yaw, 0.0f));
			}
			const Vector hand = Eyes() + Forward() * 16.0f - Up * 13.0f, other = r.p[0] + Up * 42.0f;
			Strand(hand, other, 2.0f, Color(165, 125, 75));
			Ball(hand + (other - hand) * (0.5f + r.f[0] * 0.35f), 4.0f, Color(210, 30, 30), 1.0f);
			if (fabsf(r.f[0]) >= 1.0f || r.Left() < 0.3f)
			{
				const bool has_won = r.f[0] < 0.0f;
				r.i[0] = 1;
				r.duration = r.t + 2.5f;
				has_won ? Heal(20.0f) : Hurt(5.0f);
				Punch(has_won ? -8.0f : 18.0f, 0.0f, 0.0f);
				Sound(has_won ? "common/survival_timeplus.wav" : "player/pl_fallpain.wav", 0.8f);
				Caption(has_won ? "You have won a rope. +20 health" : "You have lost the rope, and some skin", 3.0f);
			}
			Draw2D(DrawTug, r);
		} });

	add({ "sprint", "60 Metre Sprint", CAT_MOVE, 22.0f, USES_SPEED, { "Fair play", "Something starts behind you" },
		[](Run_t &r)
		{
			// f[0] metres, f[1] when it began, i[0] a false start, i[1] over
			if (r.t < 4.0f)
			{
				if (r.t > 1.6f && Wish().Length() > 0.5f && !r.i[0]++)
				{
					Hurt(2.0f);
					Caption("False start! -2 health", 2.0f);
					Sound("common/wpn_denyselect.wav", 0.8f);
				}
				gFrame.forward_scale = gFrame.side_scale = 0.0f;
				gFrame.height = -14.0f * Clamp01(r.t);
				return Draw2D(DrawSprint, r);
			}
			if (!r.i[2]++)
			{
				Sound("weapons/glock/glock_fire.wav", 0.7f);
				r.p[0] = Feet() - FlatForward() * 260.0f;
			}
			if (!r.i[1])
			{
				RunAt(r, 480.0f);
				HoldVar("smn_infinite_stamina", 1.0f);
				r.f[0] += min(Speed(), 600.0f) * r.dt / 39.0f;
				if (r.f[0] >= 60.0f)
				{
					r.i[1] = 1;
					char text[80];
					snprintf(text, sizeof(text), "%.2f seconds. A new record for this corridor! +20 health", r.t - 4.0f);
					Heal(20.0f);
					Caption(text, 3.5f);
					Sound("common/survival_timeplus.wav", 0.9f);
					r.duration = r.t + 3.0f;
				}
				if (r.v && !r.last)
				{
					Vector to = Feet() - r.p[0];
					const float dist = to.Length();
					if (dist > 4.0f)
						r.p[0] = r.p[0] + to.Normalize() * min(300.0f * r.dt, dist);
					Phantom(0, "models/faster.mdl", r.p[0], Vector(0.0f, YawTo(r.p[0], Feet()), 0.0f), "run");
					if (dist < 34.0f && r.t > r.f[1])
					{
						r.f[1] = r.t + 1.5f;
						Hurt(4.0f);
						Punch(6.0f, 0.0f, 10.0f);
						Sound("weapons/melee_hit.wav", 0.8f);
					}
				}
			}
			Draw2D(DrawSprint, r);
		} });

	add({ "chess", "Chess Rules", CAT_MOVE, 26.0f, USES_SPEED | USES_KEYS, { "Rook", "King", "Bishop" },
		[](Run_t &r)
		{
			// f[0] is when the king may step again, f[1] how long this step takes
			Draw2D(DrawChess, r);
			const bool ahead = IsHeld(IN_FORWARD) || IsHeld(IN_BACK), aside = IsHeld(IN_MOVELEFT) || IsHeld(IN_MOVERIGHT);
			if (r.v == 0 && ahead && aside)
				gFrame.side_scale = 0.0f;
			else if (r.v == 2 && !(ahead && aside))
				gFrame.forward_scale = gFrame.side_scale = 0.0f;
			else if (r.v == 1 && (ahead || aside))
			{
				if (r.t > r.f[0])
				{
					r.f[1] = r.t + 0.38f;
					r.f[0] = r.t + 1.1f;
					Sound("statue_puzzle/statue_switch.wav", 0.6f, 90);
				}
				if (r.t > r.f[1])
				{
					gFrame.forward_scale = gFrame.side_scale = 0.0f;
					if (OnGround())
						Me()->v.velocity.x = Me()->v.velocity.y = 0.0f;
				}
			}
			// A board under his feet, in the directions of the world
			const Vector feet = Feet();
			if (!OnGround())
				return;
			for (int i = 0; i < 25; i++)
			{
				const float x = floorf(feet.x / 48.0f) + i % 5 - 2, y = floorf(feet.y / 48.0f) + i / 5 - 2;
				if ((static_cast<int>(x) + static_cast<int>(y)) & 1)
					continue;
				Disc(Vector(x * 48.0f + 24.0f, y * 48.0f + 24.0f, feet.z + 1.0f), Up, 23.0f, Color(240, 225, 190), Color(200, 180, 140), 0.35f);
			}
		} });
}

static void AddSky()
{
	auto add = [](Event_t event) { Events().push_back(std::move(event)); };

	add({ "aquarium", "Aquarium", CAT_WORLD, 32.0f, USES_GRAVITY | USES_TINT, { "Goldfish", "Deep sea" },
		[](Run_t &r)
		{
			HoldVar("sv_gravity", 300.0f);
			Tint(0.72f, 0.95f, 1.15f);
			if (r.last)
				return;
			const Vector middle = r.first ? (r.p[0] = Eyes()) : (r.p[0] = r.p[0] + (Eyes() - r.p[0]) * min(r.dt * 0.8f, 1.0f));
			for (int i = 0; i < 9; i++)
			{
				const float speed = 0.35f + i % 4 * 0.12f, a = r.t * speed * (i % 2 ? 1.0f : -1.0f) + i * 2.1f, far_out = 75.0f + i * 13.0f;
				const Vector at = middle + Vector(cosf(a) * far_out, sinf(a) * far_out, sinf(r.t * 0.7f + i) * 20.0f - 6.0f);
				const Vector dir = Vector(-sinf(a), cosf(a), 0.0f) * (i % 2 ? 1.0f : -1.0f);
				const bool is_big = r.v && i < 2;
				DrawFish(at, dir, is_big ? 15.0f : 4.0f + i % 3, r.v ? Hue(0.55f + i * 0.04f, 0.8f) : Color(255, 130 + i * 8, 20), sinf(r.t * 11.0f + i));
				if (r.v && i < 3)
					Light(i, at, 90.0f, Hue(0.5f + i * 0.1f));
			}
			if (r.Every(0.12f))
				Spark(Feet() + Vector(Random(-120.0f, 120.0f), Random(-120.0f, 120.0f), 4.0f), Vector(0.0f, 0.0f, 65.0f), Color(200, 235, 255), 1.6f);
			if (RandomInt(0, 999) < static_cast<int>(r.dt * 200.0f))
				Sound(Any({ "player/pl_slosh1.wav", "player/pl_slosh4.wav" }), 0.3f, 70);
			gFrame.mix.muffle = 0.4f;
		} });

	add({ "planets", "Centre of the Universe", CAT_WORLD, 35.0f, 0, { "You are the sun", "Too many moons" },
		[](Run_t &r)
		{
			if (r.last)
				return;
			static const Color c_colors[] = { Color(170, 160, 150), Color(235, 190, 120), Color(70, 130, 230), Color(210, 90, 50), Color(225, 180, 140), Color(220, 200, 140), Color(150, 220, 230), Color(70, 90, 220) };
			static const float c_sizes[] = { 2.2f, 3.6f, 4.0f, 2.8f, 9.0f, 7.5f, 5.5f, 5.2f };
			const Vector middle = Eyes() - Up * 8.0f;
			const float in = Clamp01(min(r.t, r.Left()));
			for (int i = 0; i < 8; i++)
			{
				const float a = r.t * (1.5f / (1.0f + i * 0.35f)) + i * 1.9f, far_out = (38.0f + i * 15.0f) * in;
				const Vector at = middle + Vector(cosf(a) * far_out, sinf(a) * far_out, sinf(a + i) * far_out * 0.16f);
				Ring(middle, Up, far_out, 0.5f, Color(150, 160, 200), 0.12f);
				Ball(at, c_sizes[i], c_colors[i], 1.0f);
				if (i == 5)
					Ring(at, Vector(0.3f, 0.1f, 1.0f).Normalize(), 14.0f, 2.6f, Color(225, 210, 160), 0.8f);
				const int moons = r.v ? 3 : i == 2;
				for (int k = 0; k < moons; k++)
				{
					const float b = r.t * (4.0f + k) + k * 2.1f + i;
					Ball(at + Vector(cosf(b), sinf(b), 0.4f * sinf(b * 1.3f)) * (c_sizes[i] + 4.0f + k * 2.0f), 1.0f, Color(215, 215, 210), 1.0f);
				}
			}
			Light(0, middle, 260.0f * in, Color(255, 215, 130));
			if (r.first)
				Caption("It really does all turn around you", 3.0f);
		} });

	add({ "tentacles", "Something Below", CAT_WORLD, 30.0f, USES_SPEED | IS_NASTY, { "Curious", "Hungry" },
		[](Run_t &r)
		{
			// They grow out of the floor and hold on to whoever stands between them.
			constexpr int Arms = 7;
			static Vector s_arms[Arms];
			static float s_grown[Arms];
			if (r.last)
				return;
			for (int i = 0; i < Arms; i++)
			{
				if (r.first || (FlatDistance(s_arms[i], Feet()) > 330.0f && s_grown[i] <= 0.0f))
				{
					s_arms[i] = FloorAt(Random(0.0f, 360.0f), Random(70.0f, 230.0f));
					s_grown[i] = r.first ? -0.3f * i : 0.0f;
				}
				const bool is_far = FlatDistance(s_arms[i], Feet()) > 330.0f || r.Left() < 1.2f;
				s_grown[i] = std::clamp(s_grown[i] + r.dt * (is_far ? -1.4f : 0.9f), -3.0f, 1.0f);
				if (s_grown[i] <= 0.0f)
					continue;
				Vector to = Eyes() - s_arms[i];
				const float dist = FlatDistance(Feet(), s_arms[i]), want = Clamp01(1.0f - dist / 170.0f) * 0.9f;
				to.z = 0.0f;
				to = to.Length() > 1.0f ? to.Normalize() : Forward();
				Vector at = s_arms[i];
				for (int k = 0; k < 8; k++)
				{
					const float bend = k / 8.0f, sway = sinf(r.t * 2.3f + i * 1.7f + k * 0.7f) * 3.6f * bend;
					const Vector next = at + (Up * (12.0f * (1.0f - want * bend)) + to * (14.0f * want * bend) + CrossProduct(to, Up) * sway) * s_grown[i];
					Strand(at, next, 6.4f - k * 0.7f, Color(38 + k * 4, 12, 28));
					at = next;
				}
				Ball(at, 2.2f, Color(190, 70, 110), 1.0f);
				if (dist < 60.0f && s_grown[i] > 0.7f && OnGround())
				{
					gFrame.forward_scale = gFrame.side_scale = r.v ? 0.3f : 0.55f;
					if (r.v && r.t > r.f[0])
					{
						r.f[0] = r.t + 1.2f;
						Hurt(2.0f);
						Punch(3.0f, Random(-4.0f, 4.0f), 0.0f);
						Sound("player/pl_slosh3.wav", 0.8f, 70);
					}
				}
			}
			if (r.Every(3.0f))
				Sound("player/pl_slosh1.wav", 0.5f, 60);
		} });

	add({ "raincloud", "A Cloud of Your Own", CAT_WORLD, 35.0f, 0, { "It only rains on you", "It is angry with somebody" },
		[](Run_t &r)
		{
			if (r.last)
				return;
			if (r.first)
				r.p[0] = Eyes() + Up * 60.0f;
			const Vector roof = Trace(Eyes(), Eyes() + Up * 90.0f) - Up * 14.0f;
			r.p[0] = r.p[0] + (Vector(Eyes().x, Eyes().y, roof.z) + FlatForward() * 26.0f - r.p[0]) * min(r.dt * 2.2f, 1.0f);
			static const float c_puffs[][4] = { { 0, 0, 0, 17 }, { 15, 5, -2, 13 }, { -15, -4, -3, 13 }, { 5, 15, -2, 12 }, { -6, -15, -1, 12 }, { 8, -10, 5, 11 }, { -9, 9, 5, 11 } };
			for (auto &&p : c_puffs)
				Ball(r.p[0] + Vector(p[0], p[1], p[2] + sinf(r.t * 1.5f + p[0]) * 1.2f), p[3], r.v ? Color(70, 72, 84) : Color(135, 140, 150), 0.9f);
			if (r.Every(0.03f))
			{
				for (int i = 0; i < 2; i++)
					Spark(r.p[0] + Vector(Random(-20.0f, 20.0f), Random(-20.0f, 20.0f), -12.0f), Vector(0.0f, 0.0f, -210.0f), Color(150, 180, 220), 0.45f);
			}
			Loop("ambience/sewerdrips.wav", 0.5f, 120);
			if (!r.v)
			{
				if (r.t > 12.0f && !r.i[0]++)
					Caption("It follows you because it likes you", 3.0f, 18);
				return;
			}
			if (r.t > r.f[0])
			{
				if (!r.f[0])
				{
					r.f[0] = 2.0f;
					return;
				}
				r.f[0] = r.t + 2.6f;
				for (auto ent : KnownMonsters(480.0f))
				{
					if (!CanReach(ent))
						continue;
					const Vector at = Middle(ent);
					Beam(r.p[0], at, Color(170, 200, 255), 7.0f, 45.0f, 0.3f, "sprites/lgtning.spr");
					Light(1, at, 260.0f, Color(170, 200, 255), 0.3f);
					SoundAt("ambience/thunder2.wav", at, 0.7f);
					HurtMonster(ent, 28.0f);
					return;
				}
			}
		} });

	add({ "planetarium", "Planetarium", CAT_LIGHT, 32.0f, USES_LIGHT, { "The real sky", "New constellations" },
		[](Run_t &r)
		{
			HoldLight("b");
			if (r.last)
				return;
			const float in = Clamp01(min(r.t * 0.6f, r.Left())), turn = r.t * 0.02f;
			// So close that no ceiling is in front of them, and small enough to look far away
			constexpr float Scale = 0.24f;
			auto star = [&](int i)
			{
				const float a = (Hash(i, r.seed) >> 8) % 6283 / 1000.0f + turn, up = 0.25f + (Hash(i, r.seed + 1) >> 8) % 700 / 1000.0f;
				const float flat = sqrtf(max(1.0f - up * up, 0.0f));
				return Eyes() + Vector(cosf(a) * flat, sinf(a) * flat, up) * (130.0f * Scale);
			};
			for (int i = 0; i < 70; i++)
				Ball(star(i), (0.35f + i % 4 * 0.18f) * 0.36f, i % 7 ? Color(225, 232, 255) : Color(255, 215, 170), in * (0.65f + 0.35f * sinf(r.t * 3.0f + i)), true);

			// Shapes that are made for this sky: stars around a place, joined by lines
			static const float c_chair[][2] = { { -8, 14 }, { -8, 0 }, { 8, 0 }, { 8, -14 }, { 8, 0 }, { -8, 0 }, { -8, -14 } };
			static const float c_cat[][2] = { { -10, 0 }, { -9, 13 }, { -4, 7 }, { 4, 7 }, { 9, 13 }, { 10, 0 }, { 0, -9 }, { -10, 0 } };
			static const float c_dipper[][2] = { { -18, 9 }, { -11, 8 }, { -5, 4 }, { 1, 2 }, { 3, -6 }, { 13, -6 }, { 15, 3 }, { 1, 2 } };
			struct { const float (*points)[2]; int count; float turn; } shapes[] = { { c_dipper, 8, 0.0f }, { c_chair, 7, 2.1f }, { c_cat, 8, 4.2f } };
			for (int i = r.v ? 1 : 0; i < (r.v ? 3 : 1); i++)
			{
				const float a = r.f[0] + shapes[i].turn;
				const Vector out(cosf(a) * 0.78f, sinf(a) * 0.78f, 0.62f), side(-sinf(a), cosf(a), 0.0f), top = CrossProduct(out, side) * -1.0f;
				const Vector middle = Eyes() + out * (125.0f * Scale);
				Vector before;
				for (int k = 0; k < shapes[i].count; k++)
				{
					const Vector at = middle + side * (shapes[i].points[k][0] * -1.5f * Scale) + top * (shapes[i].points[k][1] * -1.5f * Scale);
					Ball(at, 1.2f * Scale, Color(235, 240, 255), in, true);
					if (k)
						Strand(before, at, 0.35f * Scale, Color(120, 150, 230), in * 0.8f);
					before = at;
				}
			}
			if (r.first)
			{
				r.f[0] = Yaw() / 57.29578f - (r.v ? 2.1f : 0.0f);
				Caption(r.v ? "Look up: the Chair, and the Cat" : "Look up", 3.5f);
			}
			Light(0, Eyes() + Up * 30.0f, 200.0f, Color(50, 64, 130));
		} });

	add({ "lavalamp", "Lava Lamp", CAT_LIGHT, 32.0f, USES_TINT, { "Red wax", "Every color" },
		[](Run_t &r)
		{
			if (r.last)
				return;
			const Vector feet = Feet();
			const float in = Clamp01(min(r.t, r.Left()));
			for (int i = 0; i < 12; i++)
			{
				const float a = i * 2.4f, pace = 0.11f + i % 5 * 0.024f, k = fmodf(r.t * pace + i * 0.37f, 1.0f);
				const float up = 0.5f - 0.5f * cosf(k * 6.28318f), far_out = 85.0f + i % 4 * 26.0f;
				const Vector at = Vector(r.p[0].x, r.p[0].y, feet.z) + Vector(cosf(a) * far_out + sinf(r.t * 0.6f + i) * 9.0f, sinf(a) * far_out, 10.0f + up * 95.0f);
				const Color color = r.v ? Hue(i / 12.0f + r.t * 0.03f) : Color(255, 70 + i * 6, 30);
				const float size = (9.0f + i % 3 * 4.0f) * (1.0f + 0.14f * sinf(r.t * 1.8f + i)) * in;
				Ball(at, size, color, 0.9f);
				Ball(at - Up * (size * 0.8f * cosf(k * 6.28318f)), size * 0.7f, color, 0.9f);
				if (i % 3 == 0)
					Light(i / 3, at, 170.0f * in, color);
			}
			r.p[0] = r.first ? feet : r.p[0] + (feet - r.p[0]) * min(r.dt * 1.2f, 1.0f);
			Tint(1.08f, 0.94f, 0.98f);
			if (r.first)
				Caption("Groovy", 2.5f);
		} });

	add({ "christmas", "Christmas in the Wrong Month", CAT_LIGHT, 38.0f, IS_NICE, { "White lights", "Every color at once" },
		[](Run_t &r)
		{
			// Three trees with lights, and a present under each of them
			static Vector s_trees[3];
			const char *tree = "models/props/vaxter/litengran1.mdl", *box = "models/props/inomhusd/kartong1.mdl";
			if (r.first)
			{
				for (int i = 0; i < 3; i++)
					s_trees[i] = FloorAt(i * 120.0f, 190.0f);
				Caption("Open your presents", 3.0f);
			}
			if (r.last)
				return;
			gFrame.weather = WEATHER_SNOW;
			gFrame.weather_strength = 0.35f * Clamp01(min(r.t, r.Left()));
			for (int i = 0; i < 3; i++)
			{
				Phantom(i, tree, s_trees[i] + Lift(tree), G::ZeroVec);
				for (int k = 0; k < 14; k++)
				{
					const float a = k * 1.1f + i, up = k / 14.0f;
					const Vector at = s_trees[i] + Vector(cosf(a), sinf(a), 0.0f) * ((1.0f - up) * 30.0f + 4.0f) + Up * (18.0f + up * 78.0f);
					const float glow = 0.6f + 0.4f * sinf(r.t * 2.0f + k * 1.9f);
					Ball(at, 2.0f, r.v ? Hue(k * 0.17f + floorf(r.t * 0.8f) * 0.2f) : Color(255, 235, 180), glow, true);
				}
				Light(i, s_trees[i] + Up * 50.0f, 190.0f, r.v ? Hue(i * 0.33f + r.t * 0.1f) : Color(255, 225, 160));
				const Vector at = s_trees[i] + (Feet() - s_trees[i]).Normalize() * 34.0f;
				if (r.i[0] & 1 << i)
					continue;
				Phantom(3 + i, box, Vector(at.x, at.y, s_trees[i].z) + Lift(box), Vector(0.0f, i * 40.0f, 0.0f));
				if (r.t > 1.0f && FlatDistance(Feet(), s_trees[i]) < 78.0f)
				{
					r.i[0] |= 1 << i;
					Heal(10.0f);
					Sparkle(at + Up * 16.0f, Hue(Random(0.0f, 1.0f)), 26, 120.0f);
					Sound("weapons/item_get.wav", 0.8f, 120);
					Caption(Any({ "Socks! +10 health", "A smaller box! +10 health", "Exactly what you never asked for! +10 health", "A candle. In the shape of you. +10 health" }), 2.5f);
				}
			}
		} });
}

static void AddStrangers()
{
	auto add = [](Event_t event) { Events().push_back(std::move(event)); };

	add({ "afterimages", "Left Behind Yourself", CAT_ENTITY, 32.0f, 0, { "They stand where you stood", "They look at you" },
		[](Run_t &r)
		{
			// Every three seconds one more of him stays behind.
			constexpr int Most = 9;
			static Vector s_left[Most];
			static float s_yaw[Most];
			if (r.Every(3.0f) && OnGround() && (r.i[0] == 0 || FlatDistance(Feet(), s_left[(r.i[0] - 1) % Most]) > 30.0f))
			{
				s_left[r.i[0] % Most] = Feet();
				s_yaw[r.i[0] % Most] = Yaw();
				r.i[0]++;
				Sound("weapons/camera/take_photo.wav", 0.25f, 70);
			}
			if (r.last)
				return;
			for (int i = 0; i < min(r.i[0], Most); i++)
			{
				const float dist = FlatDistance(Feet(), s_left[i]);
				if (dist < 26.0f)
					continue; // The camera would be in its head.
				const int alpha = static_cast<int>(Clamp01((dist - 20.0f) / 40.0f) * 200.0f * Clamp01(r.Left()));
				Phantom(i, "models/player.mdl", s_left[i], Vector(0.0f, r.v ? YawTo(s_left[i], Eyes()) : s_yaw[i], 0.0f), "idle", alpha);
			}
		} });

	add({ "bareprints", "Bare Feet", CAT_SCARE, 32.0f, 0, { "Behind you", "Around you" },
		[](Run_t &r)
		{
			// Wet prints appear, nobody makes them. p[0] is where nobody is.
			if (r.first)
			{
				s_prints.clear();
				r.p[0] = FloorAt(180.0f, 260.0f);
			}
			if (r.last)
				return;
			if (r.Every(0.48f) && r.t > 1.0f)
			{
				Vector aim = Feet();
				if (r.v)
					aim = aim + Vector(cosf(r.t * 0.9f), sinf(r.t * 0.9f), 0.0f) * 120.0f;
				Vector dir = aim - r.p[0];
				dir.z = 0.0f;
				if (dir.Length() > (r.v ? 10.0f : 62.0f))
				{
					dir = dir.Normalize();
					const Vector from = r.p[0] + Up * 30.0f, to = Trace(from, from + dir * 30.0f);
					r.p[0] = Vector(to.x, to.y, FloorBelow(to));
					const Vector side = CrossProduct(dir, Up) * (r.i[0]++ % 2 ? 6.0f : -6.0f);
					s_prints.push_back({ r.p[0] + side + Up * 0.8f, dir, r.t });
					SoundAt(Any({ "player/pl_slosh1.wav", "player/pl_slosh2.wav", "player/pl_slosh4.wav" }), r.p[0], 0.5f);
				}
				else if (!r.v && !r.i[1]++)
				{
					Sound("player/breathe1.wav", 0.9f, 80);
					Caption("It has stopped right behind you", 3.0f, 18);
				}
			}
			std::erase_if(s_prints, [&](auto &&p)
				{
					const float a = Clamp01(12.0f - (r.t - p.born)) * Clamp01(r.Left()) * 0.7f;
					const Color wet(60, 8, 8);
					Disc(p.at - p.dir * 4.0f, Up, 2.6f, wet, wet, a);
					Disc(p.at + p.dir * 2.0f, Up, 3.2f, wet, wet, a);
					for (int i = -2; i <= 2; i++)
						Disc(p.at + p.dir * (7.0f - abs(i) * 0.6f) + CrossProduct(p.dir, Up) * (i * 1.4f), Up, 0.9f, wet, wet, a);
					return a <= 0.0f;
				});
		} });

	add({ "birthday", "Happy Birthday, Somebody", CAT_ENTITY, 34.0f, IS_NICE, { "Five candles", "Nine candles" },
		[](Run_t &r)
		{
			// A cake, and candles around it that go out when he walks past. i[0] are those that are out.
			const int count = r.v ? 9 : 5;
			if (r.first)
			{
				r.p[0] = FloorAt(0.0f, 150.0f);
				Caption("Blow out the candles: walk right up to them", 3.5f);
			}
			if (r.last)
				return;
			Disc(r.p[0] + Up * 20.0f, Up, 17.0f, Color(255, 245, 235), Color(240, 160, 180), 1.0f);
			for (int i = 0; i < 10; i++)
			{
				const Vector out(cosf(i * 0.6283f), sinf(i * 0.6283f), 0.0f);
				Strand(r.p[0] + out * 14.0f, r.p[0] + out * 14.0f + Up * 19.0f, 9.0f, i % 2 ? Color(120, 66, 40) : Color(140, 80, 50));
			}
			int out_now = 0;
			for (int i = 0; i < count; i++)
			{
				const float a = i * 6.28318f / count;
				const Vector at = r.p[0] + Vector(cosf(a), sinf(a), 0.0f) * 62.0f;
				Strand(at, at + Up * 22.0f, 2.6f, Hue(i / static_cast<float>(count), 0.9f));
				if (r.i[0] & 1 << i)
				{
					out_now++;
					continue;
				}
				const Vector flame = at + Up * (26.0f + sinf(r.t * 13.0f + i) * 0.6f);
				Ball(flame, 2.6f, Color(255, 200, 80), 1.0f, true);
				Ball(flame, 6.0f, Color(255, 130, 30), 0.4f, true);
				if (i % 3 == 0)
					Light(i / 3, flame, 120.0f, Warm);
				if (r.t > 1.0f && FlatDistance(Feet(), at) < 30.0f)
				{
					r.i[0] |= 1 << i;
					Heal(2.0f);
					Sound("player/breathe1.wav", 0.5f, 190);
					Sparkle(flame, Color(140, 140, 140), 8, 25.0f, false);
				}
			}
			if (out_now == count && !r.i[1]++)
			{
				r.duration = r.t + 3.5f;
				Heal(20.0f);
				Sound("common/survival_timeplus.wav", 0.9f);
				Caption("It is not your birthday, but the cake counts. +20 health", 3.5f);
			}
		} });

	add({ "shy", "Shy Monsters", CAT_MONSTER, 30.0f, USES_AI | NEEDS_MONSTER | IS_NICE, { "Do not stare at them", "Painfully shy" },
		[](Run_t &r)
		{
			// Whoever is looked at backs away, with the face to the wall.
			if (r.first)
				Caption("They cannot stand it when you look at them", 3.0f);
			if (r.last)
				return;
			int n = 0;
			for (auto ent : KnownMonsters(r.v ? 1100.0f : 650.0f))
			{
				if (IsBoss(ent) || !IsInView(ent) || n >= 8 || !CanReach(ent))
					continue;
				Slide(ent, Away(ent) * (r.v ? 270.0f : 150.0f));
				ent->v.angles.y = YawTo(Me()->v.origin, ent->v.origin);
				const Vector cheek = Head(ent) - Up * 9.0f;
				Ball(cheek + (Eyes() - cheek).Normalize() * 12.0f, 7.0f, Color(255, 70, 110), 0.3f, true);
				n++;
			}
			if (n && r.t > r.f[0])
			{
				r.f[0] = r.t + 4.5f;
				Caption(Any({ "Eep!", "Do not look at me", "I have to go", "Is that my phone?", "Oh no, he saw me" }), 1.6f, 18);
			}
		} });

	add({ "matryoshka", "Nesting Dolls", CAT_MONSTER, 38.0f, NEEDS_MONSTER | IS_NASTY, { "Two smaller ones", "Three smaller ones" },
		[](Run_t &r)
		{
			// Only those of the map and of other events open up, never the small ones.
			if (r.last)
				return;
			static std::vector<Ref_t> s_small;
			if (r.first)
				s_small.clear();
			std::vector<Vector> opened;
			for (auto &&ref : r.refs)
			{
				auto ent = ref.Get();
				if (ent && IsDead(ent))
					opened.push_back(ent->v.origin);
			}
			for (auto &&at : opened)
			{
				if (s_small.size() >= 9)
					break;
				SoundAt("debris/wood3.wav", at);
				Sparkle(at + Up * 30.0f, Color(220, 60, 40), 30, 120.0f);
				for (int i = 0; i < (r.v ? 3 : 2); i++)
				{
					const float a = i * 2.1f;
					const Vector from = at + Up * 20.0f, spot = Trace(from, from + Vector(cosf(a), sinf(a), 0.0f) * 62.0f) - Vector(cosf(a), sinf(a), 0.0f) * 18.0f;
					const char *doll = CanSpawn("monster_baby") ? "monster_baby" : CanSpawn("monster_child") ? "monster_child" : "monster_slower";
					if (auto ent = SpawnAt(doll, Vector(spot.x, spot.y, at.z + 2.0f)))
					{
						ent->v.health = 12.0f;
						s_small.push_back(ent);
					}
				}
			}
			r.refs.clear();
			for (auto ent : KnownMonsters(2000.0f))
			{
				if (!std::any_of(s_small.begin(), s_small.end(), [&](auto &&ref) { return ref.Get() == ent; }))
					r.refs.push_back(ent);
			}
		} });

	add({ "crown", "King of the Hallway", CAT_MONSTER, 35.0f, NEEDS_MONSTER, { "A lazy king", "An angry king" },
		[](Run_t &r)
		{
			// The first of 'refs' wears the crown. i[0] says that he is dead.
			if (r.first)
			{
				for (auto ent : Monsters(1800.0f))
				{
					if (IsBoss(ent))
						continue;
					r.refs.push_back(ent);
					r.f[0] = ent->v.health;
					if (r.v)
						ent->v.health *= 1.5f;
					break;
				}
				Caption("The one with the crown gives the orders", 3.0f);
			}
			auto king = r.refs.empty() ? nullptr : r.refs[0].Get();
			if (r.i[0])
				return;
			if (!king || IsDead(king))
			{
				r.i[0] = 1;
				r.duration = min(r.duration, r.t + 3.0f);
				if (!king || r.last)
					return;
				Heal(25.0f);
				Sound("common/survival_timeplus.wav", 0.9f, 80);
				Caption("The king is dead. His people are confused. +25 health", 3.5f);
				for (auto ent : KnownMonsters(1200.0f))
				{
					if (!IsBoss(ent))
						HurtMonster(ent, 30.0f);
				}
				return;
			}
			if (r.last)
			{
				if (r.v)
					king->v.health = min(king->v.health, r.f[0]);
				return;
			}
			const Vector head = Head(king) + Up * 2.0f;
			for (int i = 0; i < 8; i++)
			{
				const float a = i * 0.7854f + r.t * 0.5f;
				const Vector out(cosf(a), sinf(a), 0.0f);
				Strand(head + out * 8.0f, head + out * 9.0f + Up * (i % 2 ? 11.0f : 6.0f), 2.4f, Color(255, 205, 60));
			}
			Ring(head, Up, 8.5f, 2.6f, Color(255, 205, 60));
			Light(0, head, 170.0f, Color(255, 200, 80));

			// The lazy one lets the others wait, the angry one sends them.
			for (auto ent : KnownMonsters(1400.0f))
			{
				if (ent == king || IsBoss(ent))
					continue;
				if (r.v == 0 && FlatDistance(ent->v.origin, Me()->v.origin) > 130.0f)
				{
					ent->v.velocity.x *= 0.3f;
					ent->v.velocity.y *= 0.3f;
				}
				else if (r.v && ent->v.nextthink > Now())
					ent->v.nextthink = max(Now() + 0.01f, ent->v.nextthink - r.dt * 0.5f);
			}
		} });
}

static void AddNoises()
{
	auto add = [](Event_t event) { Events().push_back(std::move(event)); };

	add({ "hydration", "Stay Hydrated", CAT_HEALTH, 38.0f, IS_NASTY, { "A dry day", "A heat wave" },
		[](Run_t &r)
		{
			// f[0] is how much water is left in him. Bottles stand around, one at a time.
			const char *bottle = "models/props/inomhusd/pet_bottle.mdl";
			if (r.first)
			{
				r.f[0] = 0.75f;
				r.p[0] = DistantFloor(190.0f);
			}
			if (r.last)
				return;
			r.f[0] = max(r.f[0] - r.dt * (r.v ? 0.085f : 0.05f) * (Speed() > 190.0f ? 1.6f : 1.0f), 0.0f);
			Phantom(0, bottle, r.p[0] + Lift(bottle), Vector(0.0f, r.t * 60.0f, 0.0f));
			Light(0, r.p[0] + Up * 16.0f, 110.0f, Color(90, 170, 255));
			Ring(r.p[0] + Up * 2.0f, Up, 16.0f + sinf(r.t * 4.0f) * 2.0f, 2.0f, Color(90, 170, 255), 0.7f);
			if (FlatDistance(Feet(), r.p[0]) < 42.0f && r.t > 1.0f)
			{
				r.f[0] = 1.0f;
				r.p[0] = DistantFloor(260.0f);
				Heal(5.0f);
				Sound("player/pl_slosh2.wav", 0.9f, 140);
				Caption(Any({ "Refreshing", "Water! +5 health", "It tastes of nothing. Perfect" }), 1.8f, 18);
			}
			if (r.f[0] <= 0.0f && r.Every(1.5f))
				Hurt(2.0f);
			if (r.v)
			{
				Tint(1.16f, 1.02f, 0.82f);
				if (r.f[0] < 0.3f)
					gFrame.roll = sinf(r.t * 1.3f) * 3.0f;
			}
			Draw2D(DrawWater, r);
		} });

	add({ "station", "Mind the Gap", CAT_SOUND, 28.0f, 0, { "Delayed", "Cancelled" },
		[](Run_t &r)
		{
			static const char *const c_late[] = { "The train to Central is delayed because of feelings", "Please keep your belongings, and your legs, with you", "The 21:09 will arrive at the 21:09 of another day", "Stand back. A train that does not stop here" };
			static const char *const c_gone[] = { "All trains are cancelled. They never existed", "A bus will replace the train. A horse will replace the bus", "Would Simon please stop walking around", "Stand back. This train does not appear on the board" };
			if (r.Every(6.0f) && r.i[0] < 4 && !r.last)
			{
				Sound("phone/tone_eight.wav", 0.5f, 70);
				Caption(r.v ? c_gone[r.i[0]] : c_late[r.i[0]], 4.0f, 20);
				if (++r.i[0] == 4)
				{
					Sound("ambience/train_by.wav", 0.8f);
					r.f[0] = r.t;
				}
			}
			// It goes past without being there.
			if (r.i[0] == 4 && r.t - r.f[0] < 6.0f && r.t - r.f[0] > 1.0f)
			{
				const float k = (r.t - r.f[0] - 1.0f) / 5.0f, strong = sinf(k * 3.14159f);
				gFrame.shift = RandomDir() * (strong * 0.9f);
				for (int i = 0; i < 2; i++)
					Light(i, Eyes() + Right() * 150.0f + FlatForward() * (700.0f - fmodf(k * 9.0f + i * 0.5f, 1.0f) * 1400.0f), 260.0f * strong, Color(255, 235, 180));
				if (OnGround())
					Push(FlatForward() * (-420.0f * strong * r.dt));
			}
			Draw2D(DrawBoard, r);
		} });

	add({ "typewriter", "Typewriter", CAT_SOUND, 45.0f, 0, { "A horror story", "A love story" },
		[](Run_t &r)
		{
			// The story goes on only while he walks.
			const float length = static_cast<float>(strlen(c_tales[r.v]));
			const int before = static_cast<int>(r.f[0]);
			if (r.first)
				Caption("The story goes on when you do", 3.0f);
			if (r.t > 0.5f)
				r.f[0] = min(r.f[0] + min(Speed(), 220.0f) * r.dt * 0.075f, length);
			if (static_cast<int>(r.f[0]) / 2 != before / 2)
				Sound("buttons/keyboard_type.wav", 0.16f, RandomInt(120, 150));
			if (r.f[0] >= length && !r.i[0]++)
			{
				Heal(15.0f);
				Sound("common/page_turn.wav", 0.9f);
				r.duration = min(r.duration, r.t + 5.0f);
				if (!r.v)
					Sound("ambience/asy_startle.wav", 0.5f, 80);
			}
			Draw2D(DrawTypewriter, r);
		} });

	add({ "crickets", "Awkward Silence", CAT_SOUND, 30.0f, USES_SOUND, { "Crickets", "Somebody coughs" },
		[](Run_t &r)
		{
			// Whatever he does, nobody is impressed. f[0] is when it gets loud again.
			if (r.first)
			{
				r.i[0] = Buttons();
				r.f[0] = -9.0f;
			}
			const int pressed = Pressed(r.i[0]);
			if (r.last)
				return;
			if (r.t - r.f[0] > 3.2f && (Shots() || (pressed & (IN_JUMP | IN_USE | IN_RELOAD))))
			{
				r.f[0] = r.t;
				if (r.v)
					Sound("player/breathe1.wav", 0.7f, 170);
				Caption(r.v ? Any({ "(somebody coughs)", "(a chair creaks)", "(somebody leaves)" }) : Any({ "...", "(crickets)", "(nobody claps)" }), 2.6f, 20);
			}
			if (r.t - r.f[0] < 2.8f)
			{
				Loop("ambience/cricketsnight.wav", r.v ? 0.25f : 0.9f);
				gFrame.sound_mode = SOUND_NO_MONSTERS;
				gFrame.has_tint = true;
				gFrame.saturation = 0.5f;
			}
			else
				SoundFx::StopLoops(r.event);
		} });
}

static void AddPictures()
{
	auto add = [](Event_t event) { Events().push_back(std::move(event)); };

	add({ "comic", "Comic Book", CAT_SCREEN, 32.0f, USES_TINT, { "Full color", "Old newspaper" },
		[](Run_t &r)
		{
			gFrame.has_tint = true;
			gFrame.saturation = r.v ? 0.0f : 1.9f;
			if (r.v)
				Tint(1.1f, 1.04f, 0.9f);
			if (Shots() || Me()->v.health < r.f[1] - 0.5f)
			{
				r.i[0]++;
				r.f[0] = r.t;
			}
			r.f[1] = Me()->v.health;
			Draw2D(DrawComic, r);
		} });

	add({ "sunglasses", "Sunglasses at Night", CAT_SCREEN, 28.0f, USES_TINT, { "Very cool, very dark", "Rose-colored" },
		[](Run_t &r)
		{
			const float on = Clamp01(min(r.t, r.Left()) * 2.5f);
			if (r.v)
			{
				Tint(1.0f + 0.35f * on, 1.0f - 0.12f * on, 1.0f + 0.08f * on);
				if (r.Every(5.0f))
					Caption(Any({ "What a lovely corridor", "That monster has kind eyes", "The blood really brings out the walls", "Everything is fine" }), 3.0f, 18);
			}
			else
			{
				Tint(1.0f - 0.6f * on, 1.0f - 0.58f * on, 1.0f - 0.5f * on);
				if (r.first)
					Caption("You look great. You see nothing", 3.0f);
			}
			Draw2D(DrawGlasses, r);
		} });

	add({ "wipers", "Windscreen Wipers", CAT_SCREEN, 28.0f, USES_SCREEN, { "Light rain", "A rainstorm" },
		[](Run_t &r)
		{
			if (r.first)
				s_drops.clear();
			const float before = r.f[0], a = WiperAngle(r);
			r.f[0] = a;
			const float px = Width() * 0.5f, py = Height + 30.0f;
			std::erase_if(s_drops, [&](auto &&d)
				{
					// What the blade has passed since the last frame is gone.
					const float y = d.y + (r.t - d.born) * d.size * 1.6f, angle = atan2f(d.x - px, py - y);
					const float reach = sqrtf((d.x - px) * (d.x - px) + (py - y) * (py - y));
					return y > Height || (reach < 680.0f && angle >= min(before, a) - 0.03f && angle <= max(before, a) + 0.03f);
				});
			r.f[1] += r.dt * (r.v ? 95.0f : 38.0f);
			for (; r.f[1] >= 1.0f; r.f[1] -= 1.0f)
			{
				if (s_drops.size() < 130 && r.Left() > 1.0f)
					s_drops.push_back({ Random(0.0f, Width()), Random(0.0f, Height * 0.9f), Random(7.0f, r.v ? 22.0f : 15.0f), r.t });
			}
			Loop("ambience/rain_in_streets.wav", r.v ? 0.6f : 0.35f);
			if ((before < 0.0f) != (a < 0.0f))
				Sound("items/padl_turn.wav", 0.3f, 60);
			Draw2D(DrawWipers, r);
		} });

	add({ "fly", "A Fly on the Screen", CAT_SCREEN, 32.0f, 0, { "Just one", "It has told its friends" },
		[](Run_t &r)
		{
			// Shaking the view scares them away for a while. f[0] is how hard he shakes.
			const int count = r.v ? 7 : 1;
			const Vector view = Me()->v.v_angle;
			if (r.first)
			{
				s_flies.clear();
				for (int i = 0; i < count; i++)
					s_flies.push_back({ Random(0.3f, 0.7f) * Width(), Random(180.0f, 420.0f), Random(0.0f, 6.28f), 0.0f, r.v ? Random(18.0f, 30.0f) : 38.0f, false });
				r.p[0] = view;
			}
			r.f[0] = max(r.f[0] * (1.0f - min(r.dt * 4.0f, 1.0f)), 0.0f) + fabsf(remainderf(view.y - r.p[0].y, 360.0f));
			r.p[0] = view;
			const bool is_shaken = r.f[0] > 130.0f;
			if (is_shaken && !r.i[0]++)
				Caption("They know where you live", 2.0f, 18);
			for (auto &&f : s_flies)
			{
				if (is_shaken && !f.is_gone)
				{
					f.is_gone = true;
					f.stop = r.t + Random(3.0f, 6.0f);
					f.turn = Random(0.0f, 6.28f);
				}
				if (f.is_gone)
				{
					// Off the screen, and back from the other side
					f.x += cosf(f.turn) * 1500.0f * r.dt;
					f.y += sinf(f.turn) * 1500.0f * r.dt;
					if (r.t > f.stop && r.Left() > 2.0f)
					{
						f.is_gone = false;
						f.x = Random(0.2f, 0.8f) * Width();
						f.y = Random(150.0f, 440.0f);
					}
					continue;
				}
				if (r.t > f.stop)
				{
					f.x += cosf(f.turn) * 90.0f * r.dt;
					f.y += sinf(f.turn) * 90.0f * r.dt;
					f.turn += Random(-7.0f, 7.0f) * r.dt;
					if (RandomInt(0, 999) < static_cast<int>(r.dt * 900.0f))
					{
						f.stop = r.t + Random(0.3f, 1.8f);
						f.turn += Random(-1.5f, 1.5f);
					}
				}
				if (f.x < 60.0f || f.x > Width() - 60.0f || f.y < 90.0f || f.y > 480.0f)
				{
					f.turn = atan2f(300.0f - f.y, Width() * 0.5f - f.x);
					f.x = std::clamp(f.x, 60.0f, Width() - 60.0f);
					f.y = std::clamp(f.y, 90.0f, 480.0f);
				}
			}
			Loop("ambience/dead_cat_flies.wav", r.v ? 0.7f : 0.4f);
			Draw2D(DrawFlies, r);
		} });

	add({ "censored", "Censored", CAT_SCREEN, 30.0f, NEEDS_MONSTER, { "Black bars", "Pixels" },
		[](Run_t &r)
		{
			if (r.first)
				Caption("This nightmare has been edited for your protection", 3.0f);
			Draw2D(DrawCensored, r);
		} });

	add({ "tapemeasure", "Tape Measure", CAT_WORLD, 30.0f, 0, { "In metres", "In bananas" },
		[](Run_t &r)
		{
			// f[0] is how far away it is, p[0] where the tape ends
			if (r.last)
				return;
			const Vector eyes = Eyes(), from = eyes + Forward() * 16.0f + Right() * 9.0f - Up * 10.0f;
			r.p[0] = Trace(eyes, eyes + Forward() * 4000.0f);
			r.f[0] = (r.p[0] - eyes).Length();
			const Vector dir = (r.p[0] - from).Normalize();
			Strand(from, r.p[0], 1.3f, Color(255, 205, 30));
			const Vector side = CrossProduct(dir, Up).Normalize();
			for (int i = 1; i <= min(static_cast<int>(r.f[0] / 39.0f), 24); i++)
			{
				const Vector at = from + dir * (i * 39.0f);
				Strand(at - side * 3.0f, at + side * 3.0f, 0.7f, Color(20, 20, 20));
			}
			if (r.Every(4.5f))
				Caption(Any({ "Measure twice, run once", "Yes, it will fit", "No sofa is ever getting through here", "Write that down", "That is a load-bearing monster" }), 2.5f, 18);
			Draw2D(DrawTape, r);
		} });
}

static void AddTools()
{
	auto add = [](Event_t event) { Events().push_back(std::move(event)); };

	add({ "paintball", "Paintball", CAT_WEAPON, 38.0f, USES_WEAPON | NEEDS_GUN | IS_NICE, { "Team red", "Every team" },
		[](Run_t &r)
		{
			if (r.first)
				s_splats.clear();
			TraceResult tr;
			if (Shots() && !r.last && Aim(&tr))
			{
				const Color color = r.v ? Hue(Random(0.0f, 1.0f)) : Color(225, 30, 40);
				Sparkle(tr.vecEndPos, color, 20, 110.0f);
				SoundAt("player/pl_slosh3.wav", tr.vecEndPos, 0.9f);
				if (IsMonster(tr.pHit))
				{
					HurtMonster(tr.pHit, 8.0f);
					if (!IsBoss(tr.pHit))
						Slide(tr.pHit, Away(tr.pHit) * 190.0f);
				}
				else
				{
					if (s_splats.size() >= 24)
						s_splats.erase(s_splats.begin());
					s_splats.push_back({ tr.vecEndPos + tr.vecPlaneNormal * 0.8f, tr.vecPlaneNormal, Random(5.0f, 9.0f), color });
				}
			}
			if (r.last)
				return;
			const float a = Clamp01(r.Left());
			for (size_t i = 0; i < s_splats.size(); i++)
			{
				auto &&s = s_splats[i];
				const Vector side = fabsf(s.normal.z) > 0.9f ? Vector(1.0f, 0.0f, 0.0f) : CrossProduct(s.normal, Up).Normalize(), top = CrossProduct(side, s.normal);
				Disc(s.at, s.normal, s.size, s.color, s.color, a);
				for (int k = 0; k < 4; k++)
				{
					const float turn = (Hash(static_cast<int>(s.at.x * 7.0f), k) >> 8) % 628 / 100.0f, out = s.size * (0.9f + k * 0.22f);
					Disc(s.at + side * (cosf(turn) * out) + top * (sinf(turn) * out), s.normal, s.size * (0.42f - k * 0.07f), s.color, s.color, a);
				}
			}
		} });

	add({ "heavygun", "Heavy Metal", CAT_WEAPON, 26.0f, USES_AIM | NEEDS_GUN | IS_NASTY, { "Quite heavy", "Made of lead" },
		[](Run_t &r)
		{
			// The barrel sinks until he lifts it again, faster after every shot.
			if (r.first)
				Caption("Was it always this heavy?", 2.5f);
			r.f[0] = max(r.f[0] - r.dt * 1.5f, 0.0f) + Shots() * 1.2f;
			const float pull = (r.v ? 11.0f : 5.5f) * (1.0f + min(r.f[0], 2.0f));
			if (Me()->v.v_angle.x < 55.0f)
				gFrame.add_pitch = pull * r.dt;
			gFrame.pitch_scale = r.v ? 0.6f : 0.8f;
			gFrame.gun_down = 2.5f + sinf(r.t * 2.0f) * 0.8f;
			gFrame.gun_roll = sinf(r.t * 1.3f) * 3.0f;
		} });

	add({ "overheat", "Overheating", CAT_WEAPON, 30.0f, USES_WEAPON | USES_KEYS | NEEDS_GUN | IS_NASTY, { "It gets warm", "It burns your fingers" },
		[](Run_t &r)
		{
			// f[0] is the heat, i[0] says that it has to cool down
			r.f[0] = std::clamp(r.f[0] + Shots() * 0.16f - r.dt * (r.i[0] ? 0.3f : 0.12f), 0.0f, 1.0f);
			if (r.f[0] >= 1.0f && !r.i[0] && !r.last)
			{
				r.i[0] = 1;
				Sound("ambience/flameup.wav", 0.7f, 140);
				if (r.v)
					Hurt(5.0f);
			}
			else if (r.f[0] <= 0.15f)
				r.i[0] = 0;
			if (r.i[0] && !r.last)
			{
				gFrame.release |= IN_ATTACK;
				gFrame.gun_down = 5.0f;
				if (r.Every(0.05f))
					Spark(Muzzle() + RandomDir() * 2.0f, Up * 26.0f + RandomDir() * 6.0f, Color(190, 190, 190), 0.9f);
				Light(0, Muzzle(), 90.0f, Color(255, 90, 20));
			}
			Draw2D(DrawHeat, r);
		} });

	add({ "doubleornothing", "Double or Nothing", CAT_META, 5.5f, 0, { "A fair coin", "A borrowed coin" },
		[](Run_t &r)
		{
			// i[0] is heads. The borrowed coin lands on its bad side more often, but pays better.
			if (r.first)
			{
				r.i[0] = RandomInt(1, 100) <= (r.v ? 35 : 50);
				Caption("Heads: good events. Tails: bad ones", 2.8f);
				Sound("weapons/item_get.wav", 0.6f, 160);
			}
			if (r.t >= 3.0f && !r.i[1]++ && !r.last)
			{
				for (int i = 0; i < (r.i[0] && r.v ? 3 : 2); i++)
					QueueKind(r.i[0] ? IS_NICE : IS_NASTY);
				Sound(r.i[0] ? "common/survival_timeplus.wav" : "common/wpn_denyselect.wav", 0.9f);
				Caption(r.i[0] ? "Heads!" : "Tails. Sorry", 2.2f, 30);
			}
			Draw2D(DrawToss, r);
		} });
}

void Chaos::AddWeirdEvents()
{
	AddRides();
	AddSky();
	AddStrangers();
	AddNoises();
	AddPictures();
	AddTools();
}
