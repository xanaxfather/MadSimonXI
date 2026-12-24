#include "events.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <new>

using namespace Chaos;

//
// What events do to the finished sound: everything the engine has mixed for the next
// moment goes through here before it is played. Each of these works on its own, so
// several events can ask for something at once.
//

constexpr float Pi2 = 6.2831853f;
constexpr int Most = 1 << 16; // Samples that are remembered, about a second and a half

struct Stereo_t
{
	float left, right;
};

struct State_t
{
	std::array<Stereo_t, Most> past = {}; // What was played, for the ones that go back
	unsigned at = 0;

	// 0 to 1: they come and go within a moment, everything else would click.
	float crushed = 0.0f, muffled = 0.0f, robotic = 0.0f, radio = 0.0f, reversed = 0.0f, turning = 0.0f;

	Stereo_t low[2] = {}, narrow[2] = {}, thin = {}, held = {};
	float robot_turn = 0.0f, around_turn = 0.0f;
	unsigned chunk = 0; // Samples of the current backwards piece
	int skip = 0;       // Samples until a new one is taken

	int stuck_left = 0, stuck_size = 0, stuck_from = 0, stuck_passed = 0;
	int until_stuck = 0;
	bool is_silent = false;

	float tick = 0.0f, until_tick = 0.0f;
};

static State_t gState;
static Mix_t gMix, gLastMix; // The last one stays while an effect fades out
static bool gIsActive;
static unsigned gNoise = 1;

// The engine's own random numbers are for the game.
static float Noise()
{
	gNoise = gNoise * 1664525u + 1013904223u;
	return static_cast<float>(gNoise >> 8) / 16777216.0f;
}

static float Follow(float &value, bool wanted, float step)
{
	return value = std::clamp(value + (wanted ? step : -step), 0.0f, 1.0f);
}

void SetMix(const Mix_t &mix)
{
	gMix = mix;
	const bool is_wanted = mix.bits > 0.0f || mix.muffle > 0.0f || mix.robot > 0.0f || mix.radio > 0.0f || mix.reverse > 0.0f || mix.around != 0.0f || mix.ticks > 0.0f || mix.stuck;

	if (is_wanted && !gIsActive)
		new (&gState) State_t(); // In place, it is too big for the stack
	gIsActive |= is_wanted;

	if (mix.bits > 0.0f)
		gLastMix.bits = mix.bits;
	if (mix.muffle > 0.0f)
		gLastMix.muffle = mix.muffle;
	if (mix.robot > 0.0f)
		gLastMix.robot = mix.robot;
	if (mix.radio > 0.0f)
		gLastMix.radio = mix.radio;
	if (mix.reverse > 0.0f)
		gLastMix.reverse = mix.reverse;
	if (mix.around != 0.0f)
		gLastMix.around = mix.around;
}

static void Blend(Stereo_t &to, const Stereo_t &with, float part)
{
	to.left += (with.left - to.left) * part;
	to.right += (with.right - to.right) * part;
}

