#include "steps.hpp"

#include "common/comfort.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <vector>

constexpr int RATE = 22050; // What the engine mixes at with "hisound 1", its default
constexpr float UNIT = 0.0254f; // Meters
constexpr float TOES = 0.045f * RATE; // The recordings have the heel first
constexpr float SOUND_SPEED = 343.0f;

// The low part of a step, felt more than heard: slower, and dull above this
constexpr float WEIGHT_RATE = 0.7f, WEIGHT_HERTZ = 160.0f;

namespace
{

// One of the game's recordings
struct Samples_s
{
	std::vector<float> data;
	float weight = 0.0f; // How much louder its low part has to be to be as loud as all of it
};

using Samples_t = std::shared_ptr<const Samples_s>;

//
// Mixer
//

// One recording on its way to the ears: a step, a part of it, or its echo from a wall.
struct Voice_t
{
	Samples_t samples;
	float rate = 1.0f, left = 0.0f, right = 0.0f;
	float send = 0.0f; // Into the room
	int delay = 0;
	bool is_echo = false;
	unsigned step = 0;

	float dull = 1.0f; // 1 lets everything through
	float rise = 0.0f; // Samples until it is at its full volume
	float kept = 1.0f; // Of the second half, where the toes come down
	float position = 0.0f, low1 = 0.0f, low2 = 0.0f;
};

// How much of the old value a filter with this limit takes over from the new one
static float Dull(float hertz)
{
	return 1.0f - expf(-6.2832f * hertz / RATE);
}

// The sound that stays in a room after the first echoes: eight delays that feed each
// other, and get quieter and duller each time.
class Room
{
public:
	void Set(float seconds, float brightness)
	{
		mSeconds += (seconds - mSeconds) * 0.35f;
		mDull = Dull(brightness);

		float kept = 0.0f;
		for (size_t i = 0; i < LINES; i++)
		{
			mKeep[i] = powf(0.001f, LENGTHS[i] / (max(0.05f, mSeconds) * RATE));
			kept += mKeep[i] * mKeep[i] / LINES;
		}

		// Equally loud for each length. How loud it should be is up to the sender.
		mLevel = sqrtf(1.0f - kept);
	}

	void Mix(const float *in, float *left, float *right, int count)
	{
		float loudest = 0.0f;

		for (int n = 0; n < count; n++)
		{
			float input = Smear(mSmear1, mAt1, in[n]);
			input = Smear(mSmear2, mAt2, input);
			loudest = max(loudest, fabsf(in[n]));

			float out[LINES], sum = 0.0f;
			for (size_t i = 0; i < LINES; i++)
			{
				mLow[i] += (mLines[i][mAt[i]] - mLow[i]) * mDull;
				out[i] = mLow[i] * mKeep[i];
				sum += out[i];
			}

			sum *= 2.0f / LINES;
			for (size_t i = 0; i < LINES; i++)
			{
				mLines[i][mAt[i]] = out[i] - sum + (i & 1 ? -input : input);
				if (++mAt[i] >= LENGTHS[i])
					mAt[i] = 0;
			}

			const float l = (out[0] + out[1] + out[2] - out[3] + out[4] - out[5] - out[6] + out[7]) * 0.5f * mLevel;
			const float r = (out[0] - out[1] + out[2] + out[3] - out[4] - out[5] + out[6] + out[7]) * 0.5f * mLevel;
			loudest = max(loudest, max(fabsf(l), fabsf(r)));
			left[n] += l;
			right[n] += r;
		}

		// Costs nothing while nobody walks.
		mQuiet = loudest < 0.5f ? mQuiet + count : 0;
		if (mQuiet > RATE / 4)
			Clear();
	}

	bool IsRinging() const { return mIsRinging; }
	void Wake() { mIsRinging = true; mQuiet = 0; }

	void Clear()
	{
		for (auto &line : mLines)
			line.fill(0.0f);
		mLow.fill(0.0f);
		mSmear1.fill(0.0f);
		mSmear2.fill(0.0f);
		mIsRinging = false;
	}

private:
	static constexpr size_t LINES = 8;
	static constexpr int LENGTHS[LINES] = { 601, 683, 787, 877, 971, 1087, 1187, 1307 };

