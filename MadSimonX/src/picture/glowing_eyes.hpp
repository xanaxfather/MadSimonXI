#pragma once

#include "core/global.hpp"

struct cl_entity_s;
struct model_s;
struct ref_params_s;

//
// The eyes of monsters in the light of a flashlight, see glowing_eyes.cpp
//
namespace Eyes
{
	extern void Register();
	extern void Reset(); // The models of the last map are gone
	extern bool IsUsed();

	extern void StartFrame(const ref_params_s *view);
	extern void AddLamp(const Vector &origin, const Vector &angles, float degrees, float reach);
	extern void Seen(const cl_entity_s *entity, const model_s *model, const studiohdr_t *header, const float (*bones)[3][4]);
	extern void DrawWorld();
}
