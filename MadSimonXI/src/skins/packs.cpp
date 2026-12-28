#include "packs.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <unordered_map>

#include "core/global.hpp"

#include "utils/file_utils.hpp"
#include "utils/text_utils.hpp"

namespace fs = std::filesystem;
using namespace Skins;

static std::vector<Pack_t> gPacks;
static std::string gChosen[KIND_COUNT]; // Folders. Empty is the first one that has something
static int gVersion[KIND_COUNT];

static constexpr const char *c_kinds[KIND_COUNT] = { "monsters", "music", "weapons" };
static constexpr char c_all[] = "*";

std::string Skins::Tidy(const char *path)
{
	std::string text = path ? path : "";
	for (auto &c : text)
		c = c == '\\' ? '/' : static_cast<char>(tolower(static_cast<BYTE>(c)));
	return text;
}

// FNV-1a, the same in every build
unsigned Skins::Hash(const std::string &text)
{
	unsigned hash = 2166136261u;
	for (const char c : text)
		hash = (hash ^ static_cast<BYTE>(c)) * 16777619u;
	return hash;
}

// What has been chosen

static std::string ChoicePath() { return U::File::InMod("madsimon_packs.txt"); }

static void ReadChoice()
{
	std::ifstream file(ChoicePath());
	for (std::string line; std::getline(file, line);)
	{
		const auto space = line.find(' ');
		for (int i = 0; i < KIND_COUNT; i++)
			if (space != std::string::npos && line.substr(0, space) == c_kinds[i])
				gChosen[i] = line.substr(space + 1);
	}
}

static void SaveChoice()
{
	std::ofstream file(ChoicePath());
	for (int i = 0; i < KIND_COUNT; i++)
		if (!gChosen[i].empty())
			file << c_kinds[i] << " " << gChosen[i] << "\n";
}

const std::vector<Pack_t> &Skins::Packs() { return gPacks; }
int Skins::PackVersion(Kind_t kind) { return gVersion[kind]; }

int Skins::ChosenPack(Kind_t kind)
{
	int first = NO_PACK;
	for (int i = 0; i < static_cast<int>(gPacks.size()); i++)
	{
		if (!gPacks[i].count[kind])
			continue;
		if (gPacks[i].folder == gChosen[kind])
			return i;
		if (first == NO_PACK)
			first = i;
	}

	return first != NO_PACK && kind == KIND_MONSTERS && gChosen[kind] == c_all ? ALL_PACKS : first;
}

bool Skins::ChoosePack(Kind_t kind, int pack)
{
	const bool is_all = pack == ALL_PACKS && kind == KIND_MONSTERS;
	if (!is_all && (pack < 0 || pack >= static_cast<int>(gPacks.size()) || !gPacks[pack].count[kind]))
		return false;

	const int before = ChosenPack(kind);
	gChosen[kind] = is_all ? c_all : gPacks[pack].folder;
	if (ChosenPack(kind) != before)
		gVersion[kind]++;
	SaveChoice();
	return true;
}

int Skins::FindPack(const std::string &name)
{
	const auto wanted = Tidy(name.c_str());
	if (wanted.empty())
		return NO_PACK;

	int found = NO_PACK;
	for (int i = 0; i < static_cast<int>(gPacks.size()); i++)
	{
		const auto folder = Tidy(gPacks[i].folder.c_str()), title = Tidy(gPacks[i].name.c_str());
		if (folder == wanted || title == wanted)
			return i;
		if (found == NO_PACK && (folder.find(wanted) != std::string::npos || title.find(wanted) != std::string::npos))
			found = i;
	}
	return found;
}

std::string Skins::PackName(int pack)
{
	return pack == ALL_PACKS ? "All packs" : pack < 0 || pack >= static_cast<int>(gPacks.size()) ? "None" : gPacks[pack].name;
}

std::string Skins::FileOf(int pack, const std::string &file)
{
	return pack >= 0 && pack < static_cast<int>(gPacks.size()) && gPacks[pack].files.count(file) ? gPacks[pack].root + file : std::string();
}

std::string Skins::FileOf(Kind_t kind, const std::string &file)
{
	const int chosen = ChosenPack(kind);
	if (chosen != ALL_PACKS)
		return FileOf(chosen, file);

	for (int i = 0; i < static_cast<int>(gPacks.size()); i++)
		if (auto path = FileOf(i, file); !path.empty())
			return path;
	return {};
}

// Finding them

static bool HasContent(const fs::path &folder)
{
	std::error_code error;
	return fs::is_directory(folder / "models", error) || fs::is_directory(folder / "sound", error) || fs::is_directory(folder / "mp3", error);
}

// Many mods are packed with a folder or two around their files, like "My mod/cryoffear/models".
static fs::path FindRoot(const fs::path &folder, int depth = 3)
{
	if (HasContent(folder) || !depth)
		return folder;

	std::error_code error;
	for (fs::directory_iterator it(folder, fs::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error))
	{
		std::error_code ignored;
		if (it->is_directory(ignored))
			if (const auto root = FindRoot(it->path(), depth - 1); HasContent(root))
				return root;
	}
	return folder;
}

