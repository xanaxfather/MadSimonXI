#include "skins_internal.hpp"
#include "acoustics.hpp"

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "common/settings.hpp"

#include "utils/ent_utils.hpp"

using namespace Skins;

cvar_t *Skins::gEnemies, *Skins::gMusic, *Skins::gWeapons;

// The files

static constexpr char c_folder[] = "madsimon/custom/";
static std::unordered_set<std::string> gFiles;
static int gModels, gTracks, gWeaponSounds;

std::string Skins::Tidy(const char *path)
{
	std::string text = path ? path : "";
	for (auto &c : text)
		c = c == '\\' ? '/' : static_cast<char>(tolower(static_cast<BYTE>(c)));
	return text;
}

bool Skins::Has(const std::string &file) { return gFiles.count(file) != 0; }
std::string Skins::PathTo(const std::string &file) { return c_folder + file; }

int Skins::ModelCount() { return gModels; }
int Skins::MusicCount() { return gTracks; }
int Skins::WeaponSoundCount() { return gWeaponSounds; }

static void FindCustoms();

static void FindFiles()
{
	namespace fs = std::filesystem;

	gFiles.clear();
	gModels = gTracks = gWeaponSounds = 0;

	std::error_code error;
	const fs::path root = fs::path(G::Engine.pfnGetGameDirectory()) / "madsimon" / "custom";

	for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error))
	{
		std::error_code ignored;
		if (!it->is_regular_file(ignored) || !it->file_size(ignored))
			continue;

		std::string name;
		try { name = Tidy(it->path().lexically_relative(root).string().c_str()); }
		catch (const std::exception &) { continue; } // Letters that the game cannot read either

		const auto is = [&](const char *folder, const char *type) { return name.starts_with(folder) && name.ends_with(type); };

		gModels += is("models/", ".mdl");
		gTracks += is("mp3/", ".mp3");
		gWeaponSounds += is("sound/weapons", ".wav");
		gFiles.insert(std::move(name));
	}

	FindCustoms();
}

// What a model consists of, as far as it matters for putting it on something

// Only for this file: other ones have structures with these names as well.
namespace
{
	struct Part_t
	{
		int base = 1;
		std::vector<bool> whole; // For every version. One without a head is for after the shot.
	};

	struct Sequence_t
	{
		std::string name;
		int activity;
	};

	struct Model_t
	{
		std::vector<Part_t> parts;
		std::vector<Sequence_t> sequences;
	};
}

static bool IsWhole(const char *name)
{
	static const char *const c_broken[] = { "headless", "nohead", "blank" };

	const auto text = Tidy(name);
	return std::none_of(std::begin(c_broken), std::end(c_broken), [&](const char *part) { return text.find(part) != std::string::npos; });
}

static Model_t Describe(const studiohdr_t *header)
{
	const auto at = [&](int offset) { return reinterpret_cast<const BYTE *>(header) + offset; };
	Model_t model;

	for (int i = 0; i < header->numbodyparts; i++)
	{
		const auto &part = reinterpret_cast<const mstudiobodyparts_t *>(at(header->bodypartindex))[i];
		const auto versions = reinterpret_cast<const mstudiomodel_t *>(at(part.modelindex));

		Part_t result;
		result.base = max(part.base, 1);
		for (int k = 0; k < part.nummodels; k++)
			result.whole.push_back(IsWhole(versions[k].name));
		if (result.whole.empty())
			result.whole.push_back(true);
		model.parts.push_back(std::move(result));
	}

	for (int i = 0; i < header->numseq; i++)
	{
		const auto &sequence = reinterpret_cast<const mstudioseqdesc_t *>(at(header->seqindex))[i];
		model.sequences.push_back({ Tidy(sequence.label), sequence.activity });
	}

	return model;
}

// The custom models for the original ones, from variants.txt and by their name

namespace
{
	struct Custom_t
	{
		std::string file;
		std::vector<std::string> twins; // The same figure in models of others
		Model_t model;
		bool is_read = false, is_good = false;
	};
}

static std::unordered_map<std::string, std::vector<Custom_t>> gCustoms;

static std::string DiskPath(const std::string &file)
{
	return std::string(G::Engine.pfnGetGameDirectory()) + "/" + PathTo(file);
}

namespace
{
	// A file as if it was in memory. Windows only reads the parts that are looked at.
	class View
	{
		HANDLE _file, _mapping = nullptr;

