#include "own_sounds.hpp"
#include "audio_file.hpp"
#include "packs.hpp"

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include "core/global.hpp"
#include "common/settings.hpp"

#include "utils/file_utils.hpp"
#include "utils/text_utils.hpp"

namespace fs = std::filesystem;
using Skins::Tidy;
using namespace OwnSounds;

namespace
{
	constexpr char c_original[] = "Original", c_muted[] = "Muted";
	constexpr uintmax_t LONG = 12 << 20; // The biggest ones of the game are as big

	// Everything that a look into the folder finds. A thread makes a new one, nobody changes it afterwards.
	struct List_t
	{
		std::unordered_map<std::string, std::vector<Take_t>> takes; // By the name of the game's sound, without ".wav"
		std::unordered_map<std::string, Take_t> singles; // Every file by itself
		std::vector<std::string> files, problems;
	};
}

static cvar_t *gIsOn;
static std::shared_ptr<const List_t> gList = std::make_shared<List_t>();
static std::shared_ptr<const List_t> gNext;
static std::mutex gNextLock;
static std::atomic<int> gRound;
static int gShown; // The round of the list that is used
static std::vector<std::string> gHeard;
static std::map<std::pair<int, std::string>, size_t> gLast; // Which take of several one plays

// "sound/slower/Pain.WAV" and "slower\pain" are the same.
static std::string KeyOf(const std::string &name)
{
	auto key = Tidy(name.c_str());
	if (key.starts_with("sound/"))
		key.erase(0, 6);
	if (const auto dot = key.rfind('.'); dot != std::string::npos && key.find('/', dot) == std::string::npos)
		key.erase(dot);
	return key;
}

static bool IsAudio(const std::string &file)
{
	static const char *const c_types[] = { ".wav", ".mp3", ".ogg", ".flac", ".m4a", ".aac", ".wma" };
	return std::any_of(std::begin(c_types), std::end(c_types), [&](const char *type) { return file.ends_with(type); });
}

// Looking into the folder

namespace
{
	struct Raw_t
	{
		std::string source; // Empty for the original one
		float volume = 1.0f, speed = 1.0f;
		bool is_muted = false;
	};

	class Finder
	{
	public:
		Finder(const fs::path &game, bool may_clean)
			: mGame(game), mRoot(game / "madsimon" / "sounds"), mCache(game / "madsimon" / "cache"), mMayClean(may_clean), mList(std::make_shared<List_t>()) {}

		std::shared_ptr<const List_t> Run()
		{
			std::error_code error;
			if (!fs::is_directory(mRoot, error))
				return mList;

			FindFiles();
			ReadRules();
			for (const auto &[key, raws] : mRaw)
				Prepare(key, raws);
			for (const auto &source : mList->files)
			{
				const auto name = Tidy(source.c_str());
				if (name.starts_with("mp3/"))
					continue;
				if (const auto file = Make(source, {}); !file.empty())
					mList->singles[name] = { source, file, false, fs::file_size(mGame / file, error) > LONG };
			}
			if (mMayClean)
				CleanUp();
			return mList;
		}

	private:
		void Complain(const std::string &what) { mList->problems.push_back(what); }

		// The names of all sounds of the game. Only looked for when a name needs it.
		const std::vector<std::string> &Known()
		{
			if (!std::exchange(mIsKnown, true))
			{
				for (const auto &[folder, start] : { std::pair("sound", ""), std::pair("mp3", "mp3/") })
				{
					std::error_code error;
					const auto root = mGame / folder;
					for (fs::recursive_directory_iterator it(root, error), end; !error && it != end; it.increment(error))
					{
						try
						{
							if (const auto name = Tidy(it->path().lexically_relative(root).string().c_str()); IsAudio(name))
								mKnown.push_back(start + KeyOf(name));
						}
						catch (const std::exception &) {}
					}
				}
			}
			return mKnown;
		}

		void FindFiles()
		{
			std::error_code error;
			for (fs::recursive_directory_iterator it(mRoot, fs::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error))
			{
				std::error_code ignored;
				if (!it->is_regular_file(ignored))
					continue;

				std::string file;
				try { file = it->path().lexically_relative(mRoot).generic_string(); }
				catch (const std::exception &)
				{
					Complain("A file in madsimon/sounds has letters in its name that the game cannot read.");
					continue;
				}
				if (!IsAudio(Tidy(file.c_str())))
					continue;

				mList->files.push_back(file);

				// "pain~2.wav" is another one for the same sound.
				auto key = KeyOf(file);
				if (const auto wave = key.rfind('~'); wave != std::string::npos && wave + 1 < key.size() && key.find_first_not_of("0123456789", wave + 1) == std::string::npos)
					key.erase(wave);

				if (key.find('/') != std::string::npos)
				{
					mRaw[key].push_back({ file });
					continue;
				}

				// Without a folder, the name is enough. If there are several, it is for all of them.
				for (const auto &known : Known())
					if (known.ends_with("/" + key) || known == key)
						mRaw[known].push_back({ file });
			}
			std::sort(mList->files.begin(), mList->files.end());
		}

