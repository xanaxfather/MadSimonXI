#pragma once

#include "items/custom_items.hpp"

namespace Items
{
	// Says in the console what is wrong with the files that it leaves out.
	extern std::vector<Item_t> ReadFiles();
	extern std::string FromScript(const std::string &path, const std::string &name);
}
