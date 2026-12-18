#include "catalog.hpp"

#include "items/custom_items.hpp"

#include "utils/ent_utils.hpp"

#include <algorithm>
#include <deque>
#include <map>
#include <string>

using namespace U::Catalog;

struct Row_t
{
	const char *id, *name;
	Kind_t kind;
	const char *help;
	int flags = 0;
	const char *model = nullptr;
	const char *classname = nullptr; // Same as the id when it is missing
};

static const Row_t c_rows[] =
{
	// Weapons

	{ "weapon_switchblade", "Switchblade", KIND_WEAPON, "Melee. Quick and weak." },
	{ "weapon_knife", "Switchblade, old name", KIND_WEAPON, "Called a knife, turns into the switchblade.", IS_UNUSED },
	{ "weapon_branch", "Branch", KIND_WEAPON, "Melee. Breaks no doors, but bones." },
	{ "weapon_nightstick", "Nightstick", KIND_WEAPON, "Melee. From the police." },
	{ "weapon_hammer", "Nightstick, old name", KIND_WEAPON, "Called a hammer, turns into the nightstick.", IS_UNUSED },
	{ "weapon_sledgehammer", "Sledgehammer", KIND_WEAPON, "Melee. Slow and heavy." },
	{ "weapon_axe", "Axe", KIND_WEAPON, "Melee. Strong." },
	{ "weapon_glock", "Glock 19", KIND_WEAPON, "Pistol. Takes the tactical light." },
	{ "weapon_beretta", "Glock, old name", KIND_WEAPON, "Called a Beretta, turns into the Glock.", IS_UNUSED },
	{ "weapon_vp70", "VP70", KIND_WEAPON, "Pistol. Fires bursts." },
	{ "weapon_p345", "P345", KIND_WEAPON, "Pistol. Stronger than the Glock." },
	{ "weapon_P228", "P345, old name", KIND_WEAPON, "Called a P228, turns into the P345.", IS_UNUSED },
	{ "weapon_revolver", "Revolver", KIND_WEAPON, "Pistol. Few shots, each of them counts." },
	{ "weapon_tmp", "TMP", KIND_WEAPON, "Submachine gun. Very fast, small bullets." },
	{ "weapon_uzi", "TMP, old name", KIND_WEAPON, "Called an Uzi, turns into the TMP.", IS_UNUSED },
	{ "weapon_mp5", "MP5", KIND_WEAPON, "Submachine gun." },
	{ "weapon_mp5k", "M16, old name", KIND_WEAPON, "Called an MP5K, turns into the M16.", IS_UNUSED },
	{ "weapon_shotgun", "Shotgun", KIND_WEAPON, "Best up close." },
	{ "weapon_m16", "M16", KIND_WEAPON, "Assault rifle. Fires bursts." },
	{ "weapon_famas", "FAMAS", KIND_WEAPON, "Assault rifle." },
	{ "weapon_rifle", "Hunting rifle", KIND_WEAPON, "One strong shot at a time." },
	{ "weapon_g43", "G43", KIND_WEAPON, "Rifle with a magazine." },
	{ "weapon_booklaser", "Book of David Leatherhoff", KIND_WEAPON, "The glowing book." },

	// Ammunition

	{ "ammo_glock", "Glock magazine", KIND_AMMO, "For the Glock." },
	{ "ammo_vp70", "VP70 magazine", KIND_AMMO, "For the VP70." },
	{ "ammo_p345", "P345 magazine", KIND_AMMO, "For the P345." },
	{ "ammo_revolver", "Revolver rounds", KIND_AMMO, "For the revolver." },
	{ "ammo_tmp", "TMP magazine", KIND_AMMO, "For the TMP." },
	{ "ammo_shells", "Shotgun shells", KIND_AMMO, "For the shotgun." },
	{ "ammo_m16", "M16 magazine", KIND_AMMO, "For the M16." },
	{ "ammo_rifle", "Rifle rounds", KIND_AMMO, "For the hunting rifle." },
	{ "ammo_g43", "G43 magazine", KIND_AMMO, "For the G43." },

	// Monsters

	{ "monster_slower", "Slower", KIND_MONSTER, "The slow one with the hammer.", IS_WEAK },
	{ "monster_slower3", "Slower, other arms", KIND_MONSTER, "The slow one again, armed differently.", IS_WEAK },
	{ "monster_slowerstuck", "Slower, stuck", KIND_MONSTER, "Can not walk away from where it is." },
	{ "monster_zombie", "Slower, old version", KIND_MONSTER, "A leftover that looks like the slower one.", IS_UNUSED | IS_WEAK },
	{ "monster_crab", "Crawling slower", KIND_MONSTER, "Goes on without its legs.", IS_WEAK },
	{ "monster_faster", "Faster", KIND_MONSTER, "Runs at you." },
	{ "monster_rcrazy", "Crazy runner", KIND_MONSTER, "Runs at you and screams." },
	{ "monster_crazybitch", "Crazy woman", KIND_MONSTER, "Knives, and no patience.", IS_WEAK },
	{ "monster_child", "Child", KIND_MONSTER, "Small and quick.", IS_WEAK },
	{ "monster_baby", "Baby", KIND_MONSTER, "Very small.", IS_WEAK },
	{ "monster_stranger", "Stranger", KIND_MONSTER, "Stands there and hurts you from far away.", IS_STRONG },
	{ "monster_taller", "Taller", KIND_MONSTER, "Big, strong and hard to bring down.", IS_STRONG },
	{ "monster_faceless", "Faceless", KIND_MONSTER, "Twists its way towards you." },
	{ "monster_facelessv", "Faceless, other version", KIND_MONSTER, "Only on a single map of the game." },
	{ "monster_sewmo", "Sewmo", KIND_MONSTER, "Sewn together, with blades for arms." },
	{ "monster_krypande", "Crawler", KIND_MONSTER, "Comes along the floor.", IS_WEAK },
	{ "monster_spitter", "Spitter", KIND_MONSTER, "Spits from a distance." },
	{ "monster_suicider", "Suicider", KIND_MONSTER, "Better kept at a distance." },
	{ "monster_watro", "Watro", KIND_MONSTER, "From the water, but not only there.", IS_STRONG },
	{ "monster_nerd", "Flyer", KIND_MONSTER, "Hangs in the air." },
	{ "monster_twitcher", "Twitcher 1", KIND_MONSTER, "From the Afraid of Monsters part.", IS_WEAK },
	{ "monster_twitcher2", "Twitcher 2", KIND_MONSTER, "From the Afraid of Monsters part.", IS_WEAK },
	{ "monster_twitcher3", "Twitcher 3", KIND_MONSTER, "From the Afraid of Monsters part.", IS_WEAK },
	{ "monster_twitcher4", "Twitcher 4", KIND_MONSTER, "From the Afraid of Monsters part.", IS_WEAK },
	{ "monster_sawrunner", "Sawrunner", KIND_MONSTER, "Runs, has a chainsaw and nearly never dies.", IS_STRONG },
	{ "monster_sawcrazy", "Crazy sawer", KIND_MONSTER, "Another chainsaw.", IS_STRONG },
	{ "monster_bosschainsaw", "Boss: chainsaw", KIND_MONSTER, "Made for its own map.", IS_BOSS },
	{ "monster_sewerboss", "Boss: sewer", KIND_MONSTER, "Made for its own map.", IS_BOSS },
	{ "monster_doctorboss", "Boss: doctor", KIND_MONSTER, "Made for its own map. Has a gun.", IS_BOSS },
	{ "monster_booksimon", "Boss: book Simon", KIND_MONSTER, "Made for its own map. Shoots.", IS_BOSS },
	{ "monster_booksimonsledgehammer", "Boss: book Simon, hammer", KIND_MONSTER, "Made for its own map. Hits.", IS_BOSS },
	{ "monster_generic", "Simon", KIND_MONSTER, "Stands there and does nothing." },

	// Items

	{ "weapon_syringe", "Syringe", KIND_ITEM, "Morphine, gives health back." },
	{ "aom_pills", "Pills", KIND_ITEM, "From the Afraid of Monsters part." },
	{ "weapon_mobile", "Phone", KIND_ITEM, "The light for one hand." },
	{ "weapon_flashlight", "Flashlight", KIND_ITEM, "A better light." },
	{ "weapon_lantern", "Lantern", KIND_ITEM, "Light all around you." },
	{ "weapon_flare", "Flare", KIND_ITEM, "Burns for a while, and burns monsters." },
	{ "weapon_camera", "Camera", KIND_ITEM, "With a flash." },
	{ "item_glocktaclight", "Tactical light", KIND_ITEM, "Goes under the Glock." },
	{ "item_nightvision", "Night vision", KIND_ITEM, "Green light everywhere." },
	{ "item_phonebattery", "Phone battery", KIND_ITEM, "For the phone." },
	{ "item_padlock", "Padlock", KIND_ITEM, "Belongs to a riddle, opens nothing here." },

	// Things and effects

	{ "tape_recorder", "Tape recorder", KIND_MISC, "Saves the game, like every other one." },
	{ "cof_burningbarrel", "Barrel", KIND_MISC, "Warm, if you are lucky." },
	{ "bowling_ball", "Bowling ball", KIND_MISC, "You can pick it up." },
	{ "cof_deadcat", "Dead cat", KIND_MISC, "Sorry." },
	{ "dave_benson_phillips", "Dave Benson Phillips", KIND_MISC, "Hidden in the game, for whatever reason.", IS_UNUSED },
	{ "boat", "Boat", KIND_MISC, "Without water." },
	{ "wheelchair", "Wheelchair", KIND_MISC, "You can sit down in it.", IS_UNUSED },
	{ "cof_computer", "Computer", KIND_MISC, "Only the screen." },
	{ "statue_owl", "Statue: owl", KIND_MISC, "Can be pushed." },
	{ "statue_eagle", "Statue: eagle", KIND_MISC, "Can be pushed." },
	{ "statue_horse", "Statue: horse", KIND_MISC, "Can be pushed." },
	{ "statue_lion", "Statue: lion", KIND_MISC, "Can be pushed." },

	{ "prop_shoes", "Shoes", KIND_MISC, "Somebody left them.", 0, "models/props/inomhusd/shoes.mdl" },
	{ "prop_box", "Cardboard box", KIND_MISC, "Empty.", IS_SOLID, "models/props/inomhusd/kartong2.mdl" },
	{ "prop_chair", "Office chair", KIND_MISC, "Take a seat.", IS_SOLID, "models/outofit/props/computer_chair1.mdl" },
	{ "prop_table", "Kitchen table", KIND_MISC, "For two.", IS_SOLID, "models/outofit/props/kitchen_table.mdl" },
	{ "prop_monitor", "Old monitor", KIND_MISC, "Heavy.", IS_SOLID, "models/outofit/props/old_monitor.mdl" },
	{ "prop_coffee", "Coffee machine", KIND_MISC, "Needed.", IS_SOLID, "models/outofit/props/coffee_machine.mdl" },
	{ "prop_plant", "Plant", KIND_MISC, "Never needs water.", IS_SOLID, "models/outofit/props/plant1.mdl" },
	{ "prop_bench", "Bench", KIND_MISC, "For a break.", IS_SOLID, "models/outofit/props/outdoor_bench.mdl" },
	{ "prop_trashcan", "Trash can", KIND_MISC, "Smells.", IS_SOLID, "models/outofit/props/trashcan1.mdl" },
	{ "prop_bicycle", "Bicycle", KIND_MISC, "Locked.", IS_SOLID, "models/props/utomhusd/cykel.mdl" },
	{ "prop_trafficlight", "Traffic light", KIND_MISC, "Never turns green.", IS_SOLID, "models/props/utomhusd/trafikljus.mdl" },
	{ "prop_streetlamp", "Street lamp", KIND_MISC, "Gives no light.", IS_SOLID, "models/props/utomhusd/victorian_streetlamp.mdl" },
	{ "prop_sack", "Flesh bag", KIND_MISC, "Do not open.", IS_SOLID, "models/props/utomhusd/flesh_bag.mdl" },
	{ "prop_headcrab", "Headcrab", KIND_MISC, "Wrong game. It does not move.", 0, "models/props/blandat/headcrab.mdl" },
	{ "prop_hulahoop", "Hula hoop", KIND_MISC, "Why not.", 0, "models/props/blandat/hula_hoop.mdl" },

	{ "effect_fire", "Fire", KIND_MISC, "Burns forever, hurts nobody.", 0, "aurora/cof_fire.aur", "env_particle" },
	{ "effect_smoke", "Smoke", KIND_MISC, "Where there is smoke, there is nothing else.", 0, "aurora/cof_smoke.aur", "env_particle" },
	{ "effect_steam", "Steam", KIND_MISC, "Like from a broken pipe.", 0, "aurora/cof_steam2.aur", "env_particle" },
	{ "effect_leaves", "Falling leaves", KIND_MISC, "Autumn.", IS_FLOATING, "aurora/cof_leaves.aur", "env_particle" },
	{ "effect_tornado", "Tornado", KIND_MISC, "A very small storm.", 0, "aurora/cof_tornado.aur", "env_particle" },
	{ "effect_oil", "Burning oil", KIND_MISC, "A bigger fire.", 0, "aurora/fireoil.aur", "env_particle" },
	{ "effect_blacksmoke", "Black smoke", KIND_MISC, "Something went wrong here.", 0, "aurora/blacksmoke.aur", "env_particle" },
	{ "effect_sparks", "Sparks", KIND_MISC, "From a wire that is not there.", IS_FLOATING, nullptr, "env_spark" },
};

