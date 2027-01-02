#pragma once

#include <string>

//
// Everything that is known about the things nearby: how they are drawn, what they play, who owns
// them. Bugs like a lamp beside the hand or a body that vanishes can only be seen in that.
//

namespace Details
{
	extern bool IsGuest(); // Of somebody else's co-op game, or a recording: only what is seen is known
	extern bool IsSent(int index); // To this picture
	extern std::string Everything();
}
