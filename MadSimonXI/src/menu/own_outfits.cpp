#include "own_outfits.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>

#include "core/global.hpp"
#include "fixes/patch.hpp"
#include "skins/packs.hpp"

#include "utils/file_utils.hpp"
#include "utils/mem_utils.hpp"
#include "utils/picture_file.hpp"
#include "utils/text_utils.hpp"

namespace fs = std::filesystem;
using namespace OwnOutfits;

static constexpr char c_costumes[] = "models/costumes/";
static constexpr const char *c_partNames[PART_COUNT] = { "the hoodie", "the sleeves", "the jeans", "the face" };

template <typename T>
static T &Client(uintptr_t offset)
{
	return *reinterpret_cast<T *>(reinterpret_cast<BYTE *>(M::GetClient().Handle) + offset);
}

// Finding them

// What a picture in the folder of an outfit is for, by a word in its name
static int PartOf(const std::string &name)
{
	static constexpr std::pair<const char *, Part_t> c_words[] =
	{
		{ "sleeve", PART_SLEEVES }, { "arm", PART_SLEEVES },
		{ "jeans", PART_JEANS }, { "pants", PART_JEANS }, { "trousers", PART_JEANS },
		{ "face", PART_FACE }, { "head", PART_FACE },
		{ "hoodie", PART_HOODIE }, { "jacket", PART_HOODIE }, { "shirt", PART_HOODIE }, { "body", PART_HOODIE },
	};

	const auto small_name = U::Text::Lower(name);
	for (const auto &[word, part] : c_words)
		if (small_name.find(word) != std::string::npos)
			return part;
	return -1;
}

static std::string Pretty(std::string name)
{
	std::replace(name.begin(), name.end(), '_', ' ');
	return name;
}

// The help and what is wrong, when all of its pictures are known
static void Finish(Own_t &own, const std::string &author)
{
	std::vector<std::string> changed;
	for (int i = 0; i < PART_COUNT; i++)
	{
		if (own.parts[i].empty())
			continue;
		changed.push_back(c_partNames[i]);
		if (own.problem.empty())
			if (const auto problem = U::PictureFile::FindProblem(U::File::InMod(own.parts[i])); !problem.empty())
				own.problem = fs::path(own.parts[i]).filename().string() + ": " + problem;
	}

	if (own.help.empty() && !changed.empty())
	{
		own.help = "Your own outfit. Changes ";
		for (size_t i = 0; i < changed.size(); i++)
			own.help += (!i ? "" : i + 1 == changed.size() ? " and " : ", ") + changed[i];
		own.help += ".";
	}
	if (!author.empty())
		own.help += " By " + author + ".";
	if (changed.empty())
		own.problem = "There is no picture in this folder. Call them hoodie, sleeve, jeans and face.";
}

static Own_t ReadFolder(const fs::path &folder)
{
	Own_t own;
	const auto name = folder.filename().string();
	const std::string from = std::string(c_costumes) + "custom/" + name + "/";
	own.name = Pretty(name);
	own.file = "custom/" + name;

	std::vector<std::string> others;
	std::error_code error;
	for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error))
	{
		const auto file = it->path().filename().string();
		if (!U::PictureFile::IsPicture(file))
			continue;

		if (const int part = PartOf(it->path().stem().string()); part < 0)
			others.push_back(file);
		else if (own.parts[part].empty())
			own.parts[part] = from + file;
	}
	if (own.parts[PART_HOODIE].empty() && others.size() == 1)
		own.parts[PART_HOODIE] = from + others[0];

	// outfit.txt is optional: name, author and help
	std::string author;
	std::ifstream about(folder / "outfit.txt");
	for (std::string line; std::getline(about, line);)
	{
		const auto words = U::Text::Split(line);
		if (words.size() < 2)
			continue;
		std::string rest = words[1];
		for (size_t i = 2; i < words.size(); i++)
			rest += " " + words[i];

		const auto key = U::Text::Lower(words[0]);
		if (key == "name") own.name = rest;
		else if (key == "author") author = rest;
		else if (key == "help") own.help = rest;
	}

	Finish(own, author);
	return own;
}