	template <size_t N>
	static float Smear(std::array<float, N> &line, size_t &at, float value)
	{
		const float old = line[at];
		line[at] = value + old * 0.6f;
		const float out = old - line[at] * 0.6f;
		at = at + 1 < N ? at + 1 : 0;
		return out;
	}

	std::array<std::array<float, 1307>, LINES> mLines = {};
	std::array<float, LINES> mLow = {}, mKeep = {};
	std::array<int, LINES> mAt = {};
	std::array<float, 113> mSmear1 = {};
	std::array<float, 337> mSmear2 = {};
	size_t mAt1 = 0, mAt2 = 0;
	float mSeconds = 0.4f, mDull = 0.5f, mLevel = 0.0f;
	int mQuiet = 0;
	bool mIsRinging = false;
};

struct Pair_t
{
	int left, right;
};

struct Sfx_t
{
	char name[64];
};

struct Cached_t
{
	int length, loopstart, speed, width, stereo;
	BYTE data[1];
};

constexpr int CHUNK = 1024; // The engine mixes up to this much at once
constexpr size_t MOST_VOICES = 96;

static BYTE *gEngine;
static bool gIsInstalled;
static Pair_t *gPaint;
static void(*orgRoomFX)(int, int, int);
static Cached_t *(*gLoadSound)(Sfx_t *, void *);
static cvar_t *gHiSound, *gTimeScale;

static std::vector<Voice_t> gVoices;
static Room gRoom;

static void Mix(std::vector<Voice_t> &voices, bool is_echo, float *left, float *right, float *send, int count)
{
	for (auto &voice : voices)
	{
		if (voice.is_echo != is_echo)
			continue;

		int n = min(voice.delay, count);
		voice.delay -= n;

		const auto &data = voice.samples->data;
		const int last = static_cast<int>(data.size()) - 3;

		for (; n < count; n++)
		{
			const int at = static_cast<int>(voice.position);
			if (at > last)
			{
				voice.samples = nullptr;
				break;
			}

			// A curve through four samples keeps slower and faster ones clean.
			const float a = at ? data[at - 1] : 0.0f, b = data[at], c = data[at + 1], d = data[at + 2], f = voice.position - at;
			const float value = b + 0.5f * f * (c - a + f * (2.0f * a - 5.0f * b + 4.0f * c - d + f * (3.0f * (b - c) + d - a)));

			float volume = voice.position < voice.rise ? voice.position / voice.rise : 1.0f;
			if (voice.kept < 1.0f && voice.position > TOES)
				volume = max(voice.kept, 1.0f - (voice.position - TOES) / TOES);

			voice.low1 += (value * volume - voice.low1) * voice.dull;
			voice.low2 += (voice.low1 - voice.low2) * voice.dull;
			voice.position += voice.rate;

			left[n] += voice.low2 * voice.left;
			right[n] += voice.low2 * voice.right;
			send[n] += voice.low2 * voice.send;
		}
	}

	std::erase_if(voices, [](const Voice_t &voice) { return !voice.samples; });
}

static void AddTo(Pair_t *paint, const float *left, const float *right, int count)
{
	for (int i = 0; i < count; i++)
	{
		paint[i].left += static_cast<int>(left[i]);
		paint[i].right += static_cast<int>(right[i]);
	}
}

// All sounds are in the buffer now, and the engine adds its own room effect. The steps
// go in before that, their echoes after it.
static void hkRoomFX(int count, int filter, int time)
{
	const bool is_paused = *reinterpret_cast<int *>(gEngine + 0x11119E4) || *reinterpret_cast<int *>(gEngine + 0x791D38);

	if (is_paused || count <= 0 || count > CHUNK || (gVoices.empty() && !gRoom.IsRinging()))
	{
		orgRoomFX(count, filter, time);
		return;
	}

	float left[CHUNK] = {}, right[CHUNK] = {}, send[CHUNK] = {};
	Mix(gVoices, false, left, right, send, count);
	AddTo(gPaint, left, right, count);

	orgRoomFX(count, filter, time);

	std::fill_n(left, count, 0.0f);
	std::fill_n(right, count, 0.0f);
	Mix(gVoices, true, left, right, send, count);
	if (gRoom.IsRinging())
		gRoom.Mix(send, left, right, count);
	AddTo(gPaint, left, right, count);
}

// A copy, as the engine throws its own away when memory gets short.
static Samples_t Load(const std::string &name)
{
	static std::map<std::string, Samples_t> loaded;

	auto &samples = loaded[name];
	if (samples)
		return samples;

	const auto sound = static_cast<Sfx_t *>(P::PrecacheSound(name.c_str()));
	const auto cached = sound ? gLoadSound(sound, nullptr) : nullptr;
	if (!cached || cached->length < 8 || cached->length > RATE * 4 || cached->speed != RATE || cached->stereo > 1)
		return nullptr;

	auto sample = std::make_shared<Samples_s>();
	sample->data.resize(cached->length);

	const float dull = Dull(WEIGHT_HERTZ / WEIGHT_RATE);
	float low1 = 0.0f, low2 = 0.0f, all = 1.0f, low = 1.0f;

	for (int i = 0; i < cached->length; i++)
	{
		const float value = cached->width == 2 ? reinterpret_cast<const short *>(cached->data)[i] : static_cast<signed char>(cached->data[i]) * 256.0f;
		sample->data[i] = value;

		low1 += (value - low1) * dull;
		low2 += (low1 - low2) * dull;
		all += value * value;
		low += low2 * low2;
	}

	sample->weight = min(4.0f, sqrtf(all / low));
	return samples = sample;
}

//
// The surroundings
//

struct Ray_t
{
	Vector direction;
	float meters = 100.0f;
	bool is_open = true; // Into the sky, or too far to answer
};

static struct
{
	std::array<Ray_t, 13> rays;
	size_t next = 0;
	bool is_known = false;

