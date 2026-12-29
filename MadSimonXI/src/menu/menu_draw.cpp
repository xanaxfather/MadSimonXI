#include "menu.hpp"
#include "menu_internal.hpp"

#include <algorithm>
#include <map>
#include <sstream>

#include "chaos/chaos.hpp"
#include "entities/own_entities.hpp"
#include "skins/skins.hpp"
#include "skins/packs.hpp"

#include "outfits.hpp"
#include "common/ui.hpp"

#include "utils/catalog.hpp"
#include "utils/gfx.hpp"

using namespace Menu;

static const char c_title[] = "MAD SIMON XI";

constexpr int HeadingSize = 24;
constexpr int RowSize = 15;
constexpr int ValueSize = 13;
constexpr int HintSize = 12;
constexpr int LabelSize = 11;

Color Menu::Accent()
{
	switch (gTheme ? int(gTheme->value) : 0)
	{
	case 1: return Color(247, 175, 74);
	case 2: return Color(119, 200, 255);
	case 3: return Color(95, 222, 171);
	default: return Color(246, 57, 48);
	}
}

constexpr float Rail = ListX + ListWidth - 158, Span = 101;

static std::string SpawnModel(const U::Catalog::Entry_t &e)
{
	if (e.model && std::string_view(e.model).ends_with(".mdl")) return e.model;
	if (e.preview.ends_with(".mdl")) return e.preview;
	if (e.slot.ends_with(".mdl")) return e.slot;
	static const std::map<std::string, std::string> aliases = {
		{"knife","switchblade"}, {"hammer","nightstick"}, {"beretta","glock"}, {"P228","p345"},
		{"uzi","tmp"}, {"mp5k","m16"}, {"crab","slower2"}, {"slowerstuck","tenslower2"},
		{"rcrazy","runningcrazy"}, {"crazybitch","crazywoman"}, {"child","children"},
		{"facelessv","twisterv"}, {"zombie","slower"}, {"nerd","flygare"}, {"generic","player"}, {"twitcher","props/blandat/zombie"}, {"twitcher2","props/blandat/zombie2"},
		{"twitcher3","props/blandat/zombie3"}, {"twitcher4","props/blandat/zombie4"},
		{"bosschainsaw","chainsawguy"}, {"sewerboss","sewer_boss"}, {"doctorboss","doctor_boss"},
		{"booksimonsledgehammer","booksimon_m"}
	};
	auto name = e.classname.substr(e.classname.find('_') + 1);
	if (auto it = aliases.find(name); it != aliases.end()) name = it->second;
	if (e.classname.starts_with("weapon_")) return "models/weapons/" + name + "/w_" + name + ".mdl";
	if (e.kind == U::Catalog::KIND_MONSTER) return "models/" + name + ".mdl";
	return {};
}

// Most monsters show the first version of each part. The weapons of this one are parts.
static int SpawnBody(const U::Catalog::Entry_t &e)
{
	constexpr int Shotgun = 1, Sledgehammer = 4, Flare = 10;
	return e.classname == "monster_booksimon" ? Shotgun : e.classname == "monster_booksimonsledgehammer" ? Sledgehammer + Flare : 0;
}

// Rebuild only when the selected model, active packs or content changes.
static std::vector<Skins::Preview_t> gPreviews;
static int gPreviewIndex;

