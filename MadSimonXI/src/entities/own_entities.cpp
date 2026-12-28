#include "own_entities.hpp"
#include "entity_commands.hpp"
#include "entity_editor.hpp"

#include <algorithm>
#include <fstream>

#include "common/simon.h"
#include "npc/npc_internal.hpp"
#include "skins/own_sounds.hpp"
#include "skins/packs.hpp"
#include "skins/skins.hpp"

#include "utils/catalog.hpp"
#include "utils/ent_utils.hpp"
#include "utils/file_utils.hpp"
#include "utils/text_utils.hpp"

using namespace OwnEntities;

static std::vector<std::shared_ptr<const Own_t>> gAll;
static std::vector<std::string> gProblems;

static bool gIsRead;
static bool gHasPlaces; // The map is new, and its own entities are still missing

namespace
{
	struct Drop_t
	{
		std::string id;
		Vector origin;
		float yaw;
	};
}

static std::vector<Drop_t> gDrops;

const std::vector<std::shared_ptr<const Own_t>> &OwnEntities::All() { return gAll; }
const std::vector<std::string> &OwnEntities::Problems() { return gProblems; }

//
// What the entity is, goes along with it into the saved game: in three numbers that the game
// saves for everything and only uses for players. Speed, damage, and the name as a number
// that is too big to be there by chance. So nothing is lost without us or without the file.
//
constexpr int Sign = 1 << 23;

static float NumberOf(const std::string &id) { return static_cast<float>(Sign | (Skins::Hash(id) & (Sign - 1))); }

static bool IsOwn(const edict_t *ent)
{
	return ent && !ent->free && !(ent->v.flags & FL_CLIENT) && ent->v.vuser3.z >= Sign && ent->v.vuser3.z < Sign * 2.0f;
}

const Own_t *OwnEntities::Of(const edict_t *ent)
{
	if (!IsOwn(ent))
		return nullptr;
	if (!gIsRead) // A saved game can be the first thing that needs them.
		U::Catalog::All();
	for (const auto &own : gAll)
		if (NumberOf(own->id) == ent->v.vuser3.z)
			return own.get();
	return nullptr;
}

float OwnEntities::SpeedOf(const edict_t *ent) { return IsOwn(ent) ? std::clamp(ent->v.vuser3.x, 0.1f, 4.0f) : 1.0f; }
float OwnEntities::DamageOf(const edict_t *ent) { return IsOwn(ent) ? std::clamp(ent->v.vuser3.y, 0.0f, 100.0f) : 1.0f; }

std::string OwnEntities::ModelOf(const edict_t *ent)
{
	const auto own = Of(ent);
	return own ? own->model : std::string();
}

std::string OwnEntities::AnimationOf(const edict_t *ent)
{
	const auto own = Of(ent);
	return own && !Npc::IsEnemy(ent) ? own->animation : std::string();
}

std::string OwnEntities::SoundOf(int index, const std::string &name)
{
	const auto own = gAll.empty() || index < 2 || (*P::gGlobals)->maxClients != 1 ? nullptr : Of(U::Ent::Get(index));
	if (!own)
		return {};

	std::vector<const std::string *> fitting;
	for (const auto &[from, to] : own->sounds)
	{
		auto wanted = Skins::Tidy(from.c_str());
		if (wanted.starts_with("sound/"))
			wanted.erase(0, 6);
		if (wanted.ends_with("*") ? name.starts_with(wanted.substr(0, wanted.size() - 1)) : name == wanted || name == wanted + ".wav")
			fitting.push_back(&to);
	}
	return fitting.empty() ? std::string() : *fitting[G::Engine.pfnRandomLong(0, static_cast<int>(fitting.size()) - 1)];
}

// Creating

static void Mark(edict_t *ent, const Own_t &own) { ent->v.vuser3 = Vector(own.speed, own.damage, NumberOf(own.id)); }