	float meters = 0.0f, openness = 1.0f; // On average

	Vector right;
	float speed = 0.0f, fastest = 0.0f;
	bool is_crouched = false, is_on_ground = false, is_under_water = false;
} scene;

static void LookAt(Ray_t &ray, Vector eyes)
{
	constexpr float REACH = 1600.0f;

	pmtrace_t hit = {};
	G::Engine.pEventAPI->EV_SetTraceHull(2);
	G::Engine.pEventAPI->EV_PlayerTrace(eyes, eyes + ray.direction * REACH, PM_STUDIO_IGNORE, -1, &hit);
	if (hit.startsolid || hit.allsolid)
		return;

	Vector before = eyes + ray.direction * max(0.0f, hit.fraction * REACH - 2.0f);
	ray.meters = hit.fraction * REACH * UNIT;
	ray.is_open = hit.fraction >= 1.0f || G::Engine.PM_PointContents(before, nullptr) == CONTENTS_SKY;
}

static void LookAround(Vector eyes)
{
	if (!scene.is_known)
	{
		for (int i = 0; i < 8; i++)
			scene.rays[i].direction = Vector(cosf(i * 0.7854f), sinf(i * 0.7854f), 0.0f);
		for (int i = 0; i < 4; i++)
			scene.rays[8 + i].direction = Vector(cosf(i * 1.5708f + 0.3f) * 0.6f, sinf(i * 1.5708f + 0.3f) * 0.6f, 0.8f);
		scene.rays[12].direction = Vector(0.0f, 0.0f, 1.0f);
	}

	// A few per frame are enough, nobody runs that fast.
	for (size_t i = 0; i < (scene.is_known ? 3 : scene.rays.size()); i++)
	{
		LookAt(scene.rays[scene.next], eyes);
		scene.next = (scene.next + 1) % scene.rays.size();
	}
	scene.is_known = true;

	float meters = 0.0f, open = 0.0f, weights = 0.0f;
	for (size_t i = 0; i < scene.rays.size(); i++)
	{
		// What is above decides whether it is a room.
		const float weight = i < 8 ? 1.0f : 2.5f;
		meters += min(scene.rays[i].meters, 25.0f) * weight;
		open += scene.rays[i].is_open ? weight : 0.0f;
		weights += weight;
	}

	scene.meters = meters / weights;
	scene.openness = open / weights;
}

//
// Steps
//

enum Surface_t
{
	SURFACE_HARD,
	SURFACE_WOOD,
	SURFACE_SOFT,	// Swallows its echo
	SURFACE_LOOSE,
	SURFACE_WATER,
	SURFACE_CRAWL,
};

static struct
{
	std::string base; // "player/footsteps/wood"
	Surface_t surface = SURFACE_HARD;
	int takes[2] = { -1, -1 };
	bool is_left = false;
	float volume = 0.0f, time = -10.0f;
	unsigned count = 0, settled = 0, echoes = 0;
	float seconds = 0.0f, wet = 0.0f;
} last;

// The game has its own numbers for everything that matters to it.
static float Random(float from, float to)
{
	static unsigned state = 0x9E3779B9;
	state ^= state << 13;
	state ^= state >> 17;
	state ^= state << 5;
	return from + (to - from) * ((state >> 8) / 16777216.0f);
}

static Surface_t SurfaceOf(const std::string &base)
{
	const auto name = base.substr(base.rfind('/') + 1);

	if (name == "crawl")
		return SURFACE_CRAWL;
	if (name == "splash" || name == "wade")
		return SURFACE_WATER;
	if (name == "carpet" || name == "snow")
		return SURFACE_SOFT;
	if (name == "grass" || name == "dirt" || name == "mud" || name == "sand" || name == "gravel" || name == "paper")
		return SURFACE_LOOSE;
	return name == "wood" ? SURFACE_WOOD : SURFACE_HARD;
}

// Any of the four recordings but the last two
static int NextTake()
{
	int take;
	do
		take = 1 + static_cast<int>(Random(0.0f, 3.999f));
	while (take == last.takes[0] || take == last.takes[1]);

	last.takes[1] = last.takes[0];
	last.takes[0] = take;
	return take;
}

static void Add(Voice_t voice)
{
	if (voice.samples && gVoices.size() < MOST_VOICES)
	{
		voice.step = last.count;
		gVoices.push_back(std::move(voice));
	}
}

static float TimeScale()
{
	return gTimeScale ? (1.0f + gTimeScale->value) * 0.5f : 1.0f;
}

// What the walls and the room send back
static void AddEchoes(const Samples_t &samples, float volume, float rate, int delay)
{
	const float strength = min(2.0f, Comfort::Value(Comfort::STEP_REFLECTIONS));

	static constexpr float SWALLOWED[] = { 0.14f, 0.22f, 0.5f, 0.34f, 0.2f, 0.25f }; // By the floor
	const float swallowed = SWALLOWED[last.surface];
	const float hard = 1.0f - swallowed;

	// The nearest walls answer one by one, from where they are.
	std::array<const Ray_t *, 13> walls;
	size_t count = 0;
	for (const auto &ray : scene.rays)
		if (!ray.is_open)
			walls[count++] = &ray;

	std::sort(walls.begin(), walls.begin() + count, [](const Ray_t *a, const Ray_t *b) { return a->meters < b->meters; });

	for (size_t i = 0; i < count && i < 7; i++)
	{
		const float meters = walls[i]->meters;

		Voice_t echo;
		echo.samples = samples;
		echo.rate = rate;
		echo.is_echo = true;
		echo.delay = delay + static_cast<int>(2.0f * meters / SOUND_SPEED * Random(0.96f, 1.04f) * RATE);
		echo.dull = Dull(7500.0f * hard / (1.0f + meters * 0.12f));

		// A wall far away in the open is heard well, as nothing else is.
		const float loudness = volume * strength * hard * 0.75f * (1.6f / (1.6f + 2.0f * meters)) * (1.0f + scene.openness * 1.2f);
		const float side = DotProduct(walls[i]->direction, scene.right) * 0.8f;
		echo.left = loudness * sqrtf((1.0f - side) * 0.5f);
		echo.right = loudness * sqrtf((1.0f + side) * 0.5f);

		if (loudness > volume * 0.01f)
		{
			Add(std::move(echo));
			++last.echoes;
		}
	}

	// Then the whole room, longer the bigger and the harder it is. What goes out into
	// the sky never comes back.
	const float closed = powf(1.0f - scene.openness, 1.5f);
	last.seconds = min(2.6f, max(0.15f, 0.045f * scene.meters / (swallowed + scene.openness)));
	last.wet = strength * closed * sqrtf(hard) * (0.5f / (1.0f + scene.meters * 0.03f));

	if (last.wet < 0.01f)
		return;

	gRoom.Set(last.seconds, 5200.0f * hard);
	gRoom.Wake();

	Voice_t send;
	send.samples = samples;
	send.rate = rate;
	send.is_echo = true;
	send.send = volume * last.wet;
	send.delay = delay + static_cast<int>(min(0.04f, scene.meters / SOUND_SPEED) * RATE);
	Add(std::move(send));
}

static std::string Take(int number)
{
	return last.base + std::to_string(number) + ".wav";
}

// How a step sounds, by the way of walking
struct Gait_t
{
	float loudness = 1.0f, rate = 1.0f, hertz = 11000.0f;
	float weight = 0.0f;			// The low part
	float rise = 0.0f, toes = 1.0f; // Sneaking rolls the foot down, sprinting hardly uses the heel
	bool has_both_feet = false;
};

static Gait_t GaitOf(float volume)
{
	const bool is_jump = volume >= 0.99f, is_landing = !is_jump && volume >= 0.8f;

	if (last.surface == SURFACE_CRAWL)
		return {};
	if (last.surface == SURFACE_WATER)
		return { .weight = scene.speed > 150.0f ? 0.5f : 0.2f };
	if (is_jump)
		return { .loudness = 0.8f, .rate = 1.06f, .weight = 0.5f, .toes = 0.5f };
	if (is_landing)
		return { .rate = 0.96f, .weight = 1.5f, .has_both_feet = true };
	if (scene.is_crouched)
		return { .loudness = 1.4f, .rate = 0.98f, .hertz = 3800.0f, .rise = 0.012f };
	if (volume < 0.35f)
		return { .hertz = 7000.0f, .weight = 0.35f, .rise = 0.003f };
	if (scene.speed > 290.0f)
		return { .loudness = 1.08f, .rate = 0.97f, .weight = 1.1f, .toes = 0.4f };
	return { .weight = 0.65f };
}

static bool PlayEnhanced(float volume, const Gait_t &gait)
{
	const auto heel = Load(Take(NextTake()));
	if (!heel)
		return false;

	const bool has_echoes = Comfort::IsOn(Comfort::STEP_REFLECTIONS) && !scene.is_under_water;
	const float time = TimeScale();

	last.is_left = !last.is_left;
	volume *= gait.loudness * Random(0.86f, 1.12f);

	// The feet are a little to the sides.
	const float close = 1.06f, away = 0.74f;
	const float left = last.is_left ? close : away, right = last.is_left ? away : close;

	Voice_t voice;
	voice.samples = heel;
	voice.rate = gait.rate * Random(0.95f, 1.05f) * time;
	voice.dull = Dull(gait.hertz * Random(0.85f, 1.15f));
	voice.left = volume * left;
	voice.right = volume * right;
	voice.rise = gait.rise * RATE;
	voice.kept = gait.toes;
	Add(voice);

	if (has_echoes)
		AddEchoes(heel, volume, voice.rate, 0);

	if (gait.weight > 0.0f)
	{
		Voice_t weight;
		weight.samples = heel;
		weight.rate = WEIGHT_RATE * time;
		weight.dull = Dull(WEIGHT_HERTZ);
		weight.left = weight.right = volume * gait.weight * heel->weight * 0.6f;
		Add(std::move(weight));
	}

	if (gait.has_both_feet)
	{
		Voice_t other;
		other.samples = Load(Take(NextTake()));
		other.rate = voice.rate * Random(0.94f, 1.02f);
		other.delay = static_cast<int>(Random(0.022f, 0.038f) * RATE / time);
		other.left = volume * 0.75f * right;
		other.right = volume * 0.75f * left;

		if (has_echoes && other.samples)
			AddEchoes(other.samples, volume * 0.75f, other.rate, other.delay);
		Add(std::move(other));
	}

	return true;
}

} // namespace

