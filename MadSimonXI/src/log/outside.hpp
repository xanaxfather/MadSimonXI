#pragma once

#include "black_box.hpp"

//
// Some crashes give the game no chance to say anything: Windows ends it at once when its memory is
// damaged, and nothing of ours is left when it crashes while it is closed. So a small process waits for
// the end of the game, looks how it ended, and writes the report if the game could not.
//
// What it needs for that lies in memory that both of them share.
//

namespace Outside
{
	struct State_t
	{
		char map[64];
		float place[3], angles[2];
		float health;
		float seconds; // Of the map
		int width, height;
		bool is_playing;
	};

	struct Note_t
	{
		DWORD time;
		char text[120];
	};

	struct Shared_t
	{
		DWORD size; // Of this, so that two builds never misread each other
		volatile LONG has_report, is_closing;
		DWORD start;
		State_t state;
		Note_t notes[16];
		unsigned note_count;
		char console[6000]; // A ring
		unsigned console_at;
		char card[256], processor[64], windows[64], user[64];
		char folder[MAX_PATH]; // For the reports
		char session[MAX_PATH]; // The session log
		char report[MAX_PATH]; // The one that was written
		BlackBox::Box_t box;
	};

	extern Shared_t &Shared();
	extern const char *Version(); // With the number of the build, as tools/install.sh keeps its files
	extern bool Start(); // Once, when the game starts
}
