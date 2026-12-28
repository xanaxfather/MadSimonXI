#pragma once

//
// Whether the settings of the graphics card decide about vertical sync instead of the game. With
// "on" there, a picture that comes a moment too late waits for a whole refresh.
//
namespace Sync
{
	enum State_t { UNKNOWN, FREE, FORCED_ON, FORCED_OFF };

	extern void Register();

	// Every frame, before the pace is set. True while it needs frames without sync, for a moment
	extern bool Look(float rate, bool can_look);
	extern void SetOff(bool is_off); // The screen does not hold the frames back, although it should
	extern State_t State();
	extern const char *Describe();
	extern void Draw(); // Says so, once
}
