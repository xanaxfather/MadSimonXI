#pragma once

struct ref_params_s;

//
// How the world looks: the light, the water, the corners and the grain.
//
namespace Picture
{
	extern void Register();
	extern bool Install();

	extern bool HasBetterLight();

	// After the camera is set. The flashlight has its place then.
	extern void BounceLight(const ref_params_s *view);

	// The world is drawn, and nothing transparent is there yet.
	extern void DrawOcclusion();

	// Water, before anything transparent
	extern void DrawWaterFirst();

	// Where the game draws it. False if the game has to do it by itself.
	extern bool DrawWater();

	// Film grain
	extern bool InstallGrain();
}