void SoundFx::Mix(int *samples, int count, int rate)
{
	if (!gIsActive)
		return;

	auto &&s = gState;
	const float hertz = static_cast<float>(rate), step = 6.0f / hertz;

	// How fast the filters follow
	auto speed = [hertz](float cut) { return 1.0f - expf(-Pi2 * min(cut, hertz * 0.45f) / hertz); };
	const float under = speed(3200.0f * powf(0.05f, gLastMix.muffle)), top = speed(2600.0f), bottom = speed(420.0f);

	const float levels = powf(2.0f, max(gLastMix.bits, 1.0f) - 1.0f), grain = 32768.0f / levels;
	const int held = gLastMix.bits < 3.0f ? max(rate / 5500, 1) : max(rate / 9000, 1);
	const unsigned piece = static_cast<unsigned>(std::clamp(gLastMix.reverse, 0.05f, 0.6f) * hertz);

	for (int i = 0; i < count; i++)
	{
		Stereo_t now = { static_cast<float>(samples[i * 2]), static_cast<float>(samples[i * 2 + 1]) };
		s.past[s.at % Most] = now;

		if (Follow(s.reversed, gMix.reverse > 0.0f, step) > 0.0f)
		{
			// The piece that was just heard, from its end to its start
			if (s.chunk >= piece)
				s.chunk = 0;
			const unsigned back = s.chunk * 2 + 1;
			const float edge = min(min(static_cast<float>(s.chunk), static_cast<float>(piece - s.chunk)) / (hertz * 0.006f), 1.0f);
			const Stereo_t old = s.at >= back ? s.past[(s.at - back) % Most] : Stereo_t{};
			Blend(now, { old.left * edge, old.right * edge }, s.reversed);
			s.chunk++;
		}

		// The same moment over and over
		if (gMix.stuck && s.stuck_left <= 0 && --s.until_stuck <= 0)
		{
			s.stuck_size = static_cast<int>(hertz * (gMix.stuck == 1 ? 0.03f + Noise() * 0.09f : gMix.stuck == 2 ? 0.16f + Noise() * 0.12f : 0.008f + Noise() * 0.06f));
			s.stuck_left = static_cast<int>(hertz * (gMix.stuck == 1 ? 0.25f + Noise() * 0.5f : gMix.stuck == 2 ? 1.6f + Noise() * 1.6f : 0.1f + Noise() * 0.4f));
			s.stuck_from = static_cast<int>(s.at) - s.stuck_size;
			s.stuck_passed = 0;
			s.is_silent = gMix.stuck == 3 && Noise() < 0.3f;
			s.until_stuck = static_cast<int>(hertz * (gMix.stuck == 1 ? 0.6f + Noise() * 2.2f : gMix.stuck == 2 ? 1.5f + Noise() * 3.0f : 0.05f + Noise() * 0.5f));
		}
		if (s.stuck_left > 0)
		{
			s.stuck_left--;
			const int from = s.stuck_from + s.stuck_passed++ % max(s.stuck_size, 1);
			now = s.is_silent || from < 0 ? Stereo_t{} : s.past[static_cast<unsigned>(from) % Most];
		}
		s.at++;

		if (Follow(s.muffled, gMix.muffle > 0.0f, step) > 0.0f)
		{
			Blend(s.low[0], now, under);
			Blend(s.low[1], s.low[0], under);
			Blend(now, s.low[1], s.muffled);
		}

		if (Follow(s.radio, gMix.radio > 0.0f, step) > 0.0f)
		{
			const float both = (now.left + now.right) * 0.5f;
			Blend(s.narrow[0], { both, both }, top);
			Blend(s.narrow[1], s.narrow[0], top);
			Blend(s.thin, s.narrow[1], bottom);
			// Too loud for its little speaker
			const float x = (s.narrow[1].left - s.thin.left) / 32768.0f * 5.0f;
			const float out = (x / (1.0f + fabsf(x)) * 0.5f + (Noise() - 0.5f) * 0.012f) * 32768.0f;
			Blend(now, { out, out }, s.radio * gLastMix.radio);
		}

		if (Follow(s.robotic, gMix.robot > 0.0f, step) > 0.0f)
		{
			s.robot_turn = fmodf(s.robot_turn + gLastMix.robot / hertz, 1.0f);
			const float wave = sinf(s.robot_turn * Pi2) * 1.35f;
			Blend(now, { now.left * wave, now.right * wave }, s.robotic * 0.9f);
		}

		if (Follow(s.crushed, gMix.bits > 0.0f, step) > 0.0f)
		{
			if (--s.skip <= 0)
			{
				s.skip = held;
				auto round = [&](float v)
					{
						// With one bit there is only loud and louder: silence stays silent.
						if (levels < 1.5f)
							return fabsf(v) < 500.0f ? 0.0f : v > 0.0f ? 4200.0f : -4200.0f;
						return floorf(v / grain + 0.5f) * grain;
					};
				s.held = { round(now.left), round(now.right) };
			}
			Blend(now, s.held, s.crushed);
		}

		if (Follow(s.turning, gMix.around != 0.0f, step) > 0.0f)
		{
			s.around_turn = fmodf(s.around_turn + gLastMix.around / hertz, 1.0f);
			const float both = (now.left + now.right) * 0.6f, side = sinf(s.around_turn * Pi2), depth = 0.8f + 0.2f * cosf(s.around_turn * Pi2);
			Blend(now, { both * depth * (0.55f - 0.45f * side), both * depth * (0.55f + 0.45f * side) }, s.turning);
		}

		if (gMix.ticks > 0.0f || s.tick > 0.001f)
		{
			// Like in a real counter there is no rhythm in it.
			if (gMix.ticks > 0.0f && (s.until_tick -= gMix.ticks / hertz) <= 0.0f)
			{
				s.until_tick = -logf(max(Noise(), 0.001f));
				s.tick = 1.0f;
			}
			const float click = (Noise() - 0.35f) * s.tick * 9000.0f;
			s.tick *= 1.0f - 700.0f / hertz;
			now.left += click;
			now.right += click;
		}

		samples[i * 2] = static_cast<int>(now.left);
		samples[i * 2 + 1] = static_cast<int>(now.right);
	}

	const bool is_wanted = gMix.bits > 0.0f || gMix.muffle > 0.0f || gMix.robot > 0.0f || gMix.radio > 0.0f || gMix.reverse > 0.0f || gMix.around != 0.0f || gMix.ticks > 0.0f || gMix.stuck;
	gIsActive = is_wanted || s.crushed + s.muffled + s.robotic + s.radio + s.reversed + s.turning > 0.0f || s.stuck_left > 0;
}
