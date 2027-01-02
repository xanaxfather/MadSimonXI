#include "bots_internal.hpp"

#include <algorithm>

#include "common/ui.hpp"
#include "utils/gfx.hpp"
#include "world/world.hpp"

using namespace Bots;

//
// The page behind "Co-op with Bots" in the main menu. It lies on the same plate as the statistics
// and the Unlockables of the game. statistics_page.cpp shows it, and gives it the mouse and the keys.
// Everything here is also in our own menu, which works while you play.
//

namespace
{
	enum Mode_t { STORY, CUSTOM, CAMPAIGN, MANHUNT, SUICIDE, OTHER, MODE_COUNT };
	constexpr const char *c_modes[] = { "Simon's story", "Custom campaign", "Co-op campaign", "Manhunt", "Suicide mode", "Other co-op maps" };
	constexpr const char *c_mode_help[] = {
		"The whole story of the game, with partners who come through every door.",
		"Any campaign that you have installed, with partners.",
		"The co-op campaign of the game. Bots take the places that are free.",
		"The Manhunt maps of the game, with bots in the free places.",
		"One wave after the other, with bots in the free places.",
		"All other co-op maps that are installed." };

	struct Choice_t { float value; const char *name; };
	struct Option_t { const char *name, *cvar, *help; std::vector<Choice_t> choices; };

	const std::vector<Choice_t> c_yes = { { 0, "Off" }, { 1, "On" } };

	const std::vector<Option_t> &Options(int tab)
	{
		static const std::vector<Option_t> s_options[] = {
			{
				{ "Skill", "smn_bots_skill", "Counts for all of them. Noobs miss and panic, an aimbot never misses.", { { 0, "Noob" }, { 1, "Rookie" }, { 2, "Regular" }, { 3, "Veteran" }, { 4, "Aimbot" }, { 5, "Mixed" } } },
				{ "Behavior", "smn_bots_style", "Careful ones stay close to you. Bold ones look for enemies.", { { 0, "Mixed" }, { 1, "Balanced" }, { 2, "Careful" }, { 3, "Bold" } } },
				{ "Weapons", "smn_bots_weapons", "What they bring along.", { { 0, "Pistols" }, { 1, "Random" }, { 2, "Big guns" }, { 3, "Melee only" } } },
				{ "Two weapons at once", "smn_bots_dual", "Good ones take a second pistol or small gun.", c_yes },
				{ "Distance to you", "smn_bots_distance", "How far behind they stay.", { { 80, "Very close" }, { 140, "Normal" }, { 240, "Far" }, { 400, "Very far" } } },
				{ "Come when lost", "smn_bots_catch_up", "If they are stuck, or you went where they can not go.", { { 0, "Only far away" }, { 1, "Normal" }, { 2, "At once" } } },
				{ "Flashlights", "smn_bots_light", "They switch them on where it is dark.", c_yes },
				{ "Names", "smn_bots_names", "Over their heads, with their health.", c_yes },
				{ "They talk", "smn_bots_talk", "With the voices of the officers.", { { 0, "Never" }, { 1, "Sometimes" }, { 2, "A lot" } } },
				{ "Chaos hits them, too", "smn_bots_chaos", "In the Chaos Mode of Mad Simon XI.", c_yes },
			},
			{
				{ "Enemies go for them", "smn_bots_hunted", "Annoying are saw runners, saw crazies, tallers, strangers, the drowned.", { { 0, "Never" }, { 1, "All" }, { 2, "Not the annoying" } } },
				{ "Sawrunner, too", "smn_bots_hunted_sawrunner", "Off: it only goes for you, and its saw does nothing to them.", c_yes },
				{ "Saw crazy, too", "smn_bots_hunted_sawcrazy", "Off: it only goes for you, and its saw does nothing to them.", c_yes },
				{ "Hold fire", "smn_bots_hold_fire", "They only shoot at what you order them to attack.", c_yes },
				{ "Damage in the story", "smn_bots_damage", "In co-op they have the weapons of the game.", { { 0, "None" }, { 0.5f, "x0.5" }, { 1, "x1" }, { 2, "x2" }, { 5, "x5" } } },
				{ "Never fall in the story", "smn_bots_immortal", "Nothing hurts them there.", c_yes },
				{ "You can hurt them", "smn_bots_hurt_by_you", "With your shots.", c_yes },
				{ "They can hurt you", "smn_bots_hurt_you", "With stray shots. Good ones look out for you.", c_yes },
				{ "You: two weapons", "smn_coop_dual", "The game does not allow it in co-op. For the one who hosts the game.", c_yes },
			},
			{
				{ "Hand things out", "smn_bots_share", "Ammunition and weapons, to whoever needs them, you or another bot.", c_yes },
				{ "Own supplies", "smn_bots_supplies", "A magazine when they run low, and a new syringe after a while.", c_yes },
				{ "Revive players", "smn_bots_revive", "They run to whoever lies on the ground.", c_yes },
				{ "Morphine for Simon", "smn_bots_medic", "In the story, when you are badly hurt.", c_yes },
				{ "Pick things up", "smn_bots_loot", "Weapons, ammunition and morphine, in co-op.", { { 0, "Never" }, { 1, "What you leave" }, { 2, "Everything" } } },
				{ "Bring you things", "smn_bots_fetch", "Puzzle items, and in the story ammunition and morphine.", { { 0, "Only if told" }, { 1, "What you leave" }, { 2, "Everything" } } },
			},
		};
		return s_options[tab - 1];
	}

