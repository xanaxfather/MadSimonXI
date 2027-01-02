#pragma once

#include <string>

#include "fixes/patch.hpp"

//
// Looks for bugs while the game runs, once in a second, and writes them into the session log together
// with the last minute. Each one only once in a map, so nothing here fills the log.
//

namespace Problems
{
	extern bool Install(const Fixes::Module &engine); // The warnings that the game only shows its developers
	extern void Look(float average); // Of the last second, in milliseconds
	extern void Report(const char *what, const std::string &text, bool has_box = true); // "what" is for only once in a map
}
