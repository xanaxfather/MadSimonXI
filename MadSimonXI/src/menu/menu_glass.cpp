#include "menu.hpp"
#include "menu_internal.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>

#include "chaos/chaos.hpp"
#include "common/ui.hpp"
#include "utils/catalog.hpp"
#include "utils/gfx.hpp"

using namespace Menu;
using namespace U::Gfx;

//
// The menu as a window of glass: the same rows as in the other look, but with a list of the
// tabs on the left, a help line below every option, and pictures of what can be spawned.
//

constexpr float WindowWidth = 900.0f, WindowHeight = 588.0f, Side = 196.0f, Edge = 20.0f, Top = 58.0f;
constexpr float TileGap = 8.0f, LineHeight = 36.0f, TileHeight = 99.0f;
constexpr int TileColumns = 4, TileLines = 4;
constexpr float TabHeight = 36.0f, TabsTop = 104.0f;

static const Color Ink(243, 241, 244), Soft(192, 187, 196), Faint(146, 141, 150), Paper(255, 255, 255), Smoke(34, 31, 37);

bool Menu::IsGlass()
{
	return gStyle && gStyle->value > 0.0f;
}

// Weapons and other things that have a picture are tiles next to each other.
int Menu::Columns()
{
	if (!IsGlass() || gGlobal || gTab != TAB_SPAWN || gRows.empty() || !gRows[0].entry)
		return 1;
	return gPage != U::Catalog::KIND_MONSTER && gPage != U::Catalog::KIND_MISC ? TileColumns : 1;
}

int Menu::VisibleLines()
{
	return Columns() > 1 ? TileLines : VisibleRows;
}

struct Window_t
{
	float x, y, list_x, list_y, list_w, info_x, info_w; // No info: its width is 0
};

static Window_t Arrange(float offset)
{
	Window_t w{};
	w.x = (Width() - WindowWidth) / 2.0f;
	w.y = (Height - WindowHeight) / 2.0f + offset;
	w.list_x = w.x + Side + Edge;
	w.list_y = w.y + Top;
	w.list_w = WindowWidth - Side - Edge * 2.0f;

	const bool has_row = gRow < static_cast<int>(gRows.size());
	const bool is_story = !gGlobal && gTab == TAB_WORLD && gPage >= PAGE_ENDINGS && gPage <= PAGE_ROUTE + 4;
	if (!gGlobal && gPage == PAGE_PRESENCE || is_story)
		w.info_w = 306.0f;
	else if (has_row && (gRows[gRow].entry || !gRows[gRow].preview.empty() || Columns() > 1))
		w.info_w = 212.0f;
	if (w.info_w > 0.0f)
		w.list_w -= w.info_w + 16.0f;
	w.info_x = w.list_x + w.list_w + 16.0f;

	gScroller.x = w.list_x;
	gScroller.y = w.list_y;
	gScroller.width = w.list_w + 8.0f;
	gScroller.visible = VisibleLines();
	gScroller.row_height = Columns() > 1 ? TileHeight : LineHeight;
	return w;
}

// Text. The sizes are the ones of the 720 pixels high screen, too.

static int Pixels(float size) { return max(9, static_cast<int>(roundf(size * Scale()))); }

float Menu::FaceWidth(const std::string &text, float size, int face)
{
	return PlainWidth(text.c_str(), Pixels(size), static_cast<Face_t>(face));
}

void Menu::FaceText(float x, float y, const std::string &text, float size, const Color &c, int face, float width)
{
	std::string shown = text;
	if (width > 0.0f && FaceWidth(shown, size, face) > width)
	{
		// \x85 is "..." as one letter
		while (!shown.empty() && FaceWidth(shown + '\x85', size, face) > width)
			shown.pop_back();
		shown += '\x85';
	}
	PlainText(x, y, shown.c_str(), Pixels(size), c, static_cast<Face_t>(face));
}

float Menu::GlassWidth(const std::string &text, float size, bool is_bold)
{
	return FaceWidth(text, size, is_bold ? FACE_SYSTEM_BOLD : FACE_SYSTEM);
}

