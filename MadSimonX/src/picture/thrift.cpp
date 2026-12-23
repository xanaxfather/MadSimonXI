#include "thrift.hpp"

#include <algorithm>

#include <Windows.h>

#include "common/settings.hpp"
#include "picture/picture.hpp"
#include "speed/pace.hpp"

static cvar_t *gAuto;
static float gSaving;
static bool gIsPaused;

void Thrift::Register()
{
	gAuto = Settings::Register("smn_auto_quality", "1");
}

bool Thrift::IsOn()
{
	return gAuto && gAuto->value > 0.0f;
}

void Thrift::Pause(bool on)
{
	gIsPaused = on;
	gSaving = 0.0f;
}

void Thrift::Update(bool is_game)
{
	static ULONGLONG next;
	static float sum;
	static int count, last;

	if (!IsOn() || gIsPaused)
	{
		gSaving = 0.0f;
		return;
	}
	if (!is_game)
		return;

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

	// Down at once, up again slowly, and nothing in between. Otherwise the quality would go up
	// and down all the time.
	const float part = sum / count / static_cast<float>(Pace::Goal() * 1000.0);
	sum = 0.0f;
	count = 0;
	if (part > 0.96f)
		gSaving = min(gSaving + (part > 1.2f ? 0.25f : 0.1f), 1.0f);
	else if (part < 0.78f)
		gSaving = max(gSaving - 0.02f, 0.0f);
}

float Thrift::Saving()
{
	return gSaving;
}

int Thrift::Steps(int all, int least)
{
	return all - static_cast<int>((all - least) * gSaving + 0.5f);
}