	public:
		const char *data = nullptr;
		size_t size = 0;

		explicit View(const std::string &path)
			: _file(CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr))
		{
			if (_file == INVALID_HANDLE_VALUE)
				return;

			_mapping = CreateFileMappingA(_file, nullptr, PAGE_READONLY, 0, 0, nullptr);
			data = _mapping ? static_cast<const char *>(MapViewOfFile(_mapping, FILE_MAP_READ, 0, 0, 0)) : nullptr;
			size = data ? GetFileSize(_file, nullptr) : 0;
		}

		~View()
		{
			if (data)
				UnmapViewOfFile(data);
			if (_mapping)
				CloseHandle(_mapping);
			if (_file != INVALID_HANDLE_VALUE)
				CloseHandle(_file);
		}

		View(const View &) = delete;
		View &operator=(const View &) = delete;
	};
}

// Once, when the first enemy of this kind appears. Most of a model are pictures and
// movements, which are not needed here.
static bool Read(Custom_t &custom)
{
	if (custom.is_read)
		return custom.is_good;
	custom.is_read = true;

	const View file(DiskPath(custom.file));
	const auto data = file.data;

	const auto header = reinterpret_cast<const studiohdr_t *>(data);
	const auto fits = [&](int offset, int count, size_t size) { return offset >= 0 && count >= 0 && offset + count * size <= file.size; };

	if (file.size < sizeof(studiohdr_t) || memcmp(data, "IDST", 4) || !header->numbodyparts || !header->numseq
		|| !fits(header->bodypartindex, header->numbodyparts, sizeof(mstudiobodyparts_t)) || !fits(header->seqindex, header->numseq, sizeof(mstudioseqdesc_t)))
		return false;

	for (int i = 0; i < header->numbodyparts; i++)
	{
		const auto &part = reinterpret_cast<const mstudiobodyparts_t *>(data + header->bodypartindex)[i];
		if (part.nummodels < 1 || !fits(part.modelindex, part.nummodels, sizeof(mstudiomodel_t)))
			return false;
	}

	custom.model = Describe(header);
	return custom.is_good = true;
}

static void FindCustoms()
{
	gCustoms.clear();

	std::ifstream list(std::string(G::Engine.pfnGetGameDirectory()) + "/" + PathTo("variants.txt"));
	for (std::string line; std::getline(list, line);)
	{
		line = Tidy(line.substr(0, line.find('#')).c_str());

		const auto colon = line.find(':');
		if (colon == std::string::npos)
			continue;

		std::string original, name;
		std::istringstream(line.substr(0, colon)) >> original;

		auto &customs = gCustoms["models/" + original + ".mdl"]; // Also if nothing follows, then it stays the original one
		for (std::istringstream names(line.substr(colon + 1)); customs.size() < 16 && names >> name;)
		{
			// "cutscene/both=slower,slowerhammer"
			std::istringstream parts(name);
			std::getline(parts, name, '=');
			if (!Has("models/" + name + ".mdl"))
				continue;

			customs.push_back({ "models/" + name + ".mdl" });
			for (std::string twin; std::getline(parts, twin, ',');)
				customs.back().twins.push_back("models/" + twin + ".mdl");
		}
	}

	for (const auto &file : gFiles)
	{
		if (file.starts_with("models/") && file.ends_with(".mdl") && !gCustoms.count(file))
			gCustoms[file].push_back({ file });
	}
}

// The enemies

namespace
{
	struct Look_t
	{
		int serial = -1;
		bool custom = false;
		bool worn = false;	// It has the custom model right now
		bool is_saved = false; // It comes from a saved game
		int file = -1;		// Which one, -1 if not chosen yet
		int group = 0;		// Which of its versions
		std::shared_ptr<const Model_t> original;
		int wanted = -1, shown = 0; // The last answer of BodyOf, it is asked for in every frame
	};
}

static std::vector<Look_t> gLooks;
static std::unordered_map<std::string, std::shared_ptr<const Model_t>> gOriginals;
static int gLastMode;
static bool gIsUndressing;
static bool gIsSceneKnown; // Drawn for the map that runs

static void(__cdecl *orgSetModel)(edict_t *, const char *);

