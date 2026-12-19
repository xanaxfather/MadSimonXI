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
	if (gRow >= count)
		SetRow(max(count - 1, 0));

	for (int i = gScroll; i < min(gScroll + VisibleRows, count); i++)
	{
		if (!Ui::Pointer.IsOver(ListX, ListY + 4.0f + (i - gScroll) * RowHeight, ListWidth, RowHeight))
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
		constexpr float Track = ListHeight - 8.0f;

		const float thumb = Track * VisibleRows / count;
		const float offset = (Track - thumb) * gScroll / (count - VisibleRows);

		U::Gfx::Rect(ListX + ListWidth - 5.0f, ListY + 4.0f + offset, 2.0f, thumb, Color(150, 146, 138), 0.7f);
	}

	U::Gfx::SmearText(ListX + 1.0f, HelpY, "DESCRIPTION", LabelSize, U::Gfx::White);
	U::Gfx::Slot(ListX, HelpY + 18.0f, ListWidth, 38.0f);

	std::string help = count ? gRows[gRow].help : "Nothing has this name.";

	float help_width = ListWidth - 24.0f;
	if (const auto entry = count ? gRows[gRow].entry : nullptr; entry && !entry->preview.empty())
	{
		constexpr float Height = 32.0f;

		const float width = U::Gfx::PictureWidth(entry->preview, Height) + 8.0f;
		U::Gfx::Picture(entry->preview, ListX + ListWidth - width, HelpY + 21.0f, Height);
		help_width -= width;
	}

	int help_size = ValueSize;
	while (U::Gfx::TextWidth(help.c_str(), help_size) > help_width && help_size > 10)
		help_size--;
	U::Gfx::Text(ListX + 12.0f, HelpY + 29.0f, help.c_str(), help_size, U::Gfx::Normal);

	std::string hint = "Arrows and Enter to use    Tab to switch    Esc to close";
	if (!gSearch.empty())
		hint = "Search: " + gSearch + (gTab == TAB_CHAOS ? "    Right to try it now" : "    Enter to create");
	else if (gTab == TAB_PLAYER && gPage >= 0)
		hint = "Arrows and Enter to use    Esc to go back";
	else if (gTab == TAB_SPAWN && gPage < 0)
		hint = "Enter to open    Type to search in all of them";
	else if (gTab == TAB_SPAWN)
		hint = gPage == U::Catalog::KIND_MONSTER || gPage == U::Catalog::KIND_MISC ? "Enter to create    Type to search    Esc to go back" : "Enter to create    Right to carry it    Type to search    Esc to go back";
	else if (gTab == TAB_CHAOS && gPage >= PAGE_TIMING)
		hint = "Left and right to change    Esc to go back";
	else if (gTab == TAB_CHAOS)
		hint = gPage >= 0 ? "Enter for on or off    Right to try it now    Esc to go back" : "Enter to use    Left and right to change    Type to search";

	U::Gfx::HintBar(PanelX, HintY, PanelWidth, 26.0f);
	U::Gfx::Text(PanelX + (PanelWidth - U::Gfx::TextWidth(hint.c_str(), HintSize)) / 2.0f, HintY + 6.0f, hint.c_str(), HintSize, U::Gfx::White);

	if (IsOpen())
		U::Gfx::Cursor(Ui::Pointer.x, Ui::Pointer.y);

	U::Gfx::SetOpacity(1.0f);
}
