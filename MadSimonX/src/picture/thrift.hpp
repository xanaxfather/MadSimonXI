#pragma once

//
// Saves work when the graphics card cannot keep up: the soft effects look at fewer points, and
// the oversized picture gets smaller. All of it comes back when there is time again.
//
namespace Thrift
{
	extern void Register();
	extern bool IsOn();
	extern void Update(bool is_game); // Every frame
	extern void Pause(bool on); // While the presets are measured

	extern float Saving(); // From 0, nothing, to 1

	// So many steps of an effect
	extern int Steps(int all, int least);
}