//
// What was chosen goes into the saved game, in a number that the game saves for
// everything and that enemies do not use. The name of the model stays the original
// one, so a saved game works without us and without the custom files.
//
constexpr int Mark = 0x5B000000, MarkCustom = 1, MarkWorn = 2, MarkChosen = 4; // Then 4 bits of file at 4, 8 of version at 8

static bool HasMark(const edict_t *ent) { return (ent->v.iuser4 & 0xFF000000) == Mark; }

static void Save(edict_t *ent, const Look_t &look)
{
	if (HasMark(ent))
		ent->v.iuser4 = Mark | (look.custom ? MarkCustom : 0) | (look.worn ? MarkWorn : 0) | (look.file < 0 ? 0 : MarkChosen | (look.file & 15) << 4 | (look.group & 255) << 8);
}

static bool IsEnemy(const edict_t *ent)
{
	return !strncmp(STRING(ent->v.classname), "monster_", 8);
}

// All figures of a cutscene have to be of one kind. It is drawn anew when a map or a saved
// game starts, but not for who only walks back into a map.
static bool IsSceneCustom()
{
	static std::unordered_map<std::string, bool> s_scenes;

	const auto globals = *P::gGlobals;
	const auto [it, is_new] = s_scenes.try_emplace(STRING(globals->mapname));

	if (is_new || (!gIsSceneKnown && !*STRING(globals->startspot)))
		it->second = G::Engine.pfnRandomLong(0, 1) != 0;

	gIsSceneKnown = true;
	return it->second;
}

static bool CopyLook(const edict_t *ent, Look_t &look, const edict_t *from, const Look_t &other)
{
	if (ent->v.model == from->v.model)
	{
		look.custom = other.custom;
		look.file = other.file;
		look.group = other.group;
		return true;
	}

	const auto mine = gCustoms.find(Tidy(STRING(ent->v.model))), others = gCustoms.find(Tidy(STRING(from->v.model)));
	if (mine == gCustoms.end() || others == gCustoms.end())
		return false;

	const auto is_twin = [](const Custom_t &a, const Custom_t &b) { return std::count(a.twins.begin(), a.twins.end(), b.file) || std::count(b.twins.begin(), b.twins.end(), a.file); };

	bool is_related = false;
	for (int i = 0; i < static_cast<int>(mine->second.size()); i++)
	{
		for (int k = 0; k < static_cast<int>(others->second.size()); k++)
		{
			if (!is_twin(mine->second[i], others->second[k]))
				continue;

			is_related = true;
			if (k == other.file) // The last one in the list, if there are more
			{
				look.file = i;
				look.group = other.group;
			}
		}
	}

	if (is_related)
		look.custom = other.custom;
	return is_related;
}

// Where a figure comes alive, like the one in the concrete or the one that Simon fights in
// the cutscene, it stays the same.
static bool BelongTogether(const edict_t *enemy, const edict_t *figure)
{
	if (strcmp(STRING(figure->v.classname), "env_model"))
		return false;

	if ((enemy->v.origin - figure->v.origin).Length() < 160.0f)
		return true;

	// After the cutscene in the street, Simon wakes up in front of this one.
	const Vector alley(1295.5f, -3381.1f, -773.0f);
	return !strcmp(STRING((*P::gGlobals)->mapname), "c_start") && !strcmp(STRING(figure->v.model), "models/cutscene/both.mdl") && (enemy->v.origin - alley).Length() < 64.0f;
}

static void CopyOther(const edict_t *ent, Look_t &look)
{
	const bool is_enemy = IsEnemy(ent);
	for (int i = 2; i < static_cast<int>(gLooks.size()); i++)
	{
		const auto other = U::Ent::Get(i);
		if (!other || other->free || other == ent || gLooks[i].serial != other->serialnumber || is_enemy == IsEnemy(other))
			continue;

		// Some of these enemies are there before their figure.
		if (BelongTogether(is_enemy ? ent : other, is_enemy ? other : ent) && CopyLook(ent, look, other, gLooks[i]))
			break;
	}
}

