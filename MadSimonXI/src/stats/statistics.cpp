#include "statistics.hpp"

#include "menu/main_menu.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include "core/global.hpp"
#include "fixes/patch.hpp"
#include "items/custom_items.hpp"
#include "utils/catalog.hpp"
#include "utils/clock.hpp"
#include "utils/ent_utils.hpp"
#include "utils/file_utils.hpp"
#include "world/world.hpp"

using Statistics::Numbers_t;

namespace
{
	Numbers_t gSession;
	std::vector<Statistics::Campaign_t> gCampaigns;
	std::map<std::string, Numbers_t> gFresh; // By map, until its campaign is known
	std::map<std::string, int> gDeaths; // By map, since the last save there
	Statistics::Boss_t gBoss;
	bool gIsChanged;

	struct
	{
		std::string map;
		Vector place;
		float health = -1.0f; // In the last frame, less than 0 if there is nothing to compare with
		bool is_dead = false;
	} gSimon;

	std::string Path() { return U::File::InMod("madsimon_statistics.txt"); }

	// Counted twice: for this session, and for the file
	template <typename Count_t>
	void Count(Count_t count)
	{
		if (gSimon.map.empty())
			return;
		count(gSession);
		count(gFresh[gSimon.map]);
		gIsChanged = true;
	}

	Statistics::Campaign_t &Of(const std::string &name)
	{
		for (auto &campaign : gCampaigns)
			if (campaign.name == name)
				return campaign;
		return gCampaigns.emplace_back(name);
	}

	std::string NameOf(const std::string &map, const World::Story_t &story)
	{
		if (!story.campaign.empty())
			return story.campaign;
		if (map.starts_with("c_doc_"))
			return "Doctor mode";
		return story.is_known ? "Cry of Fear" : "Other maps";
	}

	void Pour()
	{
		std::erase_if(gFresh, [](const auto &fresh)
			{
				const auto story = World::StoryOf(fresh.first);
				if (!story)
					return false;
				Of(NameOf(fresh.first, *story)).numbers.Add(fresh.second);
				return true;
			});
	}

	void Read()
	{
		std::ifstream file(Path());
		std::string line;
		Numbers_t *into = nullptr;

		while (std::getline(file, line))
		{
			std::istringstream words(line);
			std::string key, name;
			words >> key;
			if (key == "campaign")
			{
				std::getline(words >> std::ws, name);
				into = name.empty() || gCampaigns.size() > 200 ? nullptr : &Of(name).numbers;
				continue;
			}
			double value = 0.0;
			if (!into || !(words >> value) || !std::isfinite(value) || value < 0.0)
				continue;
			value = min(value, 1e9);

			if (key == "seconds") into->seconds = value;
			else if (key == "damage") into->damage = value;
			else if (key == "distance") into->distance = value;
			else if (key == "kills") into->kills = static_cast<int>(value);
			else if (key == "deaths") into->deaths = static_cast<int>(value);
			else if (key == "bosses") into->bosses = static_cast<int>(value);
			else if (key == "events") into->events = static_cast<int>(value);
			else if (key == "endings") into->endings = static_cast<unsigned>(value);
			else if (key == "died")
			{
				if (std::getline(words >> std::ws, name) && into->died_on.size() < 500)
					into->died_on[name] = static_cast<int>(value);
			}
			else if (double seconds = 0.0; key == "weapon" && words >> seconds && std::getline(words >> std::ws, name) && into->weapons.size() < 200)
				into->weapons[name] = { static_cast<int>(value), std::isfinite(seconds) ? std::clamp(seconds, 0.0, 1e9) : 0.0 };
		}
	}

	// "gfx/vgui/boss/mace_health_full.tga"
	std::string BossOf(const char *picture)
	{
		const char *start = strrchr(picture, '/');
		std::string name = start ? start + 1 : picture;
		name = name.substr(0, name.find('_'));

		for (const auto &[file, full] : { std::pair("doctor", "the Doctor"), { "holeboss", "the boss of the Hole" }, { "david", "David Leatherhoff" } })
			if (name == file)
				return full;
		if (name.empty())
			return "a boss";
		name[0] = static_cast<char>(toupper(static_cast<BYTE>(name[0])));
		return name;
	}

	int(__cdecl *orgBossBar)(const char *, int, void *);

