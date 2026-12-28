#include "speed_internal.hpp"

#include <Windows.h>

#include <algorithm>
#include <atomic>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "common/settings.hpp"
#include "skins/skins.hpp"

//
// Most of the time between two maps goes into waiting for the disk. While Simon walks through
// a map, a thread reads the files of all maps that its exits lead to, at the lowest priority
// for the processor and the disk, so that Windows still has them in memory at the exit. The
// game loads everything itself, as before, and keeps nothing more in its own memory.
//
// What a map needs stands in madsimon/map_files.txt. For other maps, the names in their
// entities have to do.
//

namespace fs = std::filesystem;

namespace
{
	constexpr DWORD PAUSE = 3000; // The first moments of a map belong to the game
	constexpr unsigned long long MOST = 400ull << 20, FREE = 1ull << 30;

	cvar_t *gOn;
	std::string gNames;
	std::atomic<int> gRound; // A thread of an older round stops
	std::atomic<bool> gHasWeapons; // Their sounds are read, once in a game

	struct Work_t
	{
		HMODULE self;
		int round;
		fs::path game;
		std::string from;
		std::vector<std::string> maps;
		std::string pack; // The folder of the weapon sounds that were put over those of the game
	};

	// Calls it with the text of every entity
	template <typename T>
	void ForEntities(std::string_view text, T &&call)
	{
		for (size_t open = 0; (open = text.find('{', open)) != text.npos;)
		{
			const size_t close = text.find("\n}", open);
			if (close == text.npos)
				return;
			call(text.substr(open, close - open));
			open = close;
		}
	}

	// The value behind "key"
	std::string_view Value(std::string_view entity, std::string_view key)
	{
		size_t at = entity.find(key);
		if (at == entity.npos || (at = entity.find('"', at + key.size())) == entity.npos)
			return {};
		const size_t end = entity.find('"', ++at);
		return end == entity.npos ? std::string_view() : entity.substr(at, end - at);
	}

	std::string Lower(std::string_view text)
	{
		std::string lower(text);
		for (char &c : lower)
			c = c == '\\' ? '/' : c >= 'A' && c <= 'Z' ? char(c + 32) : c;
		return lower;
	}

	class Reader
	{
	public:
		explicit Reader(const Work_t &work) : mWork(work) {}

		bool IsOver() const { return gRound != mWork.round || mRead > MOST; }

		// The game reads the sound of a weapon at its first shot, which stopped the picture for
		// 30 ms. All of them are about 40 MB.
		void ReadWeapons()
		{
			// Each weapon has a folder of its own.
			std::vector<std::string> folders { "sound/weapons_new", "sound/weapons" };
			if (!mWork.pack.empty())
				folders.insert(folders.end(), { mWork.pack + "sound/weapons_new", mWork.pack + "sound/weapons" });

			for (const auto &folder : folders)
			{
				std::error_code error;
				for (auto file = fs::recursive_directory_iterator(mWork.game / folder, error); !error && file != fs::recursive_directory_iterator() && !IsOver(); file.increment(error))
					if (std::error_code ignored; file->is_regular_file(ignored))
						Read(file->path().lexically_relative(mWork.game).string());
			}
			gHasWeapons = !IsOver();
		}

		void Read(const std::string &name)
		{
			// Names come from maps, which can be from anywhere
			if (IsOver() || name.empty() || name.find("..") != name.npos || name.find(':') != name.npos)
				return;

			const HANDLE file = CreateFileW((mWork.game / name).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
				nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
			if (file == INVALID_HANDLE_VALUE)
				return;

			DWORD size = 0;
			while (!IsOver() && ReadFile(file, mBuffer.data(), DWORD(mBuffer.size()), &size, nullptr) && size)
				mRead += size;
			CloseHandle(file);
			mFiles++;
		}

		// The entities are the first part of a map
		std::string Entities(const std::string &map)
		{
			std::ifstream file(mWork.game / ("maps/" + map + ".bsp"), std::ios::binary);
			int head[3] = {};
			if (!file.read(reinterpret_cast<char *>(head), sizeof(head)) || head[0] != 30 || head[2] <= 0 || head[2] > (8 << 20))
				return {};
			std::string text(head[2], 0);
			if (!file.seekg(head[1]) || !file.read(text.data(), text.size()))
				return {};
			return text;
		}

		int mFiles = 0;
		unsigned long long mRead = 0;

	private:
		const Work_t &mWork;
		std::vector<char> mBuffer = std::vector<char>(1 << 16);
	};

	struct List_t
	{
		std::vector<std::string> files;
		std::vector<std::pair<std::string, std::string>> maps; // Name, numbers

		explicit List_t(const fs::path &path)
		{
			std::ifstream file(path);
			for (std::string line; std::getline(file, line);)
			{
				if (line.empty() || line.starts_with("//"))
					continue;
				if (line[0] != '@')
					files.push_back(line);
				else if (const size_t space = line.find(' '); space != line.npos)
					maps.emplace_back(line.substr(1, space - 1), line.substr(space));
			}
		}

		const std::string *Find(const std::string &map) const
		{
			const auto it = std::ranges::find(maps, map, &std::pair<std::string, std::string>::first);
			return it == maps.end() ? nullptr : &it->second;
		}