static void SelectPreview(const U::Catalog::Entry_t &entry)
{
	const auto path = SpawnModel(entry);
	const bool monster = entry.kind == U::Catalog::KIND_MONSTER;
	const int version = Skins::PackVersion(Skins::KIND_MONSTERS);
	const int mode = monster ? static_cast<int>(G::Engine.pfnGetCvarFloat("smn_monster_skins")) : 0;
	static std::string last_id, last_path;
	static int last_version, last_mode;
	static std::weak_ptr<const OwnEntities::Own_t> last_own;
	if (!gPreviews.empty() && last_id == entry.id && last_path == path && last_version == version &&
		last_mode == mode && last_own.lock() == entry.own)
		return;
	last_id = entry.id;
	last_path = path;
	last_version = version;
	last_mode = mode;
	last_own = entry.own;
	gPreviewIndex = 0;
	const int body = entry.own && entry.own->body >= 0 ? entry.own->body : SpawnBody(entry);
	gPreviews.clear();
	if (monster && mode && !path.empty())
		gPreviews = Skins::Previews(path, body);
	if (gPreviews.empty() || Skins::IsMixed() || (entry.own && !entry.own->model.empty()))
		gPreviews.insert(gPreviews.begin(), Skins::Preview_t{ path, entry.own ? "Custom" : "Original", body, entry.own });
}

bool Menu::CycleSkin(const U::Catalog::Entry_t &entry, int direction)
{
	SelectPreview(entry);
	const int count = static_cast<int>(gPreviews.size());
	if (count < 2)
		return false;
	gPreviewIndex = (gPreviewIndex + direction + count) % count;
	return true;
}

std::string Menu::PreviewName(const Row_t &row)
{
	const auto &skin = gPreviews[gPreviewIndex].skin;
	return skin && !skin->name.empty() ? skin->name : row.label;
}

std::string Menu::PreviewSource()
{
	if (gPreviews.size() < 2)
		return {};
	return "<  " + std::to_string(gPreviewIndex + 1) + " / " + std::to_string(gPreviews.size()) + "  >   " + gPreviews[gPreviewIndex].pack;
}

std::string Menu::PreviewStory()
{
	return gPreviews[gPreviewIndex].story;
}

bool Menu::DrawSpawnModel(const U::Catalog::Entry_t &entry, float x, float y, float size)
{
	SelectPreview(entry);
	const auto &preview = gPreviews[gPreviewIndex];
	return !preview.file.empty() && U::Gfx::Turntable(preview.file, x, y, size, entry.kind == U::Catalog::KIND_MONSTER,
		preview.body, preview.skin ? preview.skin : entry.own);
}

static std::vector<std::string> WrapText(const std::string &text, int size, float width)
{
	std::vector<std::string> lines;
	std::istringstream words(text);
	for (std::string word; words >> word;)
	{
		if (lines.empty() || U::Gfx::TextWidth((lines.back() + " " + word).c_str(), size) > width)
			lines.push_back(word);
		else
			lines.back() += " " + word;
	}
	return lines;
}

static void DrawSpawn(const Row_t &row)
{
	using namespace U::Gfx;
	const float x = PanelX + PanelWidth + 14, size = min(268.f, Width() - x - 16);
	if (!row.entry || size < 150) return;
	const auto path = SpawnModel(*row.entry);
	if (path.empty()) return;
	SelectPreview(*row.entry);
	const auto source = PreviewSource();
	const auto story = WrapText(PreviewStory(), 12, size - 26);
	const float bottom = size + (source.empty() ? 32 : 52);
	Panel(x, PanelY, size, bottom + (story.empty() ? 0 : story.size() * 17 + 8));
	for (size_t i = 0; i < story.size(); i++)
		Text(x + 13, PanelY + bottom + i * 17, story[i].c_str(), 12, White);
	Rect(x + 8, PanelY + 8, size - 16, size - 16, Color(0,0,0), .58f);
	if (!DrawSpawnModel(*row.entry, x + 10, PanelY + 10, size - 20))
	{
		const float height = size * .55f;
		const float w = PictureWidth(row.entry->preview, height);
		if (w > 0 && w < size) Picture(row.entry->preview, x + (size-w)/2, PanelY + size*.225f, height);
		else Text(x + 20, PanelY + size/2, "Preview unavailable", 13, Dim);
	}
	Rect(x + 12, PanelY + size + 5, 2, 16, Accent(), 1);
	auto label = PreviewName(row);
	while (!label.empty() && TextWidth(label.c_str(), 14) > size - 36) label.pop_back();
	Text(x + 22, PanelY + size + 5, label.c_str(), 14, White);
	if (!source.empty())
	{
		auto hint = source;
		while (!hint.empty() && TextWidth(hint.c_str(), 12) > size - 26) hint.pop_back();
		Text(x + 13, PanelY + size + 26, hint.c_str(), 12, Dim);
	}
}

