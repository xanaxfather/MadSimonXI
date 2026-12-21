#pragma once

//
// The save reminder: after some time without saving, Simon says so, and a hint shows
// the way to the nearest tape recorder. The hint is a trail of red smoke along the
// path, a thought of Simon's with the direction, or a compass at the top. Options on
// the Gameplay tab; "smn_save_hint" shows the hint at once.
//
namespace SaveHint
{
	extern void Register();
	extern bool Install();

	extern void Update(); // Every frame of play
	extern void Draw();   // HUD
	extern void DrawWorld();
	extern void Reset();  // Not playing
}