// They are still in the game, but are only leftovers of Half-Life without a
// model, do nothing on their own, or stop the game with an error. The boss on the
// roof crashes everywhere but on its own map.
static const char *const c_useless[] =
{
	"ammo_flashlightbattery", "ammo_mp5", "item_antidote", "item_armour", "item_battery", "item_key", "item_longjump", "item_security", "item_sodacan", "item_suit",
	"monster_cine2_hvyweapons", "monster_cine2_scientist", "monster_cine2_slave", "monster_cine3_barney", "monster_cine3_scientist", "monster_cine_barney",
	"monster_cine_panther", "monster_cine_scientist", "monster_custom", "monster_furniture", "monster_generic_dead", "monster_hevsuit_dead", "monster_mortar",
	"monster_roofboss", "monster_ruben", "monster_target", "weapon_action", "weapon_browning_wheelchair", "weapon_dualweapon", "weapon_radio",
};

const KindInfo_t &U::Catalog::Kind(int kind)
{
	static const KindInfo_t c_kinds[KIND_COUNT] =
	{
		{ "Weapons", "Everything that shoots, cuts or hits." },
		{ "Ammunition", "Magazines, shells and rounds." },
		{ "Monsters and entities", "Everything that walks, crawls or flies." },
		{ "Items", "Syringes, lights and other things to carry." },
		{ "Miscellaneous", "Furniture, statues, fire and other things to put somewhere." },
	};

	return c_kinds[std::clamp(kind, 0, KIND_COUNT - 1)];
}

