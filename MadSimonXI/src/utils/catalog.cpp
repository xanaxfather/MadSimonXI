#include "catalog.hpp"

#include "entities/own_entities.hpp"
#include "items/item_files.hpp"

#include "ent_utils.hpp"
#include "utils/file_utils.hpp"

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
	{ "weapon_booklaser", "Simon's Book", KIND_WEAPON, "Simon's book. Fires a beam of light." },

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
	{ "item_nightvision", "Night vision mask", KIND_ITEM, "See in the dark." },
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
	"monster_roofboss", "monster_ruben", "monster_target", "weapon_action", "weapon_dualweapon", "weapon_radio", "weapon_browning_wheelchair",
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
		{ "Quest items", "Keys and puzzle pieces. Map triggers are not included." },
	};

	return c_kinds[std::clamp(kind, 0, KIND_COUNT - 1)];
}

static bool HasFile(const char *name)
{
	return GetFileAttributesA((U::File::InMod(name)).c_str()) != INVALID_FILE_ATTRIBUTES;
}

// Names from older versions of the game, for weapons that look like today's
static const std::map<std::string, std::string> &SameLook()
{
	static const std::map<std::string, std::string> aliases = {
		{ "weapon_knife", "weapon_switchblade" }, { "weapon_hammer", "weapon_nightstick" },
		{ "weapon_beretta", "weapon_glock" }, { "weapon_P228", "weapon_p345" },
		{ "weapon_uzi", "weapon_tmp" }, { "weapon_mp5k", "weapon_m16" }
	};
	return aliases;
}

static void SetPictures(Entry_t &entry, std::string script = {})
{
	// Several ammo scripts reference pictures that were never shipped.
	static const std::map<std::string, std::string> models = {
		{ "ammo_glock", "ammo/clip" }, { "ammo_vp70", "ammo/vp70_clip" },
		{ "ammo_p345", "ammo/p345_clip" }, { "ammo_revolver", "ammo/ammo_revolver" },
		{ "ammo_tmp", "ammo/ammo_tmp" }, { "ammo_shells", "ammo/ammo_shotshells" },
		{ "ammo_m16", "ammo/ammo_m16" }, { "ammo_rifle", "ammo/ammo_rifle" },
		{ "ammo_g43", "ammo/ammo_g43" }, { "aom_pills", "items/w_pills" },
		{ "item_nightvision", "items/w_nightvision" }, { "item_padlock", "items/padlock" }
	};
	if (auto model = models.find(entry.id); model != models.end())
	{
		entry.slot = entry.preview = "models/" + model->second + ".mdl";
		return;
	}

	const auto &aliases = SameLook();
	if (script.empty())
	{
		auto alias = aliases.find(entry.classname);
		if (entry.id == "item_phonebattery")
			script = "inventoryitems/mobile_battery.txt";
		else if (entry.id == "item_glocktaclight")
			script = "inventoryitems/taclight.txt";
		else if (entry.classname.find("weapon_") == 0)
			script = "inventoryitems/weapons/" + (alias == aliases.end() ? entry.classname : alias->second) + ".txt";
		else
			return;
	}

	entry.slot = Items::FromScript(script, "inventory_picture");
	entry.preview = Items::FromScript(script, "check_picture");
	// The pickaxe script shares the sledgehammer slot despite having a different head.
	if (entry.id == "weapon_pickaxe")
		entry.slot = entry.model;
}

