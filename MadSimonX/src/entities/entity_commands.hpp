#pragma once

#include <string>
#include <vector>

//
// Console commands that create, find and change entities.
//

namespace EntCmds
{
	extern void Register();

	// What has been spawned before, the last one first. Names of the catalog.
	extern const std::vector<std::string> &Recent();
}
