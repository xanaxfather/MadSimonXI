#include "fun_internal.hpp"

#include "utils/rendering.hpp"

#include <cstdio>

using namespace Chaos;
using namespace U::Gfx;
using namespace Chaos::Fun;

//
// Events nobody asked for: soap, socks, small talk. Most of them have a rule of their
// own that a game about fear should not have.
//

template <typename T, size_t N>
static const T &Pick(const T (&list)[N], unsigned index) { return list[index % N]; }

static unsigned Seed(const Run_t &r) { return static_cast<unsigned>(r.seed); }
static float FlatDistance(const Vector &a, const Vector &b) { return Vector(a.x - b.x, a.y - b.y, 0.0f).Length(); }
static float YawTo(const Vector &from, const Vector &to) { return atan2f(to.y - from.y, to.x - from.x) * 57.29578f; }
static float Speed() { return Me()->v.velocity.Length2D(); }

static Vector Feet()
{
	return Me()->v.origin - Vector(0.0f, 0.0f, (Me()->v.flags & FL_DUCKING) ? 18.0f : 36.0f);
}

// A place on the floor in this direction, seen from Simon, never in a wall.
static Vector FloorAt(float angle, float dist)
{
	const float yaw = (Yaw() + angle) / 57.29578f;
	const Vector dir(cosf(yaw), sinf(yaw), 0.0f), eyes = Eyes();
	const Vector at = Trace(eyes, eyes + dir * (dist + 24.0f)) - dir * 24.0f;
	return Vector(at.x, at.y, FloorBelow(at));
}

// The one of a few random places that is the furthest away
static Vector DistantFloor(float dist)
{
	Vector best = FloorAt(0.0f, dist);
	for (int i = 0; i < 8; i++)
	{
		const Vector at = FloorAt(Random(0.0f, 360.0f), dist);
		if (FlatDistance(at, Feet()) > FlatDistance(best, Feet()))
			best = at;
	}
	return best;
}

static bool Place(const Vector &at, float &x, float &y)
{
	float screen[3] = {};
	if (!U::Draw::ToScreen(at, screen))
		return false;
	x = screen[0] / ScreenScale();
	y = screen[1] / ScreenScale();
	return true;
}

static void Bubble(const Vector &at, const char *text)
{
	float x, y;
	if (!Place(at, x, y))
		return;
	const float w = TextWidth(text, 15) + 20.0f;
	x = std::clamp(x - w / 2.0f, 8.0f, max(8.0f, Width() - w - 8.0f));
	y = std::clamp(y - 34.0f, 60.0f, 460.0f);
	Rect(x, y, w, 26.0f, Color(245, 245, 240), 0.92f);
	Outline(x, y, w, 26.0f, Color(30, 30, 30), 0.9f);
	Rect(x + w / 2.0f - 4.0f, y + 26.0f, 8.0f, 6.0f, Color(245, 245, 240), 0.92f);
	Text(x + 10.0f, y + 4.0f, text, 15, Color(20, 20, 20));
}

// A small box with a title and a bar, on the right
static void Meter(const char *title, float part, const Color &color, const char *below = nullptr)
{
	const float x = Width() - 250.0f, y = 120.0f;
	Rect(x, y, 220.0f, 52.0f, Color(18, 18, 22), 0.85f);
	Outline(x, y, 220.0f, 52.0f, Color(0, 0, 0), 0.6f);
	Text(x + 12.0f, y + 6.0f, title, 14, White);
	Rect(x + 12.0f, y + 30.0f, 196.0f, 10.0f, Color(0, 0, 0), 0.8f);
	Rect(x + 12.0f, y + 30.0f, 196.0f * Clamp01(part), 10.0f, color, 1.0f);
	if (below)
		Text(x + 12.0f, y + 58.0f, below, 14, Dim);
}

// The immortal soap

static Vector s_soap[3];

static void DrawSoap(const Run_t &r)
{
	char text[48];
	snprintf(text, sizeof(text), "The soap is %.1f m away", r.f[0] / 39.0f);
	Meter("SOAP ALARM", 1.0f - r.f[0] / 500.0f, Color(255, 140, 200), text);
}

// Take a number

static void DrawNumbers(const Run_t &r)
{
	const float x = (Width() - 300.0f) / 2.0f, y = 156.0f;
	Rect(x, y, 300.0f, 76.0f, Color(15, 15, 18), 0.9f);
	Outline(x, y, 300.0f, 76.0f, Color(90, 90, 90), 0.9f);

	char text[32];
	Text(x + 18.0f, y + 8.0f, "NOW SERVING", 14, Dim);
	snprintf(text, sizeof(text), "%02d", r.i[0]);
	Text(x + 18.0f, y + 28.0f, text, 34, Color(255, 60, 40));
	Text(x + 168.0f, y + 8.0f, "YOUR NUMBER", 14, Dim);
	snprintf(text, sizeof(text), "%02d", r.i[1]);
	Text(x + 168.0f, y + 28.0f, text, 34, r.i[0] == r.i[1] ? Color(110, 240, 110) : White);
}

// Horoscope

struct Fate_t
{
	const char *text;
	int what;
};

static const Fate_t c_goodFate[] = {
	{ "Your health will improve.", 0 }, { "A light will find you.", 1 },
	{ "Somebody left something for you.", 2 }, { "You will see things from another height.", 3 },
};
static const Fate_t c_badFate[] = {
	{ "Beware of sudden movements.", 4 }, { "Somebody is right behind you.", 5 },
	{ "You will lose your balance.", 6 }, { "An old wound will hurt.", 7 },
};
static const char *const c_signs[] = { "ARIES", "TAURUS", "GEMINI", "CANCER", "LEO", "VIRGO", "LIBRA", "SCORPIO", "SAGITTARIUS", "CAPRICORN", "AQUARIUS", "PISCES" };

static constexpr float c_fate = 9.0f;
static const Fate_t &Fate(const Run_t &r, int n) { return r.v ? Pick(c_badFate, Seed(r) + n) : Pick(c_goodFate, Seed(r) + n); }