static void AddVariants(std::vector<Entry_t> &list)
{
	// Entries keep pointers to these definitions for the lifetime of the catalog.
	static std::deque<Items::Item_t> variants;
	auto add = [&](Items::Item_t item, Kind_t kind) {
		if (!U::Ent::Exists(item.base.c_str()) || std::any_of(list.begin(), list.end(),
			[&](const Entry_t &e) { return e.id == item.id; }))
			return;
		for (auto path : { &item.script, &item.view_model, &item.world_model })
			if (!path->empty() && !HasFile(path->c_str()))
				return;

		const auto &v = variants.emplace_back(std::move(item));
		list.push_back({ v.id, v.name, kind, v.base, v.world_model.empty() ? nullptr : v.world_model.c_str(),
			0, v.help, {}, {}, &v });
		SetPictures(list.back(), v.script);
	};

	auto weapon = [&](const char *id, const char *name, const char *base, const char *view,
		const char *world, const char *script, const char *help, Kind_t kind = KIND_WEAPON) {
		Items::Item_t item;
		item.id = id;
		item.name = name;
		item.base = base;
		item.view_model = view;
		item.world_model = world;
		item.script = script;
		item.help = help;
		add(std::move(item), kind);
	};

	weapon("weapon_pickaxe", "Pickaxe", "weapon_sledgehammer", "models/weapons/sledgehammer/v_e3cc3_pickaxe.mdl",
		"models/weapons/sledgehammer/w_e3cc3_pickaxe.mdl", "inventoryitems/weapons/weapon_pickaxe.txt", "Heavy melee weapon. Has its own inventory slot alongside the other heavy tools.");
	weapon("weapon_sledgeshovel", "Shovel", "weapon_sledgehammer", "models/weapons/sledgeshovel/v_sledgeshovel.mdl",
		"models/weapons/sledgeshovel/w_sledgeshovel.mdl", "inventoryitems/weapons/weapon_sledgeshovel.txt", "Heavy melee weapon. Has its own inventory slot alongside the other heavy tools.");
	weapon("weapon_oldflashlight", "Old flashlight", "weapon_flashlight", "models/weapons/flashlight/v_oldflashlight.mdl",
		"models/weapons/flashlight/w_oldflashlight.mdl", "inventoryitems/weapons/weapon_oldflashlight.txt", "The older flashlight model.", KIND_ITEM);
	weapon("weapon_ooi_ak47", "AK-47", "weapon_m16", "models/weapons/ooi_ak47/v_ooi_ak47.mdl",
		"models/weapons/ooi_ak47/w_ooi_ak47.mdl", "inventoryitems/outofit/ak47/weapon_ooi_ak47.txt", "Out of It rifle. Uses M16 ammunition.");
	weapon("ammo_ooi_ak47", "AK-47 magazine", "ammo_m16", "", "models/weapons/ooi_ak47/ammo_ak47.mdl",
		"inventoryitems/outofit/ak47/ammo_ooi_ak47.txt", "For the AK-47 or M16.", KIND_AMMO);
	weapon("weapon_browning_wheelchair", "Browning HP", "weapon_browning_wheelchair", "",
		"models/weapons/browning/w_browning.mdl", "", "Pistol from the wheelchair sequence.");

	for (const std::string base : { "axe", "glock", "lantern", "revolver", "shotgun", "switchblade", "tmp" })
	{
		auto original = std::find_if(list.begin(), list.end(), [&](const Entry_t &e) { return e.id == "weapon_" + base; });
		if (original == list.end())
			continue;
		Items::Item_t item;
		item.id = original->id + "_doctor";
		item.base = original->id;
		item.name = original->name + " (Doctor)";
		item.view_model = "models/weapons/" + base + "/v_" + base + "_doctor.mdl";
		item.help = "Doctor's first-person model. Same weapon stats.";
		add(std::move(item), original->kind);
	}
	weapon("weapon_lantern_simon", "Lantern (Simon)", "weapon_lantern", "models/weapons/lantern/v_lantern_simon.mdl",
		"", "", "Simon's first-person lantern model.", KIND_ITEM);

	// Some distributions have the scripts or classes without their required models.
	if (U::Ent::Exists("weapon_radio") && HasFile("police/models/weapons/radio/v_radio.mdl")
		&& HasFile("police/models/weapons/radio/p_radio.mdl") && HasFile("inventoryitems/weapons/weapon_radio.txt"))
	{
		list.push_back({ "weapon_radio", "Police radio", KIND_ITEM, "weapon_radio", nullptr, 0, "Use Right to carry it. No ground model." });
		SetPictures(list.back());
	}
	auto ammo = [&](const char *id, const char *name, const char *model) {
		if (U::Ent::Exists(id) && HasFile(model))
			list.push_back({ id, name, KIND_AMMO, id, nullptr, 0, "Optional pickup.", model, model });
	};
	ammo("ammo_mp5", "MP5 magazine", "models/ammo/ammo_mp5.mdl");
	ammo("ammo_flashlightbattery", "Flashlight battery", "models/weapons/flashlight/flashlight_battery.mdl");

	if (!U::Ent::Exists("item_key"))
		return;

	// Only inventory scripts backed by a real pickup model can be used as item_key.
	const size_t first = list.size();
	for (const std::string folder : { "inventoryitems/", "inventoryitems/outofit/" })
	{
		const auto pattern = std::string(G::Engine.pfnGetGameDirectory()) + "/" + folder + "*.txt";
		WIN32_FIND_DATAA file;
		HANDLE search = FindFirstFileA(pattern.c_str(), &file);
		if (search == INVALID_HANDLE_VALUE)
			continue;
		do
		{
			Items::Item_t item;
			item.script = folder + file.cFileName;
			if (Items::FromScript(item.script, "classname") != "item_key")
				continue;
			const std::string stem(file.cFileName, strlen(file.cFileName) - 4);
			if (stem.empty() || stem.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != std::string::npos)
				continue;
			item.id = "key_" + stem;
			item.name = Items::FromScript(item.script, "nice_name");
			item.world_model = Items::FromScript(item.script, "3dmdl");
			std::replace(item.world_model.begin(), item.world_model.end(), '\\', '/');
			if (item.name.empty() || item.world_model.find("models/") != 0 || item.world_model.find("..") != std::string::npos ||
				item.world_model.size() < 11 || _stricmp(item.world_model.c_str() + item.world_model.size() - 4, ".mdl"))
				continue;
			if (stem == "motelscissors")
				item.name = "Scissors (motel, left half)";
			item.base = "item_key";
			item.help = "Puzzle item (" + stem + "). No map triggers.";
			add(std::move(item), KIND_QUEST);
		} while (FindNextFileA(search, &file));
		FindClose(search);
	}
	std::sort(list.begin() + first, list.end(), [](auto &a, auto &b) {
		const int order = _stricmp(a.name.c_str(), b.name.c_str());
		return order ? order < 0 : a.id < b.id;
	});
	for (size_t i = first; i < list.size();)
	{
		size_t end = i + 1;
		while (end < list.size() && !_stricmp(list[i].name.c_str(), list[end].name.c_str()))
			end++;
		if (end > i + 1)
			for (size_t k = i; k < end; k++)
				list[k].name += " (" + list[k].id.substr(4) + ")";
		i = end;
	}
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
		SetPictures(list.back());
	}

	for (auto &&item : Items::All())
	{
		if (!U::Ent::Exists(item.base.c_str()))
			continue;

		const Kind_t kind = item.kind == "item" ? KIND_ITEM : item.kind == "ammo" ? KIND_AMMO : KIND_WEAPON;
		list.push_back({ item.id, item.name, kind, item.base, item.world_model.c_str(), 0, item.help, item.slot_picture, item.preview_picture, &item });
	}

	AddVariants(list);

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

