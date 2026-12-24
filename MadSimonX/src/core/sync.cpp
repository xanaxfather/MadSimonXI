#include "sync.hpp"

#include <algorithm>
#include <cmath>

#include <Windows.h>

#include "common/settings.hpp"
#include "core/global.hpp"
#include "utils/gfx.hpp"

using namespace Sync;

static cvar_t *gTold;
static State_t gState;
static bool gIsOff;

static double Now()
{
	LARGE_INTEGER now, frequency;
	QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&now);
	return static_cast<double>(now.QuadPart) / frequency.QuadPart;
}

void Sync::Register()
{
	gTold = Settings::Register("smn_told_sync", "0"); // The state that the player knows about
}

//
// The driver says yes to everything, whatever its own settings are. So the game runs without
// sync and with a high limit for a third of a second. If the frames still come exactly as fast as
// the screen shows them, somebody else holds them.
//
bool Sync::Look(float rate, bool can_look)
{
	constexpr int SKIP = 8, TRIES = 6;
	static double next, start;
	static int frames, tries, held;

	if (tries >= TRIES || rate < 20.0f)
		return false;

	const double now = Now();
	if (!can_look || now < next)
	{
		if (!can_look)
			next = max(next, now + 1.5);
		frames = 0;
		return false;
	}

	if (++frames <= SKIP)
	{
		start = now;
		return true;
	}
	const double passed = now - start;
	if (passed < 0.33)
		return true;

	const double share = (frames - SKIP) / passed / rate;
	frames = 0;
	tries++;
	next = now + 0.5;
	if (share > 1.08)
	{
		gState = FREE;
		tries = TRIES;
	}
	else if (share > 0.98)
	{
		// Twice, as a slow computer can hit that number by chance
		if (++held < 2)
			return false;
		gState = FORCED_ON;
		tries = TRIES;
		G::Engine.Con_Printf("Vertical sync is forced on in the settings of your graphics card. For smoother frames, set it to \"Use the 3D application setting\" there.\n");
	}
	else
		next = now + 4.0; // Too slow right now to tell
	return false;
}

void Sync::SetOff(bool is_off)
{
	if (is_off && !std::exchange(gIsOff, true))
		G::Engine.Con_Printf("The screen does not hold the frames back, although smn_vsync is on. The settings of your graphics card may force vertical sync off.\n");
	gIsOff = is_off;
}

State_t Sync::State()
{
	return gState == FORCED_ON ? FORCED_ON : gIsOff ? FORCED_OFF : gState;
}

const char *Sync::Describe()
{
	switch (State())
	{
	case FREE: return "Vertical sync: as the game wants it.";
	case FORCED_ON: return "Vertical sync: forced on by the graphics card settings.";
	case FORCED_OFF: return "Vertical sync: not held by the screen, maybe forced off by the graphics card settings.";
	default: return "Vertical sync: not known yet.";
	}
}

void Sync::Draw()
{
	constexpr float SECONDS = 14.0f, WIDTH = 392.0f, X = 24.0f, Y = 24.0f, PAD = 14.0f;
	static double since;

	const auto state = State();
	if (state != FORCED_ON || !gTold)
		return;
	const double now = Now();
	if (since == 0.0)
	{
		if (gTold->value == static_cast<float>(state))
			return;
		since = now;
		G::Engine.Cvar_SetValue(gTold->name, static_cast<float>(state));
	}
	if (now - since > SECONDS)
		return;

	U::Gfx::Panel(X, Y, WIDTH, 104.0f);
	U::Gfx::SmearText(X + PAD, Y + 9.0f, "Vertical sync is forced on", 20, U::Gfx::White);
	const char *const lines[] = { "Your graphics card settings force it, so slow moments", "stutter more than they have to. In the NVIDIA settings,", "set it to \"Use the 3D application setting\" for this game." };
	for (int i = 0; i < 3; i++)
		U::Gfx::Text(X + PAD, Y + 40.0f + 17.0f * i, lines[i], 12, U::Gfx::Normal);
}