	// A byte, two pictures, the health and the full health
	int __cdecl hkBossBar(const char *name, int size, void *buffer)
	{
		enum { GONE, FIGHT, WON };

		const auto bytes = static_cast<const char *>(buffer);
		if (const char *const end = bytes + size; bytes && size > 7)
		{
			const char *text = bytes + 1, *const picture = text;
			for (int i = 0; i < 2 && text < end; i++)
				text = std::find(text, end, '\0') + 1;

			if (text + 4 <= end)
			{
				short health[2];
				memcpy(health, text, sizeof(health));

				if (bytes[0] == FIGHT)
					gBoss = { BossOf(picture), health[1] > 0 ? std::clamp(static_cast<float>(health[0]) / health[1], 0.0f, 1.0f) : 1.0f };
				else
				{
					if (bytes[0] == WON && !gBoss.name.empty())
						Count([](Numbers_t &to) { to.bosses++; });
					gBoss = {};
				}
			}
		}
		return orgBossBar(name, size, buffer);
	}

	void Print_f()
	{
		Pour();
		for (const auto &[name, n] : gCampaigns)
			G::Engine.Con_Printf("%s: %.0f s, %d kills, %d deaths, %d bosses, %.0f damage, %.0f m, %d events, endings %u, favorite: %s\n", name.c_str(), n.seconds,
				n.kills, n.deaths, n.bosses, n.damage, n.distance / 40.0, n.events, n.endings, Statistics::FavoriteWeapon(n).c_str());
		G::Engine.Con_Printf("Here: %d deaths since the last save. Boss: %s %.0f%%\n", Statistics::DeathsHere(), gBoss.name.empty() ? "none" : gBoss.name.c_str(), gBoss.part * 100.0f);
	}
}

void Numbers_t::Add(const Numbers_t &other)
{
	seconds += other.seconds;
	damage += other.damage;
	distance += other.distance;
	kills += other.kills;
	deaths += other.deaths;
	bosses += other.bosses;
	events += other.events;
	endings |= other.endings;
	for (const auto &[name, weapon] : other.weapons)
	{
		weapons[name].kills += weapon.kills;
		weapons[name].seconds += weapon.seconds;
	}
	for (const auto &[map, count] : other.died_on)
		died_on[map] += count;
}

void Statistics::Register()
{
	G::Engine.pfnAddCommand(const_cast<char *>("smn_statistics"), Print_f);
	Of("Cry of Fear"); // Stays the first one
	Read();
	RegisterPage();
	MainMenu::Register();
}

bool Statistics::Install()
{
	const Fixes::Module client(M::GetClient());
	return !memcmp(client.At<BYTE>(0x3E610), "\x55\x8B\xEC", 3) && client.Hook(0x3E610, hkBossBar, &orgBossBar);
}

