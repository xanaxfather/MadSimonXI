#pragma once

struct ref_params_s;

//
// What a wall is made of, and blood that is still wet. See materials.cpp
//
namespace Shine
{
	extern void Register();
	extern void Reset();
	extern bool IsOn();

	// How a material shines: strength, sharpness, a wide part, and more of it at the edge of sight
	struct Gloss_t
	{
		float strength, power, wide, edge;
		bool operator==(const Gloss_t &) const = default;
	};
	extern const Gloss_t Plain; // As the game does it
	extern const Gloss_t &GlossOf(const char *texture);
	extern bool IsWood(const char *texture);

	extern void OnBlood(const Vector &at, const Vector &normal);
	extern int CountBlood(); // Places that are still wet
	extern bool NeedsLamps();
	extern void StartFrame(const ref_params_s *view);
	extern void AddLamp(const Vector &origin, const Vector &angles, float degrees, float reach);
	extern void DrawBlood();
	extern bool Ready(); // Makes its shader
}
