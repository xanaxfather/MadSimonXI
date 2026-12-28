#include "menu_internal.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>

#include "discord/presence.hpp"
#include "utils/gfx.hpp"

using namespace Menu;
using namespace U::Gfx;

//
// The card of the player's Discord profile, before friends see it. The glass one is the
// preview of Marquee (settings.html), drawn by the game. The other one belongs into Simon's world.
//

static std::string Clock(long long since)
{
	const long long s = max(0ll, time(nullptr) - since);
	char text[32];
	s >= 3600 ? sprintf_s(text, "%lld:%02lld:%02lld", s / 3600, s / 60 % 60, s % 60) : sprintf_s(text, "%lld:%02lld", s / 60, s % 60);
	return text;
}

static float Now()
{
	static const auto s_start = std::chrono::steady_clock::now();
	return std::chrono::duration<float>(std::chrono::steady_clock::now() - s_start).count();
}

// A text that changes: the old one leaves upwards while the new one comes from below.
struct Swap_t
{
	std::string now, old;
	float since = -10.0f;

	float Update(const std::string &text)
	{
		if (text != now)
		{
			old = std::exchange(now, text);
			since = Now();
		}
		const float t = std::clamp((Now() - since) / 0.28f, 0.0f, 1.0f);
		return 1.0f - (1.0f - t) * (1.0f - t);
	}
};

static Color Blend(const Color &from, const Color &to, float t)
{
	auto part = [t](int a, int b) { return static_cast<byte>(a + (b - a) * t); };
	return Color(part(from.r, to.r), part(from.g, to.g), part(from.b, to.b));
}

static const Color Sheet(50, 48, 48), Letters(255, 255, 255), Second(236, 236, 238), Quiet(158, 160, 168), Green(130, 193, 142);

static void SwapText(Swap_t &swap, const std::string &text, float x, float y, float size, const Color &c, int face, float width)
{
	const float t = swap.Update(text);
	if (t < 1.0f)
		FaceText(x, y - 7.0f * t, swap.old, size, Blend(c, Sheet, t), face, width);
	FaceText(x, y + 7.0f * (1.0f - t), swap.now, size, Blend(Sheet, c, t), face, width);
}