	constexpr const char *c_tabs[] = { "GAME", "BOTS", "FIGHTING", "HELPING" };
	constexpr int TabCount = 4, RowsPerColumn = 8, RowHeight = 28;

	int gTab, gRow = -1, gMode = CAMPAIGN;
	size_t gMap[MODE_COUNT];

	const Color c_black(4, 3, 3), c_steel(129, 119, 111), c_line(58, 52, 50), c_red(171, 30, 22), c_dark(105, 99, 95), c_light(205, 198, 192), c_hot(26, 20, 19);

	bool IsStory() { return gMode == STORY || gMode == CUSTOM; }

	std::vector<World::Map_t> MapsOf(int mode)
	{
		std::vector<World::Map_t> maps;
		for (auto &&map : CoopMaps())
			if (mode == (map.name.starts_with("cof_campaign") ? CAMPAIGN : map.name.starts_with("cof_manhunt") ? MANHUNT : map.name.starts_with("cof_suicide") ? SUICIDE : OTHER))
				maps.push_back(map);
		return maps;
	}

	const World::Custom_t *Custom()
	{
		const auto &customs = World::Customs();
		return customs.empty() ? nullptr : &customs[min(gMap[CUSTOM], customs.size() - 1)];
	}

	void Set(const char *cvar, float value)
	{
		char text[16];
		sprintf_s(text, "%g", value);
		Ui::Run(std::string(cvar) + " " + text);
	}

	const Option_t &CountOption()
	{
		static const Option_t s_story{ "Partners", "smn_bots_story", "How many come along.", { { 0, "None" }, { 1, "1" }, { 2, "2" }, { 3, "3" } } };
		static const Option_t s_coop{ "Bots", "smn_bots_count", "The game has four places. Leave one free for every friend who joins.", { { 0, "None" }, { 1, "1" }, { 2, "2" }, { 3, "3" } } };
		return IsStory() ? s_story : s_coop;
	}

	const Option_t &SkipOption()
	{
		static const Option_t s_skip{ "Skip cutscenes", "smn_skip_cutscenes", "All of them, on their own. Otherwise Enter skips the one that is running, in co-op, too.", c_yes };
		return s_skip;
	}

	const Option_t &SkillOption() { return Options(1)[0]; }

