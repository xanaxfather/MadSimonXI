#include "world_internal.hpp"

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <map>
#include <thread>

#include "utils/text_utils.hpp"

using namespace World;

//
// Which campaign and chapter a map belongs to. Nothing says it directly, but the
// files in maps/*.custom name the first map of each campaign, the maps name the ones
// that they lead to, and a cof_chapter has the title that the game shows. So it also
// works with campaigns that didn't exist when this was written.
//

using Stories_t = std::map<std::string, Story_t>;

static Stories_t gStories;
static std::atomic<bool> gIsRead;

// The next word, or everything between two quotes. False at the end.
static bool NextToken(const std::string &text, size_t &at, std::string &token)
{
	at = text.find_first_not_of(" \t\r\n", at);
	if (at == text.npos || text[at] == '\0')
		return false;

	const bool is_quoted = text[at] == '"';
	const size_t begin = at + is_quoted;
	const size_t end = min(text.find_first_of(is_quoted ? "\"" : " \t\r\n", begin), text.size());
	token = text.substr(begin, end - begin);
	at = min(end + is_quoted, text.size());
	return true;
}

static std::string Trimmed(const std::string &text)
{
	const size_t begin = text.find_first_not_of(" \t\r\n");
	return begin == text.npos ? "" : text.substr(begin, text.find_last_not_of(" \t\r\n") - begin + 1);
}

// "Chapter 4 : Name" and "Chapter 4 - Name" are the same
static std::string CleanTitle(std::string title)
{
	title = Trimmed(title);
	for (const char *gap : { " - ", " : ", ": " })
		if (const size_t at = title.find(gap); at != title.npos)
			return Trimmed(title.substr(0, at)) + ": " + Trimmed(title.substr(at + strlen(gap)));
	return title;
}

static bool IsChapter(const std::string &title) { return U::Text::Lower(title).find("chapter") != std::string::npos; }

static std::string ReadEntities(const std::filesystem::path &path)
{
	std::ifstream file(path, std::ios::binary);
	int header[3] = {}; // The version, then where the entities are and how long
	if (!file.read(reinterpret_cast<char *>(header), sizeof(header)) || header[0] != 30 || header[1] <= 0 || header[2] <= 0 || header[2] > 16 * 1024 * 1024)
		return "";

	std::string text(header[2], '\0');
	file.seekg(header[1]);
	file.read(text.data(), text.size());
	text.resize(static_cast<size_t>(max(file.gcount(), 0)));
	return text;
}

static void ReadMap(const std::string &text, Story_t &story)
{
	std::vector<std::string> titles;
	std::string key, value, name, map, message, command;

	for (size_t at = 0; NextToken(text, at, key);)
	{
		if (key == "{")
			name = map = message = command = "";
		else if (key == "}")
		{
			if (name == "cof_chapter" && !Trimmed(message).empty())
				titles.push_back(CleanTitle(message));
			else if (name == "trigger_changelevel")
				story.leads_to.push_back(U::Text::Lower(map));
			else if (name == "cof_changelevel" || name == "inter_door_coop_changelevel")
				story.leads_to.push_back(U::Text::Lower(message));
			else if (name == "trigger_command" && command.starts_with("map "))
				story.leads_to.push_back(U::Text::Lower(Trimmed(command.substr(4))));
		}
		else if (NextToken(text, at, value))
		{
			if (key == "classname") name = value;
			else if (key == "map") map = value;
			else if (key == "message") message = value;
			else if (key == "netname") command = value;
		}
	}

	// Some use it for the name of the author too
	for (auto &&title : titles)
		if (story.chapter.empty() && (titles.size() == 1 || IsChapter(title)))
			story.chapter = title;
	story.begins_chapter = !story.chapter.empty();
}

// Every map that can be reached and has no campaign yet, the first ones first
static std::vector<std::string> Claim(Stories_t &stories, const std::string &first, const std::string &campaign)
{
	std::vector<std::string> found;
	auto visit = [&](const std::string &map)
	{
		auto it = stories.find(map);
		if (it == stories.end() || it->second.is_known)
			return;
		it->second.is_known = true;
		it->second.campaign = campaign;
		found.push_back(map);
	};

	visit(first);
	for (size_t i = 0; i < found.size(); i++)
		for (auto &&next : stories[found[i]].leads_to)
			visit(next);
	return found;
}