static void DrawHoroscope(const Run_t &r)
{
	const int n = static_cast<int>(r.t / c_fate);
	if (n > 2)
		return;
	const float a = Clamp01(min(fmodf(r.t, c_fate), c_fate - fmodf(r.t, c_fate)) * 2.0f);
	const float w = 420.0f, x = (Width() - w) / 2.0f, y = 156.0f;
	Rect(x, y, w, 72.0f, Color(30, 18, 60), 0.85f * a);
	Outline(x, y, w, 72.0f, Color(200, 170, 90), 0.9f * a);
	if (a < 0.6f)
		return;
	Centered(Pick(c_signs, Seed(r) / 7), y + 8.0f, 18, Color(240, 210, 120));
	Centered(Fate(r, n).text, y + 38.0f, 17, White);
}

// Judgmental plants

static constexpr int c_plants = 5;
static Vector s_plants[c_plants];
static const char *const c_judging[] = {
	"Is that what you are wearing?", "We saw that.", "Interesting choice.", "You missed. Again.", "My mother is a tree. She is ashamed.",
	"Water me, murderer.", "Slouching.", "I would have gone left.", "You call that a hoodie?", "Do you ever sleep?",
};

static void DrawPlants(const Run_t &r)
{
	const int n = r.i[0] % c_plants;
	if (fmodf(r.t, 4.0f) < 3.0f)
		Bubble(s_plants[n] + Vector(0.0f, 0.0f, n & 1 ? 60.0f : 26.0f), Pick(c_judging, Seed(r) + r.i[0]));
}

// Small talk

struct Talk_t
{
	Vector at;
	int who;
};

static std::vector<Talk_t> s_talk;
static const char *const c_smalltalk[] = {
	"Cold today, isn't it?", "How are the kids?", "I love your hoodie.", "Is it Friday yet?", "I had soup.", "Did you see the game last night?",
	"My knee hurts when it rains.", "Nice corridor, this.", "I used to be a dentist.", "Do you come here often?", "Traffic was awful.",
};
static const char *const c_officetalk[] = {
	"Let's take this offline.", "Per my last scream...", "Can you hear me? You're on mute.", "Quick question.", "Who took my lunch?",
	"I have a hard stop at five.", "Let's circle back to killing him.", "This could have been an e-mail.", "Any blockers?", "We are like a family here.",
};

static void DrawTalk(const Run_t &r)
{
	for (auto &&talk : s_talk)
	{
		const float t = r.t + (talk.who % 7) * 0.6f;
		const unsigned line = Hash(talk.who, static_cast<int>(t / 4.0f)) >> 4;
		if (fmodf(t, 4.0f) < 3.0f)
			Bubble(talk.at, r.v ? Pick(c_officetalk, line) : Pick(c_smalltalk, line));
	}
}

// The stove

static void DrawStove(const Run_t &r)
{
	if (r.i[0])
		return;
	char text[48];
	snprintf(text, sizeof(text), "Kitchen: %.0f m", FlatDistance(Feet(), r.p[0]) / 39.0f);
	Meter("WORRY", r.t / 22.0f, Color(255, static_cast<int>(200 - 150 * Clamp01(r.t / 22.0f)), 40), text);
	Bubble(r.p[0] + Vector(0.0f, 0.0f, 30.0f), "The stove");
}

// Swedish lesson

struct Word_t
{
	const char *word, *right, *wrong;
};

static const Word_t c_easyWords[] = {
	{ "skog", "a forest", "a shoe" }, { "natt", "night", "a nut" }, { "regn", "rain", "to rule" }, { "sjuk", "ill", "a shark" },
	{ "hund", "a dog", "a hundred" }, { "arm", "an arm", "poor weather" }, { "mjuk", "soft", "milk" },
};
static const Word_t c_falseFriends[] = {
	{ "barn", "children", "a barn" }, { "gift", "poison", "a present" }, { "bra", "good", "underwear" }, { "glass", "ice cream", "a window" },
	{ "chef", "a boss", "a cook" }, { "rolig", "funny", "rolling" }, { "semester", "a vacation", "half a year" },
};

static constexpr float c_lesson = 8.0f;
static const Word_t &Word(const Run_t &r, int n) { return r.v ? Pick(c_falseFriends, Seed(r) + n) : Pick(c_easyWords, Seed(r) + n); }
static bool IsLeft(const Run_t &r, int n) { return Hash(n, r.seed) >> 7 & 1; }

static void DrawLesson(const Run_t &r)
{
	const int n = static_cast<int>(r.t / c_lesson);
	if (n > 3 || r.i[0])
		return;
	const auto &word = Word(r, n);
	const float w = 460.0f, x = (Width() - w) / 2.0f, y = 156.0f;
	Rect(x, y, w, 104.0f, Color(0, 75, 135), 0.9f);
	Rect(x, y + 98.0f, w * Clamp01(1.0f - fmodf(r.t, c_lesson) / 6.0f), 6.0f, Color(255, 205, 0), 1.0f);

	char text[64];
	snprintf(text, sizeof(text), "What does \"%s\" mean?", word.word);
	Centered(text, y + 10.0f, 22, Color(255, 215, 60));
	snprintf(text, sizeof(text), "< %s", IsLeft(r, n) ? word.right : word.wrong);
	Text(x + 24.0f, y + 52.0f, text, 18, White);
	snprintf(text, sizeof(text), "%s >", IsLeft(r, n) ? word.wrong : word.right);
	Text(x + w - 24.0f - TextWidth(text, 18), y + 52.0f, text, 18, White);
	Centered("Step to the left or to the right", y + 78.0f, 13, Dim);
}

// Modern art

static const char *const c_wallTitles[] = { "\"Wall, Again\"", "\"Untitled No. 48\"", "\"Mother\"", "\"The Weight of Rent\"", "\"Flat Surface, Crying\"", "\"Tuesday\"", "\"What the Corner Knows\"" };
static const char *const c_materials[] = { "Concrete on concrete", "Mold and regret on plaster", "Oil, probably engine oil", "Found object, please return", "Mixed media (blood)", "On loan from a private basement" };
static const char *const c_beastTitles[] = { "\"Self-Portrait\"", "\"Venus, Late for Work\"", "\"Man With Problem\"", "\"The Kiss (Please Stand Back)\"" };
static const char *const c_reviews[] = { "\"Derivative.\"", "\"My child could do this. She did.\"", "\"Brave. Too brave.\"", "\"I wept, but for other reasons.\"", "\"Needs more triangles.\"" };

