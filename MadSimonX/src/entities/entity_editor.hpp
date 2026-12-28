#pragma once

#include "core/global.hpp"

// Selecting, inspecting, moving, rotating and freezing entities.
namespace EntEdit
{
	extern void Register();

	extern void Update();
	extern void Reset();
	extern void DrawInspector();

	// The selected entity, or null if there is none or it no longer exists.
	extern edict_t *GetSelected();

	// The one under the crosshair.
	extern edict_t *GetLookedAt();

	// The selected entity, or the one under the crosshair.
	extern edict_t *GetTarget();

	extern bool IsFrozen(const edict_t *ent);
	extern bool IsGrabbing();
}
