#pragma once

#include "fixes/patch.hpp"

struct ref_params_s;

//
// Simon's own footsteps. The game plays one of four recordings in the middle of the
// head, equally in a tunnel and in a forest. Here they are mixed from several parts,
// and thrown back by the walls that are really there.
//
namespace Steps
{
	extern bool Install(const Fixes::Module &engine);

	// True if the step is played here, and the game must not play it as well.
	extern bool Play(const char *name, float volume);

	extern void Frame(const ref_params_s *view);

	// The room around Simon
	struct Space_t
	{
		float meters = 0.0f, openness = 1.0f; // How far away the walls are, and how much is sky
		bool is_under_water = false;

		struct { float meters, side; } walls[13]; // The nearest first. The side is 1 at the right.
		size_t count = 0;
	};

	extern const Space_t &Space();
	extern void Reset();
	extern void Print();
}
