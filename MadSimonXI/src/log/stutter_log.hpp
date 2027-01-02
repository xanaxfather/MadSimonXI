#pragma once

#include <string>

#include "fixes/patch.hpp"

//
// smn_stutter_log: when a frame takes much longer than the others, a text file gets a note of
// where that was and what took the time.
//
namespace Stutter
{
	// Some are within others: a texture can be loaded by the server, or while the world is drawn
	enum Part_t
	{
		COMMANDS,
		SERVER,
		MESSAGES,
		THINGS,
		TOOL,
		WORLD,
		WALLS, // From here to PROPS within the world
		PROPS,
		HUD,
		SOUND,

		// Loading, wherever it happens
		FILES,
		TEXTURES,
		MODELS,
		SOUNDS,
		SHADERS,

		SCREEN, // Waiting for the picture change, and for the right moment of the next frame
		PACE,
		EVENT, // Chaos makes the game stand still for a joke
		LOGS, // All of them, also this one
		COUNT,
	};

	class Span
	{
	public:
		explicit Span(Part_t part, const char *what = nullptr); // Loading has a name
		~Span();

	private:
		Part_t mPart;
		const char *mWhat;
		long long mStart;
		char mName[64];
	};

	extern void Register();
	extern bool Install(const Fixes::Module &engine);
	extern void EndFrame(bool is_game); // Right after the change of the picture
	extern void ResetMap();
	extern int Count(); // Since the start
	extern std::string Load(); // How much there is to do here: monsters, bots, and the effects that cost the most
	extern void PrintParts(); // For smn_frame_times: the mean of the last second or so
}