static void DrawArt(const Run_t &r)
{
	if (r.f[0] < 0.5f)
		return;
	const unsigned what = static_cast<unsigned>(r.i[0]) >> 5;
	const float w = 330.0f, x = Width() / 2.0f + 70.0f, y = 380.0f, h = r.v ? 104.0f : 78.0f;
	Rect(x, y, w, h, Color(244, 242, 236), 0.95f);
	Outline(x, y, w, h, Color(150, 150, 145), 1.0f);

	char text[64];
	Text(x + 14.0f, y + 8.0f, r.i[1] ? Pick(c_beastTitles, what) : Pick(c_wallTitles, what), 18, Color(20, 20, 20));
	snprintf(text, sizeof(text), "Unknown Swede, %d", 1961 + static_cast<int>(what / 11 % 50));
	Text(x + 14.0f, y + 33.0f, text, 14, Color(70, 70, 70));
	Text(x + 14.0f, y + 52.0f, r.i[1] ? "Flesh. Do not touch. Do not run" : Pick(c_materials, what / 7), 14, Color(70, 70, 70));
	if (r.v)
	{
		snprintf(text, sizeof(text), "%u/5  %s", 1 + what / 5 % 3, Pick(c_reviews, what / 3));
		Text(x + 14.0f, y + 76.0f, text, 14, Color(170, 30, 30));
	}
}

// Static shock

static void DrawCharge(const Run_t &r)
{
	Meter("STATIC ELECTRICITY", r.f[0], r.f[0] > 0.7f ? Color(255, 255, 120) : Color(110, 170, 255), "Don't touch anything");
}

// Somebody else's cursor

static void DrawCursor(const Run_t &r)
{
	constexpr float STEP = 1.5f;
	const auto target = [&](int n, float &x, float &y)
		{
			const unsigned h = Hash(n, r.seed);
			x = 80.0f + (h >> 3) % 1000 / 1000.0f * (Width() - 260.0f);
			y = 70.0f + (h >> 14) % 1000 / 1000.0f * 360.0f;
		};

	const int n = static_cast<int>(r.t / STEP);
	const float part = fmodf(r.t, STEP) / STEP;
	float x0, y0, x1, y1;
	target(n, x0, y0);
	target(n + 1, x1, y1);

	// The end of the second one: it finds the button.
	const float left = r.duration - r.t;
	if (r.v && left < 9.0f)
	{
		const float x = (Width() - 380.0f) / 2.0f, y = 240.0f;
		SystemWindow(x, y, 380.0f, 140.0f, "Confirm Delete");
		Text(x + 24.0f, y + 48.0f, left > 2.5f ? "Are you sure you want to delete 'Simon'?" : "Simon is open in another program.", 15, Color(20, 20, 20));
		const float yes = x + 160.0f, no = x + 265.0f, at = y + 98.0f;
		if (left > 2.5f)
			Button(yes, at, 90.0f, "Yes", left < 6.0f);
		Button(no, at, 90.0f, left > 2.5f ? "No" : "Oh", false);
		// It wants to, thinks about it, trembles and does it.
		const float k = Clamp01((9.0f - left) / 2.0f);
		Cursor(Toward(x1, yes + 40.0f, k) + (left < 6.0f && left > 2.5f ? sinf(r.t * 25.0f) * 2.0f : 0.0f), Toward(y1, at + 14.0f, k));
		return;
	}

	const float x = Toward(x0, x1, part * 1.3f), y = Toward(y0, y1, part * 1.3f);
	const int what = static_cast<int>((Hash(n, r.seed + 5) >> 6) % 3);
	if (what == 0) // Draws a frame around nothing
	{
		const float l = min(x0, x), t = min(y0, y), w = fabsf(x - x0), h = fabsf(y - y0);
		Rect(l, t, w, h, Color(0, 120, 215), 0.25f);
		Outline(l, t, w, h, Color(0, 120, 215), 0.9f);
	}
	else if (what == 1 && part > 0.2f)
	{
		static const char *const c_menu[] = { "Open", "Rename Simon", "Send to basement", "Delete", "Properties" };
		Rect(x0, y0, 170.0f, 134.0f, Color(242, 242, 242), 1.0f);
		Outline(x0, y0, 170.0f, 134.0f, Color(160, 160, 160), 1.0f);
		const int hot = static_cast<int>(part * 6.0f) - 1;
		for (int i = 0; i < 5; i++)
		{
			if (i == hot)
				Rect(x0 + 3.0f, y0 + 4.0f + i * 25.0f, 164.0f, 25.0f, Color(145, 201, 247), 1.0f);
			Text(x0 + 16.0f, y0 + 8.0f + i * 25.0f, c_menu[i], 14, Color(20, 20, 20));
		}
		Cursor(x0 + 60.0f, y0 + 14.0f + std::clamp(hot, 0, 4) * 25.0f);
		return;
	}
	Cursor(x, y);
}

// Life insurance

struct Claim_t
{
	float amount, due;
};

static std::vector<Claim_t> s_claims;

static void DrawInsurance(const Run_t &r)
{
	float open = 0.0f;
	for (auto &&claim : s_claims)
		open += claim.amount;
	char text[64];
	snprintf(text, sizeof(text), s_claims.empty() ? "No open claims. Get hurt!" : "Claims in progress: %.0f health", open);
	Meter(r.v ? "FEAR INSURANCE (basic)" : "FEAR INSURANCE (premium)", r.t / r.duration, Color(90, 160, 240), text);
}

// Whack-a-crab

static void DrawWhack(const Run_t &r)
{
	char text[32];
	snprintf(text, sizeof(text), "%d of %d crabs", r.i[0], r.i[1]);
	Meter("WHACK-A-CRAB", r.i[0] / 6.0f, Color(240, 180, 60), text);
}

