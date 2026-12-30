#include "statistics.hpp"

#include <algorithm>
#include <bit>

#include "bots/bots.hpp"
#include "common/settings.hpp"
#include "core/global.hpp"
#include "fixes/patch.hpp"
#include "menu/main_menu.hpp"
#include "common/ui.hpp"
#include "utils/catalog.hpp"
#include "utils/gfx.hpp"
#include "world/world.hpp"

//
// "Statistics" in the main menu, below "Unlockables", and the page behind it. "Co-op with Bots" is
// below "Host Server", its page is in bots/page.cpp. The entries of the game above them move up. Ours are panels
// of the menu like the others, so that they look the same. The page is drawn over the menu, in real
// pixels like the menu.
//

using Fixes::Member;
using Fixes::Virtual;
using Statistics::Numbers_t;

namespace
{
	constexpr int SetPos = 0, GetPos = 1, GetSize = 3, SetVisible = 9, IsVisible = 10, SetParent = 16;
	constexpr size_t PanelSize = 0x140; // More than an ImagePanel has
	constexpr int EntryWidth = 280, EntryHeight = 38;

	// Members of the game's menu. Counted from below, "Quit" is 1.
	constexpr uintptr_t Logo = 0xC6E4;
	constexpr struct Entry_t { uintptr_t picture, button; int row; } c_entries[] = {
		{ 0xC6F4, 0xC6B4, 10 }, { 0xC6FC, 0xC6B8, 9 }, { 0xC704, 0xC6BC, 8 }, { 0xC70C, 0xC6C0, 7 }, { 0xC734, 0xC6D4, 6 },
		{ 0xC71C, 0xC6C8, 5 }, { 0xC724, 0xC6CC, 4 }, { 0xC72C, 0xC6D0, 3 }, { 0xC714, 0xC6C4, 2 }, { 0xC73C, 0xC6D8, 1 } };
	constexpr Entry_t Unlockables = c_entries[6], Extras = c_entries[7], Quit = c_entries[9];

	// Each is in the place of an entry of the game, and moves that one and all above it up.
	struct Ours_t
	{
		int row;
		const char *words, *white, *red;
		cvar_t *show;
		void *panel, *white_image, *red_image;
		bool is_pressed, is_hot;

		bool IsOn() const { return show && show->value > 0.0f; }
	};
	Ours_t gEntries[] = {
		{ Unlockables.row, "Statistics", "madsimon/menu/entry.tga", "madsimon/menu/entry_red.tga" },
		{ 6, "Co-op with Bots", "madsimon/menu/entry_bots.tga", "madsimon/menu/entry_bots_red.tga" } };

	// How many of ours are below what the game has in this row
	int Added(int row, bool including = true)
	{
		int count = 0;
		for (const auto &ours : gEntries)
			count += ours.IsOn() && (including ? ours.row <= row : ours.row < row);
		return count;
	}

	BYTE *gClient;
	bool gIsOpen, gIsPressed, gIsMoved;
	bool gIsBots; // The page of the bots is open, not the one of the statistics
	size_t gChosen; // 0 is all of them together

	struct Row_t { const char *name; std::string value, help; };

	const Color c_black(4, 3, 3), c_steel(129, 119, 111), c_line(58, 52, 50), c_red(171, 30, 22), c_dark(105, 99, 95), c_light(205, 198, 192);

	void *ItsMenu()
	{
		const auto viewport = *reinterpret_cast<void **>(gClient + 0x1B2600);
		const auto menu = viewport ? Member<void *>(viewport, 0x1468) : nullptr;
		return menu && Member<void *>(menu, Unlockables.button) && Member<void *>(menu, Logo) ? menu : nullptr;
	}

	void *GameMenu()
	{
		if (!gClient || !P::cstate || *P::cstate != ca_active)
			return nullptr;
		const auto level = G::Engine.pfnGetLevelName();
		if (!level || !strstr(level, "c_game_menu"))
			return nullptr;
		return ItsMenu();
	}

	// Ours stay for as long as the game keeps this menu.
	void *gEntryMenu;
	void(__thiscall *pfnSetPicture)(void *, void *);