void Menu::GlassText(float x, float y, const std::string &text, float size, const Color &c, bool is_bold, float width)
{
	FaceText(x, y, text, size, c, is_bold ? FACE_SYSTEM_BOLD : FACE_SYSTEM, width);
}

float Menu::GlassParagraph(float x, float y, const std::string &text, float size, const Color &c, float width, int lines)
{
	size_t begin = 0;
	for (int line = 0; line < lines && begin < text.size(); line++, y += size + 5.0f)
	{
		size_t end = text.size();
		if (line < lines - 1)
			while (end > begin && GlassWidth(text.substr(begin, end - begin), size) > width)
			{
				const auto space = text.rfind(' ', end - 1);
				if (space == std::string::npos || space <= begin)
					break;
				end = space;
			}
		GlassText(x, y, text.substr(begin, end - begin), size, c, false, width);
		begin = end + 1;
	}
	return y;
}

// Moves towards its goal, fast at first. Independent of the frame rate.
static float gPassed;

static float Glide(float now, float goal, float speed = 16.0f)
{
	const float next = goal + (now - goal) * expf(-gPassed * speed);
	return fabsf(next - goal) < 0.002f ? goal : next;
}

static Color Mix(const Color &a, const Color &b, float t)
{
	auto part = [t](int from, int to) { return static_cast<byte>(from + (to - from) * t); };
	return Color(part(a.r, b.r), part(a.g, b.g), part(a.b, b.b));
}

static bool TakeClick(float x, float y, float w, float h)
{
	if (!Ui::Pointer.clicked || !Ui::Pointer.IsOver(x, y, w, h))
		return false;
	Ui::Pointer.clicked = false;
	return true;
}

static bool Button(float x, float y, float w, float h, const char *text, bool is_main)
{
	const bool is_over = Ui::Pointer.IsOver(x, y, w, h);
	RoundRect(x, y, w, h, 8.0f, is_main ? Accent() : Paper, is_main ? (is_over ? 1.0f : 0.86f) : is_over ? 0.24f : 0.15f);
	GlassText(x + (w - GlassWidth(text, 13.0f, true)) / 2.0f, y + h / 2.0f - 9.5f, text, 13.0f, Paper, true);
	return TakeClick(x, y, w, h);
}

//
// The list of the tabs
//

