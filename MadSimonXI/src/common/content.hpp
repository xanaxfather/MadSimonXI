#pragma once

#include <string>
#include <vector>

//
// Everything that players add themselves: packs, sounds, outfits, items and entities.
//
namespace Content
{
	extern void Register();
	extern void Reload(); // Looks at all files again, without a new start of the game
	extern void OpenFolder(const std::string &name); // In the Explorer, from the folder of the game
	extern std::vector<std::string> Problems();
}