static void Overlay()
{
	if (!gOverlay || !gOverlay->value || Ui::IsOpen() || *P::cstate != ca_active || P::gameui->IsGameUIActive())
		return;
	using namespace U::Gfx;
	static std::vector<std::string> active;
	static DWORD refreshed, changed;
	const DWORD now = GetTickCount();
	if (!refreshed || now - refreshed >= 150)
	{
		auto next = Active();
		if (next != active) changed = now;
		active = std::move(next);
		refreshed = now;
	}
	if (active.empty()) return;

	// Show details briefly after changes, then leave only a small corner indicator.
	const int visible = (gOverlay->value >= 2 || now - changed < 3500) ? min(6, int(active.size())) : 0;
	const std::string title = std::to_string(active.size()) + "  ACTIVE";
	const float right = Width() - 16;
	float width = TextWidth(title.c_str(), 11) + 32;
	for (int i = 0; i < visible; ++i)
		width = max(width, TextWidth(active[i].c_str(), 12) + 24);
	const float x = right - width;
	Rect(x, 16, width, 23, Color(0, 0, 0), 0.62f);
	Rect(x + 10, 25, 5, 5, Accent(), 1);
	Text(x + 22, 21, title.c_str(), 11, White);
	if (visible)
	{
		Rect(x, 39, width, 5 + visible * 17, Color(0, 0, 0), 0.46f);
		for (int i = 0; i < visible; ++i)
			Text(x + 10, 41 + 17*i, active[i].c_str(), 12, White);
	}
}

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
			if (gGlobal) { gGlobal = false; gSearch.clear(); }
			SetTab(i);
			Ui::Pointer.clicked = false;
		}

		U::Gfx::SmearText(x, TabsY, c_tabNames[i], TabSize,
			i == gTab ? Accent() : hovered ? Color(255, 255, 255) : Color(176, 173, 168));

		x += widths[i] + gap;
	}
}

static const std::string &SlotOf(const U::Catalog::Entry_t &entry)
{
	return entry.slot.empty() ? U::Catalog::IconOf(entry) : entry.slot;
}

