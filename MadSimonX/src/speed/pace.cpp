#include "pace.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

#include <Windows.h>
#include <gl/GL.h>

#include "common/settings.hpp"
#include "picture/picture.hpp"

//
// The graphics driver takes up to three frames in advance. With vertical sync, or when the
// graphics card is the slow part, they wait there with an old position of the mouse.
//
// So there is never more than one frame on its way. And if the screen sets the pace and there
// is time to spare, the next frame does not start at once: it waits first, reads the mouse
// after that, and is ready just before the screen wants it.
//

static cvar_t *gLess;
static double gGoal = 1.0 / 60.0;
static bool gIsHeld;

static double gStarted; // The mouse is read right after this
static double gShown; // The last picture that the screen took, while waiting for it
static double gLastSwap;
static float gFrameTime, gDelay;

static double Now()
{
	static const double s_part = []
	{
		LARGE_INTEGER frequency;
		QueryPerformanceFrequency(&frequency);
		return 1.0 / frequency.QuadPart;
	}();
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	return now.QuadPart * s_part;
}

// Something for the graphics card to tell when it gets there
using Fence_t = struct Sync *;
static Fence_t(APIENTRY *gMake)(GLenum, GLbitfield);
static GLenum(APIENTRY *gWait)(Fence_t, GLbitfield, unsigned long long);
static void(APIENTRY *gDelete)(Fence_t);

struct Flying_t
{
	Fence_t fence;
	double started;
};
static Flying_t gFlying[4];
static int gCount;

static bool HasFences()
{
	static int state;
	if (state)
		return state > 0;

	const auto get = reinterpret_cast<PROC(WINAPI *)(LPCSTR)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "wglGetProcAddress"));
	if (get)
	{
		gMake = reinterpret_cast<decltype(gMake)>(get("glFenceSync"));
		gWait = reinterpret_cast<decltype(gWait)>(get("glClientWaitSync"));
		gDelete = reinterpret_cast<decltype(gDelete)>(get("glDeleteSync"));
	}
	state = gMake && gWait && gDelete ? 1 : -1;
	return state > 0;
}

// The oldest frame on its way. False if it did not arrive in that time.
static bool Arrive(double seconds)
{
	const auto first = gFlying[0];
	const auto answer = gWait(first.fence, 1, static_cast<unsigned long long>(seconds * 1e9)); // SYNC_FLUSH_COMMANDS_BIT
	if (answer == 0x911B) // TIMEOUT_EXPIRED
		return false;

	gDelete(first.fence);
	std::copy(gFlying + 1, gFlying + gCount, gFlying);
	gCount--;
	const float ms = static_cast<float>((Now() - first.started) * 1000.0);
	gDelay += (ms - gDelay) * (fabsf(ms - gDelay) > 50.0f ? 1.0f : 0.05f);
	return true;
}

static void SleepUntil(double when)
{
	static const HANDLE timer = []
	{
		const HANDLE exact = CreateWaitableTimerExW(nullptr, nullptr, 2, TIMER_ALL_ACCESS); // HIGH_RESOLUTION
		return exact ? exact : CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
	}();

	// Windows wakes up a little late, so the last part is a loop.
	const double rest = when - Now() - 0.0006;
	if (rest > 0.0005 && timer)
	{
		LARGE_INTEGER time;
		time.QuadPart = -static_cast<LONGLONG>(rest * 1e7);
		if (SetWaitableTimer(timer, &time, 0, nullptr, nullptr, FALSE))
			WaitForSingleObject(timer, 50);
	}
	while (Now() < when)
		YieldProcessor();
}

// How long the frame needs that is about to start. Slow frames count for a while, and it goes
// down slowly, so that the frames stay even.
static double WorkTime(bool has_missed)
{
	constexpr int COUNT = 64;
	static float times[COUNT];
	static double work, margin = 0.0015;
	static int last;

	const auto &costs = Picture::Costs();
	if (costs.number != last)
	{
		last = costs.number;
		times[last % COUNT] = (costs.cpu + costs.gpu) / 1000.0f;

		// The third longest, as a single hitch says nothing about the next frame.
		float sorted[COUNT];
		std::copy(std::begin(times), std::end(times), sorted);
		std::nth_element(sorted, sorted + 2, std::end(sorted), std::greater());
		work = max(static_cast<double>(sorted[2]), work - 0.00002);
	}
	// Down again within half a minute. When it took three seconds, a frame came too late every few seconds.
	margin = has_missed ? min(margin + 0.0008, 0.006) : max(margin - 0.0000002, 0.0015);
	return work + margin;
}

// Whether the frames wait before they start. Every change of that costs one picture, and so does
// a frame that comes too late, as none is there in reserve. So where the time is short, or the
// graphics card changes its speed all the time, it stays off, each time for longer.
static int gMisses, gSwitches, gMissed;

