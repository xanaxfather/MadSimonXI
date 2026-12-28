#pragma once

#include "core/global.hpp"

// Shows what happens in the game world: fired targets, touched triggers,
// spawned and removed entities, damage and deaths.
namespace EventLog
{
	extern void Register();

	extern void Update();
	extern void Reset();
	extern void Draw();

	extern void AddLine(const Color &color, const char *text);

	extern void OnTouch(const edict_t *touched, const edict_t *other);
	extern void OnFire(const char *target, CBaseEntity *activator, CBaseEntity *caller, int useType);
}