static void DrawSide(const Window_t &w)
{
	static const char *const c_icons[TAB_COUNT] = { "favorites", "player", "weapons", "spawn", "entity", "world", "camera", "chaos", "setup" };
	static const Color c_colors[TAB_COUNT] = { Color(222, 160, 44), Color(66, 130, 216), Color(208, 88, 68), Color(152, 96, 200), Color(196, 84, 140),
		Color(56, 150, 132), Color(84, 104, 210), Color(218, 122, 44), Color(118, 122, 134) };
	static float s_mark = -1.0f;

	RoundRect(w.x, w.y, Side, WindowHeight, 14.0f, Color(8, 7, 9), 0.32f);
	Rect(w.x + Side - 14.0f, w.y, 14.0f, WindowHeight, Color(8, 7, 9), 0.0f);

	if (TakeClick(w.x + 8.0f, w.y + 8.0f, 30.0f, 30.0f))
	{
		Menu::Close();
		return;
	}
	const bool is_over_close = Ui::Pointer.IsOver(w.x + 8.0f, w.y + 8.0f, 30.0f, 30.0f);
	RoundRect(w.x + 17.0f, w.y + 17.0f, 12.0f, 12.0f, 6.0f, Color(255, 95, 87), is_over_close ? 1.0f : 0.9f);
	RoundRect(w.x + 37.0f, w.y + 17.0f, 12.0f, 12.0f, 6.0f, Paper, 0.2f);
	RoundRect(w.x + 57.0f, w.y + 17.0f, 12.0f, 12.0f, 6.0f, Paper, 0.2f);

	// The field for the search over everything. Pages with a long list have one of their own.
	const float fx = w.x + 12.0f, fy = w.y + 48.0f, fw = Side - 24.0f;
	const bool is_searching = gGlobal || !gSearch.empty();
	RoundRect(fx, fy, fw, 32.0f, 8.0f, Paper, is_searching ? 0.17f : Ui::Pointer.IsOver(fx, fy, fw, 32.0f) ? 0.13f : 0.09f);
	if (is_searching)
	{
		RoundOutline(fx, fy, fw, 32.0f, 8.0f, Accent(), 0.9f);
		GlassText(fx + 11.0f, fy + 7.0f, gSearch.empty() ? "Type a name" : gSearch, 13.0f, gSearch.empty() ? Faint : Ink, false, fw - 24.0f);
		if (!gSearch.empty() && GetTickCount() % 1000 < 550)
			Rect(fx + 13.0f + min(GlassWidth(gSearch, 13.0f), fw - 26.0f), fy + 8.0f, 1.0f, 16.0f, Ink, 0.9f);
	}
	else
	{
		GlassText(fx + 11.0f, fy + 7.0f, "Search", 13.0f, Soft);
		GlassText(fx + fw - 11.0f - GlassWidth("Ctrl F", 11.0f), fy + 9.0f, "Ctrl F", 11.0f, Faint);
	}
	if (TakeClick(fx, fy, fw, 32.0f) && !gGlobal)
	{
		gGlobal = true;
		gPage = -1;
		SetTab(gTab);
	}

	const float goal = TabsTop + gTab * (TabHeight + 2.0f);
	s_mark = s_mark < 0.0f ? goal : Glide(s_mark, goal);
	RoundRect(fx, w.y + s_mark, fw, TabHeight, 8.0f, Paper, gGlobal ? 0.0f : 0.16f);

	for (int i = 0; i < TAB_COUNT; i++)
	{
		const float y = w.y + TabsTop + i * (TabHeight + 2.0f);
		if (i != gTab && Ui::Pointer.IsOver(fx, y, fw, TabHeight))
			RoundRect(fx, y, fw, TabHeight, 8.0f, Paper, 0.07f);
		RoundRect(fx + 8.0f, y + 6.0f, 24.0f, 24.0f, 7.0f, c_colors[i], 1.0f);
		FitPicture(std::string("madsimon/menu/icons/") + c_icons[i] + ".png", fx + 12.0f, y + 10.0f, 16.0f, 16.0f, Paper);
		GlassText(fx + 42.0f, y + 8.0f, c_tabNames[i], 14.0f, Ink, i == gTab && !gGlobal);
		if (TakeClick(fx, y, fw, TabHeight))
		{
			if (gGlobal) { gGlobal = false; gSearch.clear(); }
			SetTab(i);
		}
	}
	GlassText(fx + 8.0f, w.y + WindowHeight - 32.0f, "Mad Simon XI", 12.0f, Faint);
}

//
// Rows
//

static const char *gSlider; // The one that is being dragged
constexpr float SliderWidth = 132.0f;

// Names between arrows are choices.
static bool IsChoice(const std::string &value) { return value.starts_with("<  ") && value.ends_with("  >"); }

static float ChoiceWidth(const std::string &name) { return max(96.0f, GlassWidth(name, 13.0f) + 48.0f); }

static void SetSlider(Row_t &row, float rail)
{
	const float t = std::clamp((Ui::Pointer.x - rail) / SliderWidth, 0.0f, 1.0f);
	const float value = row.low + roundf(t * (row.high - row.low) / row.step) * row.step;
	if (static_cast<int>(value) != atoi(row.value.c_str()))
	{
		if (!strcmp(row.slider, "smn_blood") || !strcmp(row.slider, "smn_health"))
			Ui::Run(std::string(row.slider) + " " + std::to_string(static_cast<int>(value)));
		else
			G::Engine.Cvar_SetValue(const_cast<char *>(row.slider), value);
	}
	row.value = std::to_string(static_cast<int>(value)) + (row.value.ends_with("%") ? "%" : "");
}

static float RailOf(const Window_t &w) { return w.list_x + w.list_w - 66.0f - SliderWidth; }

