#pragma once

#include "core/global.hpp"

// Draws triggers and hitboxes in the world.
namespace Viewer
{
	extern void Register();

	extern void DrawWorld();
	extern void DrawLabels();

	extern bool AreTriggersVisible();
	extern bool IsTriggerVolume(const edict_t *ent);
}