static bool HasFile(const char *name)
{
	return GetFileAttributesA((std::string(G::Engine.pfnGetGameDirectory()) + "/" + name).c_str()) != INVALID_FILE_ATTRIBUTES;
}

static std::vector<Entry_t> MakeList()
{
	std::vector<Entry_t> list;

	for (auto &&row : c_rows)
	{
		const char *classname = row.classname ? row.classname : row.model ? "env_model" : row.id;
		if (!U::Ent::Exists(classname) || (row.model && !HasFile(row.model)))
			continue;

		std::string help = row.help;
		if (row.flags & IS_UNUSED)
			help += " On no map of the game.";
		list.push_back({ row.id, row.name, row.kind, classname, row.model, row.flags, help });
	}

	for (auto &&item : Items::All())
	{
		if (!U::Ent::Exists(item.base.c_str()))
			continue;

		const Kind_t kind = item.kind == "item" ? KIND_ITEM : item.kind == "ammo" ? KIND_AMMO : KIND_WEAPON;
		list.push_back({ item.id, item.name, kind, item.base, item.world_model.c_str(), 0, item.help, &item });
	}

	// Classes that this list does not know, in case of another version
	static std::vector<Entry_t> *s_list;
	s_list = &list;
	U::Ent::Enumerate([](const char *name, void *, void *, void *) -> bool
		{
			static const std::pair<const char *, Kind_t> c_prefixes[] = { { "weapon_", KIND_WEAPON }, { "ammo_", KIND_AMMO }, { "monster_", KIND_MONSTER }, { "item_", KIND_ITEM } };

			for (auto &&[prefix, kind] : c_prefixes)
			{
				if (strncmp(name, prefix, strlen(prefix)) || std::any_of(std::begin(c_useless), std::end(c_useless), [=](const char *s) { return !strcmp(s, name); })
					|| std::any_of(s_list->begin(), s_list->end(), [=](auto &&e) { return e.classname == name; }))
					continue;

				s_list->push_back({ name, name, kind, name, nullptr, IS_BOSS, "Not known to this menu, be careful." });
			}

			return true;
		}, nullptr);

	return list;
}