// The entities of the player are at its end. Others keep pointers to what stands before them,
// so there is room from the start.
constexpr size_t MostOwn = 512;

static std::vector<Entry_t> &List()
{
	static std::vector<Entry_t> s_list = []
	{
		auto list = MakeList();
		list.reserve(list.size() + MostOwn);
		return list;
	}();
	return s_list;
}

const std::vector<Entry_t> &U::Catalog::All()
{
	static bool s_has_own;
	if (!std::exchange(s_has_own, true))
		OwnEntities::Reload();
	return List();
}

void U::Catalog::RefreshOwn()
{
	auto &list = List();
	while (!list.empty() && list.back().own)
		list.pop_back();

	const size_t known = list.size();
	for (const auto &own : OwnEntities::All())
	{
		const auto base = std::find_if(list.begin(), list.begin() + known, [&](const Entry_t &entry) { return !_stricmp(entry.id.c_str(), own->base.c_str()); });
		const bool has_base = base != list.begin() + known;
		if ((!has_base && !U::Ent::Exists(own->base.c_str())) || list.size() - known >= MostOwn
			|| std::any_of(list.begin(), list.end(), [&](const Entry_t &entry) { return !_stricmp(entry.id.c_str(), own->id.c_str()); }))
			continue;

		Entry_t entry;
		if (has_base)
			entry = *base;
		else
		{
			entry.classname = own->base;
			entry.kind = own->base.starts_with("monster_") ? KIND_MONSTER : KIND_MISC;
			entry.model = nullptr;
		}
		if (own->kind == "monster") entry.kind = KIND_MONSTER;
		else if (own->kind == "item") entry.kind = KIND_ITEM;
		else if (own->kind == "weapon") entry.kind = KIND_WEAPON;
		else if (own->kind == "ammo") entry.kind = KIND_AMMO;
		else if (own->kind == "misc") entry.kind = KIND_MISC;

		entry.id = own->id;
		entry.name = own->name;
		entry.help = own->help;
		entry.flags = IS_BOSS; // Chaos leaves them alone.
		if (!own->model.empty())
			entry.model = U::Ent::KeepName(own->model.c_str());
		entry.own = own;
		list.push_back(std::move(entry));
	}
}

