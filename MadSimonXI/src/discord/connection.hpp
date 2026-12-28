#pragma once

#include <string>

//
// Talks to the Discord app on this computer through its named pipe, on a thread of
// its own, so the game never waits for it. See Marquee's discord.rs, which this follows.
//
namespace Discord
{
	enum State_t
	{
		STATE_OFF,
		STATE_NOT_RUNNING,
		STATE_CONNECTED,
		STATE_REFUSED,
	};

	// JSON of the activity. Empty takes it off the profile and closes the connection.
	extern void Show(const std::string &activity);
	extern State_t State();
	extern std::string User(); // Whose profile it is
	extern std::string Problem(); // What Discord has said
	extern std::string Confirmed(); // Both lines, as Discord has answered them

	// Pictures that the application has, uploaded in Discord's developer portal
	extern bool KnowsPictures();
	extern bool HasPicture(const std::string &name);
	extern std::string Name(); // Of the application, empty until Discord has answered
	extern std::string Icon(); // Its address

	extern std::string Quote(const std::string &text); // For JSON, from the letters of Windows
}