static void ClickRows(const Window_t &w)
{
	const int columns = Columns(), count = static_cast<int>(gRows.size());
	if (!Ui::Pointer.held || !IsOpen())
		gSlider = nullptr;

	int line = gRow / columns;
	const int before = line, lines = (count + columns - 1) / columns;
	const bool is_dragging = gScroller.Drag(IsOpen(), lines, line, gScroll);
	if (line != before)
		gRow = min(line * columns + gRow % columns, count - 1);

	for (int i = gScroll * columns; i < min((gScroll + VisibleLines()) * columns, count); i++)
	{
		auto &row = gRows[i];
		const float tile = (w.list_w - TileGap * (columns - 1)) / columns;
		const float x = w.list_x + i % columns * (tile + TileGap), y = w.list_y + 4.0f + (i / columns - gScroll) * gScroller.row_height;
		const float height = columns > 1 ? TileHeight - TileGap : LineHeight;

		if (row.slider && (gSlider == row.slider || (Ui::Pointer.clicked && Ui::Pointer.IsOver(RailOf(w) - 9.0f, y, SliderWidth + 18.0f, height))))
		{
			gRow = i;
			gSlider = row.slider;
			SetSlider(row, RailOf(w));
			Ui::Pointer.clicked = false;
			break;
		}
		if (gSlider || is_dragging || !Ui::Pointer.IsOver(x, y, tile, height))
			continue;
		if (Ui::Pointer.moved || Ui::Pointer.clicked)
			gRow = i;
		if (!Ui::Pointer.clicked)
			break;

		Ui::Pointer.clicked = false;
		const float right = w.list_x + w.list_w - 12.0f;
		if (row.adjust && IsChoice(row.value))
		{
			const float wide = ChoiceWidth(row.value.substr(3, row.value.size() - 6));
			Use(Ui::Pointer.x < right - wide ? 0 : Ui::Pointer.x < right - wide / 2.0f ? -1 : 1);
		}
		else
			Use(0);
		break;
	}
}

static void DrawSwitch(float x, float y, const Row_t &row)
{
	static std::map<std::string, float> s_places;
	auto [it, is_new] = s_places.try_emplace(row.label, row.is_on ? 1.0f : 0.0f);
	const float t = it->second = Glide(it->second, row.is_on ? 1.0f : 0.0f, 20.0f);

	RoundRect(x, y, 36.0f, 21.0f, 10.5f, Mix(Color(112, 108, 116), Accent(), t), 0.62f + 0.38f * t);
	RoundRect(x + 2.0f + 15.0f * t, y + 2.0f, 17.0f, 17.0f, 8.5f, Paper, 1.0f);
}

static void DrawArrow(float x, float y, bool to_right, const Color &c)
{
	GlassText(x, y, to_right ? "\x9B" : "\x8B", 15.0f, c, true); // Small angles, left and right
}

