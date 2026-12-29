#include "skins_internal.hpp"
#include "echo.hpp"
#include "own_sounds.hpp"

#include <algorithm>
#include <atomic>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <thread>
#include <unordered_map>
#include <vector>

#include "common/settings.hpp"
#include "entities/own_entities.hpp"

#include "utils/ent_utils.hpp"
#include "utils/file_utils.hpp"

using namespace Skins;

cvar_t *Skins::gEnemies, *Skins::gMusic, *Skins::gWeapons;

static void FindCustoms();

static void FindFiles()
{
	FindPacks();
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
		float low; // Its lowest point, from the origin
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
		model.sequences.push_back({ Tidy(sequence.label), sequence.activity, sequence.bbmin.z });
	}

	return model;
}

// The custom models for the original ones, from variants.txt and by their name

namespace
{
	struct Custom_t
	{
		std::string file; // From the folder of the game
		std::vector<std::string> twins; // The same figure in models of others
		Model_t model;
		bool is_read = false, is_good = false;
		std::shared_ptr<const OwnEntities::Own_t> skin;
		std::map<int, std::string> stories; // By the number of the look, 0 for all of them
	};
}

// For each pack, by the name of the original model
using Customs_t = std::unordered_map<std::string, std::vector<Custom_t>>;
static std::vector<Customs_t> gCustoms;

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

	const View file(U::File::InMod(custom.file));
	const auto data = file.data;

	const auto header = reinterpret_cast<const studiohdr_t *>(data);
	const auto fits = [&](int offset, int count, size_t size) { return offset >= 0 && count >= 0 && offset + count * size <= file.size; };

	const auto refuse = [&](const char *why)
	{
		G::Engine.Con_Printf("Mad Simon XI: %s %s.\n", custom.file.c_str(), why);
		return false;
	};

	if (file.size < sizeof(studiohdr_t) || memcmp(data, "IDST", 4) || header->version != 10)
		return refuse("is no model of this game");
	if (header->numbones > MAXSTUDIOBONES)
		return refuse("has more bones than the game can hold");
	if ( !header->numbodyparts || !header->numseq
		|| !fits(header->bodypartindex, header->numbodyparts, sizeof(mstudiobodyparts_t)) || !fits(header->seqindex, header->numseq, sizeof(mstudioseqdesc_t)))
		return refuse("is damaged");

	for (int i = 0; i < header->numbodyparts; i++)
	{
		const auto &part = reinterpret_cast<const mstudiobodyparts_t *>(data + header->bodypartindex)[i];
		if (part.nummodels < 1 || !fits(part.modelindex, part.nummodels, sizeof(mstudiomodel_t)))
			return refuse("is damaged");

		// Too many of them end up behind the memory that the game has for them.
		const auto versions = reinterpret_cast<const mstudiomodel_t *>(data + part.modelindex);
		if (std::any_of(versions, versions + part.nummodels, [](const mstudiomodel_t &model) { return model.numverts > MAXSTUDIOVERTS || model.numnorms > MAXSTUDIOVERTS; }))
			return refuse("has more than 2048 points in one part, which would crash the game");
	}

	custom.model = Describe(header);
	return custom.is_good = true;
}

//
// "slower 2: text" is about the second look inside of slower.mdl, "slower: text" about all
// of them. Only the menu shows it.
//
static std::map<std::string, std::string> ReadStories(const Pack_t &pack)
{
	std::map<std::string, std::string> stories;
	std::ifstream file(U::File::InMod(pack.root + "descriptions.txt"));
	for (std::string line; std::getline(file, line);)
	{
		const auto colon = line.find(':');
		if (line.empty() || line[0] == '#' || colon == std::string::npos)
			continue;

		std::string name, number;
		std::istringstream(Tidy(line.substr(0, colon).c_str())) >> name >> number;
		const auto start = line.find_first_not_of(" \t", colon + 1), end = line.find_last_not_of(" \t\r");
		if (!name.empty() && start != std::string::npos)
			stories[number.empty() ? name : name + " " + number] = line.substr(start, end - start + 1);
	}
	return stories;
}