const std::vector<Entry_t> &U::Catalog::All()
{
	static const std::vector<Entry_t> s_list = MakeList();
	return s_list;
}

const Entry_t *U::Catalog::Find(const char *id)
{
	for (auto &&entry : All())
	{
		if (!_stricmp(entry.id.c_str(), id))
			return &entry;
	}

	return nullptr;
}

// Strings of entities have to stay where they are.
static string_t Keep(const char *text)
{
	static std::map<std::string, char *> s_kept;
	char *&kept = s_kept[text];
	if (!kept)
		kept = _strdup(text);
	return MAKE_STRING(kept);
}

static edict_t *SpawnEntry(const Entry_t &entry, const Vector &pos, float yaw, edict_t *recipient)
{
	const Vector angles(0.0f, yaw, 0.0f), up(0.0f, 0.0f, entry.flags & IS_FLOATING ? 70.0f : 1.0f);

	if (entry.classname == entry.id)
		return U::Ent::Create(entry.classname.c_str(), pos, angles);

	if (!*P::sv_edicts || !U::Ent::LateLoading::HasRoom() || U::Ent::FreeSlots() < 32)
		return nullptr;

	U::Ent::LateLoading loading;

	auto ent = G::Server.pfnCreateNamedEntity(Keep(entry.classname.c_str()));
	if (!ent || !ent->pvPrivateData)
		return nullptr;

	ent->v.origin = pos + up;
	ent->v.angles = angles;

	if (entry.custom)
	{
		if (recipient)
		{
			// The flags of GiveNamedItem, they let the player take it at once.
			ent->v.origin = recipient->v.origin;
			ent->v.spawnflags |= SF_NORESPAWN;
			static_assert(offsetof(edict_t, v.iuser4) == 0x2D4);
			ent->v.iuser4 = 1;
		}

		if (!Items::Configure(ent, *entry.custom))
		{
			G::Server.pfnRemoveEntity(ent);
			return nullptr;
		}
	}
	else if (entry.classname == "env_particle")
		ent->v.message = Keep(entry.model);
	else if (entry.model)
		ent->v.model = Keep(entry.model);

	// The flags as the level editor sets them
	constexpr int DropToFloor = 2, Solid = 4, StartOn = 64;
	if (entry.classname == "env_model")
		ent->v.spawnflags = DropToFloor | (entry.flags & IS_SOLID ? Solid : 0);
	else if (entry.classname == "env_spark")
		ent->v.spawnflags = StartOn;
	else if (entry.classname == "env_particle")
		ent->v.spawnflags = 1; // Starts on

	if (G::EntityInterface.pfnSpawn(ent) < 0 || ent->free)
		return nullptr;

	// The game only does this when somebody enters the map, and passes that player.
	// It does not look at it, but it has to be there.
	if (entry.classname == "env_particle")
		U::Ent::CallVirtual<void, void *>(ent->pvPrivateData, U::Ent::SLOT_PARTICLE_SEND, nullptr);

	return ent;
}

