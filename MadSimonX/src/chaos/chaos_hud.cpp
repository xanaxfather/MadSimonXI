#include "chaos_internal.hpp"

#include <algorithm>
#include <array>

#include "common/menu.hpp"

#include "utils/gfx.hpp"

using namespace Chaos;

// HUD

void Chaos::Caption(const char *text, float seconds, int size, float x, float y)
{
	gCaptions.push_back({ text, seconds, size, x, y });
}

void Chaos::Draw2D(void (*draw)(const Run_t &r), const Run_t &r)
{
	if (!r.last)
		gDraws.push_back({ draw, &r });
}

static void DrawBanners()
{
	using namespace U::Gfx;

	// The menu takes the left side.
	const float center = (Menu::IsOpen() ? Width() + 470.0f : Width()) / 2.0f;
	float y = 64.0f;

	for (auto it = gBanners.rbegin(); it != gBanners.rend(); ++it)
	{
		auto &&b = *it;
		const bool is_newest = it == gBanners.rbegin();
		const int size = is_newest ? 36 : 20;

		const float in = std::clamp(b.age / 0.18f, 0.0f, 1.0f);
		const float out = std::clamp((BannerTime - b.age) / 0.6f, 0.0f, 1.0f);
		SetOpacity(min(in, out) * (is_newest ? 1.0f : 0.6f));

		// Comes in from the side, along its own smear.
		const float shift = (1.0f - in) * (1.0f - in) * 90.0f;
		const float w = TextWidth(b.name.c_str(), size);
		const float half = max(w / 2.0f + 70.0f, 170.0f);

		Fade(center, y - 4.0f, half, size * 1.3f + 8.0f, Color(0, 0, 0), 0.55f);
		FadeIn(center - half, y - 4.0f, half, size * 1.3f + 8.0f, Color(0, 0, 0), 0.55f);

		SmearText(center - w / 2.0f + shift, y, b.name.c_str(), size, b.is_nice ? Color(190, 222, 180) : is_newest ? White : Normal);
		y += size * 1.3f;

		if (is_newest)
		{
			FadeIn(center - half, y + 3.0f, half, 1.5f, b.is_nice ? Color(90, 160, 80) : Red, 0.9f);
			Fade(center, y + 3.0f, half, 1.5f, b.is_nice ? Color(90, 160, 80) : Red, 0.9f);
			y += 8.0f;

			if (!b.variant.empty())
			{
				Text(center - TextWidth(b.variant.c_str(), 15) / 2.0f - shift * 0.5f, y, b.variant.c_str(), 15, b.is_nice ? Color(150, 190, 140) : Color(220, 120, 110));
				y += 20.0f;
			}
		}

		y += 10.0f;
	}

	SetOpacity(1.0f);
}

static void DrawList()
{
	using namespace U::Gfx;

	constexpr float Wide = 190.0f;
	const float right = Width() - 28.0f;
	float y = 24.0f;

	auto row = [&](const std::string &name, float part, const Color &text, const Color &bar)
		{
			FadeIn(right - Wide - 50.0f, y - 2.0f, Wide + 60.0f, 23.0f, Color(0, 0, 0), 0.6f);
			Text(right - TextWidth(name.c_str(), 13), y, name.c_str(), 13, text);
			Rect(right - Wide, y + 17.0f, Wide, 2.0f, Color(90, 88, 84), 0.5f);
			Rect(right - Wide * std::clamp(part, 0.0f, 1.0f), y + 17.0f, Wide * std::clamp(part, 0.0f, 1.0f), 2.0f, bar, 0.95f);
			y += 27.0f;
		};

	if (gEnabled->value > 0.0f)
	{
		if (gGraceLeft > 0.0f)
			row("Chaos begins in " + std::to_string(static_cast<int>(ceilf(gGraceLeft))), gGraceLeft / max(gGraceTime->value, 1.0f), Normal, Color(120, 150, 110));
		else
			row("Next event", gNext / max(gNextTotal, 1.0f), gNext < 3.0f ? Color(236, 34, 26) : Dim, Red);
	}

	for (auto &&run : gRuns)
	{
		if (run->duration > 0.0f && run->is_told)
			row(GetMystery() && run->event->category != CAT_META ? "? ? ?" : run->event->name, run->Left() / (run->duration + run->gone), Normal, (run->event->flags & IS_NICE) ? Color(110, 170, 100) : Color(196, 192, 186));
	}
}

static void DrawVote()
{
	using namespace U::Gfx;

	constexpr float w = 420.0f, h = 152.0f;
	const float x = (Width() - w) / 2.0f, y = Height - h - 60.0f;

	Panel(x, y, w, h);
	SmearText(x + 18.0f, y + 12.0f, "CHOOSE ONE", 22, White);

	const std::string left = std::to_string(static_cast<int>(ceilf(gVote.left)));
	Text(x + w - 18.0f - TextWidth(left.c_str(), 20), y + 14.0f, left.c_str(), 20, Red);

	Slot(x + 14.0f, y + 48.0f, w - 28.0f, 90.0f);
	for (int i = 0; i < 3; i++)
	{
		const std::string key = std::to_string(i + 1);
		Text(x + 28.0f, y + 56.0f + i * 26.0f, key.c_str(), 15, Red);
		Text(x + 50.0f, y + 56.0f + i * 26.0f, NameOf(gVote.events[i], gVote.variants[i]).c_str(), 15, Normal);
	}
}

void Chaos::DrawHud()
{
	if (!gIsPlaying)
		return;

	for (auto &&draw : gDraws)
		draw.first(*draw.second);

	// A list of what is going on would give it away.
	if (gIsFaking)
		return;

	// Several events at once would write over each other. The newest is where it should be.
	std::vector<std::array<float, 4>> taken;
	for (auto it = gCaptions.rbegin(); it != gCaptions.rend(); ++it)
	{
		auto &&c = *it;
		const float w = U::Gfx::TextWidth(c.text.c_str(), c.size);
		const float x = c.x < 0.0f ? (U::Gfx::Width() - w) / 2.0f : c.x * U::Gfx::Width() - w / 2.0f;
		float y = c.y < 0.0f ? 520.0f : c.y * U::Gfx::Height;
		const float tall = c.size * 1.5f;
		for (auto &&[left, top, right, low] : taken)
			if (x < right && x + w > left && y < low && y + tall > top)
				y = top - tall;
		if (y < 0.0f)
			continue;
		taken.push_back({ x, y, x + w, y + tall });

		U::Gfx::SetOpacity(std::clamp(c.left / 0.5f, 0.0f, 1.0f));
		U::Gfx::SmearText(x, y, c.text.c_str(), c.size, U::Gfx::White);
	}
	U::Gfx::SetOpacity(1.0f);

	if (gVote.active)
		DrawVote();
	if (gList->value > 0.0f)
		DrawList();
	if (gBanner->value > 0.0f)
		DrawBanners();
	gAreNamesSeen = true;
}
