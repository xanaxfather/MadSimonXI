#pragma once

#include "fixes/patch.hpp"

struct ref_params_s;

//
// How the place changes every sound: walls between it and Simon take the high part away,
// and the room around him answers. The engine only knows how far away something is.
//
namespace Acoustics
{
	extern void Register();
	extern bool Install(const Fixes::Module &engine);

	extern void Frame(const ref_params_s *view);
	extern void OnStart(); // Of a sound
	extern void Reset();
	extern void Print();

	extern bool HasEcho();
	extern bool IsRinging(); // Something is still to be heard
	extern bool ReplacesRoom(); // The engine's own room effect stays out then

	// What the room sends back, for the next "count" samples
	extern void Mix(float *left, float *right, int count);

	// Shots do not go through the engine. This is the file that was played.
	extern void Shot(const char *path);
}
