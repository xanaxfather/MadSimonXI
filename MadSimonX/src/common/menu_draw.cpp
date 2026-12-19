#include "menu.hpp"
#include "menu_internal.hpp"

#include <algorithm>

#include "chaos/chaos.hpp"

#include "common/outfits.hpp"
#include "common/ui.hpp"

#include "utils/catalog.hpp"
#include "utils/gfx.hpp"

using namespace Menu;

static const char c_title[] = "MADSIMON X";

constexpr int HeadingSize = 24;
constexpr int RowSize = 15;
constexpr int ValueSize = 13;
constexpr int HintSize = 12;
constexpr int LabelSize = 11;

static void DrawTabs()
{
	float widths[TAB_COUNT];
	float gap = PanelWidth - 24.0f;

	for (int i = 0; i < TAB_COUNT; i++)
	{
		widths[i] = U::Gfx::TextWidth(c_tabNames[i], TabSize);
		gap -= widths[i];
	}
	gap /= TAB_COUNT - 1;

	float x = PanelX + 12.0f;
	for (int i = 0; i < TAB_COUNT; i++)
	{
		const bool hovered = Ui::Pointer.IsOver(x - gap / 2, TabsY - 4.0f, widths[i] + gap, 28.0f);

		if (hovered && Ui::Pointer.clicked)
		{
			SetTab(i);
			Ui::Pointer.clicked = false;
		}

		U::Gfx::SmearText(x, TabsY, c_tabNames[i], TabSize,
			i == gTab ? U::Gfx::Red : hovered ? Color(255, 255, 255) : Color(176, 173, 168));

		x += widths[i] + gap;
	}
}

static void DrawValue(const Row_t &row, float y, bool selected)
{
	float right = ListX + ListWidth - 14.0f;

	if (row.entry && !row.entry->slot.empty())
		right -= U::Gfx::PictureWidth(row.entry->slot, RowHeight);

	if (row.is_toggle)
	{
		constexpr float Box = 13.0f;

		right -= Box;
		U::Gfx::Rect(right, y + 5.0f, Box, Box, Color(0, 0, 0), 0.7f);
		U::Gfx::Outline(right, y + 5.0f, Box, Box, Color(150, 146, 138), row.is_on ? 0.8f : 0.45f);
		if (row.is_on)
			U::Gfx::Rect(right + 3.0f, y + 8.0f, Box - 6.0f, Box - 6.0f, U::Gfx::Red, 1.0f);
		right -= 8.0f;
	}

	const char *text = row.value.c_str();
	U::Gfx::Text(right - U::Gfx::TextWidth(text, ValueSize), y + 4.0f, text, ValueSize,
		(row.is_toggle ? row.is_on : selected) ? U::Gfx::White : U::Gfx::Dim);
}

//
// Everything that takes a moment when it is needed for the first time, so that
// the menu opens without a pause. One step for every picture of the game, the
// fonts are made by another thread meanwhile.
//
static void Prepare()
{
	static size_t s_step;

	static const std::pair<const char *, int> c_smears[] =
	{
		{ c_title, TitleSize },
		{ c_tabNames[0], TabSize }, { c_tabNames[1], TabSize }, { c_tabNames[2], TabSize }, { c_tabNames[3], TabSize }, { c_tabNames[4], TabSize }, { c_tabNames[5], TabSize }, { c_tabNames[6], TabSize },
		{ "PLAYER", HeadingSize }, { "DESCRIPTION", LabelSize }, { "God mode", RowSize },
	};
	constexpr size_t Count = std::size(c_smears);

	if (s_step > Count + 2)
		return;

	if (s_step == 0)
		U::Gfx::PrepareFonts({ RowSize, ValueSize, HintSize, TabSize, HeadingSize, LabelSize, TitleSize, 14, 10 });
	else if (!U::Gfx::AreFontsReady())
		return;
	else if (s_step <= Count)
		U::Gfx::PrepareSmear(c_smears[s_step - 1].first, c_smears[s_step - 1].second);
	else if (s_step == Count + 1)
		U::Catalog::All();
	else
		Chaos::Entries();

	s_step++;
}

static std::string Fit(std::string text, float width, int size)
{
	if (U::Gfx::TextWidth(text.c_str(), size) <= width)
		return text;
	while (!text.empty() && U::Gfx::TextWidth((text + "...").c_str(), size) > width)
		text.pop_back();
	return text + "...";
}

