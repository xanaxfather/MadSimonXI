#pragma once

#include <string>
#include <vector>

#include "core/global.hpp"

//
// Console commands that create, find and change entities.
//

namespace EntCmds
{
	extern void Register();

	// What has been spawned before, the last one first. Names of the catalog.
	extern const std::vector<std::string> &Recent();

	// A place on the floor where the player looks, not half inside of a wall
	extern Vector FindSpawnSpot();
}