static void ReadVariants(const Pack_t &pack, Customs_t &customs)
{
	const auto stories = ReadStories(pack);
	const auto has = [&](const std::string &file) { return pack.files.count(file) != 0; };
	// A skin without a model of its own changes the pictures of the original one.
	const auto add = [&](std::vector<Custom_t> &mine, const std::string &file, const std::string &original)
	{
		const auto spec = file.substr(0, file.size() - 4) + ".skin";
		const auto model = has(file) ? pack.root + file : original;
		const auto skin = has(spec) ? OwnEntities::ReadSkin(pack.root + spec, model) : nullptr;
		if (!skin && !has(file))
			return false;
		mine.push_back({ skin ? skin->model : model });
		mine.back().skin = skin;

		const auto name = file.substr(7, file.size() - 11); // Without "models/" and ".mdl"
		if (const auto all = stories.find(name); all != stories.end())
			mine.back().stories[0] = all->second;
		for (int i = 1; i <= 16; i++)
			if (const auto one = stories.find(name + " " + std::to_string(i)); one != stories.end())
				mine.back().stories[i] = one->second;
		return true;
	};

	std::ifstream list(U::File::InMod(pack.root + "variants.txt"));
	for (std::string line; std::getline(list, line);)
	{
		line = Tidy(line.substr(0, line.find('#')).c_str());

		const auto colon = line.find(':');
		if (colon == std::string::npos)
			continue;

		std::string original, name;
		std::istringstream(line.substr(0, colon)) >> original;

		auto &mine = customs["models/" + original + ".mdl"]; // Also if nothing follows, then it stays the original one
		for (std::istringstream names(line.substr(colon + 1)); mine.size() < 16 && names >> name;)
		{
			// "cutscene/both=slower,slowerhammer"
			std::istringstream parts(name);
			std::getline(parts, name, '=');
			if (!add(mine, "models/" + name + ".mdl", "models/" + original + ".mdl"))
				continue;

			for (std::string twin; std::getline(parts, twin, ',');)
				mine.back().twins.push_back(pack.root + "models/" + twin + ".mdl");
		}
	}

	for (const auto &item : pack.files)
	{
		if (!item.starts_with("models/") || (!item.ends_with(".mdl") && !item.ends_with(".skin")))
			continue;
		const auto file = item.ends_with(".skin") ? item.substr(0, item.size() - 5) + ".mdl" : item;
		if (customs.count(file))
			continue;

		// "slower~2.mdl" and so on are more of the same, without a line in the list.
		auto &mine = customs[file];
		add(mine, file, file);
		for (int i = 2; i <= 16; i++)
			add(mine, file.substr(0, file.size() - 4) + "~" + std::to_string(i) + ".mdl", file);
	}
}

static void FindCustoms()
{
	gCustoms.assign(Packs().size(), {});
	for (size_t i = 0; i < gCustoms.size(); i++)
		ReadVariants(Packs()[i], gCustoms[i]);
}

// The enemies

namespace
{
	struct Choice_t
	{
		int pack = NO_PACK;
		int file = -1;		// Which one of the pack, -1 if not chosen yet
		int group = 0;		// Which of its versions
	};

	struct Look_t
	{
		int serial = -1;
		bool custom = false;
		bool worn = false;	// It has the custom model right now
		bool is_saved = false; // It comes from a saved game
		Choice_t choice, wears; // Not the same while a new one waits for its files
		std::shared_ptr<const Model_t> original;
		int wanted = -1, shown = 0; // The last answer of BodyOf, it is asked for in every frame
	};
}

static std::vector<Look_t> gLooks;
static std::unordered_map<std::string, std::shared_ptr<const Model_t>> gOriginals;
static int gLastMode, gLastPack;
static bool gIsUndressing;
static bool gIsSceneKnown; // Drawn for the map that runs

static void(__cdecl *orgSetModel)(edict_t *, const char *);

//
// What was chosen goes into the saved game, in a number that the game saves for
// everything and that enemies do not use. The name of the model stays the original
// one, so a saved game works without us and without the custom files.
//
constexpr int Mark = 0x5B000000, MarkCustom = 1, MarkWorn = 2, MarkChosen = 4; // Then 4 bits of file at 4, 8 of version at 8, 8 for the pack at 16