static void DrawValue(const Row_t &row, float y, bool selected)
{
	float right = ListX + ListWidth - 14.0f;

	if (row.entry && !SlotOf(*row.entry).empty())
		right -= U::Gfx::PictureWidth(SlotOf(*row.entry), RowHeight);

	if (row.slider)
	{
		const float v = float(atoi(row.value.c_str()));
		const float fill = Span * std::clamp((v - row.low) / (row.high - row.low), 0.f, 1.f);
		U::Gfx::Rect(Rail, y + 11, Span, 2, U::Gfx::Dim, 0.38f);
		U::Gfx::Rect(Rail, y + 11, fill, 2, Accent(), 0.9f);
		U::Gfx::Rect(Rail + fill - 2, y + 7, 4, 10, selected ? U::Gfx::White : Accent(), 1);
	}
	if (row.has_color)
		U::Gfx::Rect(Rail - 24.0f, y + 6.0f, 11.0f, 11.0f, row.color, 1.0f);
	if (row.is_toggle)
	{
		constexpr float Box = 13.0f;

		right -= Box;
		U::Gfx::Rect(right, y + 5.0f, Box, Box, Color(0, 0, 0), 0.7f);
		U::Gfx::Outline(right, y + 5.0f, Box, Box, Color(150, 146, 138), row.is_on ? 0.8f : 0.45f);
		if (row.is_on)
			U::Gfx::Rect(right + 3.0f, y + 8.0f, Box - 6.0f, Box - 6.0f, Accent(), 1.0f);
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
		{ "PLAYER", HeadingSize }, { "DESCRIPTION", LabelSize }, { "God mode", RowSize },
	};
	constexpr size_t Count = std::size(c_smears) + TAB_COUNT;

	if (s_step > Count + 2)
		return;

	if (s_step == 0)
	{
		U::Gfx::PrepareFonts({ RowSize, ValueSize, HintSize, TabSize, HeadingSize, LabelSize, TitleSize, 14, 10 });
		if (IsGlass())
			PrepareGlass();
	}
	else if (!U::Gfx::AreFontsReady())
		return;
	else if (s_step <= Count)
	{
		if (s_step <= TAB_COUNT)
			U::Gfx::PrepareSmear(c_tabNames[s_step - 1], TabSize);
		else
			U::Gfx::PrepareSmear(c_smears[s_step - 1 - TAB_COUNT].first, c_smears[s_step - 1 - TAB_COUNT].second);
	}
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
	if (gGlobal || !gSearch.empty())
		U::Gfx::Text(PanelX + 12, HintY + 8, Fit("Search: " + gSearch, 193, HintSize).c_str(), HintSize, U::Gfx::White);
	else
	{
		key(PanelX + 12, "WHEEL", "Scroll");
		if (gTab == TAB_SPAWN && gPage >= 0 && gPage != U::Catalog::KIND_MONSTER && gPage != U::Catalog::KIND_MISC)
			key(PanelX + 119, "RIGHT", "Carry");
		else if (gTab == TAB_CHAOS && gPage >= 0 && gPage < PAGE_TIMING)
			key(PanelX + 119, "RIGHT", "Try");
		else
			key(PanelX + 109, "CTRL F", "Search");
	}
	const bool has_row = gRow < int(gRows.size());
	if (has_row && CanPin(gRows[gRow]))
		key(PanelX + 214, "F4", gRows[gRow].is_pinned ? "Unpin" : "Pin");
	const auto entry = has_row ? gRows[gRow].entry : nullptr;
	key(PanelX + 296, "ENTER", !entry ? "Select" : entry->classname.empty() ? "Preview" : "Spawn");
	key(PanelX + 408, "ESC", gGlobal || gPage >= 0 || !gSearch.empty() ? "Back" : "Close");
}

