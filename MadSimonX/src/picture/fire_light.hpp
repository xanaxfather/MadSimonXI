#pragma once

#include "fixes/patch.hpp"

struct ref_params_s;
struct cl_entity_s;

//
// The light of shots and of fire, see fire_light.cpp
//
namespace Flames
{
	extern void Register();
	extern bool Install(const Fixes::Module &client);
	extern void Frame(const ref_params_s *view);
	extern void CreateEntities();
	extern void Print();

	// The two things that fire is made of: pictures of the engine, and particles
	extern bool IsFire(const cl_entity_s *sprite);
	extern bool IsFire(const void *system);
	extern void Seen(const Vector &origin, float size);
	extern void SeenParticles(const void *system);
	extern bool DrawBetween(cl_entity_s *sprite, void(__cdecl *draw)(cl_entity_s *));
}
