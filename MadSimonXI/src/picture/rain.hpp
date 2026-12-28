#pragma once

#include "fixes/patch.hpp"

//
// Rain and flakes that look right from every side, see rain.cpp
//
namespace Rain
{
	extern void Register();
	extern bool Install(const Fixes::Module &client);
	extern bool IsOn();

	// Between these two. The colors go from 0 to 1.
	extern void Begin(float red, float green, float blue, bool is_glowing = false);
	extern void Streak(const Vector &head, const Vector &velocity, float length, float strength);
	extern void Flake(const Vector &at, float size, float strength);
	extern void End();

	extern bool IsBehind(const Vector &at, float by); // Only valid between Begin and End
	extern float Light(); // How bright a drop is here
}
