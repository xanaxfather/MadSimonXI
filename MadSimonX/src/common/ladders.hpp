#pragma once

#include "core/global.hpp"

//
// The ladders of Cry of Fear are scenes: the player is taken up by the camera.
// With the movement of Half-Life they become boxes that can be climbed freely.
//
// They only exist in here, so nothing about them ends up in saved games. That also
// means that another computer does not know them: with several players the ladders
// stay as they are.
//
namespace Ladders
{
	struct Box_t
	{
		Vector center;
		Vector forward, right; // "forward" is where the climber looks
		float half_depth, half_width, half_height;

		edict_t *manager;
		edict_t *brushes[2]; // What the player can use. A map removes them to close the ladder.
		int serials[3];

		bool is_climbed;
		float climbed_from;

		// The climber hangs on a line this far in front of the box.
		static constexpr float Gap = 8.0f;

		bool Holds(const Vector &origin, const Vector &mins, const Vector &maxs) const;
		bool IsOpen() const;
	};

	extern void Clear();

	// For every frame in which they are in use.
	extern void Update(edict_t *player);

	extern const Box_t *Find(const Vector &origin, const Vector &mins, const Vector &maxs);
	extern bool IsConverted(const edict_t *manager);
}
