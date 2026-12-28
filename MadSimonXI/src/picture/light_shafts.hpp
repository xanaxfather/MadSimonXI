#pragma once

#include "fixes/patch.hpp"

struct ref_params_s;

//
// Light and fog in the air, see light_shafts.cpp
//
namespace Air
{
	extern bool Install(const Fixes::Module &engine);
	extern void Frame(const ref_params_s *view); // Before anything else of a frame
	extern void Print();

	extern bool HasBeams();
	extern float Covers(const Vector &origin);

	// Lights of this frame: one that shines to all sides, and one with a cone
	extern void Add(const Vector &origin, const Vector &color, float reach, float core);
	extern void AddBeam(const Vector &origin, const Vector &angles, const Vector &color, float degrees, float reach);
}
