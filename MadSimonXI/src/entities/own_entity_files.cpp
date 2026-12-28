#include "own_entities.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "npc/npc_internal.hpp"

#include "utils/ent_utils.hpp"
#include "utils/file_utils.hpp"
#include "utils/text_utils.hpp"

namespace fs = std::filesystem;
using namespace OwnEntities;

static bool HasFile(const std::string &name)
{
	std::error_code error;
	return fs::is_regular_file(U::File::InMod(name), error);
}

// A model can lie next to the text file, in the folder models, or be named with its whole path.
static std::string FindModel(const std::string &name)
{
	for (const char *folder : { "madsimon/entities/", "", "models/" })
		if (const auto path = folder + name; path.ends_with(".mdl") && HasFile(path))
			return path;
	return {};
}

// Returns what is wrong with the line, or nothing.
static const char *ReadLine(Own_t &own, const std::vector<std::string> &words)
{
	static const std::pair<const char *, std::string Own_t::*> c_texts[] = { { "name", &Own_t::name }, { "help", &Own_t::help }, { "base", &Own_t::base }, { "kind", &Own_t::kind }, { "animation", &Own_t::animation } };

	struct Number_t { const char *name; float Own_t::*member; float low, high; };
	static const Number_t c_numbers[] =
	{
		{ "health", &Own_t::health, 1.0f, 100000.0f }, { "speed", &Own_t::speed, 0.1f, 4.0f }, { "damage", &Own_t::damage, 0.0f, 100.0f },
		{ "size", &Own_t::size, 0.1f, 5.0f }, { "opacity", &Own_t::opacity, 0.0f, 1.0f },
	};

	const auto key = U::Text::Lower(words[0]);
	const size_t count = words.size() - 1;
	const auto number = [&](size_t i) { return static_cast<float>(atof(words[i].c_str())); };

	for (const auto &[name, member] : c_texts)
	{
		if (key != name)
			continue;
		if (count != 1)
			return "needs one value. Put it in quotes if it has spaces";
		own.*member = words[1];
		return nullptr;
	}

	for (const auto &value : c_numbers)
	{
		if (key != value.name)
			continue;
		if (count != 1)
			return "needs one number";
		own.*value.member = std::clamp(number(1), value.low, value.high);
		return nullptr;
	}

	if (key == "model")
	{
		own.model = count == 1 ? FindModel(words[1]) : "";
		return own.model.empty() ? "needs a file that ends with .mdl, in madsimon/entities or in models" : nullptr;
	}
	if (key == "body" || key == "skin")
	{
		if (count != 1)
			return "needs one number";
		(key == "body" ? own.body : own.skin) = std::clamp(atoi(words[1].c_str()), 0, 255);
		return nullptr;
	}
	if (key == "glow")
	{
		if (count != 3)
			return "needs three numbers from 0 to 255: red, green and blue";
		own.glows = true;
		own.glow = Vector(std::clamp(number(1), 0.0f, 255.0f), std::clamp(number(2), 0.0f, 255.0f), std::clamp(number(3), 0.0f, 255.0f));
		return nullptr;
	}
	if (key == "side")
	{
		const auto side = count == 1 ? U::Text::Lower(words[1]) : "";
		if (side != "normal" && side != "passive" && side != "ally")
			return "has to be normal, passive or ally";
		own.side = side == "passive" ? Npc::SIDE_PASSIVE : side == "ally" ? Npc::SIDE_ALLY : Npc::SIDE_NORMAL;
		return nullptr;
	}
	if (key == "set")
	{
		if (count != 2)
			return "needs the name of a key and its value";
		own.keys.emplace_back(words[1], words[2]);
		return nullptr;
	}
	if (key == "sound")
	{
		if (count != 2)
			return "needs a sound of the game and the one to hear instead";
		own.sounds.emplace_back(words[1], words[2]);
		return nullptr;
	}
	if (key == "drop")
	{
		if (count < 1)
			return "needs the name of something from the spawn menu";
		own.drops.insert(own.drops.end(), words.begin() + 1, words.end());
		return nullptr;
	}
	if (key == "place")
	{
		if (count != 4 && count != 5)
			return "needs a map, three numbers for the place, and maybe a direction";
		own.places.push_back({ U::Text::Lower(words[1]), Vector(number(2), number(3), number(4)), count == 5 ? number(5) : 0.0f });
		return nullptr;
	}
	return "is not known";
}

std::string OwnEntities::PathOf(const std::string &id) { return U::File::InMod("madsimon/entities/") + id + ".txt"; }

std::vector<std::shared_ptr<const Own_t>> OwnEntities::ReadFiles(std::vector<std::string> &problems)
{
	std::vector<std::shared_ptr<const Own_t>> result;

	std::error_code error;
	for (fs::directory_iterator it(U::File::InMod("madsimon/entities"), error), end; !error && it != end; it.increment(error))
	{
		if (it->path().extension() != ".txt")
			continue;

		auto own = std::make_shared<Own_t>();
		try { own->id = U::Text::Lower(it->path().stem().string()); }
		catch (const std::exception &) { own->id = "?"; }

		const auto complain = [&](const std::string &text) { problems.push_back("entities/" + own->id + ".txt: " + text + "."); };

		if (own->id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos)
		{
			complain("the name of the file can only have letters, digits and _");
			continue;
		}
		if (U::Ent::Exists(own->id.c_str()))
		{
			complain("the game has something with this name, call the file differently");
			continue;
		}

		// A line that is wrong is left out, so a mistake does not take everything away.
		std::ifstream file(it->path());
		int number = 0;
		for (std::string line; std::getline(file, line);)
		{
			number++;
			std::erase(line, '\r');
			const auto words = U::Text::Split(line);
			if (words.empty())
				continue;
			if (const char *problem = ReadLine(*own, words))
				complain("line " + std::to_string(number) + ": \"" + words[0] + "\" " + problem);
		}

		if (own->base.empty())
		{
			complain("it needs a base, like monster_slower");
			continue;
		}
		// The game forgets one of its sounds in saved games, and then stops while it loads them.
		if (!_stricmp(own->base.c_str(), "monster_custom"))
		{
			complain("monster_custom breaks saved games, take monster_slower as the base");
			continue;
		}
		if (own->name.empty())
			own->name = own->id;
		if (own->help.empty())
			own->help = "Your own entity, made from " + own->base + ".";
		result.push_back(std::move(own));
	}

	std::sort(result.begin(), result.end(), [](const auto &a, const auto &b) { return _stricmp(a->name.c_str(), b->name.c_str()) < 0; });
	return result;
}
