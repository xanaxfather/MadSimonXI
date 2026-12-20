#pragma once

#include "blood.hpp"

// What the files of this folder share with each other.
namespace Blood
{
	extern bool IsOn();
	extern bool IsMelee(const char *classname);

	// Of what the player on this computer holds.
	extern int StageOf(const char *model, bool is_left);

	// For the player on this computer. Says if there was something to clean.
	extern bool IsDirty(const char *classname, bool &held);

	extern bool InstallPictures();
	extern bool InstallButton();
}
