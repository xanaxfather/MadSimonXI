#include "odd_internal.hpp"

#include "utils/ent_utils.hpp"

#include <deque>

using namespace Chaos;
using namespace U::Gfx;
using namespace Chaos::Fun;
using namespace Chaos::Odd;

//
// Jokes: offices, traffic rules, show business and monsters with a private life.
//

static const Color Paper(238, 234, 222), Pencil(40, 38, 36), Orange(255, 150, 40);

static int IndexOf(const edict_t *ent) { return U::Ent::IndexOf(ent); }

static void Sheet(float x, float y, float w, float h)
{
	Rect(x + 5.0f, y + 6.0f, w, h, Color(0, 0, 0), 0.35f);
	Rect(x, y, w, h, Paper, 0.97f);
	Outline(x, y, w, h, Color(150, 145, 130), 1.0f);
}

// On hold

static void DrawHold(const Run_t &r)
{
	char text[64];
	if (r.i[0] > 0)
		snprintf(text, sizeof(text), "You are number %d in the queue", r.i[0]);
	else
		snprintf(text, sizeof(text), r.v ? "Our office is now closed" : "Connected");
	Meter("YOUR CALL IS IMPORTANT", r.t / r.duration, Color(90, 170, 220), text);
}

// Parking ticket

static void DrawTicket(const Run_t &r)
{
	if (r.f[0] > 0.8f && r.t > r.f[1])
		Meter("NO PARKING", r.f[0] / 3.0f, Color(220, 50, 40), "Keep moving");
	if (r.t > r.f[1] || !r.i[0])
		return;
	const float y = Toward(-130.0f, 110.0f, (5.0f - (r.f[1] - r.t)) * 3.0f), x = Width() * 0.5f - 140.0f;
	char text[48];
	Sheet(x, y, 280.0f, 104.0f);
	Text(x + 16.0f, y + 12.0f, "PARKING TICKET", 20, Color(190, 30, 20));
	snprintf(text, sizeof(text), "Vehicle: Simon. Ticket no. %d", r.i[0]);
	Text(x + 16.0f, y + 42.0f, text, 15, Pencil);
	Text(x + 16.0f, y + 66.0f, r.v ? "Fine: 3 health and a wheel clamp" : "Fine: 3 health", 15, Pencil);
}

// Speed camera

static float ToKmh(float speed) { return speed / 39.0f * 3.6f; }

static void DrawSpeedSign(const Run_t &r)
{
	const float limit = r.v ? 110.0f : 200.0f, x = Width() - 96.0f, y = MeterTop("SPEED");
	char text[24];
	RoundRect(x, y, 66.0f, 66.0f, 33.0f, Color(205, 25, 20), 0.95f);
	RoundRect(x + 8.0f, y + 8.0f, 50.0f, 50.0f, 25.0f, Color(245, 245, 240), 1.0f);
	snprintf(text, sizeof(text), "%.0f", ToKmh(limit));
	Text(x + 33.0f - TextWidth(text, 24) / 2.0f, y + 19.0f, text, 24, Color(20, 20, 20));
	snprintf(text, sizeof(text), "You: %.0f km/h", ToKmh(Speed()));
	Text(x - TextWidth(text, 16) - 12.0f, y + 24.0f, text, 16, Speed() > limit ? Red : White);
}

// Apples

struct Apple_t
{
	Vector at;
	float speed, until;
};
static std::vector<Apple_t> s_apples;

// The mime

static void DrawMime(const Run_t &r)
{
	char text[48];
	snprintf(text, sizeof(text), "Knock with E: %d of 8", r.i[0]);
	Meter("INVISIBLE BOX", r.i[0] / 8.0f, Color(235, 235, 235), text);
}

// What monsters think, and who they are

static const char *const c_thoughts[] = { "Did I lock the sewer?", "My feet hurt", "I should call my mother", "Is it Friday yet?", "I used to be a dentist", "Act natural", "I miss my cat",
	"Why do they always run?", "Raaah. No, too much", "I wonder what is for lunch", "This is not my first choice of job", "Left foot. Right foot", "Nobody asks how I am" };
static const char *const c_about_you[] = { "Nice jacket", "He looks tired", "Is that the new Simon?", "He smells like fear. And soap", "I thought he would be taller", "Should I say hello?", "He never waves back",
	"Just a hug. That is all", "He owes me a phone battery", "I liked his first game better", "He has pretty eyes" };
static const char *const c_names[] = { "Greg", "Ingrid", "Big Steve", "Mrs. Olsson", "Kevin", "Sven-Erik", "Tina", "Bob from work", "Aunt Karin", "Dave", "Little Lars", "Patricia", "The other Greg" };
static const char *const c_jobs[] = { "Trainee", "Accountant", "Lead Screamer", "Here since 2012", "Team Building Manager", "Night shift", "Ask me about doors", "Union representative", "Unpaid intern", "Head of Hugs" };

static void DrawThoughts(const Run_t &r)
{
	int n = 0;
	for (auto ent : KnownMonsters(1100.0f))
	{
		if (n >= 5 || !IsSeen(ent))
			continue;
		n++;
		const unsigned pick = Hash(IndexOf(ent) + static_cast<int>(r.t / 4.5f) * 7, r.seed) >> 4;
		Bubble(Head(ent), r.v ? Pick(c_about_you, pick) : Pick(c_thoughts, pick));
	}
}

static void DrawNames(const Run_t &r)
{
	int n = 0;
	for (auto ent : KnownMonsters(1100.0f))
	{
		float x, y;
		if (n >= 6 || !IsSeen(ent) || !ToPage(Head(ent), x, y))
			continue;
		n++;
		const char *name = Pick(c_names, Hash(IndexOf(ent), r.seed) >> 4), *job = Pick(c_jobs, Hash(IndexOf(ent), r.seed + 5) >> 4);
		const float w = max(max(TextWidth(name, 20), r.v ? TextWidth(job, 13) : 0.0f) + 24.0f, 120.0f), h = r.v ? 70.0f : 54.0f;
		x = std::clamp(x - w / 2.0f, 8.0f, max(8.0f, Width() - w - 8.0f));
		y = std::clamp(y - h, 60.0f, 430.0f);
		Rect(x, y, w, h, Color(200, 30, 30), 0.95f);
		Rect(x + 4.0f, y + 20.0f, w - 8.0f, h - 24.0f, Color(250, 250, 250), 0.97f);
		Text(x + (w - TextWidth("HELLO, MY NAME IS", 11)) / 2.0f, y + 4.0f, "HELLO, MY NAME IS", 11, White);
		Text(x + (w - TextWidth(name, 20)) / 2.0f, y + 23.0f, name, 20, Color(20, 30, 90));
		if (r.v)
			Text(x + (w - TextWidth(job, 13)) / 2.0f, y + 48.0f, job, 13, Color(90, 90, 90));
	}
}

// Owl post

static const char *const c_letters[][3] =
{
	{ "Dear Simon,", "the cat is fine. Eat something green.", "Here is some medicine. Mom" },
	{ "Dear Simon,", "you have won nothing, but we think of you.", "Here is some health. The lottery" },
	{ "Dear neighbour,", "please scream more quietly after ten.", "Health enclosed. Apartment 4" },
	{ "SIMON!!!", "YOU LEFT THE LIGHT ON IN THE SEWER", "THIS IS COMING OUT OF YOUR HEALTH" },
	{ "TO WHOM IT MAY CONCERN,", "YOUR LIBRARY BOOK IS NINE YEARS LATE", "WE KNOW WHERE YOU WALK" },
};

static void DrawLetter(const Run_t &r)
{
	if (r.t < 2.6f)
		return;
	const float x = Width() * 0.5f - 210.0f, y = Toward(-170.0f, 130.0f, (r.t - 2.6f) * 2.0f);
	Sheet(x, y, 420.0f, 138.0f);
	Rect(x + 360.0f, y + 12.0f, 46.0f, 34.0f, Color(150, 40, 40), 0.8f); // The stamp
	for (int i = 0; i < 3; i++)
		Text(x + 24.0f, y + 24.0f + i * 34.0f, c_letters[r.i[0]][i], 19, r.v ? Color(160, 20, 20) : Pencil);
}

// Karaoke. The words are our own.

static const char *const c_songs[][6] =
{
	{ "Ooh, the lamp is out again", "And there's something in the hall", "I have walked this street since ten", "And I've met no one at all", "Baby, hold my flashlight tight", "It will be a long, long night" },
	{ "BLOOD AND RUST AND FLUORESCENT LIGHT", "THE ELEVATOR NEVER CAME", "I FOUGHT A CHAIR, I LOST THE FIGHT", "THE CHAIR DOES NOT REMEMBER MY NAME", "SCREAM IF YOU HAVE LOST YOUR KEYS", "SCREAM IF YOU HAVE HURT YOUR KNEES" },
};
constexpr float SongLine = 3.6f;

static void DrawKaraoke(const Run_t &r)
{
	const int line = static_cast<int>(r.t / SongLine);
	if (line >= 6)
	{
		char text[64];
		snprintf(text, sizeof(text), "SCORE: %d", r.i[0]);
		Centered(text, 200.0f, 44, Orange);
		Centered(r.i[0] > 70 ? "A star is born" : r.i[0] > 35 ? "The neighbours opened a window" : "The neighbours have moved away", 256.0f, 20, White);
		return;
	}
	const char *words = c_songs[r.v][line];
	const int length = static_cast<int>(strlen(words));
	const int sung = std::clamp(static_cast<int>(fmodf(r.t, SongLine) / (SongLine - 0.5f) * length), 0, length);
	const std::string part(words, sung);
	const int size = 30;
	const float w = TextWidth(words, size), x = (Width() - w) / 2.0f, y = 400.0f, head = TextWidth(part.c_str(), size);
	Rect(x - 20.0f, y - 30.0f, w + 40.0f, 84.0f, Color(0, 0, 0), 0.5f);
	Text(x, y, words, size, White);
	Text(x, y, part.c_str(), size, Color(255, 90, 190));
	const float hop = fabsf(sinf(r.t * 5.0f)) * 14.0f;
	RoundRect(x + head - 5.0f, y - 14.0f - hop, 10.0f, 10.0f, 5.0f, Color(255, 220, 60), 1.0f);
	if (line + 1 < 6)
		Centered(c_songs[r.v][line + 1], y + 38.0f, 15, Dim);
}

// Paperwork

