#pragma once

#include <Windows.h>

//
// Real time, which goes on in slow motion and in pauses. For the time of the game there is
// G::Engine.GetClientTime().
//
namespace U::Clock
{
	inline LONGLONG Ticks()
	{
		LARGE_INTEGER now;
		QueryPerformanceCounter(&now);
		return now.QuadPart;
	}

	inline double SecondsPerTick()
	{
		static const double s_part = []
		{
			LARGE_INTEGER frequency;
			QueryPerformanceFrequency(&frequency);
			return 1.0 / frequency.QuadPart;
		}();
		return s_part;
	}

	inline double Seconds()
	{
		return Ticks() * SecondsPerTick();
	}

	inline float Milliseconds(LONGLONG ticks)
	{
		return static_cast<float>(ticks * SecondsPerTick() * 1000.0);
	}
}