static Look_t &LookOf(edict_t *ent)
{
	const size_t index = U::Ent::IndexOf(ent);
	if (gLooks.size() <= index)
		gLooks.resize(index + 1);

	auto &look = gLooks[index];
	if (look.serial == ent->serialnumber)
		return look;

	look = {};
	look.serial = ent->serialnumber;

	int &mark = ent->v.iuser4;
	if (HasMark(ent))
	{
		look.custom = (mark & MarkCustom) != 0;
		look.worn = (mark & MarkWorn) != 0;
		look.is_saved = true;
		if (mark & MarkChosen)
		{
			look.file = mark >> 4 & 15;
			look.group = mark >> 8 & 255;
		}
		return look;
	}

	if (!IsEnemy(ent))
	{
		look.custom = IsSceneCustom();
		CopyOther(ent, look);
		return look;
	}

	look.custom = G::Engine.pfnRandomLong(0, 1) != 0;

	CopyOther(ent, look);

	// These two count with it.
	const auto name = Tidy(STRING(ent->v.classname));
	if (!mark && name.find("valve") == std::string::npos && name.find("simon") == std::string::npos)
		mark = Mark;

	return look;
}

static bool WantsCustom(const Look_t &look)
{
	const int mode = static_cast<int>(gEnemies->value);
	return !gIsUndressing && (mode == MODE_CUSTOM || (mode == MODE_MIXED && look.custom));
}

static const Look_t *FindLook(int index)
{
	if (index <= 0 || index >= static_cast<int>(gLooks.size()) || !gLooks[index].worn)
		return nullptr;

	const auto ent = U::Ent::Get(index);
	return ent && ent->serialnumber == gLooks[index].serial ? &gLooks[index] : nullptr;
}

bool Skins::IsCustom(int index) { return FindLook(index) != nullptr; }

int Skins::VoiceOf(int index)
{
	const auto look = FindLook(index);
	return look ? (look->file * 7 + look->group + index) % 2 : 0;
}

// Null if there is no place for it.
static int LoadModel(const std::string &file)
{
	const char *path = U::Ent::KeepName(PathTo(file).c_str());

	if (const int index = U::Ent::LateLoading::FindModel(path))
		return index;
	if (!U::Ent::LateLoading::HasRoom(1, 0))
		return 0;
	if (U::Ent::LateLoading::IsLoading())
		return G::Server.pfnPrecacheModel(const_cast<char *>(path));

	U::Ent::LateLoading loading;
	return G::Server.pfnPrecacheModel(const_cast<char *>(path));
}

// Versions

static int CountWhole(const Part_t &part, bool whole = true)
{
	return static_cast<int>(std::count(part.whole.begin(), part.whole.end(), whole));
}

static int FindVersion(const Part_t &part, bool whole, int number)
{
	for (int i = 0; i < static_cast<int>(part.whole.size()); i++)
	{
		if (part.whole[i] == whole && !number--)
			return i;
	}
	return 0;
}

//
// Two versions that the game knows are states, like the open belly of a Sewmo. If the
// custom model has them several times over, then each time is a group, the lot chooses
// the group and the game the state. More than two are outfits, like the ones of the
// Slower. There every version is a group of its own, and so it is if the game knows one.
//
static int GroupsOf(const Part_t &part, int known)
{
	const int whole = max(CountWhole(part), 1);
	return known > 1 && whole % known == 0 ? whole / known : whole;
}

static int KnownOf(const Model_t &original, size_t part)
{
	return part < original.parts.size() && CountWhole(original.parts[part]) == 2 ? 2 : 1;
}

static int CountGroups(const Model_t &original, const Model_t &custom)
{
	int groups = 1;
	for (size_t i = 0; i < custom.parts.size(); i++)
		groups = max(groups, GroupsOf(custom.parts[i], KnownOf(original, i)));
	return groups;
}

//
// One number holds the versions of all parts. The game writes most of them as it knows
// them, but what it puts into the second part, like the dropped gun of the Suicider, it
// counts by the model that is worn. This makes it the number for the original model.
//
static int Normalize(const Model_t &original, const Model_t &worn, int body)
{
	int result = 0, rest = body;

	for (size_t i = worn.parts.size(); i-- > 1;)
	{
		const auto &part = worn.parts[i];
		const int version = rest / part.base % static_cast<int>(part.whole.size());
		rest %= part.base;

		if (version && i < original.parts.size())
			result += version % static_cast<int>(original.parts[i].whole.size()) * original.parts[i].base;
	}

	for (size_t i = 0; i < original.parts.size(); i++)
	{
		const auto &part = original.parts[i];
		const int count = static_cast<int>(part.whole.size());
		if (!(result / part.base % count))
			result += rest / part.base % count * part.base;
	}

	return result;
}

