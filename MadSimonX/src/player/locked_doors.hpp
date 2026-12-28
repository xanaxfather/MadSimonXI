#pragma once

//
// Doors that Simon found locked are remembered. When he looks at one again, he says
// so in his line of messages, until it is unlocked. Kept in madsimon_doors.txt, not
// in the save games.
//
namespace LockedDoors
{
	extern bool Install();
	extern void Update(); // Every frame of play
}
