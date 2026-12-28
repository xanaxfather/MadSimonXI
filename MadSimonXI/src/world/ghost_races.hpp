#pragma once

#include <string>

struct ref_params_s;

//
// Races against the own best run through a map, see ghost_races.cpp
//
namespace Ghost
{
	extern void Register();
	extern void OnMapStart();
	extern void OnMapEnd();
	extern void OnRestore();
	extern void Frame(const ref_params_s *view);
	extern void Spoil(); // Something happened that does not count, such as a jump to a saved place
	extern void CreateEntities();
	extern void DrawHud();

	extern std::string Lines();
	extern bool ReadLine(const std::string &key, int first, int second, const std::string &rest);
}