		void ReadRules()
		{
			std::ifstream file(mRoot / "sounds.txt");
			int number = 0;
			for (std::string line; std::getline(file, line);)
			{
				number++;
				std::erase(line, '\r');
				const auto words = U::Text::Split(line);
				if (words.empty())
					continue;

				std::vector<Raw_t> raws;
				float volume = 1.0f, speed = 1.0f;
				bool is_bad = false;
				for (size_t i = 1; i < words.size(); i++)
				{
					const auto word = Tidy(words[i].c_str());
					if (word == "=" || word == ":")
						continue;
					if ((word == "volume" || word == "speed") && i + 1 < words.size())
						(word == "volume" ? volume : speed) = std::clamp(static_cast<float>(atof(words[++i].c_str())), word == "volume" ? 0.0f : 0.25f, 4.0f);
					else if (word == "original")
						raws.push_back({});
					else if (word == "muted" || word == "mute" || word == "none")
						raws.push_back({ "", 1.0f, 1.0f, true });
					else if (std::error_code error; fs::is_regular_file(mRoot / words[i], error))
						raws.push_back({ words[i] });
					else
					{
						Complain(U::Text::Format("sounds.txt, line %d: there is no file '%s' in madsimon/sounds.", number, words[i].c_str()));
						is_bad = true;
					}
				}
				for (auto &raw : raws)
				{
					raw.volume = volume;
					raw.speed = speed;
				}

				if (raws.empty())
				{
					if (!is_bad)
						Complain(U::Text::Format("sounds.txt, line %d: nothing behind the name. Write a file, Muted or Original.", number));
					continue;
				}
				ForNames(words[0], number, [&](const std::string &key) { mRaw[key] = raws; });
			}
		}

		// "player/breathe*" is everything that begins like this.
		template <typename T>
		void ForNames(const std::string &name, int number, T &&call)
		{
			auto key = Tidy(name.c_str());
			const bool is_start = !key.empty() && key.back() == '*';
			if (is_start)
				key.pop_back();
			else
				key = KeyOf(key);
			if (key.starts_with("sound/"))
				key.erase(0, 6);

			bool is_found = false;
			for (const auto &known : Known())
			{
				if (is_start ? known.starts_with(key) : known == key || (key.find('/') == std::string::npos && known.ends_with("/" + key)))
				{
					call(known);
					is_found = true;
				}
			}
			if (!is_found && !is_start)
				call(key); // Maybe it is in a file of maps or in another folder
			if (!is_found)
				Complain(U::Text::Format("sounds.txt, line %d: the game has no sound '%s'.", number, name.c_str()));
		}

		void Prepare(const std::string &key, const std::vector<Raw_t> &raws)
		{
			auto &takes = mList->takes[key];
			for (const auto &raw : raws)
			{
				if (raw.is_muted || raw.source.empty())
				{
					takes.push_back({ "", "", raw.is_muted });
					continue;
				}

				AudioFile::Wish_t wish;
				wish.is_music = key.starts_with("mp3/");
				wish.volume = raw.volume;
				wish.speed = raw.speed;
				wish.loops = !wish.is_music && AudioFile::Loops(mGame / "sound" / (key + ".wav"));

				if (const auto file = Make(raw.source, wish); !file.empty())
				{
					std::error_code error;
					takes.push_back({ raw.source, file, false, !wish.is_music && fs::file_size(mGame / file, error) > LONG });
				}
			}
			if (takes.empty())
				mList->takes.erase(key);
		}

