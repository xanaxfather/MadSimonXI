#include "items/item_files.hpp"

#include "inventory/inventory.hpp"

#include "utils/file_utils.hpp"

#include <algorithm>
#include <fstream>
#include <map>
#include <sstream>

using namespace Items;

// The words of a line, those in quotes can have spaces in them.
static std::vector<std::string> Split(const std::string &line)
{
	std::vector<std::string> words;

	for (size_t i = 0; i < line.size();)
	{
		if (isspace(static_cast<BYTE>(line[i])))
		{
			i++;
			continue;
		}

		if (!line.compare(i, 2, "//"))
			break;

		const bool is_quoted = line[i] == '"';
		const size_t start = i + is_quoted;
		const size_t end = (std::min)(is_quoted ? line.find('"', start) : line.find_first_of(" \t\r", start), line.size());

		words.push_back(line.substr(start, end - start));
		i = end + is_quoted;
	}

	return words;
}

// The inventory has its own format, the name of a value stands before its brackets.
std::string Items::FromScript(const std::string &path, const std::string &name)
{
	// The catalog reads several fields per script. Load each file only once.
	using Fields = std::map<std::string, std::string>;
	static std::map<std::string, Fields> scripts;
	auto [script, first] = scripts.try_emplace(path);
	auto &fields = script->second;
	if (first)
	{
		int size = 0;
		auto data = reinterpret_cast<char *>(G::Engine.COM_LoadFile(const_cast<char *>(path.c_str()), 5, &size));
		if (!data)
			return {};

		std::istringstream text(std::string(data, size));
		G::Engine.COM_FreeFile(data);
		std::string key;
		for (std::string line; std::getline(text, line);)
		{
			auto words = Split(line);
			if (words.size() == 1 && words[0] != "{")
				key = words[0] == "}" ? "" : words[0];
			else if (!key.empty() && words.size() == 2 && words[0] == "data")
				fields.emplace(key, words[1]);
		}
	}
	if (auto own = Inventory::OwnPicture(path.c_str(), name.c_str()))
		return own;
	auto value = fields.find(name);
	return value == fields.end() ? std::string{} : value->second;
}

// Returns what is wrong with the line, or nothing.
static const char *ReadLine(Item_t &item, const std::vector<std::string> &words)
{
	static const std::pair<const char *, std::string Item_t::*> c_values[] =
	{
		{ "name", &Item_t::name }, { "base", &Item_t::base }, { "kind", &Item_t::kind }, { "help", &Item_t::help },
		{ "view_model", &Item_t::view_model }, { "world_model", &Item_t::world_model }, { "script", &Item_t::script },
	};

	const std::string &key = words[0];

	for (auto &&[name, member] : c_values)
	{
		if (key != name)
			continue;
		if (words.size() != 2)
			return "needs one value";

		item.*member = words[1];
		return nullptr;
	}

	if (key == "text")
	{
		if (words.size() != 3)
			return "needs the text of the game and the new one";
		item.texts.push_back({ words[1], words[2] });
	}
	else if (key == "hud_icon")
	{
		if (words.size() != 3 && words.size() != 4)
			return "needs the name of the icon, a file, and maybe an offset";
		item.icons.push_back({ words[1], words[2], words.size() == 4 ? atoi(words[3].c_str()) : 0 });
	}
	else
		return "is not known";

	return nullptr;
}

static bool ReadFile(Item_t &item, const std::string &path)
{
	auto complain = [&](const std::string &text) { G::Engine.Con_Printf("MadSimonX: %s.txt: %s.\n", item.id.c_str(), text.c_str()); };

	std::ifstream file(path);
	for (std::string line; std::getline(file, line);)
	{
		const auto words = Split(line);
		if (words.empty())
			continue;

		if (auto problem = ReadLine(item, words))
		{
			complain("\"" + words[0] + "\" " + problem);
			return false;
		}
	}

	if (item.base.empty() || item.view_model.empty() || item.world_model.empty() || item.script.empty())
	{
		complain("it needs a base, a view_model, a world_model and a script");
		return false;
	}

	if (item.kind != "weapon" && item.kind != "item" && item.kind != "ammo")
	{
		complain("the kind has to be weapon, item or ammo");
		return false;
	}

	if (item.name.empty())
		item.name = item.id;

	item.slot_picture = FromScript(item.script, "inventory_picture");
	item.preview_picture = FromScript(item.script, "check_picture");

	// The game stops with an error when it needs one that is missing.
	std::vector<std::string> files = { item.view_model, item.world_model, item.script, item.slot_picture, item.preview_picture };
	for (auto &&icon : item.icons)
		files.push_back(icon.file);

	for (auto &&name : files)
	{
		if (!U::File::FileExists(name.c_str()))
		{
			complain("the file \"" + name + "\" is missing");
			return false;
		}
	}

	return true;
}

std::vector<Item_t> Items::ReadFiles()
{
	std::vector<Item_t> items;

	const std::string folder = std::string(G::Engine.pfnGetGameDirectory()) + "\\madsimon\\items\\";

	WIN32_FIND_DATAA found;
	HANDLE search = FindFirstFileA((folder + "*.txt").c_str(), &found);
	if (search == INVALID_HANDLE_VALUE)
		return items;

	do
	{
		Item_t item;
		item.id = found.cFileName;
		item.id.resize(item.id.size() - 4); // ".txt"
		std::transform(item.id.begin(), item.id.end(), item.id.begin(), [](char c) { return static_cast<char>(tolower(c)); });

		if (ReadFile(item, folder + found.cFileName))
			items.push_back(std::move(item));
	} while (FindNextFileA(search, &found));

	FindClose(search);
	return items;
}
