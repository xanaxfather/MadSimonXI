#pragma once

//
// smn_report: everything that helps to find a bug in one file, cryoffear\bugreports\*.zip.
// The names of the player, of the computer and of others are made unreadable in it.
//

namespace Report
{
	extern void Register();
	extern void Frame(); // Says when it is done
	extern void Draw();
}
