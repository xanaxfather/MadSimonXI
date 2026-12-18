#pragma once

#include "core/global.hpp"

//
// Variables that keep their value. The engine reads its config before ours
// exist, so they have a file of their own: madsimon_settings.txt
//
namespace Settings
{
	extern cvar_t *Register(const char *name, const char *value);

	// Every frame. Saves when something has changed.
	extern void Update();
}