static void DrawForms(const Run_t &r)
{
	const int most = r.v ? 12 : 5;
	const int left = most - r.i[0];
	if (left <= 0)
		return;
	const float x = Width() * 0.5f - 190.0f, y = 130.0f;
	for (int i = min(left - 1, 4); i >= 1; i--)
		Sheet(x + i * 7.0f, y - i * 5.0f, 380.0f, 300.0f);
	Sheet(x, y, 380.0f, 300.0f);
	char text[64];
	snprintf(text, sizeof(text), "FORM %dB", 27 + r.i[0]);
	Text(x + 20.0f, y + 16.0f, text, 24, Pencil);
	static const char *const c_forms[] = { "Permission to be afraid", "Request for one flashlight battery", "Complaint about the last form", "Proof that you are Simon", "Consent to loud noises", "Application for a way out" };
	Text(x + 20.0f, y + 52.0f, Pick(c_forms, r.seed + r.i[0]), 17, Pencil);
	for (int i = 0; i < 6; i++)
		Rect(x + 20.0f, y + 92.0f + i * 20.0f, i % 3 == 2 ? 210.0f : 336.0f, 2.0f, Color(150, 148, 140), 0.9f);
	Text(x + 20.0f, y + 232.0f, "x", 20, Color(190, 30, 20));
	Rect(x + 36.0f, y + 252.0f, 170.0f, 2.0f, Pencil, 1.0f);
	snprintf(text, sizeof(text), "E to sign. %d left", left);
	Text(x + 220.0f, y + 236.0f, text, 16, Color(190, 30, 20));
}

// Cookies

static void DrawCookies(const Run_t &r)
{
	if (r.i[2])
		return;
	const int asked = r.i[0];
	static const char *const c_questions[] = { "We and our %d partners value your privacy.", "Are you sure? Our %d partners are sad now.", "%d new partners would like to change your mind.", "Please. Our %d partners have families.", "Fine. %d partners will remember this." };
	char text[96];
	snprintf(text, sizeof(text), Pick(c_questions, asked), 1204 + asked * 377);
	const float w = 660.0f, x = (Width() - w) / 2.0f, y = Toward(520.0f, 372.0f, (r.t - r.f[0]) * 5.0f);
	SetOpacity(Clamp01((r.t - r.f[0]) * 6.0f));
	Rect(x, y, w, 112.0f, Color(250, 250, 250), 0.97f);
	Outline(x, y, w, 112.0f, Color(120, 120, 120), 1.0f);
	Text(x + 20.0f, y + 16.0f, text, 18, Color(20, 20, 20));
	Text(x + 20.0f, y + 42.0f, "We use cookies to know where you hide.", 13, Color(110, 110, 110));
	// The one that they want is big and green.
	Rect(x + 20.0f, y + 66.0f, 300.0f, 34.0f, Color(30, 150, 70), 1.0f);
	Text(x + 92.0f, y + 74.0f, "ACCEPT ALL (jump)", 16, White);
	Text(x + 470.0f, y + 78.0f, "reject (crouch)", 11, Color(160, 160, 160));
	SetOpacity(1.0f);
}

// Airline

static bool IsBelted(const Run_t &r) { return (r.t > 5.0f && r.t < 11.0f) || (r.t > 17.0f && r.t < 23.0f); }

static void DrawBelt(const Run_t &r)
{
	const bool is_on = IsBelted(r);
	const float w = 250.0f, x = (Width() - w) / 2.0f, y = 112.0f;
	RoundRect(x, y, w, 40.0f, 8.0f, Color(20, 20, 24), 0.9f);
	const char *text = is_on ? "FASTEN SEAT BELT" : "no smoking";
	Text(x + (w - TextWidth(text, 20)) / 2.0f, y + 9.0f, text, 20, is_on ? Orange : Color(90, 86, 80));
}

// Pocket pet

static void DrawPet(const Run_t &r)
{
	// i[0] what it needs (0 nothing), i[1] good, i[2] bad, f[0] when it began to need it
	static const unsigned char c_awake[] = { 0x3C, 0x7E, 0xDB, 0xFF, 0xFF, 0xC3, 0x7E, 0x24 };
	static const unsigned char c_sad[] = { 0x3C, 0x7E, 0xDB, 0xFF, 0xE7, 0xDB, 0x7E, 0x24 };
	static const unsigned char c_dead[] = { 0x18, 0x18, 0x7E, 0x7E, 0x18, 0x18, 0x18, 0xFF };
	const float x = 34.0f, y = 168.0f;
	RoundRect(x, y, 176.0f, 200.0f, 40.0f, r.v ? Color(70, 60, 120) : Color(230, 110, 160), 0.97f);
	Rect(x + 22.0f, y + 28.0f, 132.0f, 116.0f, Color(168, 184, 140), 1.0f);
	Outline(x + 22.0f, y + 28.0f, 132.0f, 116.0f, Color(40, 40, 40), 1.0f);
	const unsigned char *rows = r.i[2] >= 3 ? c_dead : r.i[0] ? c_sad : c_awake;
	const float hop = r.i[2] >= 3 ? 0.0f : floorf(fabsf(sinf(r.t * (r.i[0] ? 5.0f : 2.0f))) * 2.0f) * 6.0f;
	for (int row = 0; row < 8; row++)
	{
		for (int column = 0; column < 8; column++)
		{
			if (rows[row] & 0x80 >> column)
				Rect(x + 60.0f + column * 7.0f, y + 64.0f - hop + row * 7.0f, 6.5f, 6.5f, Color(30, 40, 24), 1.0f);
		}
	}
	static const char *const c_needs[] = { "It is happy", "Hungry! Press E", "Bored! Jump", "Sleepy! Crouch" };
	const char *text = r.i[2] >= 3 ? "It ran away" : c_needs[r.i[0]];
	Text(x + 88.0f - TextWidth(text, 13) / 2.0f, y + 124.0f, text, 13, Color(30, 40, 24));
	for (int i = 0; i < 3; i++)
		RoundRect(x + 46.0f + i * 32.0f, y + 158.0f, 18.0f, 18.0f, 9.0f, r.i[2] > i ? Color(200, 30, 30) : Color(250, 240, 200), 1.0f);
}

// Staring contest

static void DrawStare(const Run_t &r)
{
	Meter("DO NOT LOOK AWAY", r.f[0] / 9.0f, Color(235, 235, 235), r.i[0] ? "" : "It has not blinked yet");
}

// Sitcom

static void DrawSitcom(const Run_t &r)
{
	if (r.t < 3.6f)
	{
		const float a = Clamp01(min(r.t * 2.0f, (3.6f - r.t) * 2.0f));
		SetOpacity(a);
		Centered("EVERYBODY HATES SIMON", 220.0f, 46, Color(255, 215, 60), true);
		Centered("filmed in front of a live audience", 284.0f, 18, White);
		SetOpacity(1.0f);
	}
	if (r.v && r.t > 9.0f && r.t < 15.0f)
		Bubble(r.p[0] + Up * 84.0f, "Special guest star!");
}

// Magic ball

static const char *const c_answers[] = { "Yes", "No", "Ask the owl", "Behind you", "Only on Tuesdays", "Yes, but louder", "My lawyer says no", "It is complicated", "Try the other door", "You do not want to know", "Certainly. Maybe" };
static const char *const c_refusals[] = { "No", "No.", "Still no", "No, and stop shaking me", "Absolutely not", "Nej", "The answer is no", "N o" };

static void DrawBall(const Run_t &r)
{
	const float shake = Clamp01(1.0f - (r.t - r.f[0]) * 1.4f) * 9.0f;
	const float x = 36.0f + sinf(r.t * 60.0f) * shake, y = 168.0f + cosf(r.t * 47.0f) * shake;
	RoundRect(x, y, 190.0f, 190.0f, 95.0f, Color(10, 10, 12), 0.98f);
	RoundRect(x + 40.0f, y + 40.0f, 110.0f, 110.0f, 55.0f, Color(20, 26, 90), 1.0f);
	if (r.i[0] && r.t - r.f[0] > 0.7f)
	{
		const char *text = r.v ? Pick(c_refusals, r.i[0] - 1) : Pick(c_answers, Hash(r.seed, r.i[0]) >> 4);
		Text(x + 95.0f - TextWidth(text, 14) / 2.0f, y + 87.0f, text, 14, Color(200, 215, 255));
	}
	else if (!r.i[0])
		Text(x + 95.0f - TextWidth("8", 44) / 2.0f, y + 66.0f, "8", 44, White);
	Text(x + 95.0f - TextWidth("E: ask it something", 14) / 2.0f, y + 198.0f, "E: ask it something", 14, Dim);
}

// Wanted

static void DrawWanted(const Run_t &r)
{
	const float x = Width() - 250.0f, y = MeterTop("WANTED");
	Text(x, y, "WANTED", 16, White);
	for (int i = 0; i < 5; i++)
	{
		const bool is_lit = i < r.i[0], is_leaving = is_lit && i == r.i[0] - 1 && r.f[0] > 2.5f && fmodf(r.t, 0.5f) < 0.25f;
		Text(x + i * 30.0f, y + 20.0f, "*", 44, is_lit && !is_leaving ? Color(255, 205, 60) : Color(70, 68, 64));
	}
}

// The boss key

