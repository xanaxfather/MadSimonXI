#pragma once

#include <string>
#include <vector>

struct Save_t
{
	std::string name; // For "load", such as cofsave1
	std::string map;
	std::wstring place, slot, when;
	std::wstring picture; // Empty when there is none
	unsigned long long time = 0;
};

namespace Saves
{
	// The newest ones first, five at most.
	extern std::vector<Save_t> Find();

	// For a player who has not saved yet
	extern std::wstring AnyPicture();
}