	void MakeEntries(void *menu)
	{
		if (gEntryMenu == menu)
			return;
		gEntryMenu = menu;
		for (auto &ours : gEntries)
			ours.panel = nullptr;

		const auto find = [](const char *name) { return reinterpret_cast<void *>(GetProcAddress(GetModuleHandleA("vgui.dll"), name)); };
		const auto construct = reinterpret_cast<void *(__thiscall *)(void *, void *)>(find("??0ImagePanel@vgui@@QAE@PAVImage@1@@Z"));
		pfnSetPicture = reinterpret_cast<decltype(pfnSetPicture)>(find("?setImage@ImagePanel@vgui@@UAEXPAVImage@2@@Z"));
		const auto load = reinterpret_cast<void *(__cdecl *)(const char *)>(gClient + 0x8640);
		if (!construct || !pfnSetPicture)
			return;
		for (auto &ours : gEntries)
		{
			ours.white_image = load(ours.white);
			ours.red_image = load(ours.red);
			const auto panel = ours.white_image && ours.red_image ? reinterpret_cast<void *(__cdecl *)(size_t)>(gClient + 0xB44CB)(PanelSize) : nullptr;
			if (!panel)
				continue;
			memset(panel, 0, PanelSize);
			construct(panel, ours.white_image);
			Virtual(panel, SetParent, menu);
			Virtual(panel, SetVisible, false);
			ours.panel = panel;
		}
	}

	bool IsAt(void *panel, int y)
	{
		int x, now;
		Virtual(panel, GetPos, &x, &now);
		return now == y;
	}

	void Place(void *panel, int y)
	{
		int x, old_y;
		Virtual(panel, GetPos, &x, &old_y);
		if (old_y != y)
			Virtual(panel, SetPos, x, y);
	}

	// Where the entries are, in pixels
	struct Rows_t
	{
		int x, quit, tall;

		int Y(const Ours_t &ours) const { return quit - tall * (ours.row - Quit.row + Added(ours.row, false)); }
	};

	Rows_t Arrange(void *menu, bool also_pictures = false)
	{
		int x, quit, extras;
		Virtual(Member<void *>(menu, Quit.button), GetPos, &x, &quit);
		Virtual(Member<void *>(menu, Extras.button), GetPos, &x, &extras);
		const int tall = (quit - extras) / (Extras.row - Quit.row), moved = tall * Added(c_entries[0].row);
		if (!moved && !std::exchange(gIsMoved, false))
			return { x, quit, tall }; // The menu is as the game made it
		gIsMoved = moved > 0;

		const auto wanted = [&](const Entry_t &entry) { return quit - tall * (entry.row - Quit.row + Added(entry.row)); };
		const auto is_right = [&](const Entry_t &entry) { return IsAt(Member<void *>(menu, entry.button), wanted(entry)) && IsAt(Member<void *>(menu, entry.picture), wanted(entry)); };
		if (also_pictures || !is_right(Unlockables) || !is_right(c_entries[0]))
		{
			for (const auto &entry : c_entries)
				if (entry.row >= Unlockables.row)
				{
					Place(Member<void *>(menu, entry.picture), wanted(entry));
					Place(Member<void *>(menu, entry.button), wanted(entry));
				}

			// On small screens the highest entry would be on the logo.
			int wide, high, screen_wide, screen_high;
			Virtual(menu, GetSize, &screen_wide, &screen_high);
			Virtual(Member<void *>(menu, Logo), GetSize, &wide, &high);
			const int top = quit - tall * (c_entries[0].row - Quit.row) - moved, normal = screen_high / 2 - high * 3;
			Place(Member<void *>(menu, Logo), moved ? max(min(normal, top - high), 0) : normal);
		}
		return { x, quit, tall };
	}

	void(__fastcall *orgResetPositions)(void *);

	void __fastcall hkResetPositions(void *menu)
	{
		orgResetPositions(menu);
		// Also while the map is still loading. The game puts its pictures back then, but not the buttons.
		if (menu == ItsMenu())
			Arrange(menu, true);
	}

	void ShowEntries(void *menu, bool is_shown)
	{
		for (const auto &entry : c_entries)
		{
			Virtual(Member<void *>(menu, entry.picture), SetVisible, is_shown);
			Virtual(Member<void *>(menu, entry.button), SetVisible, is_shown);
		}
		Virtual(Member<void *>(menu, Logo), SetVisible, is_shown);
	}

