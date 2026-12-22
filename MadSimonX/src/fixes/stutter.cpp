#include "fixes.hpp"

#include <cstring>

#include "core/global.hpp"

#include "patch.hpp"

using Fixes::Member;

//
// Work that the game does again and again in the middle of a frame.
//

static BYTE *gEngine;

// The engine sleeps 20 or 50 ms per frame while another program is in front. It only knows
// that from a message of Windows, and stayed at exactly 20 frames per second if the one for
// coming back was missing. (B366)
static bool(__fastcall *orgIsActive)(void *);

static bool __fastcall hkIsActive(void *game)
{
	return orgIsActive(game) || GetForegroundWindow() == P::game->GetMainWindow();
}

// The game loads its sprites by name in every frame, each puff of smoke as well, and the
// engine went through its list of all models each time. That list only grows. (B253)
struct HudSprite_t
{
	void *model;
	const char *name;
	int frames;
};

static int(__cdecl *orgLoadSprite)(const char *);

static int __cdecl hkLoadSprite(const char *name)
{
	constexpr uintptr_t NEEDS_LOADING = 0x40;

	const auto list = *reinterpret_cast<HudSprite_t **>(gEngine + 0x1F39D8);
	const int count = *reinterpret_cast<int *>(gEngine + 0x1F39DC);

	// By the address of the name, which is part of the code most of the time. The name decides.
	static int s_slots[256];
	int &slot = s_slots[reinterpret_cast<uintptr_t>(name) >> 2 & 255];

	if (name && list && slot > 0 && slot <= count)
	{
		const HudSprite_t &sprite = list[slot - 1];
		if (sprite.model && sprite.name && !_stricmp(sprite.name, name) && !Member<int>(sprite.model, NEEDS_LOADING))
			return slot;
	}

	return slot = orgLoadSprite(name);
}

void Fixes::InstallStutter()
{
	const Module engine(M::GetEngine());
	gEngine = engine.At<BYTE>(0);

	Check("B366", !memcmp(gEngine + 0xF9692, "\x55\x8B\xEC\x51\x89\x4D\xFC\x8B\x45\xFC\x8A\x40\x24", 13) && engine.Hook(0xF9692, hkIsActive, &orgIsActive));
	Check("B253", !memcmp(gEngine + 0x2922C, "\x55\x8B\xEC\x51\x8D\x45\x08\x50", 8) && engine.Hook(0x2922C, hkLoadSprite, &orgLoadSprite));
}
