#pragma once

#include "core/global.hpp"

struct model_s;
struct cl_entity_s;

//
// The clouds of the game are on the inside of a ball, see sky_dome.cpp
//
namespace SkyDome
{
	extern void Register();
	extern void Reset(); // The map is gone
	extern void Seen(const cl_entity_s *entity, const model_s *model, const studiohdr_t *header); // Before it is drawn
	extern float Flash(); // How bright the lightning makes the sky, 0 to 1
}