static void DrawLine(const Window_t &w, const Row_t &row, float y, bool is_selected)
{
	const float x = w.list_x, right = x + w.list_w - 12.0f;
	const bool is_heading = row.section >= 0;

	if (is_heading)
	{
		GlassText(x + 4.0f, y + 12.0f, row.label, 13.5f, is_selected ? Paper : Ink, true);
		const float end = x + 4.0f + GlassWidth(row.label, 13.5f, true);
		GlassText(end + 9.0f, y + 13.0f, row.value, 12.0f, Faint);
		const std::string word = row.is_open ? "Hide" : "Show";
		GlassText(right - GlassWidth(word, 12.0f), y + 13.0f, word, 12.0f, is_selected ? Accent() : Soft);
		return;
	}

	float used = 0.0f; // What stands at the right side
	if (row.slider)
	{
		const float rail = RailOf(w), v = static_cast<float>(atoi(row.value.c_str()));
		const float t = std::clamp((v - row.low) / (row.high - row.low), 0.0f, 1.0f), knob = gSlider == row.slider ? 18.0f : 15.0f;
		RoundRect(rail, y + 16.0f, SliderWidth, 4.0f, 2.0f, Paper, 0.22f);
		RoundRect(rail, y + 16.0f, max(4.0f, SliderWidth * t), 4.0f, 2.0f, Accent(), 1.0f);
		Shadow(rail + SliderWidth * t - knob / 2.0f, y + 19.0f - knob / 2.0f, knob, knob, 6.0f, 0.5f);
		RoundRect(rail + SliderWidth * t - knob / 2.0f, y + 18.0f - knob / 2.0f, knob, knob, knob / 2.0f, Paper, 1.0f);
		GlassText(right - GlassWidth(row.value, 13.0f), y + 9.0f, row.value, 13.0f, Ink);
		used = w.list_x + w.list_w - rail;
	}
	else if (row.is_toggle)
	{
		DrawSwitch(right - 36.0f, y + 7.5f, row);
		used = 48.0f;
	}
	else if (row.adjust && IsChoice(row.value))
	{
		const std::string name = row.value.substr(3, row.value.size() - 6);
		const float wide = ChoiceWidth(name), left = right - wide;
		const bool is_over = is_selected && Ui::Pointer.IsOver(left, y + 5.0f, wide, 26.0f);
		RoundRect(left, y + 5.0f, wide, 26.0f, 7.0f, Paper, is_over ? 0.22f : 0.13f);
		DrawArrow(left + 9.0f, y + 7.0f, false, is_selected ? Ink : Soft);
		DrawArrow(right - 14.0f, y + 7.0f, true, is_selected ? Ink : Soft);
		GlassText(left + (wide - GlassWidth(name, 13.0f)) / 2.0f, y + 9.0f, name, 13.0f, Ink);
		used = wide + 12.0f;
	}
	else
	{
		std::string value = row.value;
		float end = right;
		if (value.ends_with(">"))
		{
			// Opens a page
			value.pop_back();
			while (value.ends_with(' '))
				value.pop_back();
			DrawArrow(end - 6.0f, y + 7.0f, true, is_selected ? Ink : Faint);
			end -= 16.0f;
		}
		if (row.entry)
		{
			const auto icon = U::Catalog::IconOf(*row.entry);
			if (!icon.empty() && FitPicture(icon, end - 48.0f, y + 4.0f, 48.0f, 28.0f, Paper))
				end -= 56.0f;
		}
		const float wide = GlassWidth(value, 13.0f);
		GlassText(end - wide, y + 9.0f, value, 13.0f, Soft);
		used = right - end + wide + 12.0f;
	}
	if (row.has_color)
	{
		used += 28.0f;
		RoundRect(x + w.list_w - used, y + 10.0f, 16.0f, 16.0f, 8.0f, row.color, 1.0f);
		RoundOutline(x + w.list_w - used, y + 10.0f, 16.0f, 16.0f, 8.0f, Paper, 0.5f);
	}

	float label_x = x + 14.0f;
	if (row.is_pinned && gTab != TAB_FAVORITES)
	{
		RoundRect(label_x, y + 10.0f, 6.0f, 6.0f, 3.0f, Accent(), 1.0f);
		label_x += 13.0f;
	}
	const float space = x + w.list_w - used - 16.0f - label_x;
	const bool has_help = !row.help.empty();
	GlassText(label_x, y + (has_help ? 2.5f : 9.0f), row.label, 13.5f, is_selected ? Paper : Ink, false, space);
	if (has_help)
		GlassText(label_x, y + 18.5f, row.help, 11.0f, is_selected ? Soft : Faint, false, space);
}

static void DrawTile(const Row_t &row, float x, float y, float width, bool is_selected)
{
	const float height = TileHeight - TileGap;
	RoundRect(x, y, width, height, 10.0f, Paper, is_selected ? 0.22f : 0.12f);
	if (is_selected)
		RoundOutline(x, y, width, height, 10.0f, Accent(), 1.0f);
	const float grow = is_selected ? 3.0f : 0.0f;
	if (!FitPicture(U::Catalog::IconOf(*row.entry), x + 9.0f - grow, y + 7.0f - grow, width - 18.0f + grow * 2.0f, height - 35.0f + grow * 2.0f, Paper))
		GlassText(x + 9.0f, y + 24.0f, "No picture", 11.0f, Faint);
	const float wide = min(GlassWidth(row.label, 11.5f), width - 12.0f);
	GlassText(x + (width - wide) / 2.0f, y + height - 22.0f, row.label, 11.5f, is_selected ? Paper : Ink, false, width - 11.0f);
	if (row.is_pinned)
		RoundRect(x + width - 14.0f, y + 8.0f, 6.0f, 6.0f, 3.0f, Accent(), 1.0f);
}

