#include "auto_quality.hpp"

#include <algorithm>
#include <cmath>

#include <Windows.h>

#include "common/settings.hpp"
#include "picture.hpp"
#include "speed/frame_pacing.hpp"

static cvar_t *gAuto, *gLowest;
static float gSaving, gPart = 1.0f;
static bool gIsPaused;

constexpr float STEP = 0.05f;

void Thrift::Register()
{
	gAuto = Settings::Register("smn_auto_quality", "1");
	gLowest = Settings::Register("smn_lowest_resolution", "75");
}

bool Thrift::IsOn()
{
	return gAuto && gAuto->value > 0.0f;
}

void Thrift::Pause(bool on)
{
	gIsPaused = on;
	gSaving = 0.0f;
	gPart = 1.0f;
}

static float Lowest()
{
	return gLowest ? std::clamp(roundf(gLowest->value / 5.0f) * STEP, 0.5f, 1.0f) : 1.0f;
}

// What a frame would need with another resolution. Shapes and shadows cost the same with any.
static float Guess(float load, float from, float to)
{
	constexpr float SAME = 0.4f;
	return load * (SAME + (1.0f - SAME) * (to * to) / (from * from));
}

void Thrift::Update(bool is_game)
{
	static ULONGLONG next, calm_since, changed;
	static float sum, passed;
	static int count, last, frames;

	if (!IsOn() || gIsPaused)
	{
		gSaving = 0.0f;
		gPart = 1.0f;
		return;
	}
	if (gAuto->value >= 2.0f) // For tests
	{
		gSaving = 1.0f;
		gPart = Lowest();
		return;
	}
	if (!is_game)
		return;

	passed += Pace::FrameTime();
	frames++;
	const auto &costs = Picture::Costs();
	if (costs.number != last)
	{
		last = costs.number;
		sum += costs.gpu;
		count++;
	}

	const auto now = GetTickCount64();
	if (now < next || count < 3)
		return;
	next = now + 100;

	const float goal = static_cast<float>(Pace::Goal() * 1000.0), load = sum / count / goal, late = passed / frames / goal;
	sum = passed = 0.0f;
	count = frames = 0;

	// The times are some frames old. Right after a change they are still those from before.
	if (now < changed + 150)
		return;

	// A graphics card with little to do slows down to save power, and then seems to be busy.
	// So less is only drawn if the frames really come too late.
	const float lowest = Lowest();
	if (load > 1.15f || (load > 0.96f && late > 1.03f))
	{
		calm_since = now;
		if (gSaving < 1.0f)
			gSaving = min(gSaving + (load > 1.2f ? 0.5f : 0.2f), 1.0f);
		if ((gSaving >= 1.0f || load > 1.3f) && gPart > lowest)
		{
			float part = gPart;
			do
				part -= STEP;
			while (part > lowest + 0.01f && Guess(load, gPart, part) > 0.92f);
			gPart = max(part, lowest);
		}
		changed = now;
		return;
	}

	// Up again slowly, and only if that will surely fit. Otherwise it would go up and down
	// all the time. First the pixels, as those are what one sees.
	const float higher = min(gPart + STEP, 1.0f);
	if (gPart < 1.0f ? Guess(load, gPart, higher) > 0.86f : load > 0.78f)
		calm_since = now;
	if (gPart < lowest)
		gPart = lowest;
	else if (gPart < 1.0f && now > calm_since + 1200)
	{
		gPart = higher > 0.99f ? 1.0f : higher;
		calm_since = now - 700;
		changed = now;
	}
	else if (gPart >= 1.0f && gSaving > 0.0f && load < 0.78f)
		gSaving = max(gSaving - 0.02f, 0.0f);
}

float Thrift::Saving()
{
	return gSaving;
}

float Thrift::Part()
{
	return gPart;
}

int Thrift::Steps(int all, int least)
{
	return all - static_cast<int>((all - least) * gSaving + 0.5f);
}
