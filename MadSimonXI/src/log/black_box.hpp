#pragma once

#include <string>

#include <Windows.h>

//
// The last minute of the game: where Simon and everything around him was, which keys were held,
// what was heard and fired. It is written into a file when something goes wrong, as the cause of
// a bug is mostly over before anybody notices it.
//
// It lies in memory that another process shares, see outside.hpp, so it survives every crash.
// No pointers in here for that reason, and nothing is allocated while the game runs.
//

namespace BlackBox
{
	constexpr int SAMPLES = 600;	// Ten in a second
	constexpr int THINGS = 14;		// The closest ones
	constexpr int NAMES = 256;
	constexpr int EVENTS = 640;

	struct Thing_t
	{
		short name, sequence, health;
		short at[3], yaw;
		BYTE frame, mode, amount, effects, movetype, flags;
	};

	struct Sample_t
	{
		DWORD time;
		float at[3], pitch, yaw, speed, worst; // The longest frame since the one before
		short health;
		WORD buttons;
		BYTE fade, count;
		Thing_t things[THINGS];
	};

	struct Name_t
	{
		int index, serial;
		char text[72];
	};

	struct Event_t
	{
		DWORD time;
		char text[100];
	};

	struct Box_t
	{
		unsigned sample_count, name_count, event_count;
		Sample_t samples[SAMPLES];
		Name_t names[NAMES];
		Event_t events[EVENTS];
	};

	extern void Register();
	extern void Update(); // Every frame of play
	extern void Frame(); // Every frame, also in the main menu
	extern void OnButtons(unsigned buttons);
	extern void Event(const char *format, ...); // Costs next to nothing, for things that are too many for the session log
	extern void OnSound(int entity, const char *name);

	// Writes the file a moment later, so that it also has what comes next. Returns its name, or nothing if
	// there was one just before.
	extern std::string Request(const char *reason, bool is_important = false);
	extern void Finish(); // The game is closed

	// For both processes: all of it as a text
	extern std::string Describe(const Box_t &box, DWORD now);
}