static void DrawRows(const Window_t &w, float slide)
{
	const int columns = Columns(), count = static_cast<int>(gRows.size()), lines = (count + columns - 1) / columns;
	static float s_mark = -1.0f;

	if (!count)
	{
		GlassText(w.list_x + 14.0f, w.list_y + 14.0f, "Nothing has this name.", 14.0f, Soft);
		return;
	}
	if (columns > 1)
	{
		const float tile = (w.list_w - TileGap * (columns - 1)) / columns;
		for (int i = gScroll * columns; i < min((gScroll + TileLines) * columns, count); i++)
			DrawTile(gRows[i], w.list_x + i % columns * (tile + TileGap), w.list_y + 4.0f + (i / columns - gScroll) * TileHeight + slide, tile, i == gRow);
		s_mark = -1.0f;
	}
	else
	{
		// Rows that belong together lie on one plate.
		const int last = min(gScroll + VisibleRows, count);
		for (int i = gScroll; i < last;)
		{
			int end = i;
			while (end < last && gRows[end].section < 0)
				end++;
			if (end > i)
			{
				const float y = w.list_y + 4.0f + (i - gScroll) * LineHeight + slide;
				RoundRect(w.list_x, y, w.list_w, (end - i) * LineHeight, 10.0f, Paper, 0.07f);
				for (int k = i + 1; k < end; k++)
					Rect(w.list_x + 14.0f, y + (k - i) * LineHeight, w.list_w - 28.0f, 1.0f / Scale(), Paper, 0.1f);
			}
			i = max(end, i) + 1;
		}

		const float goal = static_cast<float>(gRow - gScroll);
		s_mark = s_mark < 0.0f || fabsf(goal - s_mark) > 3.0f ? goal : Glide(s_mark, goal, 26.0f);
		if (gRow >= gScroll && gRow < last && gRows[gRow].section < 0)
			RoundRect(w.list_x, w.list_y + 4.0f + s_mark * LineHeight + slide, w.list_w, LineHeight, 9.0f, Paper, 0.13f);

		for (int i = gScroll; i < last; i++)
			DrawLine(w, gRows[i], w.list_y + 4.0f + (i - gScroll) * LineHeight + slide, i == gRow);
	}

	if (lines > gScroller.visible)
	{
		const float track = gScroller.visible * gScroller.row_height, thumb = max(20.0f, track * gScroller.visible / lines);
		const float x = w.list_x + w.list_w + 3.0f, y = w.list_y + 4.0f + (track - thumb) * gScroll / (lines - gScroller.visible);
		RoundRect(x, y, 4.0f, thumb, 2.0f, Paper, Ui::Pointer.IsOver(x - 5.0f, w.list_y, 14.0f, track) ? 0.55f : 0.3f);
	}
}

//
// The right side: what the row is about
//