static bool HasMark(const edict_t *ent) { return (ent->v.iuser4 & 0xFF000000) == Mark; }

// The number of a pack changes with every new one, so a saved game knows it by its name.
// 0 is from before there were packs.
static int SignOf(int pack)
{
	const auto folder = Tidy(Packs()[pack].folder.c_str());
	return static_cast<int>(Hash(folder) % 255) + 1;
}

static int PackOfSign(int sign)
{
	int first = NO_PACK;
	for (int i = 0; i < static_cast<int>(Packs().size()); i++)
	{
		if (SignOf(i) == sign)
			return i;
		if (!sign && (Packs()[i].folder == "arielkruger" || (first == NO_PACK && Packs()[i].folder == "custom")))
			first = i;
	}
	return first;
}

static void Save(edict_t *ent, const Look_t &look)
{
	const auto &choice = look.choice;
	if (HasMark(ent))
		ent->v.iuser4 = Mark | (look.custom ? MarkCustom : 0) | (look.worn ? MarkWorn : 0)
			| (choice.file < 0 || choice.pack < 0 ? 0 : MarkChosen | (choice.file & 15) << 4 | (choice.group & 255) << 8 | SignOf(choice.pack) << 16);
}

// All custom models of a pack for this original one, or nothing
static std::vector<Custom_t> *CustomsOf(int pack, const char *model)
{
	if (pack < 0 || pack >= static_cast<int>(gCustoms.size()))
		return nullptr;
	const auto it = gCustoms[pack].find(Tidy(model));
	return it == gCustoms[pack].end() ? nullptr : &it->second;
}

// The model of an entity of the player. It is worn like one of a pack, but always.
constexpr int OWN_MODEL = -3;

static bool HasOwn(const edict_t *ent) { return !OwnEntities::ModelOf(ent).empty(); }

static Custom_t *OwnCustom(const edict_t *ent)
{
	static std::unordered_map<std::string, Custom_t> s_customs;
	const auto file = OwnEntities::ModelOf(ent);
	if (file.empty())
		return nullptr;
	const auto [it, is_new] = s_customs.try_emplace(file);
	if (is_new)
		it->second.file = file;
	return &it->second;
}

static Custom_t *CustomOf(const edict_t *ent, const Choice_t &choice)
{
	if (choice.pack == OWN_MODEL)
		return OwnCustom(ent);

	const auto customs = CustomsOf(choice.pack, STRING(ent->v.model));
	return customs && choice.file >= 0 && choice.file < static_cast<int>(customs->size()) ? &(*customs)[choice.file] : nullptr;
}

static bool IsActive(int pack)
{
	const int chosen = ChosenPack(KIND_MONSTERS);
	return pack >= 0 && (pack == chosen || chosen == ALL_PACKS);
}

static bool IsEnemy(const edict_t *ent)
{
	return !strncmp(STRING(ent->v.classname), "monster_", 8);
}

// All figures of a cutscene have to be of one kind. It is drawn anew when a map or a saved
// game starts, but not for who only walks back into a map.
// Its lowest bit is that, the rest is for the choice of a pack.
static int SceneLot()
{
	static std::unordered_map<std::string, int> s_scenes;

	const auto globals = *P::gGlobals;
	const auto [it, is_new] = s_scenes.try_emplace(STRING(globals->mapname));

	if (is_new || (!gIsSceneKnown && !*STRING(globals->startspot)))
		it->second = G::Engine.pfnRandomLong(0, 0xFFFF);

	gIsSceneKnown = true;
	return it->second;
}

