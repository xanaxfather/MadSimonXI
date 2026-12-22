#pragma once

#include <Windows.h>

//
// The mouse as it is: what the sensor counted, without the pointer of Windows, its speed
// and its acceleration. The game takes the way that the pointer went otherwise.
//
namespace RawInput
{
	// Our menu needs the messages too, so they come whether the option is on or not.
	extern bool Listen(HWND window, bool enable);

	extern bool IsOn();

	extern void Process(UINT msg, WPARAM wParam, LPARAM lParam);

	// Right before the game turns the head, and after it
	extern void Move();
	extern void AfterMove();
}