static int Translate(const Model_t &original, const Model_t &custom, int body, int group)
{
	int result = 0;
	body = Normalize(original, custom, body);

	for (size_t i = 0; i < custom.parts.size(); i++)
	{
		const auto &part = custom.parts[i];
		const int known = KnownOf(original, i), groups = GroupsOf(part, known), whole_count = max(CountWhole(part), 1);

		// Which one of the whole or of the broken ones the game wants.
		bool whole = true;
		int number = 0;
		if (i < original.parts.size())
		{
			const auto &from = original.parts[i];
			const int version = body / from.base % static_cast<int>(from.whole.size());
			whole = from.whole[version];
			number = static_cast<int>(std::count(from.whole.begin(), from.whole.begin() + version, whole));
		}

		number = known > 1 && whole_count % known == 0 ? group % groups * known + number % known : group % groups;

		const int broken_count = CountWhole(part, false);
		if (!whole && broken_count)
			result += FindVersion(part, false, number % broken_count) * part.base;
		else
			result += FindVersion(part, true, number % whole_count) * part.base;
	}

	return result;
}

int Skins::BodyOf(int index, int body)
{
	auto look = const_cast<Look_t *>(FindLook(index));
	if (!look || !look->original || look->file < 0)
		return body;
	if (look->wanted == body)
		return look->shown;

	const auto customs = gCustoms.find(Tidy(STRING(U::Ent::Get(index)->v.model)));
	if (customs == gCustoms.end() || look->file >= static_cast<int>(customs->second.size()))
		return body;

	look->wanted = body;
	return look->shown = Translate(*look->original, customs->second[look->file].model, body, look->group);
}

// Putting them on

static bool CanPlayAll(const Model_t &original, const Model_t &custom)
{
	return std::all_of(original.sequences.begin(), original.sequences.end(), [&](const Sequence_t &sequence)
	{
		return std::any_of(custom.sequences.begin(), custom.sequences.end(), [&](const Sequence_t &other) { return other.name == sequence.name; });
	});
}

// Every version of every file has the same chance.
static bool Choose(const edict_t *ent, Look_t &look, std::vector<Custom_t> &customs)
{
	// An enemy chooses its movements by what they are for, all others by their name.
	const auto is_fit = [&](int i) { return Read(customs[i]) && (IsEnemy(ent) || CanPlayAll(*look.original, customs[i].model)); };

	if (look.file >= 0 && look.file < static_cast<int>(customs.size()) && is_fit(look.file))
		return true;

	std::vector<std::pair<int, int>> all;
	for (int i = 0; i < static_cast<int>(customs.size()); i++)
	{
		for (int k = 0, count = is_fit(i) ? min(CountGroups(*look.original, customs[i].model), 256) : 0; k < count; k++)
			all.emplace_back(i, k);
	}

	if (all.empty())
		return false;

	std::tie(look.file, look.group) = all[G::Engine.pfnRandomLong(0, static_cast<int>(all.size()) - 1)];
	return true;
}

// The same movement has another number in the other model.
static void TranslateSequence(edict_t *ent, const Model_t &from, const Model_t &to)
{
	const int old = ent->v.sequence;
	if (old < 0 || old >= static_cast<int>(from.sequences.size()))
		return;

	const auto &wanted = from.sequences[old];
	if (old < static_cast<int>(to.sequences.size()) && to.sequences[old].name == wanted.name)
		return;

	const auto find = [&](auto is_it)
	{
		const auto it = std::find_if(to.sequences.begin(), to.sequences.end(), is_it);
		return it == to.sequences.end() ? -1 : static_cast<int>(it - to.sequences.begin());
	};

	int sequence = find([&](const Sequence_t &other) { return other.name == wanted.name; });
	if (sequence < 0 && wanted.activity)
		sequence = find([&](const Sequence_t &other) { return other.activity == wanted.activity; });
	if (sequence < 0 && ent->v.deadflag != DEAD_NO)
		sequence = find([&](const Sequence_t &other) { return other.activity == 36; }); // ACT_DIESIMPLE

	ent->v.sequence = max(sequence, 0);
}

