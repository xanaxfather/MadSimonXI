#pragma once

#include <string>

// The unlocked items and modes, in cryoffear/scriptsettings.dat
namespace Unlocks
{
	// All of them until Restore(). The own ones wait in a file next to it.
	extern bool OpenAll(std::wstring &error);
	extern bool HasSession();
	extern bool Restore(std::wstring &error);

	// None at all. Keeps a copy.
	extern bool Clear(std::wstring &error);
}
