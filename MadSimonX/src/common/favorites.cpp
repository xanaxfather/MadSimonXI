#include "menu_internal.hpp"

#include <algorithm>
#include <fstream>
#include <map>

#include "common/ui.hpp"
#include "utils/catalog.hpp"

using namespace Menu;

//
// Rows of the other tabs that have been pinned. They are found again by where they
// are and what they are called, and are the same rows there and here.
//

struct Pin_t
{
	int tab, page;
	std::string name;

	bool operator==(const Pin_t &) const = default;
};

static std::string Path()
{
	return std::string(G::Engine.pfnGetGameDirectory()) + "\\madsimon_favorites.txt";
}

// One in each line: the tab, the number of the page and the name.
static std::vector<Pin_t> &Pins()
{
	static std::vector<Pin_t> pins = []
	{
		std::vector<Pin_t> result;
		std::ifstream file(Path());
		std::string tab, name;
		int page;

		while (file >> tab >> page && std::getline(file >> std::ws, name))
		{
			const auto it = std::find(std::begin(c_tabNames), std::end(c_tabNames), tab);
			if (it != std::end(c_tabNames))
				result.push_back({ static_cast<int>(it - c_tabNames), page, name });
		}
		return result;
	}();

	return pins;
}

static void Save()
{
	std::ofstream file(Path());
	for (auto &&pin : Pins())
		file << c_tabNames[pin.tab] << " " << pin.page << " " << pin.name << "\n";
}

static Pin_t PinOf(const Row_t &row)
{
	return { row.tab >= 0 ? row.tab : gTab, row.page >= 0 ? row.page : gPage, row.entry ? row.entry->id : row.label };
}

bool Menu::CanPin(const Row_t &row)
{
	const Pin_t pin = PinOf(row);

	// What asks before it clears something should go on asking.
	return row.section < 0 && pin.tab != TAB_FAVORITES && !pin.name.empty() && !(pin.page >= PAGE_CLEAR && pin.page < PAGE_CHAPTERS);
}

void Menu::TogglePin()
{
	if (gRow >= static_cast<int>(gRows.size()) || !CanPin(gRows[gRow]))
		return;

	auto &pins = Pins();
	const Pin_t pin = PinOf(gRows[gRow]);
	if (!std::erase(pins, pin))
		pins.push_back(pin);

	Save();
	Ui::PlaySound("inventory/inventory_click.wav");
	Invalidate();
}

void Menu::MarkFavorites()
{
	auto &&pins = Pins();
	for (auto &row : gRows)
		row.is_pinned = !pins.empty() && row.section < 0 && std::find(pins.begin(), pins.end(), PinOf(row)) != pins.end();
}

void Menu::AddFavorites()
{
	// A page is made only once, however many of its rows are pinned.
	std::map<std::pair<int, int>, std::vector<Row_t>> pages;
	std::vector<Row_t> result;

	for (auto &&pin : Pins())
	{
		auto [page, is_new] = pages.try_emplace({ pin.tab, pin.page });
		if (is_new)
			page->second = CollectRows(pin.tab, pin.page);

		auto &rows = page->second;
		const auto it = std::find_if(rows.begin(), rows.end(), [&](const Row_t &row) { return PinOf(row) == pin; });
		if (it != rows.end())
		{
			result.push_back(*it);
			result.back().help = std::string(c_tabNames[pin.tab]) + "  /  " + it->help;
			continue;
		}

		// Some rows are there only at times, like those of the entity in front of Simon.
		Row_t row{ pin.name, "Not here now", std::string(c_tabNames[pin.tab]) + "  /  This cannot be used at the moment.",
			[] { Ui::PlaySound("inventory/inventory_no.wav"); } };
		row.tab = pin.tab;
		row.page = pin.page;
		result.push_back(std::move(row));
	}

	if (result.empty())
		result.push_back({ "Nothing is pinned yet", "", "Select a row on another tab and press F4, or click it with the right mouse button.",
			[] { SetTab(TAB_PLAYER); } });

	gRows = std::move(result);
}