std::vector<Own_t> OwnOutfits::Find()
{
	std::vector<Own_t> result;
	std::map<std::string, Own_t> singles; // By the name without ".tga", in small letters
	std::vector<std::pair<std::string, Part_t>> extras;

	std::error_code error;
	const auto root = fs::path(G::Engine.pfnGetGameDirectory()) / c_costumes / "custom";
	for (fs::directory_iterator it(root, fs::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error))
	{
		try
		{
			const auto name = it->path().filename().string();
			if (name.find_first_of(";\"") != std::string::npos || name.size() > 100) // These would end the command that puts it on.
				continue;

			std::error_code ignored;
			if (it->is_directory(ignored))
			{
				result.push_back(ReadFolder(it->path()));
				continue;
			}
			if (!U::PictureFile::IsPicture(name))
				continue;

			// "Purple_Camo.tga" has more of it in "Purple_Camo_sleeve.tga", "_jeans" and "_face".
			const auto stem = it->path().stem().string(), small_stem = U::Text::Lower(stem);
			const auto line = small_stem.rfind('_');
			const auto ending = line == std::string::npos ? std::string() : small_stem.substr(line + 1);
			const int part = ending == "sleeve" || ending == "sleeves" ? PART_SLEEVES : ending == "jeans" ? PART_JEANS : ending == "face" ? PART_FACE : PART_HOODIE;

			if (part != PART_HOODIE)
			{
				extras.emplace_back(name, static_cast<Part_t>(part));
				continue;
			}

			Own_t own;
			own.name = Pretty(stem);
			own.file = "custom/" + name;
			own.parts[PART_HOODIE] = c_costumes + own.file;
			singles.emplace(small_stem, std::move(own));
		}
		catch (const std::exception &) {} // Letters that the game cannot read either
	}

	for (const auto &[name, part] : extras)
	{
		const auto stem = name.substr(0, name.rfind('_')), small_stem = U::Text::Lower(stem);
		auto owner = singles.find(small_stem);
		if (owner == singles.end())
			owner = singles.find(small_stem + "_hoodie");
		if (owner == singles.end()) // Only jeans, for example
		{
			Own_t own;
			own.name = Pretty(stem);
			own.file = "custom/" + name;
			owner = singles.emplace(small_stem, std::move(own)).first;
		}
		owner->second.parts[part] = std::string(c_costumes) + "custom/" + name;
	}

	for (auto &[stem, own] : singles)
	{
		Finish(own, "");
		result.push_back(std::move(own));
	}

	std::sort(result.begin(), result.end(), [](const Own_t &a, const Own_t &b) { return _stricmp(a.name.c_str(), b.name.c_str()) < 0; });
	return result;
}

// Wearing one

// The picture as the game can read it, from its folder
static std::string Prepare(const std::string &file)
{
	const auto path = U::File::InMod(file);
	if (file.empty() || U::PictureFile::IsReady(path))
		return file;

	std::error_code error;
	const auto size = fs::file_size(path, error);
	const auto time = fs::last_write_time(path, error).time_since_epoch().count();
	if (error)
		return {};

	const auto result = U::Text::Format("madsimon/cache/o%08x.tga", Skins::Hash(U::Text::Format("%s|%llu|%lld", Skins::Tidy(file.c_str()).c_str(), static_cast<unsigned long long>(size), static_cast<long long>(time))));
	const auto to = U::File::InMod(result);
	if (fs::exists(to, error))
		return result;

	fs::create_directories(U::File::InMod("madsimon/cache"), error);
	if (U::PictureFile::Convert(path, to))
		return result;
	DeleteFileA(to.c_str());
	G::Engine.Con_Printf("Mad Simon XI: %s could not be converted.\n", file.c_str());
	return {};
}

static std::string gWorn; // The name that the pictures below belong to
static std::string gPictures[PART_COUNT];
static bool gIsNew = true;

