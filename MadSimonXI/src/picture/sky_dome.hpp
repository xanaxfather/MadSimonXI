#pragma once

#include "core/global.hpp"

struct model_s;

//
// The clouds of the game are on the inside of a ball, see sky_dome.cpp
//
namespace SkyDome
{
	extern void Register();
	extern void Reset(); // The map is gone
	extern void Seen(const model_s *model, const studiohdr_t *header); // Before it is drawn
}
