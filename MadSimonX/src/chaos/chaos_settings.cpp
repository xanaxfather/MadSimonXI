#include "chaos_internal.hpp"

#include <algorithm>
#include <fstream>
#include <set>
#include <sstream>

using namespace Chaos;

// Settings

cvar_t *gEnabled;
cvar_t *gGrace;
cvar_t *gGraceTime;
cvar_t *gInterval;
cvar_t *gLength;
cvar_t *gMaxActive;
cvar_t *gJitter;
cvar_t *gBurst;
cvar_t *gRamp;
cvar_t *gMix;
cvar_t *gFlashing;
cvar_t *gCue;
cvar_t *gBanner;
cvar_t *gList;
cvar_t *gChaosLethal;
cvar_t *gChaosLeave;
cvar_t *gChaosMonsters;

std::set<std::string> gDisabled; // Events that were turned off

// Saved between the games. Chaos itself always starts turned off.
static const std::vector<cvar_t **> c_saved = { &gGrace, &gGraceTime, &gInterval, &gLength, &gMaxActive, &gJitter, &gBurst, &gRamp, &gMix,
	&gFlashing, &gCue, &gBanner, &gList, &gChaosLethal, &gChaosLeave, &gChaosMonsters };

// How often the events of a category are picked.
int gOften[MaxCategories]; // -1 is rarely, 1 is often

static std::string SettingsPath()
{
	return std::string(G::Engine.pfnGetGameDirectory()) + "\\madsimon_chaos.txt";
}

static std::string DescribeSettings()
{
	std::ostringstream out;

	for (auto var : c_saved)
		out << (*var)->name << ' ' << (*var)->value << '\n';
	for (auto &&id : gDisabled)
		out << "off " << id << '\n';
	for (int i = 0; i < MaxCategories; i++)
	{
		if (gOften[i])
			out << "often_" << i << ' ' << gOften[i] << '\n';
	}

	return out.str();
}

static std::string gSavedSettings;

void LoadSettings()
{
	std::ifstream file(SettingsPath());
	std::string key, value;

	while (file >> key >> value)
	{
		if (key == "off")
			gDisabled.insert(value);
		if (key.starts_with("often_"))
			gOften[std::clamp(atoi(key.c_str() + 6), 0, MaxCategories - 1)] = std::clamp(atoi(value.c_str()), -1, 1);

		for (auto var : c_saved)
		{
			if (key == (*var)->name)
				G::Engine.Cvar_SetValue((*var)->name, static_cast<float>(atof(value.c_str())));
		}
	}

	gSavedSettings = DescribeSettings();
}

void SaveSettings()
{
	const std::string now = DescribeSettings();
	if (now == gSavedSettings)
		return;

	gSavedSettings = now;
	std::ofstream(SettingsPath()) << now;
}

// Events

std::vector<Event_t> &Chaos::Events()
{
	static std::vector<Event_t> s_events;
	return s_events;
}

const std::vector<Category_t> &Chaos::Categories()
{
	static const std::vector<Category_t> c_categories =
	{
		{ "Screen effects", "Changes the picture: mirrors, old film, drawings and more." },
		{ "Camera", "Turns, moves and zooms the camera." },
		{ "Lighting", "Blackouts, colors, fog, disco lights and storms." },
		{ "Movement and time", "Controls, gravity, speed and the flow of time." },
		{ "Monsters", "Ambushes, and strange things that happen to monsters." },
		{ "Weapons", "Odd bullets, recoil and ammo." },
		{ "Health", "Helps or hurts you." },
		{ "World", "Earthquakes, explosions and weather." },
		{ "Visitors and things", "Objects, strangers and crowds that should not be here." },
		{ "Scares and tricks", "Visions, messages and bad jokes." },
		{ "Sounds", "Noises from nowhere, and sounds that went wrong." },
		{ "Broken game", "Looks like something broke for good. All of it comes back." },
		{ "Chaos itself", "Votes, double events and a faster timer." },
	};

	return c_categories;
}

const std::vector<Entry_t> &Chaos::Entries()
{
	static std::vector<Entry_t> s_entries;

	if (s_entries.empty())
	{
		for (auto &&e : Events())
		{
			std::string help;
			for (auto name : e.variants)
				help += (help.empty() ? "" : ", ") + std::string(name);

			s_entries.push_back({ e.id, e.name, e.category, true, help.empty() ? "Always the same." : help + "." });
		}
	}

	for (auto &&entry : s_entries)
		entry.is_on = !gDisabled.contains(entry.id);

	return s_entries;
}

void Chaos::SetEntry(size_t index, bool is_on)
{
	const std::string id = Events()[index].id;

	if (is_on)
		gDisabled.erase(id);
	else
		gDisabled.insert(id);
}

void Chaos::SetCategory(int category, bool is_on)
{
	for (size_t i = 0; i < Events().size(); i++)
	{
		if (category < 0 || Events()[i].category == category)
			SetEntry(i, is_on);
	}
}

int Chaos::HowOften(int category)
{
	return gOften[category];
}

void Chaos::SetHowOften(int category, int often)
{
	gOften[category] = std::clamp(often, -1, 1);
}