void Menu::Draw()
{
	Overlay();
	static Ui::Fade s_fade;

	const float opacity = s_fade.Update(IsOpen());
	if (opacity <= 0.0f)
	{
		Prepare();
		return;
	}

	U::Gfx::SetOpacity(opacity);
	if (IsGlass())
	{
		DrawGlass(opacity);
		U::Gfx::Cursor(Ui::Pointer.x, Ui::Pointer.y);
		U::Gfx::SetOpacity(1.0f);
		return;
	}
	gScroller.x = ListX;
	gScroller.y = ListY;
	gScroller.width = ListWidth;
	gScroller.visible = VisibleRows;
	gScroller.row_height = RowHeight;

	// Darkest behind the menu, the rest of the game stays in view.
	U::Gfx::Fade(0.0f, 0.0f, 820.0f, U::Gfx::Height, Color(0, 0, 0), 0.72f);

	U::Gfx::SmearText(PanelX + (PanelWidth - U::Gfx::TextWidth(c_title, TitleSize)) / 2.0f, TitleY, c_title, TitleSize, U::Gfx::White);

	// Tabs go first: a click on one changes the items below.
	DrawTabs();
	if (Ui::Pointer.clicked && Ui::Pointer.IsOver(PanelX + 109, HintY, 102, 32) && !gGlobal && gSearch.empty()
		&& !((gTab == TAB_SPAWN || gTab == TAB_CHAOS) && gPage >= 0))
	{
		gGlobal = true;
		gPage = -1;
		SetTab(gTab);
		Ui::Pointer.clicked = false;
	}
	RefreshRows();

	int count = static_cast<int>(gRows.size());
	static const char *slider;
	if (!Ui::Pointer.held || !IsOpen())
		slider = nullptr;
	const bool dragging = gScroller.Drag(IsOpen(), count, gRow, gScroll);
	if (gRow >= count)
		SetRow(max(count - 1, 0));

	for (int i = gScroll; i < min(gScroll + VisibleRows, count); i++)
	{
		auto &row = gRows[i];
		if (row.slider && (slider == row.slider || (Ui::Pointer.clicked && Ui::Pointer.IsOver(Rail - 5,
			ListY + 4 + (i - gScroll) * RowHeight, Span + 10, RowHeight))))
		{
			gRow = i;
			slider = row.slider;
			const float t = std::clamp((Ui::Pointer.x - Rail) / Span, 0.f, 1.f);
			const float value = row.low + roundf(t * (row.high - row.low) / row.step) * row.step;
			if (int(value) != atoi(row.value.c_str()))
			{
				if (!strcmp(slider, "smn_blood") || !strcmp(slider, "smn_health"))
					Ui::Run(std::string(slider) + " " + std::to_string(int(value)));
				else
					G::Engine.Cvar_SetValue(const_cast<char *>(slider), value);
			}
			row.value = std::to_string(int(value)) + (row.value.ends_with("%") ? "%" : "");
			Ui::Pointer.clicked = false;
			break;
		}
		if (slider || dragging || !Ui::Pointer.IsOver(ListX, ListY + 4.0f + (i - gScroll) * RowHeight, ListWidth, RowHeight))
			continue;

		if (Ui::Pointer.moved || Ui::Pointer.clicked)
			gRow = i;

		if (Ui::Pointer.clicked)
		{
			// Spawn pictures share the same right-hand hit area as the carry action.
			const float right = ListX + ListWidth - 14.0f;
			const float width = U::Gfx::TextWidth(gRows[i].value.c_str(), ValueSize)
				+ (gRows[i].entry ? U::Gfx::PictureWidth(SlotOf(*gRows[i].entry), RowHeight) : 0.0f);

			const bool on_value = gRows[i].adjust && !gRows[i].is_toggle && Ui::Pointer.x >= right - width - 6.0f;
			Use(!on_value ? 0 : (gRows[i].entry || Ui::Pointer.x >= right - width / 2.0f) ? 1 : -1);
			break;
		}
	}

	Ui::Pointer.clicked = false;
	Ui::Pointer.moved = false;

	// A click can change the list. Without this, the old one would be drawn once more.
	RefreshRows();
	count = static_cast<int>(gRows.size());
	gScroll = std::clamp(gScroll, 0, max(0, count - VisibleRows));
	if (gRow >= count)
		SetRow(max(count - 1, 0));

	U::Gfx::Panel(PanelX, PanelY, PanelWidth, PanelHeight);
	U::Gfx::Fade(PanelX + 1, PanelY + 1, PanelWidth - 2, 42, Accent(), 0.09f);
	U::Gfx::Rect(PanelX + Pad, PanelY + 42, 30, 2, Accent(), 0.85f);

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
				- U::Gfx::PictureWidth(SlotOf(*row.entry), RowHeight);
			while (label_size > 10 && U::Gfx::TextWidth(row.label.c_str(), label_size) > available)
				label_size--;
		}

		// A category stands out, and what belongs to it stands a bit further in.
		const bool is_heading = row.section >= 0;
		const float label_x = ListX + (is_heading ? 28.0f : row.is_inside ? 28.0f : 14.0f);
		if (is_heading)
		{
			U::Gfx::Rect(ListX + 1.0f, y + 1.0f, ListWidth - 12.0f, RowHeight - 2.0f, Color(120, 112, 104), 0.16f);
			const Color &c = i == gRow ? U::Gfx::White : Accent();
			U::Gfx::Rect(ListX + 12.0f, y + 10.5f, 9.0f, 2.0f, c, 1.0f);
			if (!row.is_open)
				U::Gfx::Rect(ListX + 15.5f, y + 7.0f, 2.0f, 9.0f, c, 1.0f);
		}

		if (row.is_pinned && gTab != TAB_FAVORITES)
			U::Gfx::Rect(ListX + 5.0f, y + 9.0f, 5.0f, 5.0f, Accent(), 1.0f);

		if (i == gRow)
		{
			U::Gfx::Fade(ListX + 1.0f, y, ListWidth - 2.0f, RowHeight, Accent(), 0.23f);
			U::Gfx::Rect(ListX + 1.0f, y, 2.0f, RowHeight, Accent(), 1.0f);
			U::Gfx::SmearText(label_x, y + 3.0f, row.label.c_str(), label_size, Accent());
		}
		else
			U::Gfx::Text(label_x, y + 3.0f, row.label.c_str(), label_size, is_heading ? U::Gfx::White : U::Gfx::Normal);

		DrawValue(row, y, i == gRow);
		if (row.entry && !SlotOf(*row.entry).empty())
		{
			auto &&picture = SlotOf(*row.entry);
			U::Gfx::Picture(picture, ListX + ListWidth - U::Gfx::PictureWidth(picture, RowHeight) - 10.0f, y, RowHeight);
		}
	}

	gScroller.Draw(count, gScroll, Accent());

	U::Gfx::SmearText(ListX + 1.0f, HelpY, "DESCRIPTION", LabelSize, U::Gfx::White);
	U::Gfx::Slot(ListX, HelpY + 18.0f, ListWidth, 54.0f);

	std::string help = count ? gRows[gRow].help : "Nothing has this name.";
	if (count)
	{
		if (auto bind = BindingFor(gRows[gRow].label))
		{
			if (gBinding == bind)
				help = gWasRefused ? "Key unavailable. Choose another key or Esc." : "Press a key to bind. Delete clears the binding. Esc cancels.";
			else
			{
				const auto key = bind->value ? KeyName(int(bind->value)) + "   /   F2 rebind" : std::string("F2  Bind key");
				U::Gfx::Text(ListX + ListWidth - U::Gfx::TextWidth(key.c_str(), LabelSize), HelpY, key.c_str(), LabelSize, Accent());
			}
		}
	}

	float help_width = ListWidth - 24.0f;
	if (const auto entry = count ? gRows[gRow].entry : nullptr; entry && !entry->preview.empty())
	{
		constexpr float Height = 32.0f;

		const float width = U::Gfx::PictureWidth(entry->preview, Height) + 8.0f;
		U::Gfx::Picture(entry->preview, ListX + ListWidth - width, HelpY + 29.0f, Height);
		help_width -= width;
	}

	Description(help, help_width);

	if (count && gRows[gRow].entry) DrawSpawn(gRows[gRow]);
	if (!gGlobal && gPage == PAGE_PRESENCE)
		DrawPresence(PanelX + PanelWidth + 14.0f, PanelY, 330.0f);
	DrawStory(PanelX + PanelWidth + 14, PanelY, Accent());

	// The picture of a map, beside the menu
	if (count && !gRows[gRow].preview.empty())
	{
		constexpr float Height = 216.0f, Edge = 8.0f;
		const float width = U::Gfx::PictureWidth(gRows[gRow].preview, Height);
		if (width > 0.0f)
		{
			const float x = PanelX + PanelWidth + 14.0f;
			U::Gfx::Panel(x, PanelY, width + Edge * 2.0f, Height + Edge * 2.0f + 22.0f);
			U::Gfx::Picture(gRows[gRow].preview, x + Edge, PanelY + Edge, Height);
			U::Gfx::Text(x + Edge + 2.0f, PanelY + Height + Edge + 7.0f, gRows[gRow].label.c_str(), ValueSize, U::Gfx::White);
		}
	}

	Footer();

	if (IsOpen())
		U::Gfx::Cursor(Ui::Pointer.x, Ui::Pointer.y);

	U::Gfx::SetOpacity(1.0f);
}