static std::string FindIcon(const Entry_t &entry, int look)
{
	enum { LOOK_INVENTORY, LOOK_STUDIO, LOOK_GAME };
	auto rendered = [&](const std::string &id) -> std::string {
		const std::string plain = "madsimon/icons/" + id + ".png", studio = "madsimon/icons/studio/" + id + ".png";
		const auto &first = look == LOOK_STUDIO ? studio : plain, &second = look == LOOK_STUDIO ? plain : studio;
		return HasFile(first.c_str()) ? first : HasFile(second.c_str()) ? second : "";
	};
	auto existing = [](const std::string &path) { return !path.empty() && HasFile(path.c_str()) ? path : ""; };

	if (look == LOOK_GAME)
		for (auto &&path : { existing(entry.slot), existing(entry.preview) })
			if (!path.empty())
				return path;
	if (const auto icon = rendered(entry.id); !icon.empty())
		return icon;

	// The versions of the Doctor look like the common ones. A weapon with a model of its own doesn't.
	auto base = [&] {
		const auto alias = SameLook().find(entry.classname);
		return rendered(alias == SameLook().end() ? entry.classname : alias->second);
	};
	if (!entry.custom || entry.custom->world_model.empty() || entry.id.ends_with("_doctor"))
		if (const auto icon = base(); !icon.empty())
			return icon;
	for (auto &&path : { existing(entry.slot), existing(entry.preview), existing(entry.model ? entry.model : "") })
		if (!path.empty())
			return path;
	return base();
}

const std::string &U::Catalog::IconOf(const Entry_t &entry)
{
	// Looked up again now and then, as the script can have made new ones.
	static std::map<std::string, std::string> s_icons;
	static DWORD s_since;
	static int s_look;
	const int look = static_cast<int>(G::Engine.pfnGetCvarFloat(const_cast<char *>("smn_weapon_pictures")));
	if (const DWORD now = GetTickCount(); now - s_since > 10000 || look != s_look)
	{
		s_icons.clear();
		s_since = now;
		s_look = look;
	}
	auto [it, is_new] = s_icons.try_emplace(entry.id);
	if (is_new)
		it->second = FindIcon(entry, look);
	return it->second;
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

static edict_t *SpawnEntry(const Entry_t &entry, const Vector &pos, float yaw, edict_t *recipient, const std::function<void(edict_t *)> &prepare = nullptr)
{
	if (entry.own)
		return OwnEntities::Spawn(*entry.own, pos, yaw);

	const Vector angles(0.0f, yaw, 0.0f), up(0.0f, 0.0f, entry.flags & IS_FLOATING ? 70.0f : 1.0f);

	if (!entry.custom && entry.classname == entry.id && !prepare)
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

		if (entry.kind == KIND_QUEST)
		{
			ent->v.message = Keep(entry.custom->script.c_str());
			ent->v.model = Keep(entry.model);
		}
		else if (entry.id == "ammo_ooi_ak47")
			G::Server.pfnPrecacheModel(const_cast<char *>(entry.model));
		else if (!Items::Configure(ent, *entry.custom))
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

	if (prepare)
		prepare(ent);

	if (G::EntityInterface.pfnSpawn(ent) < 0 || ent->free)
		return nullptr;

	// The ammo class always sets the ordinary M16 model during Spawn.
	if (entry.id == "ammo_ooi_ak47")
		G::Server.pfnSetModel(ent, entry.model);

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

edict_t *U::Catalog::SpawnWith(const Entry_t &entry, const Vector &pos, float yaw, const std::function<void(edict_t *)> &prepare)
{
	return SpawnEntry(entry, pos, yaw, nullptr, prepare);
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

	if (entry->kind == KIND_QUEST)
		G::EntityInterface.pfnUse(item, player);
	else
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