bool Steps::Play(const char *name, float volume)
{
	const bool is_enhanced = Comfort::IsOn(Comfort::FOOTSTEPS), has_echoes = Comfort::IsOn(Comfort::STEP_REFLECTIONS);

	if (!gIsInstalled || (!is_enhanced && !has_echoes) || !gHiSound || gHiSound->value <= 0.0f || volume <= 0.0f)
		return false;

	std::string file = name;
	std::transform(file.begin(), file.end(), file.begin(), [](char c) { return c == '\\' ? '/' : static_cast<char>(tolower(c)); });

	if (!file.starts_with("player/footsteps/") || !file.ends_with(".wav") || file.size() < 23 || file.find("twig_snap") != std::string::npos)
		return false;

	const char number = file[file.size() - 5];
	if (number < '1' || number > '4')
		return false;

	const float now = G::Engine.GetClientTime();

	// Landing plays two at once, and the game lets the second cut off the first.
	if (fabsf(now - last.time) < 0.02f)
		std::erase_if(gVoices, [](const Voice_t &voice) { return voice.step == last.count; });

	const auto base = file.substr(0, file.size() - 5);
	if (base != last.base)
	{
		last.base = base;
		last.surface = SurfaceOf(base);
	}

	++last.count;
	last.time = now;
	last.volume = volume;

	if (is_enhanced)
		return PlayEnhanced(volume, GaitOf(volume));

	// The game plays the step itself, only the walls are missing.
	if (!scene.is_under_water)
		if (const auto samples = Load(file))
			AddEchoes(samples, volume, TimeScale(), 0);
	return false;
}

