//
// The saved games, as the launcher shows them: where Simon stood, and a picture of that place.
// A save keeps the name of the map and, in the part of that map, where the player is. The names of
// the places are the ones of the game's tape recorders, see madsimon/places/places.txt.
//

#include "saves.hpp"

#include <algorithm>
#include <cfloat>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>

#include <Windows.h>

namespace fs = std::filesystem;

static const wchar_t *const c_places = L"cryoffear\\madsimon\\places\\";

namespace
{
	struct Place_t
	{
		std::string map;
		float at[3];
		std::wstring picture, name;
	};

	// The blocks of a saved game: a header, a list of names, then fields that point to these names.
	struct Block_t
	{
		std::vector<const char *> names;
		const char *at = nullptr, *end = nullptr;

		bool Next(const char *&name, const char *&data, int &size)
		{
			if (end - at < 4)
				return false;
			int16_t length;
			uint16_t index;
			memcpy(&length, at, 2);
			memcpy(&index, at + 2, 2);
			if (length < 0 || length > end - at - 4)
				return false;
			name = index < names.size() ? names[index] : "";
			data = at + 4;
			size = length;
			at += 4 + length;
			return true;
		}
	};
}

static std::wstring Wide(const std::string &text)
{
	std::wstring wide(text.size(), 0);
	wide.resize(MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), static_cast<int>(wide.size())));
	return wide;
}

static int Number(const char *at)
{
	int value;
	memcpy(&value, at, 4);
	return value;
}

static std::string Text(const char *data, int size)
{
	return std::string(data, strnlen(data, size));
}

static bool ReadNames(const char *from, const char *end, int size, Block_t &block)
{
	if (size < 0 || size > end - from)
		return false;
	for (const char *at = from; at < from + size;)
	{
		const size_t length = strnlen(at, from + size - at);
		if (at + length == from + size)
			return false; // Without its end
		block.names.push_back(at);
		at += length + 1;
	}
	block.at = from + size;
	block.end = end;
	return true;
}

// Where the player is in the part of his map
static bool ReadPosition(const char *data, int size, float (&at)[3])
{
	Block_t block;
	if (size < 24 || memcmp(data, "VALV", 4) || !ReadNames(data + 24, data + size, Number(data + 20), block))
		return false;

	const char *name, *value;
	bool is_player = false;
	for (int length; block.Next(name, value, length);)
	{
		if (!strcmp(name, "classname"))
			is_player = Text(value, length) == "player";
		else if (is_player && length >= 12 && !strcmp(name, "origin"))
			return memcpy(at, value, 12), true;
	}
	return false;
}

static bool ReadSave(const fs::path &path, std::string &map, float (&at)[3], bool &has_position)
{
	std::ifstream file(path, std::ios::binary);
	const std::vector<char> data(std::istreambuf_iterator<char>(file), {});
	const char *const begin = data.data(), *const end = begin + data.size();
	Block_t block;
	if (data.size() < 20 || memcmp(begin, "JSAV", 4))
		return false;
	const int fields = Number(begin + 8);
	if (!ReadNames(begin + 20, end, Number(begin + 16), block) || fields < 0 || fields > block.end - block.at)
		return false;
	block.end = block.at + fields;

	const char *name, *value, *next = block.end;
	for (int length; map.empty() && block.Next(name, value, length);)
		if (!strcmp(name, "mapName"))
			map = Text(value, length);

	// Then a file for each map that he was on, each with its name and size
	has_position = false;
	while (!has_position && end - next >= 264)
	{
		const std::string part = Text(next, 260);
		const int size = Number(next + 260);
		if (size < 0 || size > end - next - 264)
			break;
		if (!_stricmp(part.c_str(), (map + ".HL1").c_str()))
			has_position = ReadPosition(next + 264, size, at);
		next += 264 + size;
	}
	return !map.empty();
}