	// Not while the list of campaigns or another page of the game is open
	void *Here()
	{
		const auto menu = GameMenu();
		if (!menu)
			gIsOpen = gIsPressed = false;
		else
			MakeEntries(menu);
		if (!menu || P::gameui->IsGameUIActive() || Ui::IsOpen() || !Virtual<bool>(menu, IsVisible))
			return nullptr;
		return gIsOpen || (Added(c_entries[0].row) && Virtual<bool>(Member<void *>(menu, Unlockables.button), IsVisible)) ? menu : nullptr;
	}

	void Open(void *menu, bool is_open)
	{
		Ui::PlaySound("ui/3d_click.wav");
		gIsOpen = is_open;
		ShowEntries(menu, !is_open);
	}

	// The page of the bots is done, or wants one of the game
	void Follow(void *menu, Bots::PageAnswer_t answer)
	{
		if (answer == Bots::PAGE_STAYS)
			return;
		Open(menu, false);
		const int command = answer == Bots::PAGE_NEW_GAME ? 1 : answer == Bots::PAGE_LOAD ? 2 : answer == Bots::PAGE_CUSTOM ? 3 : 0;
		if (command && !memcmp(gClient + 0x2EBC0, "\xFF\x71\x08\x8B\x49\x04\xE8", 7))
		{
			const auto act = reinterpret_cast<void(__thiscall *)(void *, int)>(gClient + 0x2D8D0);
			// A campaign is a new game with another first map, which the panel of the difficulty reads here.
			const auto campaign = answer == Bots::PAGE_CUSTOM ? Bots::ChosenCampaign() : nullptr;
			act(menu, campaign ? 1 : command);
			if (campaign)
				Member<const char *>(menu, 0xC6A4) = campaign;
		}
	}

	std::vector<const Statistics::Campaign_t *> Played()
	{
		std::vector<const Statistics::Campaign_t *> played;
		for (const auto &campaign : Statistics::Campaigns())
			if (campaign.numbers.seconds >= 1.0)
				played.push_back(&campaign);
		return played;
	}

	// The page is a plate of 800 by 600 in the middle of the screen, like the one of the Unlockables.
	enum Spot { NOTHING, BACK, BEFORE, NEXT };

	Spot SpotAt(int x, int y, bool has_more)
	{
		if (x >= 304 && x < 496 && y >= 503 && y < 557)
			return BACK;
		if (has_more && y >= 139 && y < 173)
			return x >= 85 && x < 133 ? BEFORE : x >= 667 && x < 715 ? NEXT : NOTHING;
		return NOTHING;
	}

	POINT OnPlate(int x, int y)
	{
		return { x - static_cast<int>(U::Gfx::Width() * U::Gfx::Scale()) / 2 + 400, y - static_cast<int>(720 * U::Gfx::Scale()) / 2 + 300 };
	}

	void Turn(int by)
	{
		const size_t count = Played().size() + 1;
		if (count < 3)
			return;
		gChosen = (min(gChosen, count - 1) + count + by) % count;
		Ui::PlaySound("ui/3d_rollover.wav");
	}

	std::string Long(double seconds)
	{
		const int minutes = static_cast<int>(seconds / 60.0);
		return minutes < 1 ? "less than a minute" : minutes < 60 ? std::to_string(minutes) + " min" : std::to_string(minutes / 60) + " h " + std::to_string(minutes % 60) + " min";
	}

	std::string Far(double units)
	{
		char text[32];
		const double meters = units / 40.0;
		meters < 1000.0 ? sprintf_s(text, "%.0f m", meters) : sprintf_s(text, "%.1f km", meters / 1000.0);
		return text;
	}

	// 12345 is hard to read, 12,345 is not.
	std::string Whole(double value)
	{
		auto text = std::to_string(static_cast<long long>(value));
		for (int i = static_cast<int>(text.size()) - 3; i > 0; i -= 3)
			text.insert(i, ",");
		return text;
	}

	std::string Endings(unsigned bits)
	{
		std::string text;
		for (int i = 1; i <= 5; i++)
			if (bits & (1u << i))
				text += (text.empty() ? "" : ", ") + std::to_string(i);
		return text.empty() ? "None yet" : text + " of 5";
	}

	std::string Worst(const Numbers_t &numbers)
	{
		const auto worst = std::ranges::max_element(numbers.died_on, {}, [](const auto &place) { return place.second; });
		if (worst == numbers.died_on.end())
			return "You have not died yet.";
		std::string place = worst->first;
		for (auto &&map : World::Maps())
			if (map.name == worst->first && !map.title.empty())
				place = map.title;
		return "Most deaths: " + place + ", " + std::to_string(worst->second) + (worst->second == 1 ? " time." : " times.");
	}