// pack.txt is optional: name, author, link and help, one in each line.
static void ReadAbout(const fs::path &folder, Pack_t &pack)
{
	std::ifstream file(folder / "pack.txt");
	for (std::string line; std::getline(file, line);)
	{
		const auto words = U::Text::Split(line);
		if (words.size() < 2)
			continue;

		std::string rest;
		for (size_t i = 1; i < words.size(); i++)
			rest += (i > 1 ? " " : "") + words[i];

		const auto key = Tidy(words[0].c_str());
		if (key == "name") pack.name = rest;
		else if (key == "author") pack.author = rest;
		else if (key == "link") pack.link = rest;
		else if (key == "help") pack.help = rest;
	}
}

static void AddPack(const fs::path &folder, const fs::path &game)
{
	Pack_t pack;
	try
	{
		pack.folder = pack.name = folder.filename().string();
		const auto root = FindRoot(folder);
		pack.root = root.lexically_relative(game).generic_string() + "/";
		ReadAbout(folder, pack);

		std::error_code error;
		for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error))
		{
			std::error_code ignored;
			if (!it->is_regular_file(ignored) || !it->file_size(ignored))
				continue;

			std::string name;
			try { name = Tidy(it->path().lexically_relative(root).string().c_str()); }
			catch (const std::exception &) { continue; } // Letters that the game cannot read either

			const auto is = [&](const char *start, const char *type) { return name.starts_with(start) && name.ends_with(type); };

			pack.count[KIND_WEAPONS] += is("sound/weapons/", ".wav") || is("sound/weapons_new/", ".wav");
			pack.count[KIND_MONSTERS] += is("models/", ".mdl") || is("models/", ".skin");
			pack.count[KIND_MUSIC] += is("mp3/", ".mp3");
			pack.files.insert(std::move(name));
		}
	}
	catch (const std::exception &)
	{
		G::Engine.Con_Printf("Mad Simon XI: a folder in madsimon/skins has letters in its name that the game cannot read.\n");
		return;
	}

	// Only sounds of monsters are a pack as well.
	if (!pack.count[KIND_MONSTERS])
		pack.count[KIND_MONSTERS] = static_cast<int>(std::count_if(pack.files.begin(), pack.files.end(), [](const std::string &file)
			{ return file.starts_with("sound/") && file.ends_with(".wav") && !file.starts_with("sound/weapons/") && !file.starts_with("sound/weapons_new/"); }));

	if (pack.count[KIND_MONSTERS] || pack.count[KIND_MUSIC] || pack.count[KIND_WEAPONS])
		gPacks.push_back(std::move(pack));
	else
		G::Engine.Con_Printf("Mad Simon XI: madsimon/skins/%s has no folder models, sound or mp3 with something in it.\n", pack.folder.c_str());
}

void Skins::FindPacks()
{
	static bool s_is_read;
	if (!std::exchange(s_is_read, true))
		ReadChoice();

	gPacks.clear();
	const fs::path game = G::Engine.pfnGetGameDirectory();

	std::vector<fs::path> folders;
	std::error_code error;
	for (fs::directory_iterator it(game / "madsimon" / "skins", fs::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error))
	{
		std::error_code ignored;
		if (it->is_directory(ignored))
			folders.push_back(it->path());
	}
	std::sort(folders.begin(), folders.end());

	// Where the only pack was in older versions.
	if (const auto old = game / "madsimon" / "custom"; HasContent(old))
		folders.push_back(old);

	for (const auto &folder : folders)
		AddPack(folder, game);

	for (auto &version : gVersion)
		version++;
}

// Short names

static bool IsPlain(const std::string &path)
{
	return std::all_of(path.begin(), path.end(), [](char c) { return static_cast<BYTE>(c) > 32 && static_cast<BYTE>(c) < 127; });
}

static bool Link(const std::string &from, const std::string &to)
{
	DeleteFileA(to.c_str()); // It can be of a file that has been replaced since
	return CreateHardLinkA(to.c_str(), from.c_str(), nullptr) || CopyFileA(from.c_str(), to.c_str(), FALSE);
}

std::string Skins::ShortPath(const std::string &file, size_t room)
{
	if (file.size() <= room && IsPlain(file))
		return file;

	static std::unordered_map<std::string, std::string> s_names;
	const auto [it, is_new] = s_names.try_emplace(file);
	if (!is_new)
		return it->second;

	const auto dot = file.rfind('.');
	const std::string stem = file.substr(0, dot), type = Tidy(file.substr(dot).c_str());
	const std::string name = U::Text::Format("madsimon/cache/%08x", Hash(Tidy(file.c_str())));

	CreateDirectoryA(U::File::InMod("madsimon/cache").c_str(), nullptr);

	// The pictures of a model can be in a second file, and its movements in more of them.
	if (type == ".mdl")
	{
		for (const char *part : { "T", "01", "02", "03", "04", "05", "06", "07" })
			if (const auto from = U::File::InMod(stem + part + type); GetFileAttributesA(from.c_str()) != INVALID_FILE_ATTRIBUTES)
				Link(from, U::File::InMod(name + part + type));
	}

	if (Link(U::File::InMod(file), U::File::InMod(name + type)))
		it->second = name + type;
	return it->second;
}