void OwnEntities::Apply(edict_t *ent, const Own_t &own)
{
	Mark(ent, own);
	Skins::Refresh(ent);

	if (own.health > 0.0f)
		ent->v.health = ent->v.max_health = own.health;
	if (own.size > 0.0f)
		ent->v.scale = own.size;
	if (own.body >= 0)
		ent->v.body = own.body;
	if (own.skin >= 0)
		ent->v.skin = own.skin;

	if (own.opacity < 1.0f)
	{
		ent->v.rendermode = kRenderTransTexture;
		ent->v.renderamt = own.opacity * 255.0f;
	}
	if (own.glows)
	{
		ent->v.renderfx = kRenderFxGlowShell;
		ent->v.rendercolor = own.glow;
		if (own.opacity >= 1.0f)
			ent->v.renderamt = 1.0f; // How thick it is
	}
	if (own.side != Npc::SIDE_NORMAL && Npc::IsEnemy(ent))
		Npc::SetSide(ent, static_cast<Npc::Side_t>(own.side));
}

static void SetKey(edict_t *ent, const std::string &name, const std::string &value)
{
	if (value.empty()) // The game stops when it looks for a sound or model without a name.
		return;

	KeyValueData data {};
	data.szClassName = const_cast<char *>(U::Ent::Str(ent->v.classname));
	data.szKeyName = const_cast<char *>(name.c_str());
	data.szValue = const_cast<char *>(value.c_str());
	G::EntityInterface.pfnKeyValue(ent, &data);
}

edict_t *OwnEntities::Spawn(const Own_t &own, const Vector &pos, float yaw)
{
	const auto base = U::Catalog::Find(own.base.c_str());

	U::Catalog::Entry_t entry;
	if (base)
		entry = *base;
	else
	{
		entry.id = entry.classname = own.base;
		entry.kind = U::Catalog::KIND_MISC;
		entry.model = nullptr;
		entry.flags = 0;
	}
	if (entry.own || !U::Ent::Exists(entry.classname.c_str()))
		return nullptr;

	const bool stands = !own.model.empty() && entry.classname == "env_model";
	const auto ent = U::Catalog::SpawnWith(entry, pos, yaw, [&](edict_t *ent)
	{
		Mark(ent, own);
		if (stands)
			ent->v.spawnflags &= ~2; // The game would drop it with the size of the other model.
		for (const auto &[name, value] : own.keys)
			SetKey(ent, name, value);

		//
		// Things that have no model by themselves get one of the game. Skins shows ours in its
		// place. So a saved game does not need our file: the game stops when a model is missing.
		//
		const bool is_generic = entry.classname.starts_with("monster_generic");
		if (!own.model.empty() && !ent->v.model && (is_generic || !entry.classname.starts_with("monster_")))
			ent->v.model = MAKE_STRING(U::Ent::KeepName(is_generic ? "models/slower.mdl" : "models/player.mdl"));
	});

	if (!ent)
		return nullptr;
	Apply(ent, own);
	if (stands)
		G::Server.pfnSetOrigin(ent, pos + Vector(0.0f, 0.0f, Skins::FloorOf(ent) * (own.size > 0.0f ? own.size : 1.0f)));
	return ent;
}

void OwnEntities::OnDeath(const edict_t *ent)
{
	const auto own = Of(ent);
	if (!own)
		return;
	// Not in the middle of its last thought
	for (const auto &drop : own->drops)
		gDrops.push_back({ drop, ent->v.origin + Vector(0.0f, 0.0f, 24.0f), ent->v.angles.y });
}

void OwnEntities::OnMapStart(bool is_new)
{
	U::Catalog::All();
	gHasPlaces = is_new && !gAll.empty();
}

void OwnEntities::Reset()
{
	gHasPlaces = false;
	gDrops.clear();
}

void OwnEntities::Update()
{
	if ((!gHasPlaces && gDrops.empty()) || !CSimon::Instance().IsValid() || (*P::gGlobals)->maxClients != 1)
		return;

	for (const auto &drop : std::exchange(gDrops, {}))
		if (const auto entry = U::Catalog::Find(drop.id.c_str()))
			U::Catalog::Spawn(*entry, drop.origin, drop.yaw);

	if (!std::exchange(gHasPlaces, false))
		return;

	const auto map = U::Text::Lower(U::File::MapName());
	for (const auto &own : gAll)
		for (const auto &place : own->places)
			if (place.map == map && !Spawn(*own, place.origin, place.yaw))
				G::Engine.Con_Printf("Mad Simon XI: %s could not be put on this map.\n", own->id.c_str());
}