// A chapter lasts until the next one begins. Maps before it stay without one, even if
// it leads back to them.
static void SpreadChapters(Stories_t &stories, const std::vector<std::string> &maps)
{
	for (size_t begin = 0; begin < maps.size(); begin++)
	{
		const auto &first = maps[begin];
		if (!stories[first].begins_chapter)
			continue;

		std::vector<std::string> way = { first };
		for (size_t i = 0; i < way.size(); i++)
			for (auto &&next : stories[way[i]].leads_to)
				if (auto it = stories.find(next); it != stories.end() && it->second.chapter.empty()
					&& std::find(maps.begin() + begin, maps.end(), next) != maps.end())
				{
					it->second.chapter = stories[first].chapter;
					way.push_back(next);
				}
	}
}

static Custom_t ReadCustom(const std::filesystem::path &path)
{
	std::ifstream file(path, std::ios::binary);
	const std::string text((std::istreambuf_iterator<char>(file)), {});
	std::string key, value;
	Custom_t custom;
	for (size_t at = 0; NextToken(text, at, key) && NextToken(text, at, value);)
	{
		if (!_stricmp(key.c_str(), "firstmap")) custom.first = U::Text::Lower(Trimmed(value));
		else if (!_stricmp(key.c_str(), "description")) custom.name = Trimmed(value);
		else if (!_stricmp(key.c_str(), "author")) custom.author = Trimmed(value);
	}
	return custom;
}

const std::vector<Custom_t> &World::Customs()
{
	// Only a handful of small files
	static const std::vector<Custom_t> s_customs = []()
		{
			std::vector<Custom_t> customs;
			std::error_code error;
			const auto folder = std::filesystem::path(G::Engine.pfnGetGameDirectory()) / "maps";
			for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error))
			{
				if (_wcsicmp(it->path().extension().wstring().c_str(), L".custom"))
					continue;
				auto custom = ReadCustom(it->path());
				std::error_code missing;
				if (!custom.first.empty() && !custom.name.empty() && std::filesystem::exists(folder / (custom.first + ".bsp"), missing))
					customs.push_back(std::move(custom));
			}
			std::sort(customs.begin(), customs.end(), [](auto &&a, auto &&b) { return _stricmp(a.name.c_str(), b.name.c_str()) < 0; });
			return customs;
		}();
	return s_customs;
}

static void ReadAll(const std::filesystem::path &folder)
{
	Stories_t stories;
	std::map<std::string, std::string> campaigns; // The first map and the name
	std::error_code error;

	for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error))
	{
		const auto extension = it->path().extension().wstring();
		if (!_wcsicmp(extension.c_str(), L".bsp"))
			ReadMap(ReadEntities(it->path()), stories[U::Text::Lower(it->path().stem().string())]);
		else if (!_wcsicmp(extension.c_str(), L".custom"))
		{
			const auto custom = ReadCustom(it->path());
			if (!custom.first.empty() && !custom.name.empty())
				campaigns[custom.first] = custom.name;
		}
	}

	// The game comes first, as a campaign may lead back to it.
	for (const char *first : { "c_start", "c_doc_city", "c_unlockables" })
		if (!campaigns.contains(first))
			SpreadChapters(stories, Claim(stories, first, ""));
	for (auto &&[first, name] : campaigns)
		SpreadChapters(stories, Claim(stories, first, name));

	// "HER" is no chapter of "HER"
	for (auto &&[map, story] : stories)
		if (!story.campaign.empty() && !IsChapter(story.chapter)
			&& U::Text::Lower(story.campaign).starts_with(U::Text::Lower(story.chapter)))
			story.chapter.clear();

	gStories = std::move(stories);
	gIsRead = true;
}

const Story_t *World::StoryOf(const std::string &map)
{
	// There can be hundreds of maps, so the game doesn't wait for them.
	static bool s_is_started;
	if (!s_is_started)
	{
		s_is_started = true;
		std::thread(ReadAll, std::filesystem::path(G::Engine.pfnGetGameDirectory()) / "maps").detach();
	}

	if (!gIsRead)
		return nullptr;
	const auto it = gStories.find(U::Text::Lower(map));
	return it == gStories.end() ? nullptr : &it->second;
}
