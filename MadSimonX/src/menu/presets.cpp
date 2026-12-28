#include "presets.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <vector>

#include "common/settings.hpp"
#include "common/ui.hpp"
#include "core/global.hpp"
#include "utils/ent_utils.hpp"

struct Preset_t
{
	Presets::Info_t info;
	std::vector<std::pair<std::string, float>> values;
};

static Preset_t gPresets[Presets::Count];
static std::map<std::string, float> gNormal; // What everything is without a change

// Cheats that are no variables
static const char *const c_commands[] = { "god", "noclip", "notarget" };

static bool IsOn(const std::string &command)
{
	auto me = U::Ent::Get(1);
	if (!me)
		return false;
	return command == "god" ? me->v.flags & FL_GODMODE : command == "notarget" ? me->v.flags & FL_NOTARGET : me->v.movetype == MOVETYPE_NOCLIP;
}

// Keys and the look of the menu belong to the player, not to a way to play.
static bool IsKept(const std::string &name)
{
	static const char *const c_others[] = { "smn_menu_", "smn_bind_", "smn_info_key", "smn_showinfo", "smn_vsync", "smn_active_cheats",
		"smn_freecam", "smn_photo", "smn_freeze_time", "smn_eventlog_filter" };

	if (name == "smn_freecam_speed")
		return true;
	return name.starts_with("smn_") && std::none_of(std::begin(c_others), std::end(c_others), [&](auto other) { return name.starts_with(other); });
}

// Calls it for each of our variables.
template <typename Func_t>
static void ForAll(Func_t func)
{
	for (auto cvar = G::Engine.GetFirstCvarPtr(); cvar; cvar = cvar->next)
		if (cvar->name && IsKept(cvar->name))
			func(cvar);
}

static std::filesystem::path PathOf(int slot)
{
	return std::filesystem::path(G::Engine.pfnGetGameDirectory()) / "madsimon_presets" / (std::to_string(slot + 1) + ".txt");
}

static std::string DefaultName(int slot)
{
	return "Preset " + std::to_string(slot + 1);
}

static void CountChanges(Preset_t &preset)
{
	preset.info.changes = static_cast<int>(std::count_if(preset.values.begin(), preset.values.end(), [](auto &&value)
		{
			auto it = gNormal.find(value.first);
			return value.second != (it != gNormal.end() ? it->second : 0.0f);
		}));
}

static void Read(int slot)
{
	auto &&preset = gPresets[slot];
	preset = {};
	preset.info.name = DefaultName(slot);

	std::ifstream file(PathOf(slot));
	std::string line;
	if (!file || !std::getline(file, line))
		return;

	if (!line.empty())
		preset.info.name = line.substr(0, 24);
	preset.info.is_used = true;

	std::string name;
	float value;
	while (file >> name >> value)
		preset.values.push_back({ name, value });
	CountChanges(preset);
}

static void Write(int slot)
{
	std::error_code error;
	std::filesystem::create_directories(PathOf(slot).parent_path(), error);

	auto &&preset = gPresets[slot];
	std::ofstream file(PathOf(slot));
	file << preset.info.name << "\n";
	for (auto &&[name, value] : preset.values)
		file << name << " " << value << "\n";

	if (!file)
		G::Engine.Con_Printf("The preset could not be written.\n");
}

const Presets::Info_t &Presets::Get(int slot)
{
	return gPresets[std::clamp(slot, 0, Count - 1)].info;
}

void Presets::Save(int slot)
{
	auto &&preset = gPresets[slot];
	preset.values.clear();
	preset.info.is_used = true;

	ForAll([&](cvar_t *cvar) { preset.values.push_back({ cvar->name, cvar->value }); });
	for (auto command : c_commands)
		preset.values.push_back({ command, IsOn(command) ? 1.0f : 0.0f });

	CountChanges(preset);
	Write(slot);
	G::Engine.Con_Printf("%s has been saved.\n", preset.info.name.c_str());
}

void Presets::Load(int slot)
{
	auto &&preset = gPresets[slot];
	if (!preset.info.is_used)
	{
		G::Engine.Con_Printf("%s is empty.\n", preset.info.name.c_str());
		return;
	}

	// Whatever is newer than the preset is off in it.
	std::map<std::string, float> wanted = gNormal;
	for (auto &&[name, value] : preset.values)
		wanted[name] = value;

	for (auto command : c_commands)
	{
		if ((wanted[command] > 0.0f) != IsOn(command))
			Ui::Run(command);
	}

	ForAll([&](cvar_t *cvar)
		{
			auto it = wanted.find(cvar->name);
			if (it != wanted.end() && it->second != cvar->value)
				G::Engine.Cvar_SetValue(const_cast<char *>(cvar->name), it->second);
		});

	G::Engine.Con_Printf("%s has been loaded.\n", preset.info.name.c_str());
}

void Presets::Delete(int slot)
{
	std::error_code error;
	std::filesystem::remove(PathOf(slot), error);
	Read(slot);
}

void Presets::Rename(int slot, const std::string &name)
{
	auto &&preset = gPresets[slot];
	const size_t start = name.find_first_not_of(' ');
	preset.info.name = start == std::string::npos ? DefaultName(slot) : name.substr(start, 24);

	if (preset.info.is_used)
		Write(slot);
}

static int SlotOfCommand()
{
	const int slot = atoi(G::Engine.Cmd_Argv(1));
	if (slot >= 1 && slot <= Presets::Count)
		return slot - 1;

	G::Engine.Con_Printf("Syntax: %s <1-%d>\n", G::Engine.Cmd_Argv(0), Presets::Count);
	return -1;
}

void Presets::Register()
{
	// Saved settings are loaded already, so a variable does not say by
	// itself what is normal.
	ForAll([](cvar_t *cvar) { gNormal[cvar->name] = Settings::NormalOf(cvar); });

	for (int i = 0; i < Count; i++)
		Read(i);

	G::Engine.pfnAddCommand("smn_preset_save", [] { if (const int slot = SlotOfCommand(); slot >= 0) Save(slot); });
	G::Engine.pfnAddCommand("smn_preset_load", [] { if (const int slot = SlotOfCommand(); slot >= 0) Load(slot); });
}