		//
		// The file in the form that the game can play, always in the cache: the engine only knows
		// short names, and a changed file needs a new one, or the old sound would be heard.
		//
		std::string Make(const std::string &source, const AudioFile::Wish_t &wish)
		{
			const auto from = mRoot / source;
			std::error_code error;
			const auto size = fs::file_size(from, error);
			const auto time = fs::last_write_time(from, error).time_since_epoch().count();

			const bool is_ready = AudioFile::IsReady(from, wish);
			if (is_ready && wish.is_music)
				return "madsimon/sounds/" + source;

			const auto name = U::Text::Format("s%08x.wav", Skins::Hash(U::Text::Format("%s|%llu|%lld|%d|%d|%.3f|%.3f", Tidy(source.c_str()).c_str(),
				static_cast<unsigned long long>(size), static_cast<long long>(time), wish.loops, wish.is_music, wish.volume, wish.speed)));
			const auto to = mCache / name;
			mUsed.insert(name);
			if (fs::exists(to, error))
				return "madsimon/cache/" + name;

			fs::create_directories(mCache, error);
			if (is_ready)
			{
				fs::create_hard_link(from, to, error);
				if (error && !fs::copy_file(from, to, error))
				{
					Complain(source + " could not be copied into madsimon/cache.");
					return {};
				}
			}
			else if (const auto problem = AudioFile::Convert(from, to, wish); !problem.empty())
			{
				if (mBad.insert(source).second)
					Complain(source + " " + problem + ".");
				return {};
			}
			return "madsimon/cache/" + name;
		}

		// Of files that are gone or were changed since
		void CleanUp()
		{
			std::vector<fs::path> old;
			std::error_code error;
			for (fs::directory_iterator it(mCache, error), end; !error && it != end; it.increment(error))
			{
				const auto name = it->path().filename().wstring();
				if (name.size() == 13 && name[0] == L's' && !mUsed.count(it->path().filename().string()))
					old.push_back(it->path());
			}
			for (const auto &file : old)
				fs::remove(file, error);
		}

		const fs::path mGame, mRoot, mCache;
		const bool mMayClean; // Later on, the game may still play one of them
		std::shared_ptr<List_t> mList;
		std::map<std::string, std::vector<Raw_t>> mRaw;
		std::vector<std::string> mKnown;
		std::unordered_set<std::string> mUsed, mBad;
		bool mIsKnown = false;
	};

	struct Work_t
	{
		HMODULE self;
		int round;
		fs::path game;
	};
}

static DWORD WINAPI Look(void *param)
{
	const auto work = static_cast<Work_t *>(param);
	const HMODULE self = work->self;
	const bool is_started = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));

	try
	{
		static std::mutex s_one_at_a_time;
		const std::lock_guard one(s_one_at_a_time);
		if (work->round == gRound)
		{
			auto list = Finder(work->game, work->round == 1).Run();
			const std::lock_guard lock(gNextLock);
			if (work->round == gRound)
				gNext = std::move(list);
		}
	}
	catch (const std::exception &) // No memory for it, or a disk that is gone
	{
		const std::lock_guard lock(gNextLock);
		gNext = std::make_shared<List_t>();
	}

	if (is_started)
		CoUninitialize();
	delete work;
	FreeLibraryAndExitThread(self, 0); // The thread keeps us loaded until it is done.
}

void OwnSounds::Reload()
{
	std::error_code error;
	const auto work = new Work_t { nullptr, ++gRound, fs::absolute(G::Engine.pfnGetGameDirectory(), error) };
	if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&Look), &work->self))
	{
		delete work;
		return;
	}

	if (const HANDLE thread = CreateThread(nullptr, 0, Look, work, 0, nullptr))
		CloseHandle(thread);
	else
	{
		FreeLibrary(work->self);
		delete work;
	}
}

void OwnSounds::Frame()
{
	if (gShown == gRound)
		return;

	{
		const std::lock_guard lock(gNextLock);
		if (!gNext)
			return;
		gList = std::move(gNext);
		gNext = nullptr;
	}
	gShown = gRound;
	gLast.clear();
	for (const auto &problem : gList->problems)
		G::Engine.Con_Printf("Mad Simon XI: %s\n", problem.c_str());
}

// Using them

static const std::vector<Take_t> *TakesOf(const std::string &name)
{
	if (gList->takes.empty())
		return nullptr;
	const auto it = gList->takes.find(KeyOf(name));
	return it == gList->takes.end() ? nullptr : &it->second;
}

bool OwnSounds::Has(const std::string &name) { return gIsOn->value > 0.0f && TakesOf(name); }

const Take_t *OwnSounds::Find(const std::string &name, int who, bool is_change)
{
	const auto takes = gIsOn->value > 0.0f ? TakesOf(name) : nullptr;
	if (!takes)
		return nullptr;
	if (takes->size() == 1)
		return &takes->front();

	auto &last = gLast[{ who, name }];
	if (!is_change)
		last = G::Engine.pfnRandomLong(0, static_cast<int>(takes->size()) - 1);
	return &(*takes)[last % takes->size()];
}

const Take_t *OwnSounds::FindFile(const std::string &source)
{
	const auto it = gList->singles.find(Tidy(source.c_str()));
	return it == gList->singles.end() ? nullptr : &it->second;
}