static const std::vector<Place_t> &Places()
{
	static const std::vector<Place_t> places = []
	{
		std::vector<Place_t> list;
		std::ifstream file(std::wstring(c_places) + L"places.txt");
		for (std::string line; std::getline(file, line);)
		{
			if (!line.empty() && line.back() == '\r')
				line.pop_back();
			std::istringstream words(line);
			Place_t place;
			std::string picture, name;
			if (!(words >> place.map >> place.at[0] >> place.at[1] >> place.at[2] >> picture) || !std::getline(words >> std::ws, name))
				continue;
			place.picture = c_places + Wide(picture);
			place.name = Wide(name);
			list.push_back(place);
		}
		return list;
	}();
	return places;
}

static std::wstring When(const fs::path &path, unsigned long long &time)
{
	WIN32_FILE_ATTRIBUTE_DATA info;
	SYSTEMTIME utc, local, now;
	if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &info))
		return L"";
	time = static_cast<unsigned long long>(info.ftLastWriteTime.dwHighDateTime) << 32 | info.ftLastWriteTime.dwLowDateTime;
	FileTimeToSystemTime(&info.ftLastWriteTime, &utc);
	SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local);

	const auto day = [](SYSTEMTIME at)
	{
		at.wHour = at.wMinute = at.wSecond = at.wMilliseconds = 0;
		FILETIME file;
		SystemTimeToFileTime(&at, &file);
		return static_cast<long long>((static_cast<unsigned long long>(file.dwHighDateTime) << 32 | file.dwLowDateTime) / 864000000000ull);
	};
	GetLocalTime(&now);
	const long long ago = day(now) - day(local);
	static const wchar_t *const months[] = { L"January", L"February", L"March", L"April", L"May", L"June", L"July", L"August", L"September", L"October", L"November", L"December" };

	wchar_t text[64];
	if (ago == 0 || ago == 1)
		swprintf_s(text, L"%s, %02d:%02d", ago ? L"Yesterday" : L"Today", local.wHour, local.wMinute);
	else if (local.wYear == now.wYear || (ago > 0 && ago < 180))
		swprintf_s(text, L"%d %s, %02d:%02d", local.wDay, months[local.wMonth - 1], local.wHour, local.wMinute);
	else
		swprintf_s(text, L"%d %s %d", local.wDay, months[local.wMonth - 1], local.wYear);
	return text;
}

// The five slots of the game, and the quick save. The game keeps the save before as cofsave101: not
// that one, and none that somebody made in the console.
static bool IsShown(const std::string &name, std::wstring &slot)
{
	if (name.size() == 8 && name.starts_with("cofsave") && name[7] >= '1' && name[7] <= '5')
		slot = std::wstring(L"Slot ") + static_cast<wchar_t>(name[7]);
	else if (name == "quick")
		slot = L"Quick save";
	else if (name == "autosave")
		slot = L"Autosave";
	return !slot.empty();
}

std::vector<Save_t> Saves::Find()
{
	std::vector<Save_t> saves;
	std::error_code code;
	for (const auto &entry : fs::directory_iterator(L"SAVE", code))
	{
		if (_wcsicmp(entry.path().extension().c_str(), L".sav"))
			continue;
		Save_t save;
		for (const wchar_t letter : entry.path().stem().wstring())
			save.name += letter < 128 ? static_cast<char>(tolower(letter)) : '?';
		float at[3];
		bool has_position;
		if (!IsShown(save.name, save.slot) || !ReadSave(entry.path(), save.map, at, has_position))
			continue;
		save.when = When(entry.path(), save.time);

		float best = FLT_MAX;
		for (const auto &place : Places())
		{
			if (_stricmp(place.map.c_str(), save.map.c_str()))
				continue;
			float away = 0.0f;
			for (int i = 0; i < 3 && has_position; i++)
				away += (place.at[i] - at[i]) * (place.at[i] - at[i]);
			if (away < best)
			{
				best = away;
				save.place = place.name;
				save.picture = place.picture;
			}
		}
		if (save.place.empty())
			save.place = Wide(save.map);
		saves.push_back(save);
	}

	std::sort(saves.begin(), saves.end(), [](const Save_t &a, const Save_t &b) { return a.time > b.time; });
	if (saves.size() > 5)
		saves.resize(5);
	return saves;
}

std::wstring Saves::AnyPicture()
{
	for (const auto &place : Places())
		if (place.map == "c_park")
			return place.picture;
	return Places().empty() ? L"" : Places().front().picture;
}