void Statistics::Write()
{
	Pour();
	if (!std::exchange(gIsChanged, false))
		return;

	const auto path = Path(), fresh = path + ".new";
	{
		std::ofstream file(fresh);
		file << std::fixed;
		file.precision(0);
		for (const auto &[name, n] : gCampaigns)
		{
			file << "campaign " << name << "\nseconds " << n.seconds << "\nkills " << n.kills << "\ndeaths " << n.deaths << "\nbosses " << n.bosses
				<< "\ndamage " << n.damage << "\ndistance " << n.distance << "\nevents " << n.events << "\nendings " << n.endings << '\n';
			for (const auto &[weapon, used] : n.weapons)
				file << "weapon " << used.kills << ' ' << used.seconds << ' ' << weapon << '\n';
			for (const auto &[map, count] : n.died_on)
				file << "died " << count << ' ' << map << '\n';
		}
		if (!file)
			return;
	}
	MoveFileExA(fresh.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

void Statistics::OnMapStart()
{
	gSimon.health = -1.0f; // A saved game can bring another health
	gBoss = {}; // The game tells it again
	Write();
}

void Statistics::OnSave()
{
	if (!gSimon.is_dead)
		gDeaths.erase(gSimon.map); // This part is done
}

void Statistics::OnKill()
{
	const auto weapon = HeldWeapon();
	Count([&](Numbers_t &to)
		{
			to.kills++;
			if (!weapon.empty())
				to.weapons[weapon].kills++;
		});
}

void Statistics::OnChaosEvent() { Count([](Numbers_t &to) { to.events++; }); }

void Statistics::Update(bool is_playing)
{
	static double last_real, last_look;
	static float last_time;

	const double now = U::Clock::Seconds();
	const float time = G::Engine.GetClientTime();
	const double passed = time != last_time ? std::clamp(now - last_real, 0.0, 0.25) : 0.0; // Not in a pause
	last_real = now;
	last_time = time;

	const auto me = is_playing ? U::Ent::Get(1) : nullptr;
	if (!me || me->free || !me->pvPrivateData)
	{
		if (!is_playing && *P::cstate == ca_active && !gSimon.map.empty()) // Back in the main menu
		{
			Write();
			gSimon.map.clear();
			gBoss = {};
		}
		gSimon.health = -1.0f;
		return;
	}

	if (gSimon.health < 0.0f)
	{
		const auto map = U::File::MapName();
		gSimon.map = map.starts_with("c_unlockables") || map.starts_with("c_difficulty") || map.starts_with("c_loadgame") ? "" : map;
	}

	const float health = max(me->v.health, 0.0f);
	const bool is_dead = me->v.deadflag != DEAD_NO || health <= 0.0f;
	if (gSimon.health >= 0.0f && health < gSimon.health)
		Count([lost = gSimon.health - health](Numbers_t &to) { to.damage += lost; });
	if (is_dead && !gSimon.is_dead)
	{
		gDeaths[gSimon.map]++;
		Count([](Numbers_t &to) { to.deaths++; to.died_on[gSimon.map]++; });
	}
	gSimon.is_dead = is_dead;

	// Jumps to another place are not walked.
	const Vector way = me->v.origin - gSimon.place;
	const float far_away = sqrtf(way.x * way.x + way.y * way.y);
	if (gSimon.health >= 0.0f && far_away > 0.0f && far_away < 64.0f && me->v.movetype != MOVETYPE_NOCLIP)
		Count([far_away](Numbers_t &to) { to.distance += far_away; });
	gSimon.place = me->v.origin;
	gSimon.health = health;

	static double sum;
	sum += passed;
	if (now - last_look < 0.5)
		return;
	last_look = now;

	const auto weapon = HeldWeapon();
	const int ending = EndingOf(gSimon.map);
	Count([&](Numbers_t &to)
		{
			to.seconds += sum;
			if (!weapon.empty())
				to.weapons[weapon].seconds += sum;
			if (ending)
				to.endings |= 1u << ending;
		});
	sum = 0.0;

	static double last_write;
	if (now - last_write > 60.0)
	{
		last_write = now;
		Write();
	}
}

const Numbers_t &Statistics::Session() { return gSession; }
const std::vector<Statistics::Campaign_t> &Statistics::Campaigns() { return gCampaigns; }
float Statistics::Health() { return gSimon.health; }
bool Statistics::IsDead() { return gSimon.is_dead; }
const Statistics::Boss_t &Statistics::Boss() { return gBoss; }

int Statistics::DeathsHere()
{
	const auto found = gDeaths.find(gSimon.map);
	return found == gDeaths.end() ? 0 : found->second;
}

// The maps "c_ending1" to "c_ending5c"
int Statistics::EndingOf(const std::string &map)
{
	const int number = map.starts_with("c_ending") && map.size() > 8 ? map[8] - '0' : 0;
	return number >= 1 && number <= 5 ? number : 0;
}

std::string Statistics::FavoriteWeapon(const Numbers_t &numbers)
{
	const auto best = std::ranges::max_element(numbers.weapons, [](const auto &a, const auto &b)
		{
			return std::pair(a.second.kills, a.second.seconds) < std::pair(b.second.kills, b.second.seconds);
		});
	return best == numbers.weapons.end() ? "" : best->first;
}

std::string Statistics::HeldWeapon()
{
	const auto held = U::Ent::HeldItem();
	const auto me = U::Ent::Get(1);
	if (!held || !me)
		return "";
	const std::string view = U::Ent::Str(me->v.viewmodel), name = STRING(held->pev->classname);
	for (auto &&entry : U::Catalog::All())
		if (entry.custom && !view.empty() && entry.custom->view_model == view)
			return entry.name;
	if (auto entry = U::Catalog::Find(name.c_str()))
		return entry->name;
	return "";
}