static void DrawInfo(const Window_t &w)
{
	if (w.info_w <= 0.0f)
		return;
	const float x = w.info_x, y = w.list_y + 4.0f, width = w.info_w;

	if (!gGlobal && gPage == PAGE_PRESENCE)
	{
		DrawPresence(x, y, width);
		return;
	}
	DrawStory(x, y, Accent());
	if (gRow >= static_cast<int>(gRows.size()))
		return;

	const Row_t row = gRows[gRow]; // A button can change the list
	if (!row.preview.empty())
	{
		if (RoundPicture(row.preview, x, y, width, width * 9.0f / 16.0f, 10.0f))
			RoundOutline(x, y, width, width * 9.0f / 16.0f, 10.0f, Paper, 0.18f);
		GlassText(x + 2.0f, y + width * 9.0f / 16.0f + 12.0f, row.label, 15.0f, Ink, true, width);
		GlassParagraph(x + 2.0f, y + width * 9.0f / 16.0f + 36.0f, row.help, 12.0f, Soft, width - 4.0f, 6);
		return;
	}
	if (!row.entry)
		return;

	RoundRect(x, y, width, width, 12.0f, Color(0, 0, 0), 0.28f);
	if (!DrawSpawnModel(*row.entry, x + 8.0f, y + 8.0f, width - 16.0f))
		FitPicture(U::Catalog::IconOf(*row.entry), x + 20.0f, y + 20.0f, width - 40.0f, width - 40.0f, Paper);
	RoundOutline(x, y, width, width, 12.0f, Paper, 0.1f);

	GlassText(x + 2.0f, y + width + 10.0f, PreviewName(row), 16.0f, Ink, true, width);
	const auto source = PreviewSource(), story = PreviewStory(); // The row's own help is also at the bottom
	if (!source.empty())
		GlassText(x + 2.0f, y + width + 33.0f, source, 12.0f, Ink, false, width);
	GlassParagraph(x + 2.0f, y + width + (source.empty() ? 36.0f : 53.0f), story.empty() ? row.help : story, 12.0f, Soft, width - 4.0f, source.empty() ? 7 : 6);

	const float by = w.list_y + VisibleRows * LineHeight - 30.0f;
	const float half = row.adjust ? (width - 8.0f) / 2.0f : width;
	if (Button(x, by, half, 32.0f, row.entry->classname.empty() ? "Preview" : "Spawn", true))
		Use(0);
	else if (row.adjust && Button(x + half + 8.0f, by, half, 32.0f, "Carry", false))
		Use(1);
}

static void DrawFooter(const Window_t &w)
{
	const float x = w.list_x, y = w.list_y + VisibleRows * LineHeight + 16.0f, width = WindowWidth - Side - Edge * 2.0f;
	Rect(w.x + Side, y, WindowWidth - Side, 1.0f / Scale(), Paper, 0.12f);
	const bool has_row = gRow < static_cast<int>(gRows.size());

	std::string help = has_row ? gRows[gRow].help : "", bound;
	if (auto bind = has_row ? BindingFor(gRows[gRow].label) : nullptr)
	{
		if (gBinding == bind)
			help = gWasRefused ? "Key unavailable. Choose another key or Esc." : "Press a key to bind. Delete clears the binding. Esc cancels.";
		else
			bound = bind->value ? KeyName(static_cast<int>(bind->value)) + ", F2 rebinds" : "F2 binds a key";
	}
	const float bound_width = bound.empty() ? 0.0f : GlassWidth(bound, 12.0f) + 20.0f;
	GlassParagraph(x + 2.0f, y + 10.0f, help, 12.5f, Ink, width - bound_width - 4.0f, 2);
	if (!bound.empty())
		GlassText(x + width - bound_width + 20.0f, y + 10.0f, bound, 12.0f, Accent());

	float at = x + 2.0f;
	auto key = [&](const char *name, const char *action) {
		const float kw = GlassWidth(name, 11.0f, true) + 12.0f;
		RoundRect(at, y + 53.0f, kw, 19.0f, 5.0f, Paper, 0.14f);
		GlassText(at + 6.0f, y + 55.0f, name, 11.0f, Ink, true);
		GlassText(at + kw + 7.0f, y + 54.5f, action, 11.5f, Soft);
		at += kw + GlassWidth(action, 11.5f) + 23.0f;
	};
	const bool is_entry = has_row && gRows[gRow].entry;
	key("Enter", is_entry ? (gRows[gRow].entry->classname.empty() ? "Preview" : "Spawn") : has_row && gRows[gRow].section >= 0 ? "Show or hide" : "Select");
	if (is_entry && gRows[gRow].adjust)
		key(Columns() > 1 ? "Shift Enter" : "Right", "Carry");
	else if (has_row && gRows[gRow].adjust && gRows[gRow].section < 0)
		key("Left Right", "Change");
	if (has_row && CanPin(gRows[gRow]))
		key("F4", gRows[gRow].is_pinned ? "Unpin" : "Pin");
	key("Tab", "Next tab");
	key("Esc", gGlobal || gPage >= 0 || !gSearch.empty() ? "Back" : "Close");
}