static void DrawMarquee(const Presence::Card_t &card, float x, float y, float width)
{
	static Swap_t first, second, picture;
	constexpr float Pad = 14.0f, Art = 80.0f;

	const float height = 128.0f + (card.button.empty() ? 0.0f : 42.0f);
	Shadow(x, y + 4.0f, width, height, 18.0f, 0.45f);
	RoundRect(x, y, width, height, 11.0f, Sheet, 1.0f);
	RoundOutline(x, y, width, height, 11.0f, Color(255, 255, 255), 0.09f);

	const bool has_art = !card.picture.empty();
	FaceText(x + Pad, y + 10.0f, "Playing", 12.0f, Letters, FACE_CARD);

	const float top = y + 34.0f, tx = x + Pad + (has_art ? Art + 11.0f : 0.0f), tw = x + width - Pad - tx;
	if (has_art)
	{
		const float t = picture.Update(card.picture);
		RoundRect(x + Pad, top, Art, Art, 9.0f, Color(30, 31, 34), 1.0f);
		if (t < 1.0f)
			RoundPicture(picture.old, x + Pad, top, Art, Art, 9.0f);
		if (!RoundPicture(card.picture, x + Pad, top, Art, Art, 9.0f, t))
			GlassText(x + Pad + 12.0f, top + 30.0f, "Picture", 11.0f, Quiet);
		RoundOutline(x + Pad, top, Art, Art, 9.0f, Color(255, 255, 255), 0.08f);
		if (!card.badge.empty())
		{
			RoundRect(x + Pad + Art - 21.0f, top + Art - 21.0f, 28.0f, 28.0f, 14.0f, Sheet, 1.0f);
			RoundPicture(card.badge, x + Pad + Art - 18.0f, top + Art - 18.0f, 22.0f, 22.0f, 11.0f);
		}
	}

	// In the middle beside the picture, however many lines there are. The name is
	// always the bold one, that is up to Discord.
	constexpr float Step = 18.0f;
	const int lines = 1 + !card.first.empty() + !card.second.empty() + !!card.since;
	float line = top + Art / 2.0f - lines * Step / 2.0f;
	FaceText(tx, line, card.app, 13.5f, Letters, FACE_CARD_BOLD, tw);
	line += Step;
	if (!card.first.empty())
	{
		SwapText(first, card.first, tx, line, 12.5f, Second, FACE_CARD, tw);
		line += Step;
	}
	if (!card.second.empty())
	{
		SwapText(second, card.second, tx, line, 12.5f, Second, FACE_CARD, tw);
		line += Step;
	}
	if (card.since)
	{
		// There is one for each usual screen, so no pixel of it is blurred.
		const int pixels = static_cast<int>(roundf(13.0f * Scale()));
		const bool is_exact = pixels == 13 || pixels == 16 || pixels == 20 || pixels == 26 || pixels == 39;
		FitPicture("madsimon/discord/gamepad" + (is_exact ? "_" + std::to_string(pixels) : "") + ".png", tx, line + 2.0f, 13.0f, 13.0f, Green);
		FaceText(tx + 17.0f, line, Clock(card.since), 13.0f, Green, FACE_CARD_CLOCK);
	}
	if (!card.button.empty())
	{
		const bool is_over = Ui::Pointer.IsOver(x + Pad, y + height - 44.0f, width - Pad * 2.0f, 31.0f);
		RoundRect(x + Pad, y + height - 44.0f, width - Pad * 2.0f, 31.0f, 7.0f, is_over ? Color(96, 99, 107) : Color(78, 80, 88), 1.0f);
		FaceText(x + (width - FaceWidth(card.button, 13.0f, FACE_CARD_BOLD)) / 2.0f, y + height - 37.0f, card.button, 13.0f, Letters, FACE_CARD_BOLD);
	}

	y += height + 14.0f;
	if (!card.tip.empty())
	{
		GlassText(x + 2.0f, y, "On the picture", 11.5f, Quiet);
		GlassText(x + 90.0f, y, card.tip, 11.5f, Letters, false, width - 92.0f);
		y += 20.0f;
	}
	GlassText(x + 2.0f, y, "Status", 11.5f, Quiet);
	GlassText(x + 90.0f, y, Presence::Status(), 11.5f, Letters, false, width - 92.0f);
	if (const auto note = Presence::PictureNote(); !note.empty())
		GlassParagraph(x + 2.0f, y + 24.0f, note, 11.5f, Quiet, width - 4.0f, 3);
}

// A line of an old heart monitor. It gets faster and wilder with less health.
static void DrawPulse(float x, float y, float w, float h, float health)
{
	const float rate = 0.8f + (1.0f - health) * 1.3f, head = fmodf(Now() * 0.33f, 1.0f);
	const float step = 2.0f;
	float last = 0.0f;
	for (float at = 0.0f; at < w; at += step)
	{
		const float t = at / w;
		const float beat = fmodf(t * 3.0f * rate, 1.0f);
		float v = health <= 0.0f ? 0.0f : beat < 0.06f ? beat / 0.06f * 0.25f : beat < 0.12f ? -0.3f : beat < 0.17f ? 1.0f : beat < 0.22f ? -0.55f : beat < 0.42f && beat > 0.32f ? 0.22f : 0.0f;
		const float age = fmodf(head - t + 1.0f, 1.0f); // Fades behind the bright point
		const float from = min(v, last), to = max(v, last);
		Rect(x + at, y + h / 2.0f - to * h / 2.0f, step, max(1.2f, (to - from) * h / 2.0f), Accent(), 0.12f + 0.8f * (1.0f - age) * (1.0f - age));
		last = v;
	}
}

