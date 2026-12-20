#include "settings.hpp"

#include <fstream>
#include <map>
#include <string>
#include <vector>

struct Setting_t
{
	cvar_t *cvar;
	float saved, normal;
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

float Settings::NormalOf(const cvar_t *cvar)
{
	for (auto &&setting : gSettings)
		if (setting.cvar == cvar)
			return setting.normal;
	return cvar->value;
}

void Settings::Update()
{
	bool has_changed = false;

	for (auto &setting : gSettings)
	{
		has_changed |= setting.saved != setting.cvar->value;
		setting.saved = setting.cvar->value;
	}

	if (!has_changed)
		return;

	std::ofstream file(Path());
	for (const auto &setting : gSettings)
		file << setting.cvar->name << " " << setting.saved << "\n";
}