// What can be worn instead of the model, or nothing if this one always keeps its own.
static std::vector<Custom_t> *CustomsFor(const edict_t *ent)
{
	if (!ent || ent->free || !ent->v.model || (*P::gGlobals)->maxClients != 1)
		return nullptr;

	// These only know the model for the enemies they make, and nobody sees them.
	const auto classname = Tidy(STRING(ent->v.classname));
	if (classname == "monstermaker" || classname == "cof_monster_random_spawn")
		return nullptr;

	const auto customs = gCustoms.find(Tidy(STRING(ent->v.model)));
	return customs == gCustoms.end() ? nullptr : &customs->second;
}

static void ReadOriginal(edict_t *ent, Look_t &look, int original)
{
	if (look.original)
		return;

	auto &known = gOriginals[Tidy(STRING(ent->v.model))];
	if (!known)
	{
		const int worn = ent->v.modelindex;
		ent->v.modelindex = original;
		if (const auto header = static_cast<const studiohdr_t *>(G::Server.pfnGetModelPtr(ent)))
			known = std::make_shared<Model_t>(Describe(header));
		ent->v.modelindex = worn;
	}
	look.original = known;
}

static void Dress(edict_t *ent)
{
	const auto customs = CustomsFor(ent);
	const int original = customs ? U::Ent::LateLoading::FindModel(STRING(ent->v.model)) : 0;
	if (!original)
		return;

	auto &look = LookOf(ent);

	// A saved one has the movements of what it wore back then.
	const Model_t *from = look.worn && look.file >= 0 && look.file < static_cast<int>(customs->size()) && Read((*customs)[look.file]) ? &(*customs)[look.file].model : nullptr;

	ReadOriginal(ent, look, original);
	if (!look.original)
		return;

	if (from)
		ent->v.body = Normalize(*look.original, *from, ent->v.body & 255);
	else
		from = look.original.get();

	int index = 0;
	if (WantsCustom(look) && Choose(ent, look, *customs))
		index = LoadModel((*customs)[look.file].file);

	look.worn = index != 0;
	look.wanted = -1;
	ent->v.modelindex = index ? index : original;

	TranslateSequence(ent, *from, index ? (*customs)[look.file].model : *look.original);
	Save(ent, look);

	// Figures are not in a saved game. One that chose already follows the enemy.
	if (!std::exchange(look.is_saved, false))
		return;

	for (int i = 2; i < static_cast<int>(gLooks.size()); i++)
	{
		const auto figure = U::Ent::Get(i);
		if (figure && !figure->free && gLooks[i].serial == figure->serialnumber && figure->v.model != ent->v.model && BelongTogether(ent, figure) && CopyLook(figure, gLooks[i], ent, look))
			Dress(figure);
	}
}

static void __cdecl hkSetModel(edict_t *ent, const char *name)
{
	orgSetModel(ent, name);

	if (!ent || ent->free)
		return;

	// The game has just put the original one on, maybe of something else than before.
	const size_t index = U::Ent::IndexOf(ent);
	if (index < gLooks.size() && gLooks[index].serial == ent->serialnumber)
	{
		gLooks[index].worn = false;
		gLooks[index].original = nullptr;
	}

	// A saved game can also hold one that wore a custom model when the option was on.
	if (static_cast<int>(gEnemies->value) != MODE_ORIGINAL || (HasMark(ent) && ent->v.iuser4 & MarkWorn))
		Dress(ent);
}

static void DressAll()
{
	for (int i = 2; i < U::Ent::Count(); i++)
		Dress(U::Ent::Get(i));
}

//
// When the option changes in the middle of a game, all enemies need their models at once. So
// the files are read in the background first, and the game gets one of them at a time.
//
namespace
{
	struct Waiting_t
	{
		int index, serial;
		float distance;
	};
}

static std::vector<Waiting_t> gWaiting; // The nearest ones first

// Says if the file is in the memory of Windows, from where the game gets it quickly.
static bool IsFetched(const std::string &file)
{
	static std::unordered_map<std::string, std::shared_ptr<std::atomic<bool>>> s_files;

	const auto [it, is_new] = s_files.try_emplace(file);
	if (is_new)
	{
		it->second = std::make_shared<std::atomic<bool>>(false);
		std::thread([path = DiskPath(file), is_done = it->second]
		{
			if (std::ifstream in(path, std::ios::binary); in)
			{
				std::vector<char> part(1 << 20);
				while (in.read(part.data(), part.size()))
					;
			}
			*is_done = true;
		}).detach();
	}
	return *it->second;
}