static bool WaitsFirst(bool is_late, bool fits, double now)
{
	constexpr double SHORTEST = 2.0, LONGEST = 120.0;
	static double pause = SHORTEST, free_at, look_at;

	if (now > look_at)
	{
		// Ten seconds without trouble make up for one bad moment
		if (is_late && !gMisses)
			pause = max(pause * 0.8, SHORTEST);
		look_at = now + 10.0;
		gMisses = 0;
	}

	if (is_late && (!fits || gMisses >= 3))
	{
		free_at = now + pause;
		pause = min(pause * 2.0, LONGEST);
		gMisses = 0;
		return false;
	}
	if (!is_late && !fits)
		free_at = max(free_at, now + SHORTEST);
	return fits && now >= free_at;
}

// With one frame on its way, a single one that is a little too slow comes a whole refresh late.
// Where that happens again and again, a second one is kept in reserve. That is one frame more of
// delay, so it goes away when the graphics card has had time to spare for a while. And where
// the graphics card is too slow on average, it would only mix short and long frames.
static bool gHasReserve;

static void UpdateReserve(bool can_wait, double need, double now)
{
	static double look_at, until;
	static int slow;
	static double mean;
	mean += (Picture::Costs().gpu / 1000.0 - mean) * 0.02;

	if (can_wait || gFrameTime > 100.0f || mean > gGoal * 0.95 || gLess->value == 3.0f)
	{
		gHasReserve = false;
		slow = 0;
		return;
	}
	slow += gFrameTime > gGoal * 1400.0;
	if (slow >= 4)
	{
		gHasReserve = true;
		until = now + 20.0;
		slow = 0;
	}
	if (now > look_at)
	{
		look_at = now + 5.0;
		slow = 0;
	}
	if (gHasReserve && now > until)
	{
		gHasReserve = need > gGoal * 0.8;
		until = now + 5.0;
	}
}

void Pace::PrintState()
{
	G::Engine.Con_Printf("Input delay: waits %s, %d changes, %d frames came too late.\n", gShown > 0.0 ? "before each frame" : gHasReserve ? "not, keeps a frame in reserve" : "not", gSwitches, gMissed);
}

void Pace::Register()
{
	gLess = Settings::Register("smn_less_input_delay", "1");
}

void Pace::SetGoal(double goal, bool is_held)
{
	gGoal = std::clamp(goal, 0.002, 0.05);
	gIsHeld = is_held;
}

double Pace::Goal()
{
	return gGoal;
}

float Pace::FrameTime()
{
	return gFrameTime;
}

float Pace::Delay()
{
	return gDelay;
}

void Pace::ReadsMouse()
{
	gStarted = Now();
}

void Pace::AfterSwap(bool is_game)
{
	static HGLRC last_context;
	static bool is_late;
	static const auto get_context = reinterpret_cast<HGLRC(WINAPI *)()>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "wglGetCurrentContext"));

	const double swapped = Now();
	gFrameTime = static_cast<float>((swapped - gLastSwap) * 1000.0);
	gLastSwap = swapped;

	const auto context = get_context ? get_context() : nullptr;
	if (!context || !HasFences())
		return;
	if (context != last_context)
	{
		// They went with the old window.
		gCount = 0;
		last_context = context;
	}

	// While loading or behind another window nobody waits for a picture.
	const bool is_less = gLess && gLess->value > 0.0f && is_game && (gLess->value >= 2.0f || GetForegroundWindow() == P::game->GetMainWindow()); // 2 is for tests, 3 as well, without a reserve

	if (gCount == int(std::size(gFlying)) && !Arrive(0.05))
	{
		gStarted = Now();
		return;
	}
	gFlying[gCount++] = { gMake(0x9117, 0), gStarted }; // SYNC_GPU_COMMANDS_COMPLETE

	if (!is_less)
	{
		gHasReserve = false;
		// As the game was. Only looks which ones have arrived.
		while (gCount && Arrive(0.0))
			;
		gShown = 0.0;
		is_late = false;
		gStarted = Now();
		return;
	}

	const double before = gShown;
	static double need;
	const bool was_late = is_late;
	is_late = WaitsFirst(is_late, gIsHeld && need > 0.0 && need < gGoal * (is_late ? 0.95 : 0.8), swapped);
	gSwitches += is_late != was_late;

	UpdateReserve(is_late, need, swapped);
	while (gCount > (is_late ? 0 : gHasReserve ? 2 : 1) && Arrive(0.05))
		;
	while (gCount && Arrive(0.0))
		;

	const double now = Now();
	gShown = is_late ? now : 0.0;
	const bool has_missed = is_late && before > 0.0 && now - before > gGoal * 1.4 && now - before < 0.1;
	if (has_missed)
	{
		gMissed++;
		gMisses++;
	}
	need = WorkTime(has_missed);
	if (is_late && need < gGoal)
		SleepUntil(now + gGoal - need);
	gStarted = Now();
}