	struct Row_t { std::string name, value, help; };

	size_t IndexOf(const Option_t &option)
	{
		const float value = G::Engine.pfnGetCvarFloat(const_cast<char *>(option.cvar));
		return std::ranges::min_element(option.choices, {}, [&](const Choice_t &choice) { return fabsf(choice.value - value); }) - option.choices.begin();
	}

	Row_t RowOf(const Option_t &option) { return { option.name, option.choices[IndexOf(option)].name, option.help }; }

	// The rows of the first tab in their order: what, where, how many, how good, cutscenes
	const Option_t *GameOption(int row) { return row == 2 ? &CountOption() : row == 3 ? &SkillOption() : row == 4 ? &SkipOption() : nullptr; }

	std::vector<Row_t> Rows()
	{
		std::vector<Row_t> rows;
		if (gTab)
		{
			for (auto &&option : Options(gTab))
				rows.push_back(RowOf(option));
			return rows;
		}
		rows.push_back({ "Play", c_modes[gMode], c_mode_help[gMode] });
		if (gMode == STORY)
			rows.push_back({ "Map", "From the start", "You choose the difficulty, or a saved game, on the next page." });
		else if (gMode == CUSTOM)
		{
			const auto custom = Custom();
			rows.push_back({ "Map", custom ? custom->name : "None", custom ? custom->author.empty() ? custom->first : "By " + custom->author + ". You choose the difficulty on the next page." : "No custom campaign is installed." });
		}
		else
		{
			const auto maps = MapsOf(gMode);
			const auto &map = maps.empty() ? World::Map_t{ "", "None" } : maps[min(gMap[gMode], maps.size() - 1)];
			rows.push_back({ "Map", map.title.empty() ? map.name : map.title, map.name });
		}
		for (int i = 2; i < 5; i++)
			rows.push_back(RowOf(*GameOption(i)));
		return rows;
	}

	void Change(int row, int by)
	{
		const auto turn = [by](size_t now, size_t count) { return (now + count + by) % count; };
		const Option_t *option = gTab ? &Options(gTab)[row] : GameOption(row);
		if (option)
			Set(option->cvar, option->choices[turn(IndexOf(*option), option->choices.size())].value);
		else if (row == 0)
		{
			do
				gMode = static_cast<int>(turn(gMode, MODE_COUNT));
			while ((!IsStory() && MapsOf(gMode).empty()) || (gMode == CUSTOM && World::Customs().empty()));
			if (IsStory() && G::Engine.pfnGetCvarFloat(const_cast<char *>("smn_bots_story")) <= 0.0f)
				Set("smn_bots_story", 2);
		}
		else if (const auto count = gMode == CUSTOM ? World::Customs().size() : MapsOf(gMode).size(); gMode != STORY && count)
			gMap[gMode] = turn(min(gMap[gMode], count - 1), count);
		Ui::PlaySound("ui/3d_rollover.wav");
	}

	struct Box_t
	{
		int x, y, w, h;
		bool Has(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
	};

	Box_t TabBox(int tab) { return { 85 + tab * 630 / TabCount, 139, 630 / TabCount, 34 }; }
	Box_t RowBox(int row) { return { row < RowsPerColumn ? 86 : 401, 178 + row % RowsPerColumn * RowHeight, 314, RowHeight }; }

	// START, LOAD GAME and BACK. Only a story can be loaded.
	Box_t ButtonBox(int button)
	{
		if (IsStory())
			return { 96 + button * 208, 503, 192, 54 };
		return button == 1 ? Box_t{ 0, 0, 0, 0 } : Box_t{ button ? 408 : 200, 503, 192, 54 };
	}

