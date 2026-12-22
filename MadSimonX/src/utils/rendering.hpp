#pragma once

#include <Windows.h>

// Utility
namespace U::Draw
{
	extern void Area(int x, int y, int w, int h, BYTE r, BYTE g, BYTE b, BYTE a);
	extern void SimpleBox(int x, int y, int w, int h, int linewidth, BYTE r, BYTE g, BYTE b, byte a);
	extern void OnNewSize(); // The screen has another one now.
	extern int ScreenWidth();
	extern int ScreenHeight();

	// Returns 'false' if the point is off the screen.
	extern bool ToScreen(const float *origin, float *screen);

	extern void HealthBar(int x, int y, float health, float maxhealth);
}