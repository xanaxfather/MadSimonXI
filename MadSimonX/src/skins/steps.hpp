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
	extern void Reset();
	extern void Print();
}
