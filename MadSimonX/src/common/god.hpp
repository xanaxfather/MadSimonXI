#pragma once

//
// God mode that nothing gets through: the kill moves of monsters miss, saws don't
// cut, and any other death is refused. A ladder no longer turns it off. Killing
// oneself still works. Off, the game is as it was.
//
namespace God
{
	extern bool Install();
	extern void Update();  // Every frame of play
	extern void Wanted(bool is_on); // From the "god" command
}
