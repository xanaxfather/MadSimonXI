#pragma once

//
// When a frame starts. The game reads the mouse at the start of one and then draws, so
// everything that waits after that is delay between the hand and the picture.
//
namespace Pace
{
	extern void Register();

	// From the vertical sync: how long one picture should stay, and whether the screen
	// really holds the frames back. In seconds.
	extern void SetGoal(double goal, bool is_held);
	extern double Goal();

	// The game reads the mouse now. The limit of frames is behind it then.
	extern void ReadsMouse();

	// After the change to the next picture
	extern void AfterSwap(bool is_game);

	// Milliseconds between two pictures, and from the mouse to the picture. The last one
	// is only known while somebody asks for it.
	extern float FrameTime();
	extern float Delay();
	extern void PrintState(); // For smn_frame_times
}