static void DrawSpreadsheet(const Run_t &r)
{
	const float w = Width();
	Rect(0.0f, 0.0f, w, Height, Color(255, 255, 255), 1.0f);
	Rect(0.0f, 0.0f, w, 34.0f, Color(33, 115, 70), 1.0f);
	Text(16.0f, 8.0f, "quarterly_report_final_FINAL_2.xlsx", 15, White);
	Rect(0.0f, 34.0f, w, 46.0f, Color(243, 243, 243), 1.0f);
	static const char *const c_tabs[] = { "File", "Home", "Insert", "Formulas", "Data", "Panic", "Help" };
	for (int i = 0; i < 7; i++)
		Text(20.0f + i * 92.0f, 48.0f, c_tabs[i], 15, Color(60, 60, 60));

	static const char *const c_head[] = { "Name", "Department", "Steps", "Screams", "Doors", "Mood", "Bonus" };
	static const char *const c_rows[] = { "Henriksson, S.", "Slower, G.", "Faster, K.", "Child, A.", "Woman, Crazy", "Sawer, P.", "Crab, H.", "TOTAL" };
	static const char *const c_places[] = { "Running", "Hallways", "Hallways", "Ceilings", "Forest", "Tools", "Soap", "" };
	static const char *const c_moods[] = { "Tired", "Slow", "Fast", "Laughing", "Crazy", "Loud", "Round", "See above" };
	const float cell = (w - 60.0f) / 7.0f;
	for (int row = 0; row < 20; row++)
	{
		const float y = 90.0f + row * 30.0f;
		Rect(0.0f, y, w, 1.0f, Color(212, 212, 212), 1.0f);
		char text[32];
		snprintf(text, sizeof(text), "%d", row + 1);
		Text(18.0f, y + 7.0f, text, 13, Color(120, 120, 120));
		if (row > 8)
			continue;
		for (int column = 0; column < 7; column++)
		{
			const float x = 68.0f + column * cell;
			if (row == 0)
			{
				Rect(x - 8.0f, y + 1.0f, cell, 29.0f, Color(226, 239, 218), 1.0f);
				Text(x, y + 7.0f, c_head[column], 15, Color(20, 20, 20));
				continue;
			}
			const unsigned number = Hash(row * 7 + column, r.seed) % 900;
			snprintf(text, sizeof(text), row == 1 && column == 2 ? "%.0f" : "%u", number);
			if (row == 1 && column == 3)
				snprintf(text, sizeof(text), "%.0f", Me()->v.health);
			else if (column == 6)
				snprintf(text, sizeof(text), row == 8 ? "0 kr" : "#DIV/0!");
			else if (column != 0 && column != 1 && column != 5)
				snprintf(text, sizeof(text), "%u", number);
			const char *shown = column == 0 ? c_rows[row - 1] : column == 1 ? c_places[row - 1] : column == 5 ? c_moods[row - 1] : text;
			Text(x, y + 7.0f, shown, 15, column == 6 && row < 8 ? Color(190, 30, 20) : Color(20, 20, 20));
		}
	}
	for (int column = 0; column < 8; column++)
		Rect(60.0f + column * cell, 90.0f, 1.0f, 600.0f, Color(212, 212, 212), 1.0f);
	const int row = 1 + static_cast<int>(r.t * 1.4f) % 8, column = static_cast<int>(r.t * 0.9f) % 7;
	Outline(60.0f + column * cell, 90.0f + row * 30.0f, cell, 30.0f, Color(33, 115, 70), 1.0f);
	if (r.t > 5.2f)
	{
		SystemWindow(w * 0.5f - 190.0f, 280.0f, 380.0f, 140.0f, "Boss key");
		Text(w * 0.5f - 166.0f, 330.0f, "The boss has left the room. Back to the game?", 15, Color(20, 20, 20));
		Button(w * 0.5f + 60.0f, 374.0f, 110.0f, "Quickly", r.t > 6.2f);
	}
}

// Mobile game

static void DrawEnergy(const Run_t &r)
{
	const float w = 400.0f, x = (Width() - w) / 2.0f, y = 108.0f;
	RoundRect(x, y, w, 44.0f, 22.0f, Color(40, 30, 80), 0.92f);
	RoundOutline(x, y, w, 44.0f, 22.0f, Color(255, 205, 60), 0.9f);
	for (int i = 0; i < 10; i++)
		RoundRect(x + 78.0f + i * 29.0f, y + 12.0f, 23.0f, 20.0f, 5.0f, r.f[0] > i ? Color(255, 205, 60) : Color(80, 70, 120), 1.0f);
	Text(x + 16.0f, y + 13.0f, "ENERGY", 14, White);
	if (r.f[0] < 1.0f)
		Centered("Out of energy! Wait, or buy a Starter Pack", y + 54.0f, 20, Color(255, 205, 60));
	if (r.v)
	{
		static const char *const c_offers[] = { "ONE TIME OFFER! 80 gems for 99,99", "BEST VALUE! A door for 499 gems", "LAST CHANCE! (There will be others)", "VIP Simon: 10% less fear", "Your friend Greg sent you 1 energy" };
		const float ox = Width() - 300.0f, oy = MeterTop("OFFER");
		RoundRect(ox, oy, 270.0f, 52.0f, 10.0f, Color(200, 40, 110), 0.95f);
		Text(ox + 14.0f, oy + 17.0f, Pick(c_offers, static_cast<int>(r.t / 4.0f) + r.seed), 14, White);
	}
}

// Reviews

struct Review_t
{
	const char *hours, *first, *second;
	bool is_good;
};
static const Review_t c_reviews[] =
{
	{ "0.3 hrs on record", "Simon walked into a wall.", "The wall was the best part.", false },
	{ "1,204 hrs on record", "Haven't played it much,", "but it seems fine.", true },
	{ "2.1 hrs on record", "My flashlight works better", "than this protagonist.", false },
	{ "14 hrs on record", "Great walking. Would watch", "this Simon be lost again.", true },
	{ "0.1 hrs on record", "Too dark. Turned the", "monitor on. Still too dark.", false },
	{ "66 hrs on record", "I am one of the monsters.", "He is very rude to us.", false },
	{ "5.5 hrs on record", "Bought it for the doors.", "The doors were locked.", false },
};

static void DrawReview(const Run_t &r)
{
	const int n = static_cast<int>(r.t / 5.0f);
	const Review_t *review = nullptr;
	for (int i = 0; i < 7 && !review; i++)
	{
		auto &&next = Pick(c_reviews, r.seed + n * (r.v ? 2 : 1) + i);
		if (!r.v || !next.is_good)
			review = &next;
	}
	const float x = Toward(-400.0f, 30.0f, fmodf(r.t, 5.0f) * 3.0f), y = 170.0f;
	Rect(x, y, 330.0f, 150.0f, Color(22, 32, 45), 0.96f);
	Rect(x, y, 330.0f, 46.0f, Color(12, 20, 30), 0.96f);
	const Color color = review->is_good ? Color(80, 160, 240) : Color(200, 70, 50);
	Rect(x + 10.0f, y + 8.0f, 30.0f, 30.0f, color, 1.0f);
	Rect(x + 17.0f, y + (review->is_good ? 20.0f : 13.0f), 16.0f, 12.0f, White, 1.0f);
	Rect(x + 22.0f, y + (review->is_good ? 12.0f : 24.0f), 6.0f, 10.0f, White, 1.0f);
	Text(x + 52.0f, y + 7.0f, review->is_good ? "Recommended" : "Not Recommended", 17, White);
	Text(x + 52.0f, y + 28.0f, review->hours, 12, Dim);
	Text(x + 14.0f, y + 62.0f, review->first, 17, Normal);
	Text(x + 14.0f, y + 86.0f, review->second, 17, Normal);
	char text[64];
	snprintf(text, sizeof(text), "%u people found this review funny", 12 + Hash(n, r.seed) % 900);
	Text(x + 14.0f, y + 122.0f, text, 12, Dim);
}

// Bad translation

static const char *const c_translated[][7] =
{
	{ "Push E for make the door open", "Your light is need of a battery", "Be warning: it is a monster", "You are having good health", "Please to not fall down the hole", "The key is for other door", "Simon says: I am afraid also" },
	{ "Squeeze the letter. The wall is embarrassed", "The lamp is hungry for small cylinders", "Attention! An unpleasant uncle", "Your body is a delicious percent", "The floor has resigned", "This metal finger belongs to a different rectangle", "The trousers of night are long" },
};

static void DrawTranslated(const Run_t &r)
{
	const float lt = fmodf(r.t, 4.0f);
	if (lt > 3.3f)
		return;
	const char *text = Pick(c_translated[r.v], static_cast<int>(r.t / 4.0f) + r.seed);
	const float w = TextWidth(text, 22) + 40.0f;
	Rect((Width() - w) / 2.0f, 420.0f, w, 42.0f, Color(0, 0, 0), 0.6f);
	Centered(text, 429.0f, 22, White);
}

// Text adventure

static std::deque<std::string> s_lines;

static void DrawAdventure(const Run_t &r)
{
	const float x = 28.0f, y = 150.0f;
	Rect(x, y, 440.0f, 262.0f, Color(0, 8, 0), 0.9f);
	Outline(x, y, 440.0f, 262.0f, Color(40, 120, 50), 0.8f);
	float top = y + 12.0f;
	for (auto &&line : s_lines)
	{
		Text(x + 14.0f, top, line.c_str(), 15, line[0] == '>' ? Color(190, 255, 190) : Color(70, 220, 90));
		top += 22.0f;
	}
	if (fmodf(r.t, 0.8f) < 0.4f)
		Rect(x + 14.0f, min(top + 3.0f, y + 246.0f), 9.0f, 14.0f, Color(70, 220, 90), 1.0f);
}

static void Write(const std::string &line)
{
	s_lines.push_back(line);
	while (s_lines.size() > 11)
		s_lines.pop_front();
}

static const char *Compass(float yaw)
{
	static const char *const c_ways[] = { "EAST", "NORTH", "WEST", "SOUTH" };
	return c_ways[static_cast<int>(floorf((yaw + 45.0f) / 90.0f) + 8.0f) % 4];
}

// Web diagnosis

static const char *const c_symptoms[] = { "walking alone at night", "sweaty hands", "hearing footsteps", "talking to a phone", "seeing twitching people" };
static const char *const c_harmless[] = { "Possible cause: night", "Possible cause: hands", "Possible cause: feet", "Possible cause: loneliness", "Possible cause: a cold" };
static const char *const c_serious[] = { "You have 3 days left", "You have 2 days left", "You have no legs", "You are a horse", "You have a cold" };

static void DrawDiagnosis(const Run_t &r)
{
	const int step = min(static_cast<int>(r.t / 4.2f), 4);
	const float lt = r.t - step * 4.2f, x = 30.0f, y = 168.0f;
	SystemWindow(x, y, 380.0f, 190.0f, "DoctorWeb - what is wrong with me");
	const std::string typed = std::string(c_symptoms[step]).substr(0, static_cast<size_t>(max(lt, 0.0f) * 20.0f));
	Rect(x + 16.0f, y + 44.0f, 348.0f, 32.0f, Color(255, 255, 255), 1.0f);
	Outline(x + 16.0f, y + 44.0f, 348.0f, 32.0f, Color(0, 120, 215), 1.0f);
	Text(x + 26.0f, y + 51.0f, typed.c_str(), 16, Color(20, 20, 20));
	if (lt > 1.8f)
	{
		Text(x + 18.0f, y + 92.0f, r.v ? c_serious[step] : c_harmless[step], 20, step < 4 ? Color(190, 30, 20) : Color(20, 120, 50));
		Text(x + 18.0f, y + 124.0f, step < 4 ? "9 out of 10 doctors are worried." : "Drink some tea. +15 health", 15, Color(70, 70, 70));
		Text(x + 18.0f, y + 150.0f, "Related: is it normal to have a spine?", 13, Color(0, 90, 200));
	}
}