	std::string Kills(int count) { return Whole(count) + (count == 1 ? " kill" : " kills"); }
}

void Statistics::RegisterPage()
{
	gEntries[0].show = Settings::Register("smn_menu_statistics", "1");
}

bool Statistics::InstallPage()
{
	const Fixes::Module client(M::GetClient());
	if (memcmp(client.At<BYTE>(0x2EA30), "\x55\x8B\xEC\x83\xEC\x1C\x53\x56", 8) || memcmp(client.At<BYTE>(0x2EEB0), "\x55\x8B\xEC\x81\xEC\x0C\x01", 7)
		|| !client.Hook(0x2EA30, hkResetPositions, &orgResetPositions))
		return false;
	gEntries[1].show = G::Engine.pfnGetCvarPointer("smn_menu_bots");
	gClient = client.At<BYTE>(0);
	return true;
}

bool Statistics::IsPageHere()
{
	if (gIsMoved && !Added(c_entries[0].row))
		if (const auto menu = GameMenu())
			Arrange(menu, true);

	auto menu = Here();
	if (menu && MainMenu::IsWaiting(MainMenu::PAGE_STATISTICS))
	{
		gChosen = 0;
		Open(menu, true);
	}
	// Not over the list of campaigns
	if ((menu || (menu = GameMenu())) && menu == gEntryMenu)
		for (const auto &ours : gEntries)
		{
			const bool is_shown = !gIsOpen && ours.IsOn() && Virtual<bool>(Member<void *>(menu, Unlockables.button), IsVisible);
			if (ours.panel && Virtual<bool>(ours.panel, IsVisible) != is_shown)
				Virtual(ours.panel, SetVisible, is_shown);
		}
	return Here() != nullptr;
}

bool Statistics::PageInput(UINT msg, WPARAM key, LPARAM pos)
{
	if (msg != WM_LBUTTONDOWN && msg != WM_LBUTTONUP && msg != WM_LBUTTONDBLCLK && msg != WM_KEYDOWN)
		return false;
	const auto menu = Here();
	if (!menu)
		return false;

	const int x = static_cast<short>(LOWORD(pos)), y = static_cast<short>(HIWORD(pos));
	if (!gIsOpen)
	{
		if (msg == WM_KEYDOWN)
			return false;
		const auto rows = Arrange(menu);
		bool is_used = false;
		for (auto &ours : gEntries)
		{
			const int top = rows.Y(ours);
			const bool is_on = ours.IsOn() && x >= rows.x && x < rows.x + EntryWidth && y >= top && y < top + EntryHeight;
			is_used |= is_on;
			if (msg != WM_LBUTTONUP)
				ours.is_pressed = is_on;
			else if (std::exchange(ours.is_pressed, false) && is_on)
			{
				gIsBots = &ours != gEntries;
				gChosen = 0;
				Open(menu, true);
			}
		}
		return is_used;
	}

	if (gIsBots)
	{
		const auto plate = OnPlate(x, y);
		if (msg == WM_KEYDOWN)
		{
			const auto answer = Bots::KeyOnPage(static_cast<int>(key));
			if (answer == Bots::PAGE_NOT_USED)
				return false;
			Follow(menu, answer);
		}
		else if (msg != WM_LBUTTONUP)
			gIsPressed = true;
		else if (std::exchange(gIsPressed, false))
			Follow(menu, Bots::ClickPage(plate.x, plate.y));
		return true;
	}

	if (msg == WM_KEYDOWN)
	{
		if (key == VK_ESCAPE)
			Open(menu, false);
		else if (key == VK_LEFT || key == VK_RIGHT)
			Turn(key == VK_LEFT ? -1 : 1);
		else
			return false;
		return true;
	}

	if (msg == WM_LBUTTONUP)
	{
		const auto plate = OnPlate(x, y);
		switch (std::exchange(gIsPressed, false) ? SpotAt(plate.x, plate.y, Played().size() > 1) : NOTHING)
		{
		case BACK: Open(menu, false); break;
		case BEFORE: Turn(-1); break;
		case NEXT: Turn(1); break;
		}
	}
	else
		gIsPressed = true;
	return true;
}