edict_t *U::Catalog::Spawn(const Entry_t &entry, const Vector &pos, float yaw)
{
	return SpawnEntry(entry, pos, yaw, nullptr);
}

static bool GiveNow(const std::string &id)
{
	auto entry = U::Catalog::Find(id.c_str());
	if (!entry || !entry->custom)
		return U::Ent::Give(id.c_str());

	auto player = U::Ent::Get(1);
	auto item = player ? SpawnEntry(*entry, player->v.origin, 0.0f, player) : nullptr;
	if (!item)
		return false;

	U::Ent::PickUp(item, player);
	return true;
}

//
// The game takes the place in the inventory of a weapon with its own script for a
// free one until the next frame. Something else that comes in the same frame would
// replace it, so the rest of them wait.
//
static std::deque<std::string> gWaiting;
static bool gHasGiven;

static void GiveOrComplain(const std::string &id)
{
	gHasGiven = true;
	if (!GiveNow(id))
		G::Engine.Con_Printf("Could not give '%s'.\n", id.c_str());
}

void U::Catalog::Give(const char *id)
{
	if (gHasGiven)
		gWaiting.push_back(id);
	else
		GiveOrComplain(id);
}

void U::Catalog::Update(bool is_playing)
{
	if (!is_playing)
		gWaiting.clear();

	if (gHasGiven || gWaiting.empty())
	{
		gHasGiven = false;
		return;
	}

	const auto id = gWaiting.front();
	gWaiting.pop_front();
	GiveOrComplain(id);
}