void Menu::PrepareGlass()
{
	std::initializer_list<std::pair<float, int>> sizes = { { 13.5f, FACE_SYSTEM }, { 11.0f, FACE_SYSTEM }, { 13.0f, FACE_SYSTEM }, { 14.0f, FACE_SYSTEM }, { 12.0f, FACE_SYSTEM },
		{ 11.5f, FACE_SYSTEM }, { 12.5f, FACE_SYSTEM }, { 13.5f, FACE_SYSTEM_BOLD }, { 14.0f, FACE_SYSTEM_BOLD }, { 11.0f, FACE_SYSTEM_BOLD }, { 19.0f, FACE_SYSTEM_BOLD },
		{ 15.0f, FACE_SYSTEM_BOLD }, { 13.0f, FACE_SYSTEM_BOLD } };
	for (auto &&[size, face] : sizes)
		PreparePlain({ { Pixels(size), face } });
}

void Menu::DrawGlass(float opacity)
{
	static auto s_last = std::chrono::steady_clock::now();
	const auto now = std::chrono::steady_clock::now();
	gPassed = std::clamp(std::chrono::duration<float>(now - s_last).count(), 0.0f, 0.1f);
	s_last = now;

	// It rises a bit while it appears.
	const float eased = 1.0f - (1.0f - opacity) * (1.0f - opacity);
	Rect(0.0f, 0.0f, Width(), Height, Color(0, 0, 0), 0.26f);

	RefreshRows();
	auto w = Arrange((1.0f - eased) * 14.0f);
	Shadow(w.x, w.y + 12.0f, WindowWidth, WindowHeight, 60.0f, 0.6f);
	Glass(w.x, w.y, WindowWidth, WindowHeight, 14.0f, Smoke, 0.58f);

	DrawSide(w);
	RefreshRows();
	w = Arrange((1.0f - eased) * 14.0f);
	const int count = static_cast<int>(gRows.size());
	if (gRow >= count)
		SetRow(max(count - 1, 0));
	ClickRows(w);

	// A click can change the list. Without this, the old one would be drawn once more.
	RefreshRows();
	w = Arrange((1.0f - eased) * 14.0f);
	const int lines = (static_cast<int>(gRows.size()) + Columns() - 1) / Columns();
	gScroll = std::clamp(gScroll, 0, max(0, lines - VisibleLines()));
	if (gRow >= static_cast<int>(gRows.size()))
		SetRow(max(static_cast<int>(gRows.size()) - 1, 0));

	// Another page comes in from below, or from above on the way up.
	static int s_tab = -1, s_page = -1;
	static float s_slide;
	if (s_tab != gTab || s_page != gPage)
	{
		s_slide = gTab < s_tab || (gTab == s_tab && gPage < s_page) ? -12.0f : 12.0f;
		s_tab = gTab;
		s_page = gPage;
	}
	s_slide = Glide(s_slide, 0.0f, 18.0f);

	const bool can_leave = !gGlobal && gPage >= 0;
	float title = w.list_x + 2.0f;
	if (can_leave)
	{
		const bool is_over = Ui::Pointer.IsOver(title - 2.0f, w.y + 15.0f, 28.0f, 28.0f);
		RoundRect(title - 2.0f, w.y + 15.0f, 28.0f, 28.0f, 8.0f, Paper, is_over ? 0.24f : 0.13f);
		DrawArrow(title + 8.5f, w.y + 18.0f, false, Ink);
		title += 38.0f;
	}
	GlassText(title, w.y + 15.0f, PageName(), 19.0f, Ink, true);
	const std::string counter = std::to_string(gRows.empty() ? 0 : gRow + 1) + " of " + std::to_string(gRows.size());
	GlassText(w.x + WindowWidth - Edge - GlassWidth(counter, 12.0f), w.y + 21.0f, counter, 12.0f, Faint);

	DrawRows(w, s_slide);
	DrawFooter(w);
	DrawInfo(w);
	if (can_leave && TakeClick(w.list_x, w.y + 15.0f, 28.0f, 28.0f))
		LeavePage();

	RoundOutline(w.x, w.y, WindowWidth, WindowHeight, 14.0f, Paper, 0.16f);
	Ui::Pointer.clicked = false;
	Ui::Pointer.moved = false;
}