void Steps::Frame(const ref_params_s *view)
{
	const bool is_enhanced = Comfort::IsOn(Comfort::FOOTSTEPS);

	scene.speed = Vector(view->simvel[0], view->simvel[1], view->simvel[2]).Length2D();
	scene.is_crouched = view->viewheight[2] < 20;
	scene.is_on_ground = view->onground != 0;
	scene.is_under_water = view->waterlevel > 2;
	scene.right = Vector(view->right[0], view->right[1], view->right[2]);

	if (Comfort::IsOn(Comfort::STEP_REFLECTIONS))
		LookAround(Vector(view->vieworg[0], view->vieworg[1], view->vieworg[2]));

	// Who stops puts the other foot down, too.
	const float now = view->time;
	scene.fastest = max(scene.speed, scene.fastest - 900.0f * max(0.0f, view->frametime));

	if (is_enhanced && scene.fastest > 70.0f && scene.speed < 15.0f)
	{
		const float passed = now - last.time;
		if (scene.is_on_ground && passed > 0.12f && passed < 0.7f && last.volume < 0.8f && last.surface != SURFACE_CRAWL && !last.base.empty())
		{
			++last.count;
			++last.settled;
			PlayEnhanced(last.volume * 0.5f, { .rate = 1.03f, .hertz = 4500.0f, .weight = 0.2f, .rise = 0.006f });
			last.time = now;
		}
		scene.fastest = 0.0f;
	}
}