// The file that has to be loaded before this one can get dressed.
static std::string MissingFile(edict_t *ent)
{
	const auto customs = CustomsFor(ent);
	const int original = customs ? U::Ent::LateLoading::FindModel(STRING(ent->v.model)) : 0;
	if (!original)
		return {};

	auto &look = LookOf(ent);
	ReadOriginal(ent, look, original);
	if (!look.original || !WantsCustom(look) || !Choose(ent, look, *customs))
		return {};

	const auto &file = (*customs)[look.file].file;
	return U::Ent::LateLoading::FindModel(PathTo(file).c_str()) ? std::string() : file;
}

static void DressWaiting()
{
	constexpr DWORD Pause = 60; // Some frames, so that the game stays smooth

	static DWORD s_last;
	bool may_load = GetTickCount() - s_last >= Pause;

	std::erase_if(gWaiting, [&](const Waiting_t &waiting)
	{
		const auto ent = U::Ent::Get(waiting.index);
		if (!ent || ent->free || ent->serialnumber != waiting.serial)
			return true;

		if (const auto file = MissingFile(ent); !file.empty())
		{
			if (!IsFetched(file) || !may_load)
				return false;

			may_load = false;
			s_last = GetTickCount();
		}

		Dress(ent);
		return true;
	});
}

void Skins::Update()
{
	const int mode = static_cast<int>(gEnemies->value);
	if (mode == gLastMode)
	{
		if (!gWaiting.empty())
			DressWaiting();
		return;
	}

	gLastMode = mode;
	gWaiting.clear();

	const auto player = U::Ent::Get(1);
	for (int i = 2; i < U::Ent::Count(); i++)
	{
		if (const auto ent = U::Ent::Get(i); CustomsFor(ent))
			gWaiting.push_back({ i, ent->serialnumber, player ? (ent->v.origin - player->v.origin).Length() : 0.0f });
	}
	std::sort(gWaiting.begin(), gWaiting.end(), [](const Waiting_t &a, const Waiting_t &b) { return a.distance < b.distance; });
}

void Skins::Frame()
{
	UpdateMusic();
}

void Skins::Reset()
{
	ResetEffects();
	gLooks.clear();
	gWaiting.clear();
	gOriginals.clear();
	gIsSceneKnown = false;
}

static void Skins_f()
{
	if (G::Engine.Cmd_Argc() > 1 && !_stricmp(G::Engine.Cmd_Argv(1), "reload"))
	{
		// What is worn now belongs to the old list.
		gIsUndressing = true;
		DressAll();
		gIsUndressing = false;

		FindFiles();
		for (auto &look : gLooks)
			look.file = -1;
		if (gEnemies->value > 0.0f)
			DressAll();
	}

	G::Engine.Con_Printf("Custom files: %d models, %d music tracks, %d weapon sounds, %d files in all.\n", gModels, gTracks, gWeaponSounds, static_cast<int>(gFiles.size()));

	PrintSounds();

	for (int i = 2; i < U::Ent::Count(); i++)
	{
		const auto ent = U::Ent::Get(i);
		if (!ent || ent->free || !ent->v.model)
			continue;

		const auto customs = gCustoms.find(Tidy(STRING(ent->v.model)));
		if (customs == gCustoms.end())
			continue;

		const auto look = FindLook(i);
		G::Engine.Con_Printf("%d %s: %s, body %d, sequence %d, %s", i, STRING(ent->v.classname), STRING(ent->v.model), ent->v.body, ent->v.sequence, look ? "custom " : "original\n");
		if (look)
			G::Engine.Con_Printf("%s, version %d\n", customs->second[look->file].file.c_str(), BodyOf(i, ent->v.body));
	}
}

void Skins::Register()
{
	Acoustics::Register();
	gEnemies = Settings::Register("smn_monster_skins", "0");
	gMusic = Settings::Register("smn_custom_music", "0");
	gWeapons = Settings::Register("smn_custom_weapon_sounds", "0");

	G::Engine.pfnAddCommand("smn_custom_files", Skins_f);
	FindFiles();
}

bool Skins::Install()
{
	const Fixes::Module engine(M::GetEngine());
	gLastMode = static_cast<int>(gEnemies->value);

	return engine.Hook(0xA2796, hkSetModel, &orgSetModel) && InstallSounds();
}

void Skins::Remove()
{
	RemoveSounds();
}