// Introductions

static const char *const c_titles[] = { "THE ACCOUNTANT", "GRANDMA'S REGRET", "MISTER ELBOWS", "THE LAST BUS DRIVER", "LADY STAIRCASE", "THE UNPAID INTERN", "SAD KENNETH", "THE PLUMBER'S SHADOW" };
static const char *const c_talents[] = { "hits hard, cries harder", "never returns a pen", "knows your address", "afraid of pigeons", "two weeks before retirement", "has read none of the reviews", "allergic to light" };
static const char *const c_confessions[] = { "\"I am not here to make friends.\"", "\"Simon said WHAT about me?\"", "\"I just think he is fake, you know?\"", "\"This corridor is not big enough for us.\"", "\"I did it all for my kids.\"", "\"I came here to win.\"" };

static void DrawIntroduction(const Run_t &r)
{
	const float since = r.t - r.f[0];
	if (!r.i[0] || since > 2.6f)
		return;
	const float in = Clamp01(min(since * 5.0f, (2.6f - since) * 4.0f)), y = 340.0f;
	const unsigned pick = Hash(r.i[0], r.seed) >> 4;
	SetOpacity(in);
	if (r.v == 0)
	{
		Rect(0.0f, y, Width(), 104.0f, Color(150, 12, 8), 0.9f);
		SmearText(90.0f - (1.0f - in) * 200.0f, y + 12.0f, Pick(c_titles, pick), 48, White);
		Text(94.0f, y + 72.0f, Pick(c_talents, pick / 7), 19, Color(255, 220, 200));
	}
	else
	{
		Rect(70.0f, y, 560.0f, 78.0f, Color(240, 240, 240), 0.95f);
		Rect(70.0f, y, 10.0f, 78.0f, Color(220, 40, 120), 1.0f);
		char text[64];
		snprintf(text, sizeof(text), "%s, %u, monster", Pick(c_names, pick), 19 + pick % 60);
		Text(96.0f, y + 10.0f, text, 22, Color(20, 20, 20));
		Text(96.0f, y + 44.0f, Pick(c_confessions, pick / 7), 18, Color(80, 80, 80));
	}
	SetOpacity(1.0f);
}

// Selfie

static void DrawSelfie(const Run_t &r)
{
	const float h = 470.0f, w = 300.0f, x = (Width() - w) / 2.0f, y = 96.0f;
	RoundOutline(x, y, w, h, 26.0f, Color(20, 20, 22), 1.0f);
	RoundOutline(x - 1.0f, y - 1.0f, w + 2.0f, h + 2.0f, 27.0f, Color(200, 200, 205), 0.9f);
	char text[48];
	snprintf(text, sizeof(text), "%d likes", r.i[0]);
	Text(x + 18.0f, y + h - 64.0f, text, 18, White);
	static const char *const c_tags[] = { "#nofilter", "#stillalive", "#fogselfie", "#stockholm", "#whoisbehindme", "#jacketoftheday" };
	Text(x + 18.0f, y + h - 38.0f, Pick(c_tags, static_cast<int>(r.t / 4.0f) + r.seed), 16, Color(150, 200, 255));
	const float since = fmodf(r.t, 4.0f);
	if (since < 0.25f && r.t > 1.0f)
		Rect(x, y, w, h, White, 0.55f * (1.0f - since * 4.0f));
}

// Bananas

struct Peel_t
{
	Vector at;
	float turn;
};
static std::vector<Peel_t> s_peels;

// Protection money

static void DrawBribe(const Run_t &r)
{
	auto ent = r.refs.empty() ? nullptr : r.refs[0].Get();
	if (ent && IsMonster(ent) && !r.i[0])
		Bubble(Head(ent), r.v ? "20 health and we all retire (E)" : "8 health and I retire (E)");
}

static void AddOffice()
{
	auto add = [](Event_t event) { Events().push_back(std::move(event)); };

	add({ "onhold", "Your Call Is Important", CAT_SOUND, 26.0f, 0, { "Number 5 in the queue", "Number 812 in the queue" },
		[](Run_t &r)
		{
			// A little tune of phone tones, over and over
			static const char *const c_tune[] = { "phone/tone_five.wav", "phone/tone_six.wav", "phone/tone_eight.wav", "phone/tone_six.wav", "phone/tone_nine.wav", "phone/tone_eight.wav", "phone/tone_five.wav", "" };
			if (r.first)
				r.i[0] = r.v ? 812 : 5;
			if (r.Every(0.42f) && r.Left() > 3.0f)
			{
				if (const char *note = Pick(c_tune, r.i[1]++); *note)
					Sound(note, 0.25f);
			}
			const int place = r.v ? 812 - static_cast<int>(r.t / 6.0f) : 5 - static_cast<int>(r.t / 4.4f);
			if (place != r.i[0] && r.Left() > 3.0f)
			{
				static const char *const c_lines[] = { "Did you know that you can also scream online?", "All our staff are busy or missing", "Please stay on the line. Do not turn around", "Your call may be recorded by something in the wall" };
				Caption(Pick(c_lines, r.seed + place), 3.5f, 20);
				r.i[0] = max(place, 1);
			}
			if (r.Left() < 3.0f && !r.i[2]++)
			{
				r.i[0] = 0;
				Sound(r.v ? "phone/telephone_dial_tone.wav" : "phone/telephone_receiver_up.wav", 0.7f);
				if (!r.v)
					Heal(20.0f);
				Caption(r.v ? "Our office is now closed. Goodbye" : "\"Have you tried turning it off and on?\" +20 health", 3.0f);
			}
			Draw2D(DrawHold, r);
		} });

	add({ "paperwork", "Paperwork", CAT_BROKEN, 30.0f, USES_SPEED | IS_NASTY, { "Five forms", "In triplicate" },
		[](Run_t &r)
		{
			if (r.first)
				r.i[1] = Buttons();
			const int most = r.v ? 12 : 5;
			if (r.i[0] < most)
			{
				gFrame.forward_scale = gFrame.side_scale = 0.55f; // He reads while he walks
				if ((Pressed(r.i[1]) & IN_USE) && !r.last)
				{
					r.i[0]++;
					Sound("common/page_turn.wav", 0.8f, RandomInt(95, 115));
					if (r.i[0] == most)
					{
						Heal(5.0f);
						Caption("Approved! Your copy arrives in six to eight weeks. +5 health", 3.5f);
						r.duration = r.t + 0.5f;
					}
				}
			}
			Draw2D(DrawForms, r);
		} });

	add({ "cookies", "We Value Your Privacy", CAT_BROKEN, 30.0f, 0, { "1,204 partners", "They will not take no for an answer" },
		[](Run_t &r)
		{
			// i[0] how often he said no, i[2] that it is over, f[0] when they asked
			if (r.first)
				r.i[1] = Buttons();
			const int pressed = Pressed(r.i[1]);
			if (r.i[2] || r.last || r.t - r.f[0] < 0.5f)
				return Draw2D(DrawCookies, r);
			if (pressed & IN_JUMP)
			{
				r.i[2] = 1;
				r.duration = r.t + 3.5f;
				Sound("ui/buttonclick.wav", 0.8f);
				Caption("Thank you. We are behind you now", 3.5f);
			}
			else if (pressed & IN_DUCK)
			{
				r.f[0] = r.t;
				Sound("ui/buttonclick.wav", 0.8f, 80);
				if (++r.i[0] >= (r.v ? 5 : 2))
				{
					r.i[2] = 1;
					r.duration = r.t + 3.5f;
					Heal(10.0f);
					Caption("You have your privacy. Enjoy it alone. +10 health", 3.5f);
				}
			}
			Draw2D(DrawCookies, r);
		} });

	add({ "bosskey", "Boss Key", CAT_BROKEN, 7.0f, USES_SCREEN | USES_HUD | USES_KEYS | USES_TIME | USES_SOUND | IS_PRANK | IS_SOLO, { "Look busy" },
		[](Run_t &r)
		{
			gFrame.hide_hud = true;
			gFrame.timescale = 0.1f;
			Freeze();
			if (r.Every(0.9f) && r.t < 5.0f)
				Sound("buttons/keyboard_type.wav", 0.5f, RandomInt(95, 110));
			Draw2D(DrawSpreadsheet, r);
		} });

	add({ "diagnosis", "Web Diagnosis", CAT_HEALTH, 23.0f, 0, { "It is probably nothing", "It is probably everything" },
		[](Run_t &r)
		{
			const int step = static_cast<int>(r.t / 4.2f);
			if (step != r.i[0])
			{
				r.i[0] = step;
				Sound("buttons/keyboard_type.wav", 0.4f);
			}
			if (r.t > 4.2f * 4.0f + 1.9f && !r.i[1]++)
			{
				Heal(15.0f);
				Sound("player/go_to_heal.wav", 0.6f);
			}
			Draw2D(DrawDiagnosis, r);
		} });

	add({ "textadventure", "Text Adventure", CAT_BROKEN, 32.0f, 0, { "1983", "With a rude narrator" },
		[](Run_t &r)
		{
			// i[0] the last direction, i[1] how long ago the last line was, i[2] the buttons
			if (r.first)
			{
				s_lines.clear();
				Write("CRY OF FEAR, an interactive nightmare");
				Write("You are Simon. It is dark.");
				r.i[2] = Buttons();
				r.i[0] = -1;
			}
			const int pressed = Pressed(r.i[2]);
			if (pressed & IN_JUMP)
				Write("> JUMP");
			if (pressed & IN_USE)
			{
				Write("> USE THING");
				Write("You see no THING here.");
			}
			if (Shots())
				Write("> MAKE LOUD NOISE");

			const float yaw = Yaw();
			if (r.Every(3.5f) && r.Left() > 1.0f)
			{
				const Vector dir = Wish();
				char text[96];
				if (dir.Length() > 0.5f)
				{
					snprintf(text, sizeof(text), "> GO %s", Compass(atan2f(dir.y, dir.x) * 57.29578f));
					Write(text);
				}
				const auto monsters = KnownMonsters(900.0f);
				switch (r.i[1]++ % 4)
				{
				case 0:
					snprintf(text, sizeof(text), "You are facing %s.", Compass(yaw));
					break;
				case 1:
					if (monsters.empty())
						snprintf(text, sizeof(text), "You are alone. You think.");
					else
						snprintf(text, sizeof(text), "There is %s here. It has noticed you.", monsters.size() > 1 ? "a MONSTER, and another," : "a MONSTER");
					break;
				case 2:
					snprintf(text, sizeof(text), "You have %.0f HEALTH and one JACKET.", Me()->v.health);
					break;
				default:
					snprintf(text, sizeof(text), "%s", Trace(Eyes(), Eyes() + FlatForward() * 90.0f) == Eyes() + FlatForward() * 90.0f ? "There is an exit somewhere." : "There is a WALL. It is winning.");
				}
				Write(text);
				if (r.v)
				{
					static const char *const c_rude[] = { "Even a grue would be embarrassed.", "I have seen better heroes in manuals.", "Your score is 0 of 350.", "Your mother was right.", "Please stop touching things.", "I would have gone the other way." };
					Write(Pick(c_rude, r.seed + r.i[1]));
				}
				Sound("buttons/keyboard_type.wav", 0.25f, 120);
			}
			Draw2D(DrawAdventure, r);
		} });

	add({ "reviews", "User Reviews", CAT_BROKEN, 30.0f, 0, { "Mixed", "Overwhelmingly negative" },
		[](Run_t &r)
		{
			if (r.Every(5.0f))
				Sound("ui/buttonrollover.wav", 0.5f);
			Draw2D(DrawReview, r);
		} });

	add({ "translation", "Badly Translated", CAT_BROKEN, 28.0f, 0, { "Translated once", "Translated through nine languages" },
		[](Run_t &r) { Draw2D(DrawTranslated, r); } });

	add({ "mobilegame", "Mobile Game", CAT_BROKEN, 32.0f, USES_KEYS | IS_NASTY, { "Out of energy", "With special offers" },
		[](Run_t &r)
		{
			// f[0] is the energy. Jumps, shots and running use it up.
			if (r.first)
			{
				r.f[0] = 10.0f;
				r.i[1] = Buttons();
			}
			if (Pressed(r.i[1]) & IN_JUMP)
				r.f[0] -= 1.0f;
			r.f[0] -= Shots();
			r.f[0] = std::clamp(r.f[0] + r.dt * (Speed() > 190.0f ? -0.6f : 0.35f), 0.0f, 10.0f);
			if (r.f[0] < 1.0f)
				gFrame.release |= IN_JUMP | IN_ATTACK;
			Draw2D(DrawEnergy, r);
		} });
}