void OwnSounds::Remember(const std::string &name)
{
	if (!gHeard.empty() && gHeard.front() == name)
		return;
	std::erase(gHeard, name);
	gHeard.insert(gHeard.begin(), name);
	if (gHeard.size() > 40)
		gHeard.pop_back();
}

const std::vector<std::string> &OwnSounds::Heard() { return gHeard; }
const std::vector<std::string> &OwnSounds::Files() { return gList->files; }
const std::vector<std::string> &OwnSounds::Problems() { return gList->problems; }
int OwnSounds::Count() { return static_cast<int>(gList->takes.size()); }
bool OwnSounds::IsBusy() { return gShown != gRound; }

std::string OwnSounds::Describe(const std::string &name)
{
	const auto takes = TakesOf(name);
	if (!takes)
		return c_original;

	const auto &first = takes->front();
	auto text = first.is_muted ? c_muted : first.source.empty() ? c_original : first.source;
	if (takes->size() > 1)
		text += " and " + std::to_string(takes->size() - 1) + " more";
	return text;
}

// One line in sounds.txt, all others stay as they are.
void OwnSounds::Choose(const std::string &name, const std::string &what)
{
	const auto folder = U::File::InMod("madsimon/sounds"), path = folder + "/sounds.txt";
	const auto key = KeyOf(name);

	std::vector<std::string> lines;
	{
		std::ifstream file(path);
		for (std::string line; std::getline(file, line);)
		{
			const auto words = U::Text::Split(line);
			if (words.empty() || KeyOf(words[0]) != key)
				lines.push_back(line);
		}
	}
	if (lines.empty())
		lines.push_back("// What to hear instead of a sound of the game, see docs/custom-sounds.md");
	lines.push_back("\"" + key + "\" = \"" + what + "\"");

	CreateDirectoryA(U::File::InMod("madsimon").c_str(), nullptr);
	CreateDirectoryA(folder.c_str(), nullptr);
	{
		std::ofstream file(path);
		for (const auto &line : lines)
			file << line << "\n";
	}
	Reload();
}

void OwnSounds::Play(const std::string &name)
{
	if (!name.starts_with("mp3/"))
		G::Engine.pfnPlaySoundByName(const_cast<char *>(name.c_str()), 1.0f);
}

// The command

static std::string NameOf(const char *text)
{
	const int number = atoi(text);
	if (number > 0 && number <= static_cast<int>(gHeard.size()) && !strpbrk(text, "/."))
		return gHeard[number - 1];
	return text;
}

static void Sounds_f()
{
	const int count = G::Engine.Cmd_Argc();
	const std::string what = count > 1 ? Tidy(G::Engine.Cmd_Argv(1)) : "";

	if (what == "heard")
	{
		int number = 0;
		for (const auto &name : gHeard)
			G::Engine.Con_Printf("%2d. %s: %s\n", ++number, name.c_str(), Describe(name).c_str());
		if (gHeard.empty())
			G::Engine.Con_Printf("Nothing yet.\n");
	}
	else if (what == "reload")
	{
		Reload();
		G::Engine.Con_Printf("Looking into madsimon/sounds.\n");
	}
	else if (count > 2 && what == "play")
		Play(NameOf(G::Engine.Cmd_Argv(2)));
	else if (count > 2 && (what == "mute" || what == "original"))
		Choose(NameOf(G::Engine.Cmd_Argv(2)), what == "mute" ? c_muted : c_original);
	else if (count > 3 && what == "replace")
		Choose(NameOf(G::Engine.Cmd_Argv(2)), G::Engine.Cmd_Argv(3));
	else if (!what.empty())
		G::Engine.Con_Printf("smn_sounds [heard] [play <sound>] [replace <sound> <file>] [mute <sound>] [original <sound>] [reload]\nA sound is its name, like slower/slower_pain1.wav, or its number in the list of 'heard'.\n");
	else
	{
		G::Engine.Con_Printf("%d files in madsimon/sounds, for %d sounds of the game%s.\n", static_cast<int>(gList->files.size()), Count(), IsBusy() ? ", still looking" : gIsOn->value > 0.0f ? "" : ", switched off");
		int shown = 0;
		for (const auto &[key, takes] : gList->takes)
		{
			if (shown++ == 40)
			{
				G::Engine.Con_Printf("And %d more.\n", Count() - 40);
				break;
			}
			G::Engine.Con_Printf("  %s: %s\n", key.c_str(), Describe(key).c_str());
		}
		for (const auto &problem : gList->problems)
			G::Engine.Con_Printf("  %s\n", problem.c_str());
	}
}

void OwnSounds::Register()
{
	gIsOn = Settings::Register("smn_own_sounds", "1");
	G::Engine.pfnAddCommand("smn_sounds", Sounds_f);
	Reload();
}
