#include "npc_internal.hpp"

#include <algorithm>
#include <cctype>
#include <string>

#include "utils/ent_utils.hpp"

using namespace Npc;

//
// Jumpscares are made of normal entities of the maps: a model that shows up for
// a moment, and a scream. Only these two are kept from the player. The triggers
// behind them still do everything else, so no door stays closed.
//
static void(__cdecl *orgAmbientSound)(edict_t *, const Vector *, const char *, float, float, int, int);

static bool Has(std::string text, std::initializer_list<const char *> parts)
{
	for (auto &c : text)
		c = c == '\\' ? '/' : static_cast<char>(tolower(static_cast<unsigned char>(c)));
	return std::any_of(parts.begin(), parts.end(), [&](const char *part) { return text.find(part) != std::string::npos; });
}

bool Npc::HidesEntity(const edict_t *ent)
{
	if (gNoScares->value <= 0.0f || !IsSinglePlayer() || !ent || ent->free || !ent->v.modelindex)
		return false;

	// Asked for everything in sight with every update, so the cheap question goes first.
	const char *name = U::Ent::Str(ent->v.classname);
	if (strcmp(name, "env_model") && strcmp(name, "monster_generic") && strcmp(name, "cutscene_model"))
		return false;

	return Has(U::Ent::Str(ent->v.targetname), { "scare" })
		|| Has(U::Ent::Str(ent->v.model), { "/windowghost.", "/lolledghost.", "childrenscare.", "underscare.", "models/hanger.", "facehead.", "models/dreamer." });
}

static void __cdecl hkAmbientSound(edict_t *ent, const Vector *origin, const char *sample, float volume, float attenuation, int flags, int pitch)
{
	constexpr int Stop = 1 << 5; // One that plays already can still be stopped

	if (gNoScares->value > 0.0f && sample && !(flags & Stop) && IsSinglePlayer()
		&& Has(sample, { "scream", "radioscare", "cutscene/shock.", "white_noise_flash" }))
		return;

	orgAmbientSound(ent, origin, sample, volume, attenuation, flags, pitch);
}

bool Npc::InstallScares(const Fixes::Module &server)
{
	return server.Hook(0x1182B0, hkAmbientSound, &orgAmbientSound);
}