static void AddRules()
{
	auto add = [](Event_t event) { Events().push_back(std::move(event)); };

	add({ "parking", "Parking Ticket", CAT_MOVE, 32.0f, USES_SPEED | IS_NASTY, { "No stopping here", "Wheel clamps" },
		[](Run_t &r)
		{
			// f[0] is how long he stands still, f[1] when the ticket is over, i[0] how many
			r.f[0] = Speed() < 20.0f && r.t > r.f[1] ? r.f[0] + r.dt : 0.0f;
			if (r.first)
				Caption("No stopping between 00:00 and 24:00", 3.0f);
			if (r.f[0] > 3.0f && !r.last)
			{
				r.f[0] = 0.0f;
				r.f[1] = r.t + 5.0f;
				r.i[0]++;
				Hurt(3.0f);
				Sound("common/page_turn.wav", 1.0f);
				if (r.v)
					Sound("ambience/metallicdrop.wav", 0.8f);
			}
			if (r.v && r.t < r.f[1])
				gFrame.forward_scale = gFrame.side_scale = 0.3f;
			Draw2D(DrawTicket, r);
		} });

	add({ "speedcamera", "Speed Camera", CAT_MOVE, 32.0f, IS_NASTY, { "In town", "In front of a school" },
		[](Run_t &r)
		{
			// f[0] how long he is too fast, f[1] when the camera is ready again
			const float limit = r.v ? 110.0f : 200.0f;
			r.f[0] = Speed() > limit ? r.f[0] + r.dt : 0.0f;
			if (r.f[0] > 0.5f && r.t > r.f[1] && !r.last)
			{
				r.f[1] = r.t + 4.0f;
				Sound("weapons/camera/take_photo.wav", 0.9f);
				Light(0, Eyes() + Forward() * 50.0f, 420.0f, Color(255, 255, 255), 0.3f);
				Hurt(2.0f);
				char text[80];
				snprintf(text, sizeof(text), "%.0f km/h. Smile! Your fine is 2 health", ToKmh(Speed()));
				Caption(text, 2.5f);
			}
			Draw2D(DrawSpeedSign, r);
		} });

	add({ "reversing", "This Vehicle Is Reversing", CAT_SOUND, 32.0f, 0, { "With a warning light", "With somebody who helps" },
		[](Run_t &r)
		{
			if (r.first)
				Caption("Walk backwards. Safety first", 3.0f);
			if (!IsHeld(IN_BACK) || Speed() < 20.0f || r.last)
				return;
			if (fmodf(r.t, 0.9f) < 0.45f)
				Light(0, Eyes() - FlatForward() * 30.0f + Up * 16.0f, 190.0f, Orange);
			if (r.Every(0.9f))
			{
				Sound("phone/tone_nine.wav", 0.5f, 120);
				if (r.v && r.i[0]++ % 2 == 0)
				{
					static const char *const c_help[] = { "Keep coming", "Left a bit", "Your OTHER left", "You have plenty of room", "More... more...", "Stop. STOP!", "That was my car" };
					Caption(Pick(c_help, r.i[1]++), 1.6f, 20);
				}
			}
		} });

	add({ "wanted", "Wanted", CAT_SCARE, 40.0f, USES_SOUND | IS_FLASHING, { "Two stars", "Four stars" },
		[](Run_t &r)
		{
			// i[0] stars, f[0] how long he behaves. Each calm five seconds cost one.
			if (r.first)
			{
				r.i[0] = r.v ? 4 : 2;
				Caption("You are wanted. Walk, and do not shoot", 3.5f);
			}
			if (Shots())
			{
				r.i[0] = min(r.i[0] + 1, 5);
				r.f[0] = 0.0f;
			}
			r.f[0] = Speed() < 190.0f ? r.f[0] + r.dt : 0.0f;
			if (r.f[0] > 5.0f && r.i[0] > 0 && !r.last)
			{
				r.f[0] = 0.0f;
				if (--r.i[0] == 0)
				{
					Heal(15.0f);
					Sound("common/survival_timeplus.wav", 0.8f);
					Caption("They lost you. +15 health", 3.0f);
					r.duration = r.t + 3.0f;
				}
			}
			if (r.i[0] > 0 && !r.last)
			{
				Loop("ambience/police_radio_city.wav", 0.5f);
				const bool is_red = fmodf(r.t, 1.2f) < 0.6f;
				Light(0, Eyes() + Right() * (is_red ? -130.0f : 130.0f) + Up * 20.0f, 230.0f, is_red ? Color(255, 20, 20) : Color(30, 60, 255));
				if (r.i[0] >= 3)
				{
					const Vector spot = Feet() + Vector(cosf(r.t * 0.7f), sinf(r.t * 0.7f), 0.0f) * 60.0f;
					Light(1, spot + Up * 40.0f, 170.0f, Color(235, 240, 255));
					if (r.Every(3.5f) && r.t > 2.0f)
					{
						const Vector at = OnWall(300.0f);
						SoundAt("weapons/ric1.wav", at);
						Sparkle(at, Color(255, 220, 150), 14, 120.0f);
					}
				}
			}
			else
				SoundFx::StopLoops(r.event);
			Draw2D(DrawWanted, r);
		} });

	add({ "airline", "This Is Your Captain", CAT_CAMERA, 28.0f, USES_VIEW, { "A smooth flight", "Turbulence" },
		[](Run_t &r)
		{
			static const struct { float at; const char *text; } c_words[] =
			{
				{ 0.0f, "Good evening. We are flying at a height of zero metres" }, { 5.0f, "Please stay where you are while the sign is on" },
				{ 11.5f, "On your left you can see a wall" }, { 17.0f, "We are passing through some bad memories" }, { 24.0f, "We have arrived where we started. Thank you for flying with us" },
			};
			if (r.i[0] < 5 && r.t >= c_words[r.i[0]].at && !r.last)
			{
				Caption(c_words[r.i[0]].text, 4.0f, 20);
				if (++r.i[0] == 5)
					Heal(max(0.0f, 15.0f - r.i[1] * 5.0f));
				Sound("phone/tone_eight.wav", 0.4f, 70);
			}
			const bool is_on = IsBelted(r);
			r.f[0] += ((is_on ? 1.0f : 0.25f) - r.f[0]) * min(r.dt * 2.0f, 1.0f);
			const float shake = r.f[0] * (r.v ? 1.6f : 0.6f);
			gFrame.roll = (sinf(r.t * 1.1f) * 4.0f + sinf(r.t * 23.0f) * 0.4f) * shake;
			gFrame.pitch = (sinf(r.t * 0.8f) * 2.0f + sinf(r.t * 19.0f) * 0.4f) * shake;
			gFrame.height = sinf(r.t * 9.0f) * shake;
			Loop("ambience/truckwind.wav", 0.35f);

			// Who walks around now is thrown about.
			if (is_on && Speed() > 60.0f && r.t > r.f[1])
			{
				r.f[1] = r.t + 1.6f;
				r.i[1]++;
				Hurt(r.v ? 3.0f : 1.0f);
				Punch(Random(-10.0f, 10.0f), Random(-14.0f, 14.0f), Random(-12.0f, 12.0f));
				const Vector dir = RandomDir();
				Push(Vector(dir.x, dir.y, 0.0f) * 240.0f);
				Sound("debris/wood3.wav", 0.7f);
			}
			Draw2D(DrawBelt, r);
		} });

	add({ "mime", "The Mime", CAT_MOVE, 30.0f, USES_SPEED | IS_NASTY, { "An invisible box", "It is getting smaller" },
		[](Run_t &r)
		{
			// i[0] knocks, i[1] the buttons, p[0] the middle of the box
			if (r.first)
			{
				r.p[0] = Feet();
				r.i[1] = Buttons();
				Caption("There is nothing around you. You cannot get through it", 3.5f);
			}
			const float half = r.v ? max(80.0f - r.t * 2.0f, 34.0f) : 80.0f;
			const int pressed = Pressed(r.i[1]);
			auto &&v = Me()->v.velocity;
			Vector hand = Vector(0.0f, 0.0f, 0.0f);
			for (int axis = 0; axis < 2; axis++)
			{
				const float off = (&Me()->v.origin.x)[axis] - (&r.p[0].x)[axis];
				if (fabsf(off) < half)
					continue;
				(&v.x)[axis] = (off > 0.0f ? -1.0f : 1.0f) * max(40.0f, (fabsf(off) - half) * 9.0f);
				(&hand.x)[axis] = off > 0.0f ? 1.0f : -1.0f;
			}
			if (hand.Length() > 0.5f)
			{
				const Vector at = Eyes() + hand.Normalize() * 20.0f - Up * 5.0f;
				const Vector side = CrossProduct(hand.Normalize(), Up);
				for (float s : { -8.0f, 8.0f })
				{
					Disc(at + side * s, hand.Normalize() * -1.0f, 3.2f, White, White, 0.7f);
					for (int i = -2; i <= 2; i++)
						Strand(at + side * s, at + side * (s + i * 1.7f) + Up * (6.5f - abs(i) * 0.7f), 1.0f, White, 0.7f);
				}
			}
			if ((pressed & IN_USE) && !r.last)
			{
				Sound("debris/wood3.wav", 0.5f, 90 + r.i[0] * 6);
				Punch(1.5f, 0.0f, 0.0f);
				if (++r.i[0] >= 8)
				{
					Sound("weapons/melee_hit.wav", 0.8f, 130);
					Caption("The audience claps without a sound", 3.0f);
					r.duration = r.t;
				}
			}
			Draw2D(DrawMime, r);
		} });

	add({ "coyote", "Cartoon Physics", CAT_MOVE, 32.0f, USES_GRAVITY | IS_NICE, { "Until you look down", "Until you notice" },
		[](Run_t &r)
		{
			// f[0] is how long he hangs there, i[0] says that he knows it now
			if (r.first)
				Caption("You only fall if you look down", 3.0f);
			auto &&v = Me()->v;
			if (OnGround() || r.last)
			{
				r.f[0] = 0.0f;
				r.i[0] = 0;
				return;
			}
			if (r.i[0] || v.velocity.z > 0.0f)
				return;
			r.f[0] += r.dt;
			if (v.v_angle.x > 32.0f || r.f[0] > (r.v ? 1.8f : 6.0f))
			{
				r.i[0] = 1;
				Caption("Oh.", 1.2f, 30);
				Sound("player/water_jump.wav", 0.6f, 180);
				return;
			}
			v.velocity.z = 0.0f;
			v.flFallVelocity = 0.0f;
			gFrame.height = sinf(r.t * 11.0f) * 0.8f;
			if (r.Every(0.12f))
				Spark(Feet() + RandomDir() * 12.0f, Vector(0.0f, 0.0f, -30.0f), Color(220, 220, 220), 0.4f);
		} });
}

