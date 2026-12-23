#pragma once

#include "core/global.hpp"

//
// Variables that keep their value. The engine reads its config before ours
// exist, so they have a file of their own: madsimon_settings.txt
//
namespace Settings
{
	extern cvar_t *Register(const char *name, const char *value);

	// Raises an option until the game closes. The file keeps the player's own value.
	extern void Lend(const char *name, float value);

	// The same up or down. Any later change is the player's own.
	extern void Borrow(const char *name, float value);

	// What it is without a change of the player. Others are as they were registered.
	extern float NormalOf(const cvar_t *cvar);

	// Uses no memory of its own, so a crash report can ask, too.
	extern void Each(void(*func)(const char *name, float value, float normal, void *param), void *param);

	// Every frame. Saves when something has changed.
	extern void Update();
}
