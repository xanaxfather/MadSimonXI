#pragma once

#include "world.hpp"

#include "common/settings.hpp"
#include "fixes/patch.hpp"

namespace World
{
	using Fixes::Member;

	// A setting of these pages, it knows what it is when it is off.
	struct Option_t
	{
		cvar_t *cvar = nullptr;

		bool On() const { return cvar && cvar->value > 0.0f; }
		float Value() const { return cvar ? cvar->value : 0.0f; }
		void Set(float value) const;
	};

	// Looks are kept for the next time, anything that would surprise is not.
	extern Option_t MakeOption(const char *name, const char *normal, bool is_kept = true);

	// barriers.cpp
	extern void RegisterLevel();
	extern bool InstallLevel();
	extern void UpdateLevel();

	// coop_scenes.cpp
	extern bool InstallCoopScenes();

	// maps.cpp
	extern void RegisterMaps();
	extern void ResetMaps();
}
