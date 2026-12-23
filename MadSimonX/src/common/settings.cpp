#include "settings.hpp"

#include <fstream>
#include <map>
#include <string>
#include <vector>

struct Setting_t
{
	cvar_t *cvar;
	float saved, normal;
	float own = 0.0f, lent = 0.0f;
	bool is_lent = false;
};

static std::vector<Setting_t> gSettings;

static std::string Path()
{
	return std::string(G::Engine.pfnGetGameDirectory()) + "\\madsimon_settings.txt";
}

// The engine keeps the pointers, so the texts have to stay.
static std::map<std::string, std::string> &Values()
{
	static std::map<std::string, std::string> values = []
	{
		std::map<std::string, std::string> result;
		std::ifstream file(Path());
		std::string name;
		float value;

		while (file >> name >> value)
			result[name] = std::to_string(value);

		return result;
	}();

	return values;
}

cvar_t *Settings::Register(const char *name, const char *value)
{
	auto it = Values().find(name);
	auto cvar = G::Engine.pfnRegisterVariable(const_cast<char *>(name),
		const_cast<char *>(it != Values().end() ? it->second.c_str() : value), 0);

	if (cvar)
		gSettings.push_back({ cvar, cvar->value, static_cast<float>(atof(value)) });

	return cvar;
}

void Settings::Each(void(*func)(const char *, float, float, void *), void *param)
{
	for (const auto &setting : gSettings)
		func(setting.cvar->name, setting.cvar->value, setting.normal, param);
}

float Settings::NormalOf(const cvar_t *cvar)
{
	for (auto &&setting : gSettings)
		if (setting.cvar == cvar)
			return setting.normal;
	return cvar->value;
}

void Settings::Lend(const char *name, float value)
{
	for (const auto &setting : gSettings)
		if (!strcmp(setting.cvar->name, name) && setting.cvar->value < value)
			return Borrow(name, value);
}

void Settings::Borrow(const char *name, float value)
{
	for (auto &setting : gSettings)
	{
		if (strcmp(setting.cvar->name, name) || setting.cvar->value == value)
			continue;

		setting.own = setting.cvar->value;
		setting.lent = value;
		setting.is_lent = true;
		G::Engine.Cvar_SetValue(setting.cvar->name, value);
	}
}

// What belongs into the file. A lent value that was changed since then is the player's own.
static float ToSave(Setting_t &setting)
{
	setting.is_lent = setting.is_lent && setting.cvar->value == setting.lent;
	return setting.is_lent ? setting.own : setting.cvar->value;
}

void Settings::Update()
{
	bool has_changed = false;

	for (auto &setting : gSettings)
	{
		const float value = ToSave(setting);
		has_changed |= setting.saved != value;
		setting.saved = value;
	}

	if (!has_changed)
		return;

	std::ofstream file(Path());
	for (const auto &setting : gSettings)
		file << setting.cvar->name << " " << setting.saved << "\n";
}
