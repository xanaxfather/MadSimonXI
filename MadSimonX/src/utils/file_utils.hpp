#pragma once

#include <string>

// Utility
namespace U::File
{
	extern bool FileExists(const char *path);
	extern std::string InMod(const std::string &name); // "x.txt" in the folder of the mod
	extern std::string MapName(); // "c_start", empty in the main menu
}