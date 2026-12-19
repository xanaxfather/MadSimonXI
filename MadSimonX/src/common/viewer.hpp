#pragma once

#include "core/global.hpp"

// Draws triggers and hitboxes in the world.
namespace Viewer
{
	extern void Register();

	// Keeps the hitboxes of a model where it has just been drawn.
	extern void OnModelDrawn(const cl_entity_t *ent, const studiohdr_t *hdr, const float (*rotation)[3][4], const float (*bones)[3][4]);

	extern void DrawWorld();
	extern void DrawLabels();

	extern bool AreTriggersVisible();
	extern bool AreHitboxesVisible();
	extern bool IsTriggerVolume(const edict_t *ent);
}
