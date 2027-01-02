#pragma once

#include "fixes/patch.hpp"

struct ref_params_s;

//
// Floors in the rain, and drops on the picture, see wet_ground.cpp
//
namespace Wet
{
	extern void Register();
	extern bool Install(const Fixes::Module &client);
	extern void Reset();

	extern void Frame(const ref_params_s *view);
	extern void Draw(); // When the solid things are drawn. What the ground mirrors, for layers.cpp
	extern void BindGround(unsigned program, const float (&fog)[4]);
	extern void DrawDrops(); // Before the HUD
	extern bool IsOpen(const Vector &at); // Whether rain gets there. No if it is not known
	extern bool Ready(); // Makes the shader of the drops
}
