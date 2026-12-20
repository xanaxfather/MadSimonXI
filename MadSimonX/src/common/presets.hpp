#pragma once

#include <string>

// Keeps all cheats and options at once, under a name. One file for each in
// cryoffear/madsimon_presets
namespace Presets
{
	constexpr int Count = 8;

	struct Info_t
	{
		std::string name;
		bool is_used = false;
		int changes = 0; // How many options were not normal
	};

	extern void Register();

	// Counted from 0.
	extern const Info_t &Get(int slot);
	extern void Save(int slot);
	extern void Load(int slot);
	extern void Delete(int slot);
	extern void Rename(int slot, const std::string &name);
}
