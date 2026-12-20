#pragma once

#include <Windows.h>

// In-game menu, works with both mouse and keyboard.
namespace Menu
{
	extern void Register();

	extern void Draw();
	bool UnlockScreen();
	void DrawUnlocks();
	bool UnlockInput(UINT msg, WPARAM key, LPARAM pos);
	extern void Close();
	extern bool IsOpen();

	// Returns 'true' if the message belongs to the menu and the game must not see it.
	extern bool ProcessInput(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
}