void Steps::Reset()
{
	gVoices.clear();
	gRoom.Clear();
	scene = {};
	last = {};
}

void Steps::Print()
{
	G::Engine.Con_Printf("Steps: %u, last on %s, volume %.2f, speed %.0f, stops: %u\n", last.count, last.base.c_str(), last.volume, scene.speed, last.settled);
	G::Engine.Con_Printf("Room: %.1f m, %.0f%% open, echoes: %u, rings for %.2f s at %.0f%%\n", scene.meters, scene.openness * 100.0f, last.echoes, last.seconds, last.wet * 100.0f);
}

bool Steps::Install(const Fixes::Module &engine)
{
	gEngine = engine.At<BYTE>(0);
	gHiSound = G::Engine.pfnGetCvarPointer("hisound");
	gTimeScale = G::Engine.pfnGetCvarPointer("sys_timescale");
	gLoadSound = engine.At<Cached_t *(Sfx_t *, void *)>(0xCB0B0);

	// "snd_p = paintbuffer" tells where the engine mixes.
	const auto code = engine.At<BYTE>(0xCBD78);
	if (code[0] != 0xC7 || code[1] != 0x05 || memcmp(gLoadSound, "\x55\x8B\xEC", 3))
		return false;

	gPaint = *reinterpret_cast<Pair_t **>(code + 6);
	orgRoomFX = engine.At<void(int, int, int)>(0xCEFBA);
	gVoices.reserve(MOST_VOICES);

	return gIsInstalled = engine.Call(0xCD4D5, 0xCEFBA, hkRoomFX);
}