static void AddNeighbours()
{
	auto add = [](Event_t event) { Events().push_back(std::move(event)); };

	add({ "mindreader", "Mind Reader", CAT_MONSTER, 35.0f, NEEDS_MONSTER, { "What monsters think", "What they think of you" },
		[](Run_t &r) { Draw2D(DrawThoughts, r); } });

	add({ "nametags", "Hello, My Name Is", CAT_MONSTER, 40.0f, NEEDS_MONSTER, { "First names", "Name and job" },
		[](Run_t &r) { Draw2D(DrawNames, r); } });

	add({ "hats", "Hat Day", CAT_MONSTER, 40.0f, NEEDS_MONSTER, { "Safety first", "Flower pots", "Whatever they found" },
		[](Run_t &r)
		{
			static const char *const c_hats[] = { "models/props/fpsc/helmet_yellow.mdl", "models/props/inomhusd/blomma1.mdl", "models/props/inomhusd/saucepan.mdl", "models/props/blandat/bowling_ball.mdl",
				"models/props/fpsc/dirty_bucket.mdl", "models/props/inomhusd/shoes.mdl" };
			int slot = 0;
			for (auto ent : KnownMonsters(1500.0f))
			{
				if (slot >= 8 || r.last)
					break;
				const char *hat = r.v < 2 ? c_hats[r.v] : Pick(c_hats, Hash(IndexOf(ent), r.seed) >> 4);
				Phantom(slot++, hat, Head(ent) - Up * 6.0f + Lift(hat), Vector(sinf(r.t * 5.0f + slot) * 5.0f, ent->v.angles.y, 0.0f));
			}
		} });

	add({ "kites", "Kite Flying", CAT_MONSTER, 30.0f, USES_MODELS | NEEDS_MONSTER, { "A light breeze", "A strong wind" },
		[](Run_t &r)
		{
			// They only look like that: who hits what stands below hurts them as always.
			const float rise = Clamp01(min(r.t, r.Left()) * 0.7f);
			const float lift = (r.v ? 130.0f : 64.0f) * rise + sinf(r.t * 1.7f) * (r.v ? 16.0f : 7.0f) * rise;
			auto &&look = Look();
			look.lift = lift;
			look.tip = sinf(r.t * 1.3f) * (r.v ? 28.0f : 12.0f) * rise;
			look.z = 1.0f - 0.25f * rise;
			if (r.first)
				Caption("Hold on tight", 2.0f);
			const Vector hand = Eyes() + Forward() * 14.0f + Right() * 8.0f - Up * 11.0f;
			int n = 0;
			for (auto ent : KnownMonsters(1400.0f))
			{
				if (n++ >= 8 || r.last)
					break;
				Strand(hand, Middle(ent) + Up * lift, 0.8f, Color(225, 225, 215), 0.8f);
			}
			Loop("ambience/vind1.wav", 0.4f);
		} });

	add({ "bribe", "Early Retirement", CAT_MONSTER, 32.0f, NEEDS_MONSTER | IS_NICE, { "One at a time", "The whole department" },
		[](Run_t &r)
		{
			// The first of 'refs' is the one he can pay. i[0] says that all have been paid.
			if (r.first)
			{
				r.i[1] = Buttons();
				Caption("They are willing to talk about money", 3.0f);
			}
			const int pressed = Pressed(r.i[1]);
			if (r.last)
				return;
			if (r.i[0])
			{
				if (!r.Every(0.8f))
					return;
				for (auto ent : KnownMonsters(1200.0f))
				{
					if (IsBoss(ent))
						continue;
					Sparkle(Middle(ent), Color(255, 215, 90), 20, 90.0f);
					HurtMonster(ent, ent->v.health + 10.0f);
					return;
				}
				r.duration = r.t;
				return;
			}
			r.refs.clear();
			for (auto ent : KnownMonsters(330.0f))
			{
				if (IsBoss(ent) || !IsSeen(ent))
					continue;
				r.refs.push_back(ent);
				break;
			}
			const float price = r.v ? 20.0f : 8.0f;
			if ((pressed & IN_USE) && !r.refs.empty())
			{
				if (Me()->v.health <= price)
				{
					Caption("You cannot afford that", 2.0f);
					Sound("common/wpn_denyselect.wav", 0.7f);
				}
				else
				{
					Hurt(price);
					Sound("weapons/item_get.wav", 0.8f);
					auto ent = r.refs[0].Get();
					Sparkle(Middle(ent), Color(255, 215, 90), 20, 90.0f);
					HurtMonster(ent, ent->v.health + 10.0f);
					Caption(r.v ? "A pleasure doing business with you" : "It always wanted to open a small bakery", 3.0f);
					r.i[0] = r.v;
				}
			}
			Draw2D(DrawBribe, r);
		} });

	add({ "introductions", "Introducing...", CAT_MONSTER, 40.0f, USES_TIME | NEEDS_MONSTER, { "Like in an action film", "Like in a reality show" },
		[](Run_t &r)
		{
			// i[0] is the one that is shown, 'refs' are those that have been
			if (r.first)
				r.f[0] = -9.0f;
			if (r.t - r.f[0] > 3.4f && r.Left() > 3.0f && !r.last)
			{
				for (auto ent : KnownMonsters(1000.0f))
				{
					if (std::any_of(r.refs.begin(), r.refs.end(), [&](auto &&ref) { return ref.Get() == ent; }) || !IsSeen(ent))
						continue;
					r.refs.push_back(ent);
					r.i[0] = IndexOf(ent);
					r.f[0] = r.t;
					Sound(r.v ? "ambience/laugh2.wav" : "ambience/new_chapter.wav", 0.6f);
					break;
				}
			}
			if (r.i[0] && r.t - r.f[0] < 2.2f)
				gFrame.timescale = r.v ? 0.6f : 0.25f;
			Draw2D(DrawIntroduction, r);
		} });

	add({ "ola", "La Ola", CAT_ENTITY, 26.0f, 0, { "Just watch", "Join in" },
		[](Run_t &r)
		{
			static const char *const c_fans[] = { "models/stranger.mdl", "models/slower.mdl", "models/crazywoman.mdl", "models/faceless.mdl", "models/children.mdl" };
			constexpr int Fans = 12;
			static Vector s_fans[Fans];
			if (r.first)
			{
				for (int i = 0; i < Fans; i++)
					s_fans[i] = FloorAt(i * 360.0f / Fans, 230.0f);
				r.i[1] = Buttons();
				Caption(r.v ? "Jump when the wave passes in front of you" : "The crowd is on your side", 3.0f);
			}
			if (r.last)
				return;
			const float wave = fmodf(r.t * 0.35f, 1.0f);
			for (int i = 0; i < Fans; i++)
			{
				float off = fabsf(remainderf(wave - i / static_cast<float>(Fans), 1.0f));
				const float up = max(0.0f, cosf(off * 3.14159f * 4.0f)) * (off < 0.125f ? 30.0f : 0.0f);
				Phantom(i, Pick(c_fans, i * 3 + r.seed), s_fans[i] + Up * up, Vector(0.0f, YawTo(s_fans[i], Eyes()), 0.0f));
			}
			Light(0, Eyes() + Up * 30.0f, 380.0f, Color(200, 190, 160));
			Loop("ambience/city_ambientscape1.wav", 0.4f, 120);
			if (r.v && (Pressed(r.i[1]) & IN_JUMP))
			{
				// The one that he looks at
				int front = 0;
				for (int i = 1; i < Fans; i++)
				{
					if (DotProduct((s_fans[i] - Feet()).Normalize(), FlatForward()) > DotProduct((s_fans[front] - Feet()).Normalize(), FlatForward()))
						front = i;
				}
				if (fabsf(remainderf(wave - front / static_cast<float>(Fans), 1.0f)) < 0.14f)
				{
					Heal(6.0f);
					Sound("common/survival_timeplus.wav", 0.6f, 120);
					Caption("The crowd goes wild! +6 health", 1.8f);
				}
				else
					Caption("Too early. Or too late", 1.5f, 18);
			}
		} });
}