		// "3 7-9" marks 3, 7, 8 and 9
		void Mark(const std::string &numbers, std::vector<char> &marks, char value) const
		{
			const char *at = numbers.c_str(), *const end = at + numbers.size();
			while (at < end)
			{
				size_t first = 0;
				auto [next, error] = std::from_chars(at, end, first);
				if (error != std::errc())
				{
					at++;
					continue;
				}
				size_t last = first;
				if (next < end && *next == '-')
					next = std::from_chars(next + 1, end, last).ptr;
				for (size_t i = first; i <= last && i < marks.size(); i++)
					marks[i] = value;
				at = next;
			}
		}
	};

	void ReadMaps(const Work_t &work, Reader &reader)
	{
		const List_t list(work.game / "madsimon/map_files.txt");

		// The files of this map are in memory already
		std::vector<char> marks(list.files.size());
		std::vector<std::string> others;
		for (const auto &map : work.maps)
			if (const auto numbers = list.Find(map))
				list.Mark(*numbers, marks, 1);
			else
				others.push_back(map);
		if (const auto numbers = list.Find(work.from))
			list.Mark(*numbers, marks, 0);

		// The maps are the biggest files, so they come first
		for (const auto &map : work.maps)
			reader.Read("maps/" + map + ".bsp");
		for (size_t i = 0; i < marks.size() && !reader.IsOver(); i++)
			if (marks[i])
				reader.Read(list.files[i]);

		for (const auto &map : others)
		{
			std::vector<std::string> names;
			const std::string text = reader.Entities(map);
			for (size_t at = 0; (at = text.find('"', at)) != text.npos;)
			{
				const size_t end = text.find('"', at + 1);
				if (end == text.npos)
					break;
				const std::string word = end - at < 128 ? Lower(std::string_view(text).substr(at + 1, end - at - 1)) : std::string();
				if (word.ends_with(".mdl") || word.ends_with(".spr"))
					names.push_back(word);
				else if (word.ends_with(".wav"))
					names.push_back("sound/" + word);
				at = end + 1;
			}
			std::ranges::sort(names);
			names.erase(std::unique(names.begin(), names.end()), names.end());
			for (const auto &name : names)
				reader.Read(name);
		}
	}

	// Of the last round, for smn_next_maps
	std::atomic<int> gFiles, gMegabytes, gMilliseconds;

	DWORD WINAPI Thread(void *param)
	{
		const auto work = static_cast<Work_t *>(param);
		const HMODULE self = work->self;

		SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
		if (!gHasWeapons)
			try
			{
				Reader(*work).ReadWeapons();
			}
			catch (...) {}
		for (DWORD waited = 0; waited < PAUSE && gRound == work->round; waited += 100)
			Sleep(100);

		MEMORYSTATUSEX memory { sizeof(memory) };
		if (gRound == work->round && !work->maps.empty() && GlobalMemoryStatusEx(&memory) && memory.ullAvailPhys > FREE)
			try
			{
				Reader reader(*work);
				const ULONGLONG start = GetTickCount64();
				ReadMaps(*work, reader);
				if (gRound == work->round)
				{
					gFiles = reader.mFiles;
					gMegabytes = int(reader.mRead >> 20);
					gMilliseconds = int(GetTickCount64() - start);
				}
			}
			catch (...) {} // Without memory there is just nothing prepared

		delete work;

		// The thread keeps Mad Simon XI loaded until it is done
		FreeLibraryAndExitThread(self, 0);
	}
}

void Speed::RegisterNextMaps()
{
	gOn = Settings::Register("smn_fast_map_changes", "1");
	G::Engine.pfnAddCommand("smn_next_maps", []
		{
			G::Engine.Con_Printf("Next maps:%s. Read: %d files, %d MB in %d ms\n", gNames.empty() ? " none" : gNames.c_str(), gFiles.load(), gMegabytes.load(), gMilliseconds.load());
		});
}

void Speed::StopNextMaps()
{
	gRound++;
}

void Speed::ReadNextMaps()
{
	StopNextMaps();
	if (!gOn || gOn->value <= 0.0f)
		return;

	const auto world = G::Engine.GetEntityByIndex(0);
	if (!world || !world->model || !world->model->entities)
		return;

	gNames.clear();
	gFiles = gMegabytes = gMilliseconds = 0;

	std::vector<std::string> maps;
	std::string from = Lower(world->model->name);
	if (from.starts_with("maps/") && from.ends_with(".bsp"))
		from = from.substr(5, from.size() - 9);
	ForEntities(world->model->entities, [&](std::string_view entity)
		{
			if (entity.find("\"trigger_changelevel\"") == entity.npos)
				return;
			const std::string map = Lower(Value(entity, "\"map\""));
			if (!map.empty() && map != from && std::ranges::find(maps, map) == maps.end())
				maps.push_back(map);
		});
	for (const auto &map : maps)
		gNames += ' ' + map;
	if (maps.empty() && gHasWeapons)
		return;

	HMODULE self = nullptr;
	if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&Thread), &self))
		return;

	std::error_code error;
	auto work = new Work_t { self, gRound, fs::absolute(G::Engine.pfnGetGameDirectory(), error), from, maps, Skins::WeaponFolder() };
	if (const HANDLE thread = CreateThread(nullptr, 0, Thread, work, 0, nullptr))
		CloseHandle(thread);
	else
	{
		delete work;
		FreeLibrary(self);
	}
}
