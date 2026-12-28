#include "door_skip.hpp"

#include "core/global.hpp"

#include "common/settings.hpp"

#include "fixes/patch.hpp"

using Fixes::Member;

static cvar_t *gSkip;

static void *gEndSequence;
static void(*gScreenFade)(void *player, const Vector &color, float time, float hold, int alpha, int flags);

static bool IsSkipped()
{
	return gSkip->value > 0.0f;
}

static void hkFadeOut(void *player, const Vector &color, float time, float hold, int alpha, int flags)
{
	if (!IsSkipped())
		gScreenFade(player, color, time, hold, alpha, flags);
}

static void hkFadeIn(void *player, const Vector &color, float time, float hold, int alpha, int flags)
{
	// An empty one, which also ends a fade from before the option was turned on.
	if (IsSkipped())
		gScreenFade(player, color, 0.0f, 0.0f, 0, flags);
	else
		gScreenFade(player, color, time, hold, alpha, flags);
}

static void(__fastcall *orgStartSequence)(void *, int);

static void __fastcall hkStartSequence(void *self, int edx)
{
	constexpr float Wait = 0.1f;
	constexpr int SetNextThink = 2;

	orgStartSequence(self, edx);

	// The game comes back to the door when it is time to move the player.
	if (IsSkipped() && Member<void *>(self, 0x78) == gEndSequence)
		(*static_cast<void(__thiscall ***)(void *, float)>(self))[SetNextThink](self, Wait);
}

void Doors::Register()
{
	gSkip = Settings::Register("smn_door_skip", "0");
}

bool Doors::Install()
{
	const Fixes::Module server(M::GetModLib());

	gEndSequence = server.At(0x48070);
	gScreenFade = server.At<void(void *, const Vector &, float, float, int, int)>(0x119C00);

	return server.Call(0x48D69, 0x119C00, hkFadeOut)
		&& server.Call(0x48462, 0x119C00, hkFadeIn)
		&& server.Hook(0x48CB0, hkStartSequence, &orgStartSequence);
}