void OwnEntities::Reload()
{
	gIsRead = true;
	gProblems.clear();
	gAll = ReadFiles(gProblems);
	U::Catalog::RefreshOwn();

	// These need the list of everything else.
	for (const auto &own : gAll)
	{
		const auto base = U::Catalog::Find(own->base.c_str());
		if (base ? base->own != nullptr : !U::Ent::Exists(own->base.c_str()))
			gProblems.push_back("entities/" + own->id + ".txt: the game has no \"" + own->base + "\" to make it from. ent_dump lists what there is.");
		for (const auto &drop : own->drops)
			if (!U::Catalog::Find(drop.c_str()))
				gProblems.push_back("entities/" + own->id + ".txt: there is no \"" + drop + "\" that it could drop.");
	}
	for (const auto &problem : gProblems)
		G::Engine.Con_Printf("Mad Simon XI: %s\n", problem.c_str());

	if (P::cstate && *P::cstate == ca_active)
		for (int i = 2; i < U::Ent::Count(); i++)
			if (auto ent = U::Ent::Get(i); Of(ent))
			{
				Mark(ent, *Of(ent));
				Skins::Refresh(ent);
			}
}

// The commands

static std::string Number(float value)
{
	auto text = U::Text::Format("%.2f", value);
	text.erase(text.find_last_not_of('0') + 1);
	return text.back() == '.' ? text.substr(0, text.size() - 1) : text;
}

// A file to begin with: made from what Simon looks at, or from the class that is given.
static void New(std::string id, std::string base)
{
	const auto ent = *P::cstate == ca_active && base.empty() ? EntEdit::GetTarget() : nullptr;
	if (ent)
		base = U::Ent::Str(ent->v.classname);
	if (base.empty())
	{
		G::Engine.Con_Printf("Look at something, or say what it is made from: smn_entities new my_monster monster_slower\n");
		return;
	}

	id = U::Text::Lower(id);
	for (auto &c : id)
		if (!isalnum(static_cast<BYTE>(c)) && c != '_' && c != '-')
			c = '_';
	if (id.empty())
	{
		const auto start = "my_" + base.substr(base.find('_') + 1);
		id = start;
		for (int i = 2; GetFileAttributesA(PathOf(id).c_str()) != INVALID_FILE_ATTRIBUTES; i++)
			id = start + "_" + std::to_string(i);
	}
	if (GetFileAttributesA(PathOf(id).c_str()) != INVALID_FILE_ATTRIBUTES)
	{
		G::Engine.Con_Printf("madsimon/entities/%s.txt is there already.\n", id.c_str());
		return;
	}

	CreateDirectoryA(U::File::InMod("madsimon").c_str(), nullptr);
	CreateDirectoryA(U::File::InMod("madsimon/entities").c_str(), nullptr);
	{
		const auto old = ent ? Of(ent) : nullptr;
		std::ofstream file(PathOf(id));
		file << "// Everything but the base is optional. All keys are explained in docs/custom-entities.md\n"
			<< "name    \"" << (old ? old->name + " 2" : id) << "\"\nbase    " << (old ? old->base : base) << "\n\n";
		if (old && !old->model.empty())
			file << "model   " << old->model << "\n";
		else
			file << "// model   my_model.mdl      // Next to this file, or in the folder models\n";
		file << (ent && ent->v.health > 0.0f ? "health  " + Number(ent->v.health) : "// health  100") << "\n"
			<< (ent && SpeedOf(ent) != 1.0f ? "" : "// ") << "speed   " << (ent && SpeedOf(ent) != 1.0f ? Number(SpeedOf(ent)) : "1.5") << "               // How fast it walks and attacks\n"
			<< (ent && DamageOf(ent) != 1.0f ? "" : "// ") << "damage  " << (ent && DamageOf(ent) != 1.0f ? Number(DamageOf(ent)) : "2") << "                 // Times the usual\n"
			<< (ent && ent->v.scale > 0.0f && ent->v.scale != 1.0f ? "" : "// ") << "size    " << (ent && ent->v.scale > 0.0f && ent->v.scale != 1.0f ? Number(ent->v.scale) : "1.2") << "\n"
			<< "// opacity 0.5\n// glow    255 0 0\n// side    ally              // normal, passive or ally\n"
			<< "// drop    weapon_syringe\n// sound   \"slower/slower_pain1.wav\"  my_sound.mp3   // From madsimon/sounds\n";
		if (!file)
		{
			G::Engine.Con_Printf("madsimon/entities/%s.txt could not be written.\n", id.c_str());
			return;
		}
	}

	Reload();
	G::Engine.Con_Printf("Made madsimon/entities/%s.txt. Change it, then: smn_entities reload\n", id.c_str());
}