static void LookAt(const std::string &file)
{
	gIsNew = false;
	gWorn = file;
	for (auto &picture : gPictures)
		picture.clear();

	for (const auto &own : Find())
	{
		if (_stricmp(own.file.c_str(), file.c_str()))
			continue;
		for (int i = 0; i < PART_COUNT; i++)
			gPictures[i] = Prepare(own.parts[i]);
		return;
	}

	// The one of the game itself, in the folder above
	const auto stem = c_costumes + file.substr(0, file.rfind('.'));
	gPictures[PART_HOODIE] = Prepare(c_costumes + file);
	for (const auto &[part, ending] : { std::pair(PART_SLEEVES, "_sleeve.tga"), std::pair(PART_JEANS, "_jeans.tga"), std::pair(PART_FACE, "_face.tga") })
		if (std::error_code error; fs::exists(U::File::InMod(stem + ending), error))
			gPictures[part] = Prepare(stem + ending);
}

void OwnOutfits::Renew() { gIsNew = true; }

// The game asks for them in every frame until they are there.
namespace
{
	struct Slot_t
	{
		uintptr_t loader, is_loaded, texture;
	};
}

static constexpr Slot_t c_slots[PART_COUNT] = { { 0x64340, 0x4D26C5, 0x4D26B8 }, { 0x64D60, 0x4D26C6, 0x4D26BC }, { 0x64EC0, 0x4D26D1, 0x4D26D4 }, { 0x641D0, 0x4D26D2, 0x4D26D8 } };

static bool IsWorn() { return Client<int>(0x18CA20) == Number && Client<int>(0x18CA1C); }

static void Load(Part_t part)
{
	const auto &slot = c_slots[part];
	auto &is_loaded = Client<bool>(slot.is_loaded);
	if (is_loaded)
		return;

	const char *file = G::Engine.pfnGetCvarString(const_cast<char *>("sv_custom_hoodie"));
	if (gIsNew || gWorn != file)
		LookAt(file);

	auto &picture = gPictures[part];
	if (picture.empty())
		return;

	auto &texture = Client<int>(slot.texture);
	if (!texture)
		texture = Client<int>(0x18FE8C)++;

	const auto create = reinterpret_cast<int(__cdecl *)(const char *, int, int)>(&Client<BYTE>(0x69630));
	is_loaded = create(picture.c_str(), 0, texture) != 0;
	if (!is_loaded)
		picture.clear();
}

static void(__cdecl *orgHoodie)(bool);
static void(__cdecl *orgSleeves)();
static void(__cdecl *orgJeans)();
static void(__cdecl *orgFace)();

// The clothes that lie on the bed show what has been unlocked.
static bool ShowsUnlocked() { return Client<int>(0x1B27BC) > 0; }

static void __cdecl hkHoodie(bool is_unlocked)
{
	if (IsWorn() && !is_unlocked)
		Load(PART_HOODIE);
	else
		orgHoodie(is_unlocked);
}

static void __cdecl hkSleeves()
{
	if (!IsWorn())
		orgSleeves();
	else if (strlen(&Client<char>(0x18A0DC)) <= 2) // Some maps bring their own
		Load(PART_SLEEVES);
}

static void __cdecl hkJeans()
{
	if (IsWorn() && !ShowsUnlocked())
		Load(PART_JEANS);
	else
		orgJeans();
}

static void __cdecl hkFace()
{
	if (IsWorn())
		Load(PART_FACE);
	else
		orgFace();
}

bool OwnOutfits::Install()
{
	const Fixes::Module client(M::GetClient());
	const auto is_known = [&](uintptr_t offset) { return !memcmp(client.At<BYTE>(offset), "\x55\x8B\xEC\x81\xEC\x04\x01\x00\x00\xA1", 10); };

	for (const auto &slot : c_slots)
		if (!is_known(slot.loader))
			return false;
	if (memcmp(client.At<BYTE>(0x69630), "\x55\x8B\xEC\xB8\x24\x0C\x0C\x00", 8))
		return false;

	return client.Hook(c_slots[PART_HOODIE].loader, hkHoodie, &orgHoodie) && client.Hook(c_slots[PART_SLEEVES].loader, hkSleeves, &orgSleeves)
		&& client.Hook(c_slots[PART_JEANS].loader, hkJeans, &orgJeans) && client.Hook(c_slots[PART_FACE].loader, hkFace, &orgFace);
}
