#pragma once

#include <string>
#include <vector>

struct ref_params_s;

//
// How the world looks: the light, the water, the corners and the grain.
//
namespace Picture
{
	extern void Register();
	extern bool Install();

	extern bool HasBetterLight();

	// The picture of the game behind a menu, blurred like through frosted glass
	extern bool MakeFrost();
	extern void BindFrost();
	// What the graphics card needs for an effect, for smn_picture_times. Not one within another.
	class Cost
	{
	public:
		explicit Cost(const char *name);
		~Cost();
	private:
		const char *mName, *mOuter;
	};

	extern void KeepDepth(bool on);

	// The same numbers all the time, for whoever needs them. They are some frames old.
	struct Costs_t
	{
		struct Part_t { std::string name; float ms; };
		int number = 0; // Counts up with every frame that was measured
		float gpu = 0.0f, cpu = 0.0f, wait = 0.0f;
		std::vector<Part_t> parts;
	};
	extern const Costs_t &Costs();
	extern void StartFrame(bool is_wanted); // Around everything between two pictures
	extern void BeginWork(); // The limit of frames has let it through
	extern void EndFrame();
	extern void ReadyPrograms(); // The shaders that a map does not need at once

	// After the camera is set. The flashlight has its place then.
	extern void BounceLight(const ref_params_s *view);

	// Before the world is drawn
	extern void StartWorld();

	// The world is drawn, and nothing transparent is there yet.
	extern void DrawGround(); // The dark corners and the wet ground, as far as they are ready
	extern void DrawOcclusion();
	extern void DrawOcclusionView(); // Nothing but that, for smn_occlusion_view

	// Water, before anything transparent
	extern void DrawWaterFirst();

	// Before what is in the air: it ends at the water, not at the ground below it
	extern void AddWaterDepth();
	extern void ResetAround();

	// Where the game draws it. False if the game has to do it by itself.
	extern bool DrawWater();

	// Everything but the weapon is there: motion blur and depth of field.
	extern void DrawAir();
	extern void DrawLens();

	// The picture is complete, and the grain and the HUD come next.
	extern void DrawPolish();

	// While Simon holds something in both hands, the game draws everything a second time,
	// but with the left hand only. There is no world then, and no depth of it.
	extern bool IsHandPass();

	// Film grain
	extern bool InstallGrain();
}
