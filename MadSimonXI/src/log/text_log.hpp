#pragma once

#include <functional>
#include <string>

//
// Text files that are written in the background. Opening a file takes a moment, longer with a
// virus scanner, and the game should not wait for a log about how smooth it runs.
//
namespace TextLog
{
	extern void Append(const char *name, const std::string &text); // In the folder of the mod
	extern void Later(std::function<void()> work); // Something slow for the same thread
	extern void Flush(); // Now, on this thread. For the end of the game and crashes

	// The first line of a session. Deletes the file before if it has become too big
	extern std::string Begin(const char *name, unsigned most_bytes);
}