void Statistics::DrawPage()
{
	using namespace U::Gfx;

	const auto menu = Here();
	if (!menu)
		return;

	const float unit = 1.0f / Scale();
	int mx, my;
	G::Engine.GetMousePosition(&mx, &my);

	if (!gIsOpen)
	{
		const auto rows = Arrange(menu);
		for (auto &ours : gEntries)
		{
			if (!ours.IsOn())
				continue;
			const int x = rows.x, y = rows.Y(ours);
			const bool is_hot = mx >= x && mx < x + EntryWidth && my >= y && my < y + EntryHeight;
			if (is_hot && !ours.is_hot)
				Ui::PlaySound("ui/3d_rollover.wav");
			if (ours.panel && is_hot != ours.is_hot)
				pfnSetPicture(ours.panel, is_hot ? ours.red_image : ours.white_image);
			ours.is_hot = is_hot;

			// The game shakes the one under the mouse.
			const int shake = is_hot ? G::Engine.pfnRandomLong(-3, 3) : 0;
			const char *const art = is_hot ? ours.red : ours.white;
			if (ours.panel)
				Virtual(ours.panel, SetPos, x + shake, y);
			else if (PictureWidth(art, EntryHeight * unit) > 0.0f)
				Picture(art, (x + shake) * unit, y * unit, EntryHeight * unit);
			else
			{
				const int size = max(static_cast<int>(20 * unit + 0.5f), 7);
				Text((x + shake + EntryWidth / 2) * unit - TextWidth(ours.words, size) / 2, (y + 8) * unit, ours.words, size, is_hot ? Color(203, 0, 0) : White);
			}
		}
		return;
	}

	if (gIsBots)
	{
		const auto plate = OnPlate(mx, my);
		Bots::DrawPage(plate.x, plate.y);
		return;
	}

	const float left = Width() / 2 - 400 * unit, top = Height / 2 - 300 * unit;
	const auto box = [&](int x, int y, int w, int h, const Color &c) { Rect(left + x * unit, top + y * unit, w * unit, h * unit, c, 1.0f); };
	const auto size_of = [&](int pixels) { return max(static_cast<int>(pixels * unit + 0.5f), 7); };
	const auto width_of = [&](const std::string &text, int pixels) { return TextWidth(text.c_str(), size_of(pixels)) / unit; };
	const auto text = [&](float x, int y, const std::string &what, int pixels, const Color &c, float side = 0.0f) // 0 from the left, 1 up to the right
		{
			Text(left + (x - width_of(what, pixels) * side) * unit, top + y * unit, what.c_str(), size_of(pixels), c);
		};
	const auto shortened = [&](std::string what, int pixels, float room)
		{
			if (width_of(what, pixels) <= room)
				return what;
			while (what.size() > 1 && width_of(what + "...", pixels) > room)
				what.pop_back();
			return what + "...";
		};
	const auto [px, py] = OnPlate(mx, my);

	if (PictureWidth("madsimon/menu/statistics.tga", 600 * unit) > 0.0f)
		Picture("madsimon/menu/statistics.tga", left, top, 600 * unit);
	else
	{
		box(0, 0, 800, 600, Color(52, 47, 44));
		text(400, 48, "STATISTICS", 40, c_light, 0.5f);
	}

	const auto played = Played();
	const bool has_more = played.size() > 1;
	const auto hot = SpotAt(px, py, has_more);
	gChosen = min(gChosen, played.size());

	Numbers_t numbers;
	std::string title = "NOTHING YET";
	if (gChosen > 0)
	{
		numbers = played[gChosen - 1]->numbers;
		title = played[gChosen - 1]->name;
	}
	else
	{
		for (const auto campaign : played)
			numbers.Add(campaign->numbers);
		if (!played.empty())
			title = has_more ? "All campaigns" : played[0]->name;
	}
	const bool has_story = gChosen ? title == Campaigns().front().name : numbers.endings || (!played.empty() && played[0]->name == Campaigns().front().name);

	// The campaign
	box(84, 138, 632, 272, c_steel);
	box(85, 139, 630, 270, c_black);
	box(85, 173, 630, 1, c_line);
	text(400, 145, shortened(title, 21, 440), 21, White, 0.5f);
	if (has_more)
	{
		text(109, 143, "<", 24, hot == BEFORE ? White : c_red, 0.5f);
		text(691, 143, ">", 24, hot == NEXT ? White : c_red, 0.5f);
		if (gChosen)
			text(655, 150, std::to_string(gChosen) + " / " + std::to_string(played.size()), 13, c_dark, 1.0f);
	}

	// The numbers
	std::string hint = played.empty() ? "Play a little, and what you have done will be here." : Worst(numbers);
	const Row_t rows[] = {
		{ "Time played", Long(numbers.seconds), "Without pauses and the main menu." },
		{ "Kills", Whole(numbers.kills), "Every enemy that died, also from fire or a fall." },
		{ "Deaths", Whole(numbers.deaths), Worst(numbers) },
		{ "Boss fights won", Whole(numbers.bosses), "Bosses are the ones with a bar for their health." },
		{ "Damage taken", Whole(numbers.damage), "Simon has 100 health." },
		{ "Distance walked", Far(numbers.distance), "Also the way you ran, in circles or not." },
		{ "Chaos events", Whole(numbers.events), "Only with the Chaos Mode of Mad Simon XI." },
		{ "Endings seen", has_story ? Endings(numbers.endings) : "-", has_story ? "Which ones depends on what you do. See Unlockables, Information." : "Only the story of the game has five endings." },
	};
	for (int i = 0; i < static_cast<int>(std::size(rows)); i++)
	{
		const int y = 180 + i * 28;
		const bool is_on = px >= 86 && px < 392 && py >= y - 2 && py < y + 26;
		if (is_on)
		{
			box(86, y - 2, 305, 28, Color(26, 20, 19));
			hint = rows[i].help;
		}
		text(103, y + 3, rows[i].name, 16, is_on ? White : c_light);
		text(377, y + 3, rows[i].value, 16, White, 1.0f);
	}
	box(392, 174, 1, 235, c_line);

	// The weapons, the best one large
	std::vector<std::pair<std::string, Weapon_t>> weapons(numbers.weapons.begin(), numbers.weapons.end());
	std::ranges::sort(weapons, [](const auto &a, const auto &b) { return std::pair(a.second.kills, a.second.seconds) > std::pair(b.second.kills, b.second.seconds); });
	text(409, 183, "Favorite weapon", 14, c_dark);
	if (weapons.empty())
		text(409, 203, "None yet", 21, White);
	else
	{
		for (auto &&entry : U::Catalog::All())
			if (entry.name == weapons[0].first && !entry.slot.empty())
			{
				FitPicture(entry.slot, left + 600 * unit, top + 180 * unit, 104 * unit, 66 * unit, White);
				break;
			}
		text(409, 201, shortened(weapons[0].first, 21, 186), 21, White);
		text(409, 228, Kills(weapons[0].second.kills), 14, c_light);
	}

	const int most = weapons.empty() ? 1 : max(weapons[0].second.kills, 1);
	for (int i = 0; i < min(static_cast<int>(weapons.size()), 5); i++)
	{
		const auto &[name, weapon] = weapons[i];
		const int y = 254 + i * 30;
		if (px >= 393 && px < 715 && py >= y - 2 && py < y + 28)
		{
			box(394, y - 2, 320, 30, Color(26, 20, 19));
			hint = name + ": " + Kills(weapon.kills) + ", " + Long(weapon.seconds) + " in the hand.";
		}
		text(409, y, shortened(name, 14, 200), 14, c_light);
		text(703, y, Kills(weapon.kills), 14, White, 1.0f);
		box(409, y + 20, 294, 3, c_line);
		if (weapon.kills)
			box(409, y + 20, max(294 * weapon.kills / most, 3), 3, c_red);
	}

	box(125, 427, 551, 49, c_steel);
	box(126, 428, 549, 47, c_black);
	text(400, 442, shortened(hint, 15, 530), 15, White, 0.5f);

	if (PictureWidth("madsimon/menu/back.tga", 54 * unit) > 0.0f)
		Picture("madsimon/menu/back.tga", left + 304 * unit, top + 503 * unit, 54 * unit);
	else
	{
		box(304, 503, 192, 54, c_steel);
		box(309, 508, 182, 44, c_black);
		text(400, 517, "BACK", 22, c_red, 0.5f);
	}
	if (hot == BACK)
		Outline(left + 304 * unit, top + 503 * unit, 192 * unit, 54 * unit, c_red, 1.0f);
}