static void Description(const std::string &text, float width)
{
	std::vector<std::string> lines;
	int size = ValueSize;
	for (; size >= 10; --size)
	{
		lines.clear();
		for (size_t begin = 0; begin < text.size();)
		{
			auto end = text.find(' ', begin);
			while (end != text.npos)
			{
				const auto next = text.find(' ', end + 1);
				if (U::Gfx::TextWidth(text.substr(begin, next - begin).c_str(), size) > width)
					break;
				end = next;
			}
			lines.push_back(text.substr(begin, end - begin));
			if (end == text.npos)
				break;
			begin = end + 1;
		}
		if (lines.size() <= 3 && std::all_of(lines.begin(), lines.end(), [=](const auto &s) { return U::Gfx::TextWidth(s.c_str(), size) <= width; }))
			break;
	}
	size = max(size, 10);
	if (lines.size() > 3)
	{
		lines.resize(3);
		lines.back() += "...";
	}
	const float step = size + 2.f;
	float y = HelpY + 45.f - step * lines.size() / 2;
	for (const auto &line : lines)
	{
		U::Gfx::Text(ListX + 12, y, Fit(line, width, size).c_str(), size, U::Gfx::Normal);
		y += step;
	}
}

static void Footer()
{
	U::Gfx::Slot(PanelX, HintY, PanelWidth, 32);
	auto key = [](float x, const char *name, const char *action)
	{
		const float w = U::Gfx::TextWidth(name, LabelSize) + 12;
		U::Gfx::Rect(x, HintY + 7, w, 18, Color(72, 65, 60), 0.55f);
		U::Gfx::Outline(x, HintY + 7, w, 18, Color(166, 157, 148), 0.5f);
		U::Gfx::Text(x + 6, HintY + 9, name, LabelSize, U::Gfx::White);
		U::Gfx::Text(x + w + 7, HintY + 8, action, HintSize, U::Gfx::Normal);
	};
	if (!gSearch.empty())
		U::Gfx::Text(PanelX + 12, HintY + 8, Fit("Search: " + gSearch, 193, HintSize).c_str(), HintSize, U::Gfx::White);
	else
	{
		key(PanelX + 12, "WHEEL", "Scroll");
		if (gTab == TAB_SPAWN && gPage >= 0 && gPage != U::Catalog::KIND_MONSTER && gPage != U::Catalog::KIND_MISC)
			key(PanelX + 119, "RIGHT", "Carry");
		else if (gTab == TAB_CHAOS && gPage >= 0 && gPage < PAGE_TIMING)
			key(PanelX + 119, "RIGHT", "Try");
		else if (HasPages())
			key(PanelX + 119, "TYPE", "Search");
		else
			key(PanelX + 119, "TAB", "Switch");
	}
	const bool spawn = gTab == TAB_SPAWN && (gPage >= 0 || !gSearch.empty());
	key(PanelX + 218, "ENTER", spawn ? "Spawn" : "Select");
	key(PanelX + 337, "ESC", gPage >= 0 || !gSearch.empty() ? "Back" : "Close");
}