static void AddShowBusiness()
{
	auto add = [](Event_t event) { Events().push_back(std::move(event)); };

	add({ "apples", "Newton's Apples", CAT_WORLD, 28.0f, 0, { "Gravity was discovered today", "An apple a day" },
		[](Run_t &r)
		{
			if (r.first)
				s_apples.clear();
			if (r.Every(r.v ? 0.55f : 0.4f) && s_apples.size() < 16 && r.Left() > 2.0f)
			{
				const Vector over = Eyes() + Vector(Random(-90.0f, 90.0f), Random(-90.0f, 90.0f), 0.0f) * (RandomInt(0, 2) ? 1.0f : 0.1f);
				s_apples.push_back({ Trace(Eyes(), Vector(over.x, over.y, Eyes().z + 210.0f)) - Up * 10.0f, 0.0f, r.t + 4.0f });
			}
			std::erase_if(s_apples, [&](auto &&a)
				{
					a.speed += 700.0f * r.dt;
					const Vector to = a.at - Up * (a.speed * r.dt + 5.0f);
					const Vector hit = Trace(a.at, to);
					if (FlatDistance(a.at, Eyes()) < 15.0f && a.at.z < Eyes().z + 9.0f && a.at.z > Feet().z + 20.0f && a.speed > 60.0f)
					{
						r.v ? Heal(3.0f) : Hurt(1.0f);
						Punch(r.v ? 2.0f : 5.0f, Random(-3.0f, 3.0f), 0.0f);
						Sound("weapons/melee_hit.wav", 0.5f, 150);
						Sparkle(a.at, Color(230, 220, 180), 10, 70.0f);
						Caption(r.v ? "Crunch. +3 health" : Any({ "Ow", "Eureka!", "Gravity!", "Again?" }), 1.0f, 18);
						return true;
					}
					if (hit.z > to.z + 0.5f && a.speed > 0.0f)
					{
						a.at = hit + Up * 5.0f;
						a.speed = a.speed > 120.0f ? a.speed * -0.35f : 0.0f;
					}
					else
						a.at = to + Up * 5.0f;
					Ball(a.at, 5.0f, Color(200, 25, 20), 1.0f);
					Ball(a.at + Up * 1.5f - Right() * 1.5f, 1.4f, Color(255, 170, 160), 0.8f);
					Strand(a.at + Up * 4.0f, a.at + Up * 8.0f + Right(), 0.9f, Color(80, 50, 20));
					return r.t > a.until;
				});
		} });

	add({ "owlpost", "Owl Post", CAT_ENTITY, 13.0f, 0, { "A friendly letter", "An angry letter" },
		[](Run_t &r)
		{
			const char *owl = "models/props/utomhusd/owl.mdl";
			if (r.first)
			{
				r.p[0] = FloorAt(0.0f, 110.0f);
				r.i[0] = r.v ? 3 + RandomInt(0, 1) : RandomInt(0, 2);
			}
			const float in = Clamp01(r.t / 2.4f), out = Clamp01((r.t - 10.5f) / 2.0f);
			const float high = (1.0f - in) * (1.0f - in) * 190.0f + out * out * 240.0f;
			const Vector at = r.p[0] + Right() * ((1.0f - in) * 130.0f) + Up * (high + (in < 1.0f || out > 0.0f ? sinf(r.t * 16.0f) * 5.0f : 0.0f));
			Phantom(0, owl, at + Lift(owl), Vector(0.0f, YawTo(at, Eyes()), 0.0f), "centre");
			Light(0, at + Up * 30.0f, 120.0f, Color(255, 230, 180));
			if (r.t > 2.6f && !r.i[1]++)
			{
				Sound("common/page_turn.wav", 1.0f);
				if (r.v)
				{
					Hurt(4.0f);
					Shake(5.0f, 1.0f);
					Sound("slower/scream1.wav", 0.5f, 130);
				}
				else if (r.i[0] == 0 && CanSpawn("weapon_syringe"))
				{
					if (auto ent = SpawnAt("weapon_syringe", r.p[0] + Up * 20.0f))
						KeepSpawned(ent);
				}
				else
					Heal(15.0f);
			}
			Draw2D(DrawLetter, r);
		} });

	add({ "karaoke", "Karaoke Night", CAT_SOUND, SongLine * 6.0f + 4.0f, 0, { "A slow ballad", "Heavy metal" },
		[](Run_t &r)
		{
			// Every jump or E is a note, and nobody checks whether it was the right one.
			if (r.first)
			{
				r.i[1] = Buttons();
				r.i[0] = RandomInt(3, 12);
				Caption("Sing with E or jump", 3.0f);
			}
			const bool is_singing = r.t < SongLine * 6.0f;
			if ((Pressed(r.i[1]) & (IN_USE | IN_JUMP)) && is_singing)
			{
				r.i[0] = min(r.i[0] + RandomInt(4, 9), 99);
				Sound(r.v ? "slower/scream1.wav" : "ambience/gah.wav", 0.35f, RandomInt(70, 170));
			}
			static const char *const c_slow[] = { "phone/tone_one.wav", "phone/tone_five.wav", "phone/tone_eight.wav", "phone/tone_five.wav" };
			if (is_singing && r.Every(r.v ? 0.24f : 0.5f))
				Sound(r.v ? (r.i[2] % 2 ? "debris/concrete2.wav" : "phone/tone_one.wav") : c_slow[r.i[2] % 4], 0.22f, r.v ? 60 + (r.i[2] / 8 % 3) * 9 : 80 + (r.i[2] / 4 % 3) * 10), r.i[2]++;
			if (!is_singing && !r.i[3]++)
			{
				Heal(r.i[0] / 5.0f);
				Sound("common/survival_timeplus.wav", 0.8f);
			}
			Draw2D(DrawKaraoke, r);
		} });

	add({ "pocketpet", "Pocket Pet", CAT_SCARE, 40.0f, 0, { "An easy one", "A spoiled one" },
		[](Run_t &r)
		{
			// i[0] what it needs, i[1] good answers, i[2] bad ones, i[3] the buttons, f[0] when it asked, f[1] when it asks again
			if (r.first)
			{
				r.i[3] = Buttons();
				r.f[1] = 2.5f;
				Caption("It is yours now. Take care of it", 3.0f);
			}
			const int pressed = Pressed(r.i[3]);
			if (r.i[2] < 3 && !r.last && r.Left() > 3.0f)
			{
				static const int c_keys[] = { 0, IN_USE, IN_JUMP, IN_DUCK };
				if (!r.i[0] && r.t > r.f[1])
				{
					r.i[0] = RandomInt(1, 3);
					r.f[0] = r.t;
					Sound("phone/tone_nine.wav", 0.4f, 170);
				}
				else if (r.i[0] && (pressed & c_keys[r.i[0]]))
				{
					r.i[0] = 0;
					r.i[1]++;
					r.f[1] = r.t + (r.v ? 1.8f : 3.5f);
					Heal(4.0f);
					Sound("weapons/item_get.wav", 0.5f, 150);
				}
				else if (r.i[0] && r.t - r.f[0] > (r.v ? 3.0f : 4.5f))
				{
					r.i[0] = 0;
					r.f[1] = r.t + 2.0f;
					Sound("phone/tone_zero.wav", 0.5f, 60);
					if (++r.i[2] == 3)
					{
						Hurt(5.0f);
						r.duration = r.t + 5.0f;
						Caption("It has found a better home", 3.5f);
					}
				}
			}
			else if (r.i[2] < 3 && !r.last && !r.f[2])
			{
				r.f[2] = 1.0f;
				Heal(10.0f);
				Caption("It is all grown up and moves out. +10 health", 3.0f);
			}
			Draw2D(DrawPet, r);
		} });

	add({ "staring", "Staring Contest", CAT_SCARE, 30.0f, 0, { "With a child", "With a crazy woman" },
		[](Run_t &r)
		{
			// f[0] is how long he has looked, f[1] how near it is, i[0] says that it is over
			const char *model = r.v ? "models/crazywoman.mdl" : "models/children.mdl";
			if (r.first)
			{
				r.f[1] = 130.0f;
				r.f[2] = Yaw();
				r.p[0] = FloorAt(0.0f, r.f[1]);
			}
			if (r.i[0])
				return Draw2D(DrawStare, r);

			const Vector face = r.p[0] + Up * (r.v ? 62.0f : 42.0f);
			const bool is_looking = DotProduct((face - Eyes()).Normalize(), Forward()) > 0.93f;
			if (r.t > 1.5f && is_looking)
				r.f[0] += r.dt;
			else if (r.t > 1.5f)
			{
				// It comes closer while nobody looks.
				r.f[0] = max(r.f[0] - r.dt * 1.5f, 0.0f);
				const Vector to = Eyes() - r.p[0];
				if (to.Length2D() > 58.0f)
					r.p[0] = r.p[0] + Vector(to.x, to.y, 0.0f).Normalize() * (r.dt * 34.0f);
			}
			Phantom(0, model, r.p[0], Vector(0.0f, YawTo(r.p[0], Eyes()), 0.0f));
			Light(0, face + (Eyes() - face).Normalize() * 20.0f, 90.0f, Color(220, 215, 205));
			Loop("player/heartbeat1.wav", 0.5f);
			if (r.f[0] >= 9.0f || r.t > 24.0f)
			{
				const bool has_won = r.f[0] >= 9.0f;
				r.i[0] = 1;
				r.duration = r.t + 2.5f;
				SoundFx::StopLoops(r.event);
				Sound(has_won ? "common/survival_timeplus.wav" : "ambience/asy_startle.wav", 0.8f);
				has_won ? Heal(20.0f) : Hurt(6.0f);
				Caption(has_won ? "It blinked. You win! +20 health" : "You blinked", 3.0f);
			}
			Draw2D(DrawStare, r);
		} });

	add({ "sitcom", "Situation Comedy", CAT_SOUND, 35.0f, 0, { "With a laugh track", "With a guest star" },
		[](Run_t &r)
		{
			// i[0] the buttons, f[0] the health, f[1] when they can laugh again
			if (r.first)
			{
				r.i[0] = Buttons();
				r.f[0] = Me()->v.health;
				r.f[1] = 4.0f;
			}
			const int pressed = Pressed(r.i[0]);
			const bool was_hurt = Me()->v.health < r.f[0] - 0.5f;
			r.f[0] = Me()->v.health;
			if (r.last)
				return;
			if (r.t > r.f[1] && (was_hurt || Shots() || (pressed & (IN_JUMP | IN_USE | IN_RELOAD | IN_DUCK))))
			{
				r.f[1] = r.t + 3.5f;
				Sound(Any({ "ambience/laugh1.wav", "ambience/laugh2.wav", "ambience/laugh3.wav" }), 0.7f, RandomInt(95, 110));
				Caption(was_hurt ? "(the audience goes \"awww\")" : Any({ "(the audience laughs)", "(loud laughter)", "(one person laughs)", "(polite laughter)" }), 2.2f, 18);
			}
			if (r.v && r.t > 9.0f && r.t < 15.0f)
			{
				if (!r.i[1]++)
				{
					r.p[0] = FloorAt(0.0f, 150.0f);
					Sound("ambience/laugh1.wav", 0.8f, 120);
				}
				Phantom(0, "models/stranger.mdl", r.p[0], Vector(0.0f, YawTo(r.p[0], Eyes()), 0.0f));
				Light(0, r.p[0] + Up * 70.0f, 160.0f, Color(255, 240, 200));
			}
			Draw2D(DrawSitcom, r);
		} });

	add({ "magicball", "Magic 8 Ball", CAT_SCARE, 28.0f, 0, { "It knows everything", "It says no" },
		[](Run_t &r)
		{
			if (r.first)
			{
				r.i[1] = Buttons();
				r.f[0] = -9.0f;
			}
			if ((Pressed(r.i[1]) & IN_USE) && r.t - r.f[0] > 1.0f && !r.last)
			{
				r.i[0]++;
				r.f[0] = r.t;
				Sound("player/pl_slosh3.wav", 0.7f, 120);
				if (r.i[0] <= 5)
					Heal(2.0f);
			}
			Draw2D(DrawBall, r);
		} });

	add({ "selfie", "Selfie", CAT_CAMERA, 20.0f, USES_VIEW, { "Just you", "With friends" },
		[](Run_t &r)
		{
			gFrame.thirdperson = true;
			gFrame.distance = 74.0f;
			gFrame.orbit = 180.0f + sinf(r.t * 0.9f) * 9.0f;
			gFrame.roll = sinf(r.t * 0.7f) * 4.0f;
			if (r.Every(4.0f) && r.t > 1.0f)
			{
				Sound("weapons/camera/take_photo.wav", 0.7f);
				r.i[0] += RandomInt(1, 9) * (r.v ? 11 : 1);
			}
			if (r.v)
			{
				static const char *const c_friends[] = { "models/slower.mdl", "models/stranger.mdl", "models/crazywoman.mdl" };
				for (int i = 0; i < 3; i++)
				{
					const Vector spot = Feet() - FlatForward() * (26.0f + i % 2 * 12.0f) + Right() * ((i - 1) * 36.0f);
					Phantom(i, c_friends[i], Vector(spot.x, spot.y, Feet().z), Vector(0.0f, Yaw(), 0.0f));
				}
			}
			Light(0, Eyes() + FlatForward() * 60.0f, 150.0f, Color(235, 235, 255));
			Draw2D(DrawSelfie, r);
		} });

	add({ "bananas", "Banana Peels", CAT_WORLD, 32.0f, 0, { "Somebody had lunch", "You are having lunch" },
		[](Run_t &r)
		{
			if (r.first)
			{
				s_peels.clear();
				for (int i = 0; i < (r.v ? 0 : 11); i++)
					s_peels.push_back({ FloorAt(i * 137.5f, 90.0f + i * 24.0f), Random(0.0f, 6.0f) });
				if (r.v)
					Caption("Walk. They will follow you, and regret it", 3.0f);
			}
			if (r.last)
				return;
			if (r.v && r.Every(1.5f) && OnGround() && s_peels.size() < 14)
				s_peels.push_back({ Feet() - Wish() * 44.0f - FlatForward() * (Wish().Length() > 0.5f ? 0.0f : 44.0f), Random(0.0f, 6.0f) });

			const auto monsters = KnownMonsters(900.0f);
			std::erase_if(s_peels, [&](auto &&peel)
				{
					for (int i = 0; i < 4; i++)
					{
						const float a = peel.turn + i * 1.5708f;
						const Vector out(cosf(a), sinf(a), 0.0f);
						Strand(peel.at + Up * 4.5f, peel.at + out * 5.0f + Up * 3.0f, 2.6f, Color(245, 210, 50));
						Strand(peel.at + out * 5.0f + Up * 3.0f, peel.at + out * 10.0f + Up * 0.8f, 2.0f, Color(215, 175, 35));
					}
					if (OnGround() && Speed() > 60.0f && FlatDistance(Feet(), peel.at) < 15.0f && fabsf(Feet().z - peel.at.z) < 24.0f)
					{
						const Vector dir = Me()->v.velocity.Normalize();
						Me()->v.velocity = Vector(dir.x, dir.y, 0.0f) * 420.0f;
						Push(Up * 200.0f);
						Punch(-26.0f, Random(-10.0f, 10.0f), Random(-30.0f, 30.0f));
						Sound("player/pl_fallpain.wav", 0.6f, 120);
						Hurt(1.0f);
						return true;
					}
					for (auto ent : monsters)
					{
						if (FlatDistance(ent->v.origin, peel.at) > 26.0f || fabsf(ent->v.absmin.z - peel.at.z) > 30.0f)
							continue;
						if (!IsBoss(ent))
							Toss(ent, Away(ent) * 220.0f + Up * 230.0f);
						SoundAt("player/pl_fallpain.wav", peel.at);
						HurtMonster(ent, 25.0f);
						return true;
					}
					return false;
				});
		} });

	add({ "sugar", "Sugar Rush", CAT_MOVE, 26.0f, USES_SPEED | USES_FOV, { "One soda", "Six sodas" },
		[](Run_t &r)
		{
			const float high = r.duration * 0.58f;
			if (r.first)
				Caption(r.v ? "SIX SODAS. WHY SIX SODAS" : "That was a lot of sugar", 2.5f);
			if (r.t < high)
			{
				RunAt(r, r.v ? 620.0f : 420.0f);
				gFrame.fov = 96.0f + sinf(r.t * 15.0f) * (r.v ? 4.0f : 1.5f);
				gFrame.has_tint = true;
				gFrame.saturation = r.v ? 1.7f : 1.35f;
				Loop("player/heartbeat1.wav", 0.5f, r.v ? 210 : 160);
				return;
			}
			if (!r.i[0]++)
			{
				SoundFx::StopLoops(r.event);
				Sound("player/player_out_of_breath.wav", 0.7f, 90);
				Caption("And now the other half of it", 2.5f);
			}
			gFrame.forward_scale = gFrame.side_scale = 0.5f;
			gFrame.has_tint = true;
			gFrame.saturation = 0.35f;
			gFrame.gun_down = 7.0f;
			gFrame.height = -5.0f + sinf(r.t * 1.5f) * 2.0f;
		} });

	add({ "talkinggun", "The Gun Has Opinions", CAT_WEAPON, 38.0f, NEEDS_GUN, { "A grumpy gun", "A very supportive gun" },
		[](Run_t &r)
		{
			static const char *const c_grumpy[][4] =
			{
				{ "Gun: You missed. I did not", "Gun: That wall had a family", "Gun: Aim. It is a word. Look it up", "Gun: I could have been a toaster" },
				{ "Gun: Fine. That one was fine", "Gun: Even you could hit that", "Gun: Do not get used to it", "Gun: I did all the work" },
				{ "Gun: Cold hands. Every time", "Gun: Careful, I am ticklish", "Gun: Again with the clicking", "Gun: Wash your hands first" },
				{ "Gun: So we just walk now?", "Gun: I am bored", "Gun: The shotgun gets to go places", "Gun: Are we lost?" },
			};
			static const char *const c_kind[][4] =
			{
				{ "Gun: So close! I believe in us", "Gun: The wall needed that", "Gun: Warm-up shot! Smart!", "Gun: Nobody saw it" },
				{ "Gun: YES! Did you see that?!", "Gun: You are a natural!", "Gun: I am telling everyone", "Gun: We are the best team" },
				{ "Gun: Thank you, I was thirsty", "Gun: You have gentle hands", "Gun: Take your time", "Gun: Best reload today" },
				{ "Gun: I like our walks", "Gun: Drink some water", "Gun: You have got this", "Gun: No pressure. Ha! Pressure" },
			};
			if (r.first)
			{
				r.i[0] = Buttons();
				r.f[0] = 1.0f;
				r.f[1] = 7.0f;
			}
			const int pressed = Pressed(r.i[0]);
			int topic = -1;
			TraceResult tr;
			if (Shots())
				topic = Aim(&tr) && IsMonster(tr.pHit);
			else if (pressed & IN_RELOAD)
				topic = 2;
			else if (r.t > r.f[1])
				topic = 3;
			if (topic < 0 || r.t < r.f[0] || r.last)
				return;
			r.f[0] = r.t + 2.4f;
			r.f[1] = r.t + 8.0f;
			Caption(r.v ? c_kind[topic][RandomInt(0, 3)] : c_grumpy[topic][RandomInt(0, 3)], 2.6f, 20);
			Sound("weapons/radio/radio_start.wav", 0.35f, r.v ? 150 : 80);
		} });

	add({ "musicalgun", "Musical Gun", CAT_WEAPON, 40.0f, USES_WEAPON | NEEDS_GUN | IS_NICE, { "Ode to Joy", "Up and down the scale" },
		[](Run_t &r)
		{
			static const int c_joy[] = { 4, 4, 5, 7, 7, 5, 4, 2, 0, 0, 2, 4, 4, 2, 2 }, c_scale[] = { 0, 2, 4, 5, 7, 9, 11, 12, 11, 9, 7, 5, 4, 2, 0 };
			if (!Shots() || r.last)
				return;
			const int note = r.v ? c_scale[r.i[0] % 15] : c_joy[r.i[0] % 15];
			Sound("phone/tone_one.wav", 1.0f, static_cast<int>(100.0f * powf(2.0f, note / 12.0f)));
			Ring(Muzzle() + Forward() * 30.0f, Forward(), 6.0f + note, 2.0f, Hue(note / 12.0f));
			Sparkle(Muzzle() + Forward() * 20.0f, Hue(note / 12.0f), 10, 50.0f);
			TraceResult tr;
			if (Aim(&tr) && IsMonster(tr.pHit))
				HurtMonster(tr.pHit, 6.0f + note);
			if (++r.i[0] % 15 == 0)
			{
				Heal(15.0f);
				Caption("Bravo! That was the whole piece. +15 health", 3.0f);
			}
		} });
}

void Chaos::AddSillyEvents()
{
	AddOffice();
	AddRules();
	AddNeighbours();
	AddShowBusiness();
}