	PageAnswer_t Start(bool is_loaded)
	{
		if (gMode == STORY)
			return is_loaded ? PAGE_LOAD : PAGE_NEW_GAME;
		if (gMode == CUSTOM)
			return is_loaded ? PAGE_LOAD : PAGE_CUSTOM;
		const auto maps = MapsOf(gMode);
		if (maps.empty())
			return PAGE_STAYS;
		Ui::PlaySound("ui/3d_click.wav");
		Ui::Run("smn_coop_start " + maps[min(gMap[gMode], maps.size() - 1)].name);
		return PAGE_LEFT;
	}
}

const char *Bots::ChosenCampaign()
{
	const auto custom = Custom(); // The list stays, so the game can keep the pointer
	return custom ? custom->first.c_str() : nullptr;
}

PageAnswer_t Bots::ClickPage(int x, int y)
{
	for (int i = 0; i < TabCount; i++)
		if (TabBox(i).Has(x, y))
		{
			gTab = i;
			gRow = -1;
			Ui::PlaySound("ui/3d_rollover.wav");
			return PAGE_STAYS;
		}
	for (int i = 0; i < static_cast<int>(Rows().size()); i++)
		if (const auto box = RowBox(i); box.Has(x, y))
		{
			Change(i, x >= box.x + 156 && x < box.x + 200 ? -1 : 1);
			return PAGE_STAYS;
		}
	for (int i = 0; i < 3; i++)
		if (ButtonBox(i).Has(x, y))
			return i == 2 ? PAGE_BACK : Start(i == 1);
	return PAGE_STAYS;
}

PageAnswer_t Bots::KeyOnPage(int key)
{
	const int count = static_cast<int>(Rows().size());
	switch (key)
	{
	case VK_ESCAPE: return PAGE_BACK;
	case VK_RETURN: return Start(false);
	case VK_TAB:
		gTab = (gTab + 1) % TabCount;
		gRow = -1;
		Ui::PlaySound("ui/3d_rollover.wav");
		break;
	case VK_UP: gRow = gRow <= 0 ? count - 1 : gRow - 1; break;
	case VK_DOWN: gRow = (gRow + 1) % count; break;
	case VK_LEFT:
	case VK_RIGHT:
		if (gRow >= 0)
			Change(gRow, key == VK_LEFT ? -1 : 1);
		break;
	default: return PAGE_NOT_USED;
	}
	return PAGE_STAYS;
}

void Bots::DrawPage(int px, int py)
{
	using namespace U::Gfx;

	const float unit = 1.0f / Scale(), left = Width() / 2 - 400 * unit, top = Height / 2 - 300 * unit;
	const auto box = [&](int x, int y, int w, int h, const Color &c) { Rect(left + x * unit, top + y * unit, w * unit, h * unit, c, 1.0f); };
	const auto size_of = [&](int pixels) { return max(static_cast<int>(pixels * unit + 0.5f), 7); };
	const auto width_of = [&](const std::string &text, int pixels) { return TextWidth(text.c_str(), size_of(pixels)) / unit; };
	const auto text = [&](float x, int y, std::string what, int pixels, const Color &c, float side, float room) // 0 from the left, 1 up to the right
		{
			if (width_of(what, pixels) > room)
			{
				while (what.size() > 1 && width_of(what + "...", pixels) > room)
					what.pop_back();
				what += "...";
			}
			Text(left + (x - width_of(what, pixels) * side) * unit, top + y * unit, what.c_str(), size_of(pixels), c);
		};

	static int s_x, s_y; // The mouse only takes the row from the keys when it moves
	const bool is_moved = std::exchange(s_x, px) != px || std::exchange(s_y, py) != py;

	if (PictureWidth("madsimon/menu/bots.tga", 600 * unit) > 0.0f)
		Picture("madsimon/menu/bots.tga", left, top, 600 * unit);
	else
	{
		box(0, 0, 800, 600, Color(52, 47, 44));
		text(400, 48, "CO-OP WITH BOTS", 40, c_light, 0.5f, 600);
	}

	box(84, 138, 632, 272, c_steel);
	box(85, 139, 630, 270, c_black);
	for (int i = 0; i < TabCount; i++)
	{
		const auto tab = TabBox(i);
		if (i == gTab)
			box(tab.x, tab.y, tab.w, tab.h, Color(38, 14, 12));
		text(tab.x + tab.w / 2.0f, 147, c_tabs[i], 17, i == gTab ? White : tab.Has(px, py) ? c_light : c_dark, 0.5f, 150);
		if (i)
			box(tab.x, tab.y, 1, tab.h, c_line);
	}
	box(85, 173, 630, 1, c_line);

	const auto rows = Rows();
	if (is_moved)
	{
		gRow = -1;
		for (int i = 0; i < static_cast<int>(rows.size()); i++)
			if (RowBox(i).Has(px, py))
				gRow = i;
	}
	for (int i = 0; i < static_cast<int>(rows.size()); i++)
	{
		const auto row = RowBox(i);
		const bool is_on = i == gRow;
		if (is_on)
			box(row.x, row.y, row.w, row.h, c_hot);
		text(row.x + 15.0f, row.y + 6, rows[i].name, 14, is_on ? White : c_light, 0.0f, 150);
		text(row.x + 180.0f, row.y + 5, "<", 15, is_on ? White : c_red, 0.5f, 20);
		text(row.x + 302.0f, row.y + 5, ">", 15, is_on ? White : c_red, 0.5f, 20);
		text(row.x + 241.0f, row.y + 6, rows[i].value, 14, White, 0.5f, 106);
	}

	std::string hint = gRow >= 0 && gRow < static_cast<int>(rows.size()) ? rows[gRow].help : "";
	if (gTab == 0)
	{
		box(400, 174, 1, 235, c_line);
		std::string picture;
		if (!IsStory())
		{
			const auto maps = MapsOf(gMode);
			picture = maps.empty() ? "" : maps[min(gMap[gMode], maps.size() - 1)].picture;
		}
		else if (gMode == STORY)
			picture = World::PictureOf("c_start");
		else if (const auto custom = Custom())
			picture = World::PictureOf(custom->first);
		if (!picture.empty())
			FitPicture(picture, left + 411 * unit, top + 184 * unit, 294 * unit, 176 * unit, White);
		text(558, 370, gMode != STORY ? rows[1].value : c_modes[gMode], 19, White, 0.5f, 290);
		if (hint.empty())
			hint = c_mode_help[gMode];
	}
	else if (static_cast<int>(rows.size()) > RowsPerColumn)
		box(400, 174, 1, 235, c_line);
	if (hint.empty())
		hint = "While you play, all of this is in the menu of Mad Simon XI.";

	box(125, 427, 551, 49, c_steel);
	box(126, 428, 549, 47, c_black);
	const int hint_size = width_of(hint, 15) > 530 ? width_of(hint, 13) > 530 ? 11 : 13 : 15;
	text(400, 442 + (15 - hint_size) / 2, hint, hint_size, White, 0.5f, 535);

	constexpr const char *c_words[] = { "START", "LOAD GAME", "BACK" }, *c_art[] = { "madsimon/menu/start.tga", "madsimon/menu/load.tga", "madsimon/menu/back.tga" };
	for (int i = 0; i < 3; i++)
	{
		const auto button = ButtonBox(i);
		if (!button.w)
			continue;
		if (PictureWidth(c_art[i], 54 * unit) > 0.0f)
			Picture(c_art[i], left + button.x * unit, top + button.y * unit, 54 * unit);
		else
		{
			box(button.x, button.y, 192, 54, c_steel);
			box(button.x + 5, button.y + 5, 182, 44, c_black);
			text(button.x + 96.0f, button.y + 14, c_words[i], 22, c_red, 0.5f, 180);
		}
		if (button.Has(px, py))
			Outline(left + button.x * unit, top + button.y * unit, 192 * unit, 54 * unit, c_red, 1.0f);
	}
}