static void DrawGritty(const Presence::Card_t &card, float x, float y, float width)
{
	constexpr float Pad = 16.0f, Art = 104.0f;
	const float health = card.health < 0.0f ? 1.0f : card.health;
	const bool has_art = !card.picture.empty();
	const float height = 250.0f + (card.button.empty() ? 0.0f : 34.0f);

	Panel(x, y, width, height);
	Fade(x + 1.0f, y + 1.0f, width - 2.0f, 38.0f, Accent(), 0.13f);
	Rect(x + Pad, y + 38.0f, 30.0f, 2.0f, Accent(), 0.85f);
	SmearText(x + Pad + 2.0f, y + 11.0f, "PROFILE ON DISCORD", 17, White);

	const float top = y + 54.0f;
	std::string head = "Playing " + card.app;
	Text(x + Pad, top - 4.0f, head.c_str(), 12, Dim);

	const float art_y = top + 18.0f, tx = x + Pad + (has_art ? Art + 14.0f : 0.0f), tw = x + width - Pad - tx;
	if (has_art)
	{
		// Shaky and torn, like a tape that was played too often
		const float now = Now(), jump = fmodf(now, 5.3f) < 0.09f ? 2.0f : 0.0f;
		Rect(x + Pad, art_y, Art, Art, Color(0, 0, 0), 0.8f);
		if (!RoundPicture(card.picture, x + Pad + 1.0f + jump, art_y + 1.0f, Art - 2.0f, Art - 2.0f, 1.0f, 0.82f + 0.05f * sinf(now * 11.0f)))
			Text(x + Pad + 14.0f, art_y + 44.0f, "No picture", 12, Dim);
		for (float line = 2.0f; line < Art - 2.0f; line += 3.0f)
			Rect(x + Pad + 1.0f, art_y + line, Art - 2.0f, 1.0f, Color(0, 0, 0), 0.3f);
		const float hurt = (1.0f - health) * (0.4f + 0.15f * sinf(now * 5.0f));
		Fade(x + Pad + 1.0f, art_y + 1.0f, Art * 0.6f, Art - 2.0f, Color(120, 0, 0), 0.12f + hurt);
		FadeIn(x + Pad + Art * 0.4f, art_y + 1.0f, Art * 0.6f - 1.0f, Art - 2.0f, Color(60, 0, 0), 0.12f + hurt);
		Rect(x + Pad + 1.0f, art_y + fmodf(now * 23.0f, Art - 8.0f), Art - 2.0f, 6.0f, White, 0.05f);
		Outline(x + Pad, art_y, Art, Art, Color(150, 146, 138), 0.45f);
		if (!card.badge.empty())
		{
			Rect(x + Pad + Art - 20.0f, art_y + Art - 20.0f, 26.0f, 26.0f, Color(0, 0, 0), 1.0f);
			RoundPicture(card.badge, x + Pad + Art - 18.0f, art_y + Art - 18.0f, 22.0f, 22.0f, 1.0f, 0.9f);
			Outline(x + Pad + Art - 20.0f, art_y + Art - 20.0f, 26.0f, 26.0f, Accent(), 0.7f);
		}
	}

	auto fit = [](std::string text, int size, float space) {
		if (TextWidth(text.c_str(), size) <= space)
			return text;
		while (!text.empty() && TextWidth((text + "...").c_str(), size) > space)
			text.pop_back();
		return text + "...";
	};
	float line = art_y + 12.0f;
	if (!card.first.empty())
	{
		SmearText(tx, line, fit(card.first, 16, tw).c_str(), 16, White);
		line += 27.0f;
	}
	if (!card.second.empty())
	{
		Text(tx, line, fit(card.second, 12, tw).c_str(), 12, Normal);
		line += 25.0f;
	}
	if (card.since)
		Text(tx, line, (Clock(card.since) + " elapsed").c_str(), 13, Accent());

	float below = art_y + Art + 14.0f;
	if (!card.button.empty())
	{
		Slot(x + Pad, below, width - Pad * 2.0f, 26.0f);
		Text(x + (width - TextWidth(card.button.c_str(), 13)) / 2.0f, below + 5.0f, card.button.c_str(), 13, White);
		below += 34.0f;
	}
	Slot(x + Pad, below, width - Pad * 2.0f, 42.0f);
	DrawPulse(x + Pad + 4.0f, below + 5.0f, width - Pad * 2.0f - 8.0f, 32.0f, health);

	y += height + 8.0f;
	const auto note = Presence::PictureNote();
	Panel(x, y, width, note.empty() ? 50.0f : 68.0f);
	Text(x + Pad, y + 7.0f, fit("Status: " + Presence::Status(), 12, width - Pad * 2.0f).c_str(), 12, White);
	Text(x + Pad, y + 26.0f, fit("On the picture: " + (card.tip.empty() ? "nothing" : card.tip), 12, width - Pad * 2.0f).c_str(), 12, Normal);
	if (!note.empty())
		Text(x + Pad, y + 45.0f, fit("Not uploaded, Discord shows the cover instead.", 12, width - Pad * 2.0f).c_str(), 12, Dim);
}

void Menu::DrawPresence(float x, float y, float width)
{
	const auto &card = Presence::Card();
	IsGlass() ? DrawMarquee(card, x, y, width) : DrawGritty(card, x, y, width);
}