static const Own_t *FindOwn(const std::string &id)
{
	for (const auto &own : gAll)
		if (!_stricmp(own->id.c_str(), id.c_str()))
			return own.get();
	G::Engine.Con_Printf("There is no madsimon/entities/%s.txt.\n", id.c_str());
	return nullptr;
}

// Where Simon looks, from now on in every new game
static void Place(const std::string &id)
{
	const auto own = FindOwn(id);
	const auto me = U::Ent::Get(1);
	if (!own || !me || !CSimon::Instance().IsValid())
		return;

	const Vector spot = EntCmds::FindSpawnSpot();
	const float yaw = me->v.v_angle.y + 180.0f;
	const auto map = U::File::MapName();
	{
		std::ofstream file(PathOf(own->id), std::ios::app);
		file << "\nplace   " << map << " " << Number(spot.x) << " " << Number(spot.y) << " " << Number(spot.z) << " " << Number(yaw);
	}
	if (!Spawn(*own, spot, yaw))
		G::Engine.Con_Printf("It could not be created right now.\n");
	G::Engine.Con_Printf("%s is here whenever %s starts anew. Maps in a saved game stay as they are.\n", own->name.c_str(), map.c_str());
	Reload();
}

static void Unplace(const std::string &id)
{
	const auto own = FindOwn(id);
	if (!own)
		return;

	const auto path = PathOf(own->id), map = U::Text::Lower(U::File::MapName());
	std::vector<std::string> lines;
	int gone = 0;
	{
		std::ifstream file(path);
		for (std::string line; std::getline(file, line);)
		{
			const auto words = U::Text::Split(line);
			if (words.size() > 1 && words[0] == "place" && U::Text::Lower(words[1]) == map)
				gone++;
			else
				lines.push_back(line);
		}
	}
	if (gone)
	{
		std::ofstream file(path);
		for (const auto &line : lines)
			file << line << "\n";
	}
	G::Engine.Con_Printf("%d places on this map are gone. What stands here already stays.\n", gone);
	Reload();
}

static void Entities_f()
{
	const auto word = [](int i) { return std::string(G::Engine.Cmd_Argc() > i ? G::Engine.Cmd_Argv(i) : ""); };
	const auto what = word(1);

	if (what == "new")
		return New(word(2), word(3));
	if (what == "place" && !word(2).empty())
		return Place(word(2));
	if (what == "unplace" && !word(2).empty())
		return Unplace(word(2));
	if (what == "reload")
		Reload();
	else if (!what.empty())
		G::Engine.Con_Printf("smn_entities [new [name] [base]] [place <name>] [unplace <name>] [reload]\n");

	for (const auto &own : gAll)
		G::Engine.Con_Printf("  %s: %s, from %s%s\n", own->id.c_str(), own->name.c_str(), own->base.c_str(), own->places.empty() ? "" : U::Text::Format(", %d places", static_cast<int>(own->places.size())).c_str());
	if (gAll.empty())
		G::Engine.Con_Printf("There are no files in madsimon/entities. Look at something and use: smn_entities new\n");
}

void OwnEntities::Register()
{
	G::Engine.pfnAddCommand("smn_entities", Entities_f);
}
