#include "speed_internal.hpp"

#include <iterator>

#include <string.h>

//
// For the light on each model the game asks for three of its options by their names, and the
// engine then compares the name with those of all options, one after the other. With hundreds of
// models in view that took longer than drawing them. So names are remembered, but only while
// the picture is drawn: nothing can remove an option then.
//

static cvar_t *gFound[256];
static bool gIsDrawing;

static cvar_t *(__cdecl *orgFindVar)(const char *name);

static cvar_t *__cdecl hkFindVar(const char *name)
{
	if (!gIsDrawing || !name)
		return orgFindVar(name);

	unsigned hash = 2166136261u;
	for (auto at = name; *at; at++)
		hash = (hash ^ (*at | 0x20)) * 16777619u;

	auto &found = gFound[(hash ^ (hash >> 16)) % std::size(gFound)];
	if (!found || _stricmp(found->name, name))
		found = orgFindVar(name);
	return found;
}

void Speed::StartLookups()
{
	if (!orgFindVar || !gGpuModels || gGpuModels->value <= 0.0f)
		return;
	memset(gFound, 0, sizeof(gFound));
	gIsDrawing = true;
}

void Speed::EndLookups()
{
	gIsDrawing = false;
}

bool Speed::InstallLookups(const Fixes::Module &engine)
{
	return !memcmp(engine.At(0x4CDD4), "\x55\x8B\xEC\x51\x8D\x45\x08\x50\xFF\x15", 10) && engine.Hook(0x4CDD4, hkFindVar, &orgFindVar);
}