void Chaos::AddOddEvents()
{
	auto add = [](Event_t event) { Events().push_back(std::move(event)); };

	add({ "immortalsoap", "The Immortal Soap", CAT_ENTITY, 45.0f, 0, { "Slow, but it never stops", "Three of them" },
		[](Run_t &r)
		{
			// Goes through walls, and nothing can hurt it.
			const int count = r.v ? 3 : 1;
			if (r.first)
			{
				for (auto &&soap : s_soap)
					soap = DistantFloor(500.0f);
				Caption(r.v ? "Three immortal bars of soap want to touch you" : "An immortal bar of soap wants to touch you", 3.0f);
			}

			// f[1] is until when it leaves Simon alone, so that it isn't there at once in a small room.
			if (r.first)
				r.f[1] = r.t + 4.0f;
			const float speed = r.t < r.f[1] ? 0.0f : r.v ? 42.0f : 58.0f;
			const Vector feet = Feet();
			r.f[0] = 9999.0f;
			for (int i = 0; i < count; i++)
			{
				const Vector way = feet - s_soap[i];
				const float dist = way.Length();
				if (dist > 1.0f)
					s_soap[i] = s_soap[i] + way * (min(dist, speed * r.dt) / dist);
				r.f[0] = min(r.f[0], dist);

				Phantom(i, "models/props/blandat/soap.mdl", s_soap[i] + Vector(0.0f, 0.0f, 1.0f), Vector(0.0f, r.t * 90.0f, 0.0f));
				Light(i, s_soap[i] + Vector(0.0f, 0.0f, 12.0f), 90.0f, Color(255, 120, 190));
				if (speed > 0.0f && r.Left() > 0.5f && dist < 24.0f)
				{
					Push(FlatForward() * 260.0f + Vector(0.0f, 0.0f, 220.0f));
					Punch(-35.0f, 0.0f, 30.0f);
					Hurt(10.0f);
					Sound("player/pl_slosh1.wav", 1.0f);
					Caption("You slipped. The soap is pleased.", 2.0f);
					r.f[1] = r.t + 4.0f;
					s_soap[i] = DistantFloor(500.0f);
				}
			}
			Draw2D(DrawSoap, r);
		} });

	add({ "takeanumber", "Take a Number", CAT_WEAPON, 30.0f, USES_WEAPON | IS_NASTY, { "Short queue", "Somebody cuts in line" },
		[](Run_t &r)
		{
			// No weapon works until the number is called. f[1] is when it was.
			if (r.first)
			{
				r.i[0] = 10 + Seed(r) % 70;
				r.i[1] = r.i[0] + 4;
				r.next = r.t + 2.5f;
				Caption("Please wait until your number is called before you attack", 3.0f);
			}

			if (r.i[0] < r.i[1] && r.t >= r.next)
			{
				r.next = r.t + 2.5f;
				r.i[0]++;
				Sound("buttons/button9.wav", 0.7f, 140);
				if (r.v && r.i[0] == r.i[1] - 1 && !r.i[2]++)
				{
					r.i[1] += 3;
					Caption("A lady with only one question cut in line", 2.5f);
				}
				else if (r.i[0] == r.i[1])
				{
					Heal(5.0f);
					Caption("Your turn! Thank you for your patience. +5 health", 2.5f);
					r.duration = r.t + 4.0f;
				}
			}
			if (r.i[0] < r.i[1])
				gFrame.release |= IN_ATTACK | IN_ATTACK2;
			Draw2D(DrawNumbers, r);
		} });

	add({ "horoscope", "Horoscope", CAT_SCARE, c_fate * 3.0f, 0, { "Good stars", "Bad stars" },
		[](Run_t &r)
		{
			// Each one comes true four seconds after it could be read.
			const int n = static_cast<int>(r.t / c_fate);
			const float lt = fmodf(r.t, c_fate);
			if (n > 2 || lt < 4.0f)
			{
				Draw2D(DrawHoroscope, r);
				return;
			}

			const bool now = r.i[0] == n;
			r.i[0] = n + 1;
			switch (Fate(r, n).what)
			{
			case 0:
				if (now)
					Heal(12.0f), Sound("items/smallmedkit1.wav", 0.8f);
				break;
			case 1:
				Light(0, Eyes() + FlatForward() * 50.0f, 420.0f, Color(255, 220, 150));
				break;
			case 2:
				if (now)
					SpawnNear("weapon_syringe", Where::Front, 50.0f, 160.0f), Sound("weapons/item_get.wav", 0.8f);
				break;
			case 3:
				gFrame.height = 26.0f * sinf((lt - 4.0f) / 5.0f * 3.1416f);
				break;
			case 4:
				if (now)
					Push(Right() * (RandomInt(0, 1) ? 380.0f : -380.0f) + Vector(0.0f, 0.0f, 160.0f)), Punch(0.0f, 0.0f, 20.0f);
				break;
			case 5:
				if (now)
					SoundAt("children/child_alert10.wav", Eyes() - FlatForward() * 40.0f);
				break;
			case 6:
				gFrame.roll = 24.0f * sinf((lt - 4.0f) / 5.0f * 6.2832f);
				break;
			case 7:
				if (now)
					Hurt(6.0f), Punch(12.0f, 0.0f, 0.0f);
				break;
			}
			Draw2D(DrawHoroscope, r);
		} });

	add({ "plants", "Judgmental Plants", CAT_ENTITY, 32.0f, 0, { "They have opinions", "They come closer when you look away" },
		[](Run_t &r)
		{
			if (r.first)
				for (int i = 0; i < c_plants; i++)
					s_plants[i] = FloorAt(i * 72.0f + Random(-25.0f, 25.0f), Random(110.0f, 280.0f));

			const int alpha = static_cast<int>(Clamp01(min(r.t, r.Left())) * 255.0f);
			for (int i = 0; i < c_plants; i++)
			{
				const char *model = i & 1 ? "models/props/inomhusd/blomma2.mdl" : "models/props/inomhusd/blomma1.mdl";
				const Vector way = Feet() - s_plants[i];
				const float dist = way.Length2D();
				const bool is_seen = DotProduct((s_plants[i] - Eyes()).Normalize(), Forward()) > 0.5f;
				if (r.v && !is_seen && dist > 48.0f)
				{
					const Vector to = s_plants[i] + Vector(way.x, way.y, 0.0f) * (70.0f * r.dt / dist);
					s_plants[i] = Vector(to.x, to.y, FloorBelow(to + Vector(0.0f, 0.0f, 24.0f)));
				}
				Phantom(i, model, s_plants[i] + Lift(model), Vector(0.0f, YawTo(s_plants[i], Eyes()), 0.0f), "idle", alpha);
				if (is_seen && fmodf(r.t, 4.0f) < 0.2f)
					r.i[1] = i;
			}
			// The next one to speak is one that is in sight.
			if (r.Every(4.0f))
				r.i[0] = (r.i[0] / c_plants + 1) * c_plants + r.i[1];
			Draw2D(DrawPlants, r);
		} });

	add({ "smalltalk", "Small Talk", CAT_MONSTER, 32.0f, NEEDS_MONSTER, { "At the bus stop", "At the office" },
		[](Run_t &r)
		{
			s_talk.clear();
			for (auto ent : Monsters(1200.0f))
			{
				const Vector head = ent->v.origin + Vector(0.0f, 0.0f, ent->v.maxs.z + 8.0f);
				if (s_talk.size() < 5 && (Trace(Eyes(), head) - head).Length() < 24.0f)
					s_talk.push_back({ head, G::Server.pfnIndexOfEdict(ent) });
			}
			Draw2D(DrawTalk, r);
		} });

	add({ "wetsocks", "Wet Socks", CAT_MOVE, 34.0f, USES_SPEED | IS_NASTY, { "The left one", "Both" },
		[](Run_t &r)
		{
			// f[0] is the way since the last step, f[1] how long Simon has crouched
			if (r.first)
				Caption(r.v ? "Both of your socks are wet. Crouch to wring them out" : "Your left sock is wet. Crouch to wring it out", 3.5f);

			if (r.t < r.f[2])
				return;
			r.f[1] = (Me()->v.flags & FL_DUCKING) && Speed() < 20.0f ? r.f[1] + r.dt : 0.0f;
			if (r.f[1] > 2.0f)
			{
				r.f[1] = 0.0f;
				r.f[2] = r.t + 10.0f;
				Sound("ambience/waterdrain.wav", 0.4f, 150);
				Caption("Dry! For about ten seconds.", 2.0f);
				return;
			}

			gFrame.forward_scale = gFrame.side_scale = r.v ? 0.6f : 0.75f;
			if (OnGround())
				r.f[0] += Speed() * r.dt;
			if (r.f[0] < (r.v ? 42.0f : 84.0f))
				return;
			static const char *const c_steps[] = { "player/pl_slosh1.wav", "player/pl_slosh2.wav", "player/pl_slosh3.wav", "player/pl_slosh4.wav" };
			r.f[0] = 0.0f;
			Sound(c_steps[RandomInt(0, 3)], 0.9f, RandomInt(85, 120));
			gFrame.roll = 1.5f;
			if (RandomInt(0, 9) == 0)
				Caption("*squelch*", 0.8f, 18);
		} });

	add({ "stove", "Did You Leave the Stove On?", CAT_SCARE, 25.0f, 0, { "Probably not", "Probably" },
		[](Run_t &r)
		{
			if (r.first)
			{
				r.p[0] = DistantFloor(420.0f);
				Caption("Did you leave the stove on? Better go and check", 3.5f);
			}

			static const char *const c_worries[] = { "I turned it off. Did I turn it off?", "I can smell something.", "It will be fine. It will not be fine." };
			if (!r.i[0] && r.t > 6.0f && r.Every(5.0f))
				Caption(Pick(c_worries, r.i[1]++), 2.0f, 18);

			Phantom(0, "models/props/inomhusd/saucepan.mdl", r.p[0], G::ZeroVec);
			if (r.v)
				Light(0, r.p[0] + Vector(0.0f, 0.0f, 16.0f), 110.0f + 20.0f * sinf(r.t * 17.0f), Color(255, 110, 30));

			if (!r.i[0] && FlatDistance(Feet(), r.p[0]) < 52.0f && r.t > 1.0f)
			{
				r.i[0] = 1;
				r.duration = r.t + 3.0f;
				Heal(r.v ? 20.0f : 6.0f);
				Sound("buttons/lightswitch2.wav", 1.0f);
				Caption(r.v ? "It WAS on. Good thing you checked. +20 health" : "It was off. Of course it was. +6 health", 3.0f);
			}
			else if (!r.i[0] && r.t > 22.0f)
			{
				r.i[0] = 2;
				if (r.v)
					Explosion(r.p[0], 2.0f);
				Caption(r.v ? "It was on." : "It was off. But you will never know", 3.0f);
			}
			Draw2D(DrawStove, r);
		} });

	add({ "highseas", "High Seas", CAT_CAMERA, 28.0f, USES_VIEW | USES_SPEED, { "Calm sea", "Storm" },
		[](Run_t &r)
		{
			// The floor tilts, and Simon slides down with it.
			const float in = Clamp01(min(r.t, r.Left()) / 2.0f);
			const float wave = sinf(r.t * 0.9f) * in * (r.v ? 1.0f : 0.5f);
			gFrame.roll = wave * 20.0f;
			gFrame.pitch = sinf(r.t * 0.63f) * in * (r.v ? 7.0f : 3.0f);
			gFrame.height = sinf(r.t * 1.3f) * in * 4.0f;
			if (OnGround())
				Push(Right() * (wave * 900.0f * r.dt));
			Loop("ambience/waterstream.wav", 0.5f, 70);
			if (r.first)
				Caption("All aboard", 2.5f);
			if (r.v && r.t > 9.0f && !r.i[0]++)
				Caption("Land ahoy! No, wait. That's a wall", 3.0f);
		} });

	add({ "escalator", "Escalator", CAT_MOVE, 26.0f, USES_SPEED, { "Your way", "The wrong way", "Out of order" },
		[](Run_t &r)
		{
			if (r.first)
			{
				r.p[0] = FlatForward();
				Caption("Please hold the handrail", 2.5f);
			}
			// The last one stops and starts again.
			if (r.v == 2 && r.Every(2.6f))
			{
				r.i[0] = !r.i[0];
				Punch(r.i[0] ? -6.0f : 6.0f, 0.0f, 0.0f);
				Sound("ambience/metallicdrop.wav", 0.5f);
			}
			if (r.v == 2 && !r.i[0])
			{
				SoundFx::StopLoops(r.event);
				return;
			}

			const Vector dir = r.v == 1 ? FlatForward() * -1.0f : r.p[0];
			if (OnGround())
				Push(dir * (900.0f * r.dt));
			gFrame.height = fabsf(sinf(r.t * 14.0f)) * 0.5f;
			Loop("ambience/rulltrappa.wav", 0.6f);
		} });

	add({ "swedish", "Swedish Lesson", CAT_ENTITY, c_lesson * 4.0f, 0, { "Beginner", "False friends" },
		[](Run_t &r)
		{
			// f[0] is how close the owl is, i[0] says that this word is over
			const int n = static_cast<int>(r.t / c_lesson);
			if (r.first)
			{
				r.f[0] = 200.0f;
				r.i[1] = Me()->v.button;
			}
			if (n != r.i[2])
			{
				r.i[2] = n;
				r.i[0] = 0;
			}

			const char *owl = "models/props/utomhusd/owl.mdl";
			const Vector at = FloorAt(0.0f, r.f[0]);
			Phantom(0, owl, at + Lift(owl), Vector(0.0f, YawTo(at, Eyes()), 0.0f), "centre");
			Light(0, at + Vector(0.0f, 0.0f, 90.0f), 150.0f, Color(255, 225, 120));

			const int pressed = Pressed(r.i[1]);
			const float lt = fmodf(r.t, c_lesson);
			if (n < 4 && !r.i[0] && lt > 0.8f)
			{
				const bool is_late = lt > 6.0f;
				if (is_late || (pressed & (IN_MOVELEFT | IN_MOVERIGHT)))
				{
					r.i[0] = 1;
					const bool is_right = !is_late && ((pressed & IN_MOVELEFT) != 0) == IsLeft(r, n);
					char text[96];
					snprintf(text, sizeof(text), is_right ? "Bra! +5 health" : "Fel! \"%s\" means %s. The owl is disappointed", Word(r, n).word, Word(r, n).right);
					Caption(text, 2.0f);
					Sound(is_right ? "weapons/item_get.wav" : "common/wpn_denyselect.wav", 1.0f);
					is_right ? Heal(5.0f) : Hurt(4.0f);
					if (!is_right)
						r.f[0] = max(95.0f, r.f[0] - 35.0f);
				}
			}
			Draw2D(DrawLesson, r);
		} });

	add({ "museum", "Modern Art", CAT_WORLD, 32.0f, 0, { "Museum", "With a critic" },
		[](Run_t &r)
		{
			// i[0] stands for the thing that Simon looks at, f[0] for how long
			TraceResult tr;
			int what = 0;
			if (Aim(&tr) && (tr.vecEndPos - Eyes()).Length() < 420.0f)
			{
				r.i[1] = tr.pHit && IsMonster(tr.pHit);
				const Vector at = tr.vecEndPos * (1.0f / 96.0f);
				what = r.i[1] ? Hash(G::Server.pfnIndexOfEdict(tr.pHit)) : Hash(static_cast<int>(floorf(at.x)) * 31 + static_cast<int>(floorf(at.y)), static_cast<int>(floorf(at.z)));
			}
			r.f[0] = what && what == r.i[0] ? r.f[0] + r.dt : 0.0f;
			r.i[0] = what;
			if (r.first)
				Caption("Welcome to the museum. Please look at the art", 3.0f);
			Draw2D(DrawArt, r);
		} });

	add({ "staticshock", "Static Shock", CAT_HEALTH, 34.0f, 0, { "Carpet", "Carpet and a wool sweater" },
		[](Run_t &r)
		{
			// Walking charges Simon. What he comes close to first gets it.
			if (OnGround())
				r.f[0] = min(1.0f, r.f[0] + Speed() * r.dt / (r.v ? 550.0f : 1100.0f));
			Draw2D(DrawCharge, r);
			if (r.f[0] < 0.35f)
				return;

			const Vector from = Eyes() - Vector(0.0f, 0.0f, 14.0f);
			Vector to = from;
			auto monsters = Monsters(110.0f);
			if (!monsters.empty())
			{
				to = monsters[0]->v.origin;
				HurtMonster(monsters[0], r.f[0] * 70.0f);
			}
			else
			{
				float closest = 27.0f;
				for (int i = 0; i < 8; i++)
				{
					const Vector dir(cosf(i * 0.7854f), sinf(i * 0.7854f), 0.0f);
					const Vector end = Trace(from, from + dir * 40.0f);
					if (const float dist = (end - from).Length(); dist < closest)
						closest = dist, to = end;
				}
				if (closest >= 27.0f)
					return;
				Hurt(r.f[0] * 7.0f);
				Punch(-8.0f * r.f[0], 0.0f, 10.0f * r.f[0]);
			}
			for (int i = 0; i < 3; i++)
				Beam(from + Vector(0.0f, 0.0f, -4.0f), to, Color(150, 190, 255), 6.0f, 18.0f, 0.2f);
			Light(0, to, 220.0f, Color(150, 190, 255), 0.2f);
			Sound("ambience/elec1.wav", 0.7f, 130);
			r.f[0] = 0.0f;
		} });

	add({ "personalspace", "Personal Space", CAT_MOVE, 28.0f, USES_SPEED, { "Walls need some, too", "Everybody needs some" },
		[](Run_t &r)
		{
			// Walls push Simon away, and he pushes monsters away.
			const Vector from = Me()->v.origin;
			bool is_close = false;
			for (int i = 0; i < 8; i++)
			{
				const Vector dir(cosf(i * 0.7854f), sinf(i * 0.7854f), 0.0f);
				const float dist = (Trace(from, from + dir * 64.0f) - from).Length();
				if (dist > 60.0f)
					continue;
				is_close = is_close || dist < 34.0f;
				Push(dir * ((dist - 64.0f) * 34.0f * r.dt));
			}
			static const char *const c_sorry[] = { "\"Excuse me.\" - the wall", "\"A bit close, don't you think?\" - the wall", "\"Sir.\" - the wall" };
			if (is_close && r.t > r.f[0])
			{
				r.f[0] = r.t + 4.0f;
				Caption(Pick(c_sorry, r.i[0]++), 1.8f, 18);
			}

			if (r.v)
				for (auto ent : Monsters(170.0f))
				{
					const Vector way = ent->v.origin - from;
					const float dist = max(1.0f, way.Length2D());
					ent->v.velocity = Vector(way.x / dist * 260.0f, way.y / dist * 260.0f, ent->v.velocity.z);
				}
		} });

	add({ "bungee", "Bungee Cord", CAT_MOVE, 26.0f, USES_SPEED, { "Long", "Short" },
		[](Run_t &r)
		{
			const Vector feet = Me()->v.origin;
			Vector way = r.p[0] - feet;
			// Also after a teleport or a level change
			if (r.first || way.Length() > 1200.0f)
			{
				r.p[0] = feet;
				way = G::ZeroVec;
				Caption("Somebody tied a bungee cord to you", 2.5f);
			}

			const float length = r.v ? 90.0f : 190.0f, dist = way.Length2D();
			if (r.Every(0.05f))
				Beam(r.p[0], feet - Vector(0.0f, 0.0f, 6.0f), dist > length ? Color(255, 90, 60) : Color(90, 200, 110), 9.0f, 0.0f, 0.07f);
			if (dist <= length)
				return;

			const Vector dir(way.x / dist, way.y / dist, 0.0f);
			const float pull = dist - length;
			Push(dir * (pull * 22.0f * r.dt));
			gFrame.fov = min(pull * 0.12f, 18.0f);
			if (pull > length * 0.9f && r.t > r.f[0])
			{
				r.f[0] = r.t + 1.5f;
				Push(dir * 620.0f + Vector(0.0f, 0.0f, 170.0f));
				Punch(-10.0f, 0.0f, 12.0f);
				Sound("common/bodydrop1.wav", 0.8f, 160);
				Caption("BOING", 1.0f, 34);
			}
		} });

	add({ "thirteen", "It Strikes Thirteen", CAT_LIGHT, 34.0f, USES_TINT | USES_TIME, { "Late", "Too late" },
		[](Run_t &r)
		{
			constexpr float STRIKE = 2.33f / 1.1f; // The beat of the bells, at this pitch
			static const char *const c_numbers[] = { "One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine", "Ten", "Eleven", "Twelve", "THIRTEEN" };

			if (r.i[0] < 13 && r.t >= r.i[0] * STRIKE)
			{
				const int n = r.i[0]++;
				if (n == 0 || n == 11) // There are only eleven strokes in the file
				{
					SoundFx::StopLoops(r.event);
					Loop("ambience/kyrkklockor.wav", 0.8f, 110);
				}
				Shake(1.5f + n * 0.35f, 0.5f);
				Caption(c_numbers[n], 1.1f, n == 12 ? 44 : 26);
				if (n == 12)
				{
					r.f[0] = r.t;
					Sound("ambience/ctwist3.wav", 0.8f, 60);
					if (r.v)
						SpawnNear("monster_slower", Where::Behind);
				}
			}

			if (r.i[0] == 13 && r.t > r.f[0] + 1.8f && !r.i[1]++)
				SoundFx::StopLoops(r.event);

			// Darker with every stroke. The thirteenth hour goes slower.
			const float out = Clamp01(r.Left() / 1.5f);
			const float dark = r.i[0] / 13.0f * (r.v ? 0.8f : 0.65f) * out;
			Tint(1.0f - dark, 1.0f - dark, 1.0f - dark * 0.8f);
			gFrame.saturation = 1.0f - dark;
			if (r.i[0] == 13)
				gFrame.timescale = 1.0f - 0.45f * Clamp01(r.t - r.f[0]) * out;
		} });

	add({ "othercursor", "Somebody Else's Cursor", CAT_BROKEN, 26.0f, 0, { "Curious", "It wants to delete you" },
		[](Run_t &r)
		{
			if (r.Every(1.5f))
				Sound("ui/buttonclick.wav", 0.5f);
			Draw2D(DrawCursor, r);
		} });

	add({ "insurance", "Life Insurance", CAT_HEALTH, 45.0f, IS_NICE, { "Full cover", "Small print" },
		[](Run_t &r)
		{
			// f[0] is the health of the last frame. What is lost comes back later, or a part.
			const float health = Me()->v.health;
			if (r.first)
			{
				s_claims.clear();
				Caption("You are now insured against everything", 3.0f);
			}
			else if (health > 0.0f && r.f[0] - health >= 1.0f)
				s_claims.push_back({ r.f[0] - health, r.t + 5.0f });

			for (size_t i = 0; i < s_claims.size(); i++)
			{
				if (r.t < s_claims[i].due && r.Left() > 0.1f)
					continue;
				const float pay = max(1.0f, floorf(s_claims[i].amount * (r.v ? 0.25f : 1.0f)));
				s_claims.erase(s_claims.begin() + i);
				if (health > 0.0f)
				{
					Heal(pay);
					char text[96];
					snprintf(text, sizeof(text), r.v ? "Claim approved: +%.0f health, minus fees, tax and monsters (see page 94)" : "Claim approved: +%.0f health", pay);
					Caption(text, 2.5f);
					Sound("common/survival_timeplus.wav", 0.6f);
				}
				break;
			}
			r.f[0] = Me()->v.health;
			Draw2D(DrawInsurance, r);
		} });

	add({ "shoelaces", "Untied Shoelaces", CAT_MOVE, 40.0f, USES_SPEED | IS_NASTY, { "One shoe", "Both, to each other" },
		[](Run_t &r)
		{
			// f[0] is the time on the run, f[1] the time crouching, f[2] when he can fall again
			if (r.first)
				Caption("Your shoelaces are untied. Crouch to tie them, and don't run", 3.5f);
			if (r.i[0])
				return;

			r.f[1] = (Me()->v.flags & FL_DUCKING) && Speed() < 20.0f ? r.f[1] + r.dt : 0.0f;
			if (r.f[1] > 2.5f)
			{
				r.i[0] = 1;
				r.duration = r.t + 2.5f;
				Heal(4.0f);
				Sound("weapons/item_get.wav", 0.8f);
				Caption("A double knot. Mother would be proud", 2.5f);
				return;
			}

			const float limit = r.v ? 60.0f : 130.0f;
			r.f[0] = OnGround() && Speed() > limit ? r.f[0] + r.dt : 0.0f;
			if (r.f[0] > (r.v ? 1.2f : 1.6f) && r.t > r.f[2])
			{
				r.f[0] = 0.0f;
				r.f[2] = r.t + 3.0f;
				Push(FlatForward() * 220.0f + Vector(0.0f, 0.0f, 130.0f));
				Punch(40.0f, 0.0f, 22.0f);
				Shake(6.0f, 0.5f);
				Hurt(3.0f);
				Sound("common/bodydrop2.wav", 1.0f);
				Caption("You tripped over your own shoelaces", 1.8f);
			}
			// Lies on the floor for a moment
			if (r.f[2] > 0.0f && r.t < r.f[2] - 2.0f)
			{
				gFrame.height = -30.0f * sinf((r.t - r.f[2] + 3.0f) * 3.1416f);
				gFrame.forward_scale = gFrame.side_scale = 0.1f;
			}
		} });

	add({ "whackacrab", "Whack-a-Crab", CAT_ENTITY, 30.0f, 0, { "Slow crabs", "Fast crabs" },
		[](Run_t &r)
		{
			// i[0] hits, i[1] crabs so far, i[2] the last buttons, f[0] when this one came
			const float up = r.v ? 1.3f : 2.1f;
			if (r.first)
			{
				r.i[2] = Me()->v.button;
				r.f[0] = -10.0f;
				Caption("Hit the crabs! Shoot, or just swing at them", 3.0f);
			}
			if (r.t > r.f[0] + up + 0.3f && r.Left() > 2.5f)
			{
				r.f[0] = r.t;
				r.i[1]++;
				r.i[3] = 0;
				r.p[0] = FloorAt(Random(-32.0f, 32.0f), Random(70.0f, 150.0f));
				SoundAt("headcrab/hc_alert1.wav", r.p[0], 0.7f);
			}

			const float lt = r.t - r.f[0];
			const float out = r.i[3] ? 0.0f : Clamp01(min(lt, up - lt) * 6.0f);
			const Vector at = r.p[0] + Vector(0.0f, 0.0f, out * 20.0f - 20.0f);
			const int pressed = Pressed(r.i[2]);
			if (out > 0.0f)
			{
				Phantom(0, "models/props/blandat/headcrab.mdl", at, Vector(0.0f, YawTo(at, Eyes()), 0.0f), "idle2");
				Light(0, r.p[0] + Vector(0.0f, 0.0f, 34.0f), 110.0f, Color(255, 200, 110));

				const Vector aim = at + Vector(0.0f, 0.0f, 8.0f) - Eyes();
				if ((Shots() || (pressed & IN_ATTACK)) && DotProduct(aim, Forward()) > 0.0f && CrossProduct(aim, Forward()).Length() < 20.0f)
				{
					r.i[0]++;
					r.i[3] = 1;
					SoundAt("headcrab/hc_die1.wav", at);
					for (int i = 0; i < 14; i++)
						Spark(at + Vector(0.0f, 0.0f, 10.0f), RandomDir() * 90.0f + Vector(0.0f, 0.0f, 70.0f), Color(250, 220, 90), 0.8f, true);
				}
			}

			if (r.Left() < 2.0f && !r.last && r.f[1] <= 0.0f)
			{
				r.f[1] = 1.0f;
				char text[64];
				const bool is_good = r.i[0] >= 6;
				snprintf(text, sizeof(text), is_good ? "%d crabs! You win a syringe" : "%d crabs. The crabs win", r.i[0]);
				Caption(text, 2.5f, 26);
				if (is_good)
					SpawnNear("weapon_syringe", Where::Front, 40.0f, 140.0f);
			}
			Draw2D(DrawWhack, r);
		} });

	add({ "musicalchairs", "Musical Chairs", CAT_ENTITY, 40.0f, 0, { "One chair", "The chair is afraid of you" },
		[](Run_t &r)
		{
			// i[0]: 0 for the music, 1 for the race, 2 for the end of the round. f[0] is when it changes.
			const char *chair = "models/props/mobler/ostol1.mdl";
			if (r.first)
			{
				r.f[0] = r.t + Random(3.0f, 5.0f);
				Caption("When the music stops, get to the chair", 3.0f);
			}

			if (r.i[0] == 0)
			{
				Loop("fear/fear_music.wav", 0.7f, 125);
				if (r.t > r.f[0])
				{
					SoundFx::StopLoops(r.event);
					r.i[0] = 1;
					r.f[0] = r.t + 5.0f;
					r.p[0] = DistantFloor(260.0f);
					SoundAt("debris/wood3.wav", r.p[0]);
					Caption("SIT!", 1.2f, 40);
				}
				return;
			}

			const float dist = FlatDistance(Feet(), r.p[0]);
			if (r.i[0] == 1)
			{
				if (r.v && dist < 160.0f)
				{
					const Vector away = (r.p[0] - Feet()) * (1.0f / max(dist, 1.0f));
					const Vector from = r.p[0] + Vector(0.0f, 0.0f, 20.0f);
					const Vector to = Trace(from, from + Vector(away.x, away.y, 0.0f) * (75.0f * r.dt + 16.0f)) - Vector(away.x, away.y, 0.0f) * 16.0f;
					r.p[0] = Vector(to.x, to.y, FloorBelow(to));
				}
				if (dist < 44.0f || r.t > r.f[0])
				{
					r.i[1] = dist < 44.0f;
					r.i[0] = 2;
					r.f[0] = r.t + 2.5f;
					r.i[1] ? Heal(8.0f) : Hurt(8.0f);
					Sound(r.i[1] ? "weapons/item_get.wav" : "common/wpn_denyselect.wav", 1.0f);
					Caption(r.i[1] ? "You got the chair! +8 health" : "Somebody else sat down. You are out", 2.0f, 26);
				}
			}
			else if (r.t > r.f[0])
			{
				r.i[0] = 0;
				r.f[0] = r.t + Random(3.0f, 5.5f);
				if (r.Left() < 11.0f)
					r.duration = r.t + 0.1f;
				return;
			}

			const float yaw = YawTo(r.p[0], Eyes());
			Phantom(0, chair, r.p[0] + Lift(chair), Vector(0.0f, yaw, 0.0f));
			Light(0, r.p[0] + Vector(0.0f, 0.0f, 70.0f), 190.0f, Color(255, 225, 150));
			// The one who was faster
			if (r.i[0] == 2 && !r.i[1])
				Phantom(1, "models/slower.mdl", r.p[0] + Lift("models/slower.mdl"), Vector(0.0f, yaw, 0.0f));
		} });
}