static bool CopyLook(const edict_t *ent, Look_t &look, const edict_t *from, const Look_t &other)
{
	if (ent->v.model == from->v.model)
	{
		look.custom = other.custom;
		look.choice = other.choice;
		return true;
	}

	const int pack = other.choice.pack != NO_PACK ? other.choice.pack : ChosenPack(KIND_MONSTERS);
	const auto mine = CustomsOf(pack, STRING(ent->v.model)), others = CustomsOf(pack, STRING(from->v.model));
	if (!mine || !others)
		return false;

	const auto is_twin = [](const Custom_t &a, const Custom_t &b) { return std::count(a.twins.begin(), a.twins.end(), b.file) || std::count(b.twins.begin(), b.twins.end(), a.file); };

	bool is_related = false;
	for (int i = 0; i < static_cast<int>(mine->size()); i++)
	{
		for (int k = 0; k < static_cast<int>(others->size()); k++)
		{
			if (!is_twin((*mine)[i], (*others)[k]))
				continue;

			is_related = true;
			if (k == other.choice.file) // The last one in the list, if there are more
				look.choice = { pack, i, other.choice.group };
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
		if (!other || other->free || other == ent || gLooks[i].serial != other->serialnumber || is_enemy == IsEnemy(other) || HasOwn(other))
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
			look.choice = { PackOfSign(mark >> 16 & 255), mark >> 4 & 15, mark >> 8 & 255 };
		if (HasOwn(ent))
			look.choice = { OWN_MODEL, 0, 0 };
		look.wears = look.choice;
		return look;
	}

	const bool has_own = HasOwn(ent);
	if (has_own)
		look.choice = { OWN_MODEL, 0, 0 };

	if (!IsEnemy(ent))
	{
		if (has_own)
			return look;
		look.custom = SceneLot() & 1;
		CopyOther(ent, look);
		return look;
	}

	look.custom = G::Engine.pfnRandomLong(0, 1) != 0;

	if (!has_own)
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
	return !gIsUndressing && (look.choice.pack == OWN_MODEL || mode == MODE_CUSTOM || (mode == MODE_MIXED && look.custom));
}

static const Look_t *FindLook(int index)
{
	if (index <= 0 || index >= static_cast<int>(gLooks.size()) || !gLooks[index].worn)
		return nullptr;

	const auto ent = U::Ent::Get(index);
	return ent && ent->serialnumber == gLooks[index].serial ? &gLooks[index] : nullptr;
}

bool Skins::IsCustom(int index) { return FindLook(index) != nullptr; }

const OwnEntities::Own_t *Skins::WornSkin(int index)
{
	const auto look = FindLook(index);
	if (!look || look->wears.pack < 0)
		return nullptr;
	const auto custom = CustomOf(U::Ent::Get(index), look->wears);
	return custom ? custom->skin.get() : nullptr;
}

int Skins::VoiceOf(int index)
{
	const auto look = FindLook(index);
	return look ? (look->wears.file * 7 + look->wears.group + index) % 2 : 0;
}

int Skins::PackOf(int index)
{
	const auto look = FindLook(index);
	return look ? look->wears.pack : NO_PACK;
}

// Null if there is no place for it.
static int LoadModel(const std::string &file)
{
	const auto name = ShortPath(file);
	if (name.empty())
		return 0;
	const char *path = U::Ent::KeepName(name.c_str());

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

std::vector<Preview_t> Skins::Previews(const std::string &file, int body)
{
	std::vector<Preview_t> result;
	if (!gEnemies || gEnemies->value <= 0)
		return result;

	Custom_t original{ file };
	for (int pack = 0; pack < static_cast<int>(gCustoms.size()); pack++)
	{
		const auto models = IsActive(pack) ? CustomsOf(pack, file.c_str()) : nullptr;
		if (!models)
			continue;
		for (auto &custom : *models)
		{
			if (!Read(custom))
				continue;
			const bool known = Read(original);
			const int groups = known ? min(CountGroups(original.model, custom.model), 256) : 1;
			for (int group = 0; group < groups; group++)
			{
				const int version = known ? Translate(original.model, custom.model, body, group) : 0;
				auto story = custom.stories.find(group + 1);
				if (story == custom.stories.end())
					story = custom.stories.find(0);
				result.push_back({ custom.file, PackName(pack), version, custom.skin, story == custom.stories.end() ? "" : story->second });
			}
		}
	}
	return result;
}

int Skins::BodyOf(int index, int body)
{
	auto look = const_cast<Look_t *>(FindLook(index));
	if (!look || !look->original || look->wears.pack == OWN_MODEL)
		return body;
	if (look->wanted == body)
		return look->shown;

	const auto custom = CustomOf(U::Ent::Get(index), look->wears);
	if (!custom)
		return body;

	look->wanted = body;
	return look->shown = Translate(*look->original, custom->model, body, look->wears.group);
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
static bool Choose(const edict_t *ent, Look_t &look)
{
	if (look.choice.pack == OWN_MODEL)
	{
		const auto own = OwnCustom(ent);
		return own && Read(*own);
	}

	// An enemy chooses its movements by what they are for, all others by their name.
	const bool is_enemy = IsEnemy(ent);
	const auto is_fit = [&](Custom_t *custom) { return custom && Read(*custom) && (is_enemy || CanPlayAll(*look.original, custom->model)); };

	if (IsActive(look.choice.pack) && is_fit(CustomOf(ent, look.choice)))
		return true;

	std::vector<Choice_t> all;
	std::vector<int> packs; // That have something for this one
	for (int pack = 0; pack < static_cast<int>(gCustoms.size()); pack++)
	{
		const auto customs = IsActive(pack) ? CustomsOf(pack, STRING(ent->v.model)) : nullptr;
		if (!customs)
			continue;

		for (int i = 0; i < static_cast<int>(customs->size()); i++)
		{
			auto &custom = (*customs)[i];
			for (int k = 0, count = is_fit(&custom) ? min(CountGroups(*look.original, custom.model), 256) : 0; k < count; k++)
				all.push_back({ pack, i, k });
		}
		if (!all.empty() && all.back().pack == pack)
			packs.push_back(pack);
	}

	if (all.empty())
		return false;

	// The figures of a cutscene come from the same one.
	if (!is_enemy && packs.size() > 1)
	{
		const int pack = packs[(SceneLot() >> 1) % packs.size()];
		std::erase_if(all, [=](const Choice_t &choice) { return choice.pack != pack; });
	}

	look.choice = all[G::Engine.pfnRandomLong(0, static_cast<int>(all.size()) - 1)];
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

// Whether something can be worn instead of the model. Some always keep their own.
static bool HasCustom(const edict_t *ent)
{
	if (!ent || ent->free || !ent->v.model || (*P::gGlobals)->maxClients != 1)
		return false;

	// These only know the model for the enemies they make, and nobody sees them.
	const auto classname = Tidy(STRING(ent->v.classname));
	if (classname == "monstermaker" || classname == "cof_monster_random_spawn")
		return false;
	if (HasOwn(ent))
		return true;

	const auto model = Tidy(STRING(ent->v.model));
	return std::any_of(gCustoms.begin(), gCustoms.end(), [&](const Customs_t &customs) { return customs.count(model) != 0; });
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
	const int original = HasCustom(ent) ? U::Ent::LateLoading::FindModel(STRING(ent->v.model)) : 0;
	if (!original)
		return;

	auto &look = LookOf(ent);

	// A saved one has the movements of what it wore back then.
	const auto worn = look.worn ? CustomOf(ent, look.wears) : nullptr;
	const Model_t *from = worn && Read(*worn) ? &worn->model : nullptr;

	ReadOriginal(ent, look, original);
	if (!look.original)
		return;

	if (from && look.wears.pack == OWN_MODEL)
		; // Its numbers are its own.
	else if (from)
		ent->v.body = Normalize(*look.original, *from, ent->v.body & 255);
	else
		from = look.original.get();

	int index = 0;
	const auto custom = WantsCustom(look) && Choose(ent, look) ? CustomOf(ent, look.choice) : nullptr;
	if (custom)
		index = LoadModel(custom->file);

	look.worn = index != 0;
	look.wears = look.choice;
	look.wanted = -1;
	ent->v.modelindex = index ? index : original;

	const auto animation = index && look.wears.pack == OWN_MODEL ? Tidy(OwnEntities::AnimationOf(ent).c_str()) : std::string();
	const auto &own = index ? custom->model.sequences : look.original->sequences;
	const auto wanted = std::find_if(own.begin(), own.end(), [&](const Sequence_t &sequence) { return sequence.name == animation; });
	if (!animation.empty() && wanted != own.end())
		ent->v.sequence = static_cast<int>(wanted - own.begin());
	else
		TranslateSequence(ent, *from, index ? custom->model : *look.original);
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
	if (static_cast<int>(gEnemies->value) != MODE_ORIGINAL || (HasMark(ent) && ent->v.iuser4 & MarkWorn) || HasOwn(ent))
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
		std::thread([path = U::File::InMod(file), is_done = it->second]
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
	const int original = HasCustom(ent) ? U::Ent::LateLoading::FindModel(STRING(ent->v.model)) : 0;
	if (!original)
		return {};

	auto &look = LookOf(ent);
	ReadOriginal(ent, look, original);
	if (!look.original || !WantsCustom(look) || !Choose(ent, look))
		return {};

	const auto &file = CustomOf(ent, look.choice)->file;
	return U::Ent::LateLoading::FindModel(ShortPath(file).c_str()) ? std::string() : file;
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
	const int pack = PackVersion(KIND_MONSTERS);
	if (mode == gLastMode && pack == gLastPack)
	{
		if (!gWaiting.empty())
			DressWaiting();
		return;
	}

	gLastMode = mode;
	gLastPack = pack;
	gWaiting.clear();

	const auto player = U::Ent::Get(1);
	for (int i = 2; i < U::Ent::Count(); i++)
	{
		if (const auto ent = U::Ent::Get(i); HasCustom(ent))
			gWaiting.push_back({ i, ent->serialnumber, player ? (ent->v.origin - player->v.origin).Length() : 0.0f });
	}
	std::sort(gWaiting.begin(), gWaiting.end(), [](const Waiting_t &a, const Waiting_t &b) { return a.distance < b.distance; });
}

void Skins::Frame()
{
	UpdateMusic();
	OwnSounds::Frame();
}

void Skins::Reset()
{
	ResetEffects();
	gLooks.clear();
	gWaiting.clear();
	gOriginals.clear();
	gIsSceneKnown = false;
}

static void Reload()
{
	// What is worn now belongs to the old list.
	gIsUndressing = true;
	DressAll();
	gIsUndressing = false;

	FindFiles();
	gLooks.clear();
	for (int i = 2; i < U::Ent::Count(); i++)
		if (const auto ent = U::Ent::Get(i); gEnemies->value > 0.0f || HasOwn(ent))
			Dress(ent);
	gLastPack = PackVersion(KIND_MONSTERS);
}

static void PrintPacks()
{
	const auto print = [](const char *name, Kind_t kind, float value)
	{
		G::Engine.Con_Printf("%s: %s%s\n", name, value > 0.0f ? PackName(ChosenPack(kind)).c_str() : "original", kind == KIND_MONSTERS && IsMixed() ? ", mixed with the original" : "");
	};
	print("Monsters", KIND_MONSTERS, gEnemies->value);
	print("Music", KIND_MUSIC, gMusic->value);
	print("Weapon sounds", KIND_WEAPONS, gWeapons->value);

	int number = 0;
	for (const auto &pack : Packs())
		G::Engine.Con_Printf("%d. %s%s%s: %d for monsters, %d songs, %d weapon sounds (%s)\n", ++number, pack.name.c_str(), pack.author.empty() ? "" : " by ", pack.author.c_str(),
			pack.count[KIND_MONSTERS], pack.count[KIND_MUSIC], pack.count[KIND_WEAPONS], pack.root.c_str());
	if (Packs().empty())
		G::Engine.Con_Printf("There are no packs in madsimon/skins.\n");
}

// Everything about the enemies of this map
static void PrintLooks()
{
	PrintSounds();

	for (int i = 2; i < U::Ent::Count(); i++)
	{
		const auto ent = U::Ent::Get(i);
		if (!HasCustom(ent))
			continue;

		const auto look = FindLook(i);
		const auto custom = look ? CustomOf(ent, look->wears) : nullptr;
		G::Engine.Con_Printf("%d %s: %s, body %d, sequence %d, %s", i, STRING(ent->v.classname), STRING(ent->v.model), ent->v.body, ent->v.sequence, custom ? "custom " : "original\n");
		if (custom)
			G::Engine.Con_Printf("%s, version %d\n", custom->file.c_str(), BodyOf(i, ent->v.body));
	}
}

static void Use(const std::string &name, const std::string &kind_name)
{
	static constexpr const char *c_kinds[] = { "monsters", "music", "weapons" };
	cvar_t *const cvars[] = { gEnemies, gMusic, gWeapons };

	const auto wanted = Tidy(name.c_str());
	const int number = atoi(wanted.c_str());
	const int pack = wanted == "all" ? ALL_PACKS : number > 0 && number <= static_cast<int>(Packs().size()) ? number - 1 : FindPack(wanted);

	bool was_used = false;
	for (int i = 0; i < KIND_COUNT; i++)
	{
		if (!kind_name.empty() && !std::string(c_kinds[i]).starts_with(kind_name))
			continue;

		if (wanted == "original" || wanted == "off")
			G::Engine.Cvar_SetValue(cvars[i]->name, 0.0f);
		else if (!ChoosePack(static_cast<Kind_t>(i), pack))
			continue;
		else if (cvars[i]->value <= 0.0f)
			G::Engine.Cvar_SetValue(cvars[i]->name, 1.0f);
		was_used = true;
	}

	if (was_used)
		PrintPacks();
	else
		G::Engine.Con_Printf("There is no pack '%s' with files for this.\n", name.c_str());
}

static void Skins_f()
{
	const int count = G::Engine.Cmd_Argc();
	const std::string what = count > 1 ? Tidy(G::Engine.Cmd_Argv(1)) : "";

	if (what == "use" && count > 2)
		return Use(G::Engine.Cmd_Argv(2), count > 3 ? Tidy(G::Engine.Cmd_Argv(3)) : "");
	if (what == "map")
		return PrintLooks();
	if (what == "reload")
		Reload();
	else if (!what.empty())
		G::Engine.Con_Printf("smn_skins [use <pack|all|original> [monsters|music|weapons]] [reload] [map]\n");

	PrintPacks();
	if (!_stricmp(G::Engine.Cmd_Argv(0), "smn_custom_files"))
		PrintLooks();
}

bool Skins::IsMixed() { return static_cast<int>(gEnemies->value) == MODE_MIXED; }
float Skins::FloorOf(const edict_t *ent)
{
	const auto custom = OwnCustom(ent);
	if (!custom || !Read(*custom) || ent->v.sequence < 0 || ent->v.sequence >= static_cast<int>(custom->model.sequences.size()))
		return 0.0f;
	return max(-custom->model.sequences[ent->v.sequence].low, 0.0f);
}

void Skins::Refresh(edict_t *ent)
{
	const size_t index = U::Ent::IndexOf(ent);
	if (!ent->v.model || (!HasOwn(ent) && (index >= gLooks.size() || gLooks[index].choice.pack != OWN_MODEL)))
		return;

	auto &look = LookOf(ent);
	if (HasOwn(ent))
		look.choice = { OWN_MODEL, 0, 0 };
	else
		look.choice = {};
	look.original = nullptr;
	Dress(ent);
}

void Skins::ReloadPacks() { Reload(); }

std::string Skins::WeaponFolder()
{
	const int pack = gWeapons && gWeapons->value > 0.0f ? ChosenPack(KIND_WEAPONS) : NO_PACK;
	return pack == NO_PACK ? std::string() : Packs()[pack].root;
}

void Skins::Register()
{
	Acoustics::Register();
	OwnSounds::Register();
	gEnemies = Settings::Register("smn_monster_skins", "0");
	gMusic = Settings::Register("smn_custom_music", "0");
	gWeapons = Settings::Register("smn_custom_weapon_sounds", "0");

	G::Engine.pfnAddCommand("smn_skins", Skins_f);
	G::Engine.pfnAddCommand("smn_custom_files", Skins_f); // The old name
	FindFiles();
}

bool Skins::Install()
{
	const Fixes::Module engine(M::GetEngine());
	gLastMode = static_cast<int>(gEnemies->value);
	gLastPack = PackVersion(KIND_MONSTERS);

	return engine.Hook(0xA2796, hkSetModel, &orgSetModel) && InstallSounds();
}

void Skins::Remove()
{
	RemoveSounds();
}