void Menu::Draw()
{
	static Ui::Fade s_fade;

	const float opacity = s_fade.Update(IsOpen());
	if (opacity <= 0.0f)
	{
		Prepare();
		return;
	}

	U::Gfx::SetOpacity(opacity);

	// Darkest behind the menu, the rest of the game stays in view.
	U::Gfx::Fade(0.0f, 0.0f, 820.0f, U::Gfx::Height, Color(0, 0, 0), 0.72f);

	U::Gfx::SmearText(PanelX + (PanelWidth - U::Gfx::TextWidth(c_title, TitleSize)) / 2.0f, TitleY, c_title, TitleSize, U::Gfx::White);

	// Tabs go first: a click on one changes the items below.
	DrawTabs();
	RefreshRows();

	const int count = static_cast<int>(gRows.size());
	static bool dragging;
	static float dragOffset;
	if (!Ui::Pointer.held || count <= VisibleRows || !IsOpen())
		dragging = false;
	constexpr float track = ListHeight - 8.f;
	const float thumb = max(20.f, track * VisibleRows / max(count, 1));
	const float mouse = Ui::Pointer.y - ListY - 4.f;
	if (count > VisibleRows && Ui::Pointer.clicked && Ui::Pointer.IsOver(ListX + ListWidth - 10, ListY, 10, ListHeight))
	{
		const float delta = mouse - (track - thumb) * gScroll / (count - VisibleRows);
		dragOffset = delta >= 0 && delta <= thumb ? delta : thumb / 2;
		dragging = true;
		Ui::Pointer.clicked = false;
	}
	if (dragging)
	{
		const int row = gRow - gScroll;
		gScroll = int(std::clamp((mouse - dragOffset) / (track - thumb), 0.f, 1.f) * (count - VisibleRows) + 0.5f);
		gRow = gScroll + std::clamp(row, 0, VisibleRows - 1);
	}
	gScroll = std::clamp(gScroll, 0, max(0, count - VisibleRows));
	if (gRow >= count)
		SetRow(max(count - 1, 0));

	for (int i = gScroll; i < min(gScroll + VisibleRows, count); i++)
	{
		if (dragging || !Ui::Pointer.IsOver(ListX, ListY + 4.0f + (i - gScroll) * RowHeight, ListWidth, RowHeight))
			continue;

		if (Ui::Pointer.moved || Ui::Pointer.clicked)
			gRow = i;

		if (Ui::Pointer.clicked)
		{
			// Spawn pictures share the same right-hand hit area as the carry action.
			const float right = ListX + ListWidth - 14.0f;
			const float width = U::Gfx::TextWidth(gRows[i].value.c_str(), ValueSize)
				+ (gRows[i].entry ? U::Gfx::PictureWidth(gRows[i].entry->slot, RowHeight) : 0.0f);

			const bool on_value = gRows[i].adjust && !gRows[i].is_toggle && Ui::Pointer.x >= right - width - 6.0f;
			Use(!on_value ? 0 : (gRows[i].entry || Ui::Pointer.x >= right - width / 2.0f) ? 1 : -1);
			break;
		}
	}

	Ui::Pointer.clicked = false;
	Ui::Pointer.moved = false;

	U::Gfx::Panel(PanelX, PanelY, PanelWidth, PanelHeight);

	std::string heading = PageName();
	for (auto &&c : heading)
		c = static_cast<char>(toupper(c));
	U::Gfx::SmearText(PanelX + Pad + 2.0f, PanelY + 13.0f, heading.c_str(), HeadingSize, U::Gfx::White);

	const std::string counter = std::to_string(count ? gRow + 1 : 0) + " / " + std::to_string(count);
	U::Gfx::Text(PanelX + PanelWidth - Pad - U::Gfx::TextWidth(counter.c_str(), HintSize), PanelY + 26.0f, counter.c_str(), HintSize, U::Gfx::Dim);

	U::Gfx::Slot(ListX, ListY, ListWidth, ListHeight);

	for (int i = gScroll; i < min(gScroll + VisibleRows, count); i++)
	{
		auto &&row = gRows[i];
		const float y = ListY + 4.0f + (i - gScroll) * RowHeight;

		int label_size = RowSize;
		if (row.entry)
		{
			const float available = ListWidth - 34.0f - U::Gfx::TextWidth(row.value.c_str(), ValueSize)
				- U::Gfx::PictureWidth(row.entry->slot, RowHeight);
			while (label_size > 10 && U::Gfx::TextWidth(row.label.c_str(), label_size) > available)
				label_size--;
		}

		if (i == gRow)
		{
			U::Gfx::Fade(ListX + 1.0f, y, ListWidth - 2.0f, RowHeight, Color(120, 6, 4), 0.5f);
			U::Gfx::Rect(ListX + 1.0f, y, 2.0f, RowHeight, U::Gfx::Red, 1.0f);
			U::Gfx::SmearText(ListX + 14.0f, y + 3.0f, row.label.c_str(), label_size, Color(236, 34, 26));
		}
		else
			U::Gfx::Text(ListX + 14.0f, y + 3.0f, row.label.c_str(), label_size, U::Gfx::Normal);

		DrawValue(row, y, i == gRow);
		if (row.entry && !row.entry->slot.empty())
		{
			auto &&picture = row.entry->slot;
			U::Gfx::Picture(picture, ListX + ListWidth - U::Gfx::PictureWidth(picture, RowHeight) - 10.0f, y, RowHeight);
		}
	}

	if (count > VisibleRows)
	{
		const bool hover = dragging || Ui::Pointer.IsOver(ListX + ListWidth - 10, ListY, 10, ListHeight);
		const float offset = (track - thumb) * gScroll / (count - VisibleRows);

		U::Gfx::Rect(ListX + ListWidth - 7, ListY + 4, 4, track, Color(74, 70, 65), 0.48f);
		U::Gfx::Rect(ListX + ListWidth - 7, ListY + 4 + offset, 4, thumb, hover ? U::Gfx::Red : U::Gfx::Dim, 0.95f);
	}

	U::Gfx::SmearText(ListX + 1.0f, HelpY, "DESCRIPTION", LabelSize, U::Gfx::White);
	U::Gfx::Slot(ListX, HelpY + 18.0f, ListWidth, 54.0f);

	std::string help = count ? gRows[gRow].help : "Nothing has this name.";

	float help_width = ListWidth - 24.0f;
	if (const auto entry = count ? gRows[gRow].entry : nullptr; entry && !entry->preview.empty())
	{
		constexpr float Height = 32.0f;

		const float width = U::Gfx::PictureWidth(entry->preview, Height) + 8.0f;
		U::Gfx::Picture(entry->preview, ListX + ListWidth - width, HelpY + 29.0f, Height);
		help_width -= width;
	}

	Description(help, help_width);
	Footer();

	if (IsOpen())
		U::Gfx::Cursor(Ui::Pointer.x, Ui::Pointer.y);

	U::Gfx::SetOpacity(1.0f);
}
