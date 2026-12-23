#include "acoustics.hpp"

#include "room.hpp"
#include "steps.hpp"

#include "common/comfort.hpp"
#include "common/settings.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace
{
	constexpr float UNIT = 0.0254f; // Meters
	constexpr float SOUND_SPEED = 343.0f;
	constexpr int PIECE = 1024; // The engine mixes up to this much at once
	constexpr int CHANNELS = 128, FIRST = 4; // The first four are the wind of the map

	struct Sfx_t
	{
		char name[64];
	};

	struct Channel_t
	{
		Sfx_t *sound;
		int left, right, end, position, looping, entity, channel;
		float origin[3], distance;
		int volume, sentence, word, pitch, rear_left, rear_right;
	};
	static_assert(sizeof(Channel_t) == 0x48);

	struct Pair_t
	{
		int left, right;
	};

	//
	// What is known about each channel
	//
	struct Way_t
	{
		// The channel is used again and again, so this tells whether it is still the same.
		const Sfx_t *sound = nullptr;
		int entity = 0, channel = 0;

		bool is_heard = false; // Has been painted before
		bool echoes = false;
		float blocked = 0.0f, wanted = 0.0f; // 0 open, 1 behind thick walls
		float send = 0.0f;
		float low[4] = {};
	};

	BYTE *gEngine;
	bool gIsInstalled;
	cvar_t *gEcho, *gMuffle;
	Channel_t *gChannels;
	Pair_t *gPaint;
	Way_t gWays[CHANNELS];
	size_t gNext;
	Vector gEyes;
	int gSelf = 1;
	bool gIsCamera;

	// In which of its passes the engine is: sounds with half the rate come first.
	bool gIsFine, gIsVoice;

	float gSend[PIECE];
	bool gHasSend;

	unsigned gTraces, gMuffled, gShots; // For smn_steps

	int &Count()
	{
		return *reinterpret_cast<int *>(gEngine + 0xA649EC);
	}

	//
	// The first echoes of the nearest walls: one long delay that is read at a few places
	//
	struct Tap_t
	{
		int delay = 0;
		float left = 0.0f, right = 0.0f;
	};

	using Taps_t = std::array<Tap_t, 6>;

	constexpr int LONGEST = 1 << 13; // 64 m there and back

	std::array<float, LONGEST> gPast;
	unsigned gPastAt;
	int gPastQuiet = LONGEST;
	float gPastLow;
	Taps_t gTaps, gNewTaps;
	bool gHasNewTaps;

	Room gRoom;
	float gWet, gSeconds;

	//
	// Shots
	//
	using Samples_t = std::shared_ptr<const std::vector<float>>;

	struct Shot_t
	{
		Samples_t samples;
		size_t at;
	};

	std::vector<Shot_t> gShotsNow;

	// Any normal WAV file, made as fine as the engine mixes. The weapons have 96000 Hz.
	Samples_t Load(const std::string &path)
	{
		static std::map<std::string, Samples_t> loaded;
		const auto [it, is_new] = loaded.try_emplace(path);
		if (!is_new)
			return it->second;

		std::ifstream file(path, std::ios::binary);
		char head[12];
		if (!file.read(head, 12) || memcmp(head, "RIFF", 4) || memcmp(head + 8, "WAVE", 4))
			return nullptr;

		struct Format_t
		{
			WORD kind, channels;
			DWORD rate, bytes;
			WORD block, bits;
		} format = {};

		for (struct { char name[4]; DWORD size; } part; file.read(reinterpret_cast<char *>(&part), 8);)
		{
			const auto next = file.tellg() + static_cast<std::streamoff>(part.size + (part.size & 1));

			if (!memcmp(part.name, "fmt ", 4) && part.size >= sizeof(format))
				file.read(reinterpret_cast<char *>(&format), sizeof(format));
			else if (!memcmp(part.name, "data", 4))
			{
				const int bytes = format.bits / 8;
				if ((format.kind != 1 && format.kind != 0xFFFE) || bytes < 1 || bytes > 3 || !format.channels || format.channels > 2
					|| format.block != bytes * format.channels || format.rate < 8000 || format.rate > 192000)
					return nullptr;

				// The echo of two seconds is enough.
				std::vector<BYTE> data(min(part.size, format.rate * 2 * format.block));
				file.read(reinterpret_cast<char *>(data.data()), data.size());
				const size_t count = static_cast<size_t>(file.gcount()) / format.block;
				const float step = static_cast<float>(format.rate) / RATE;

				const auto value = [&](size_t i)
					{
						float sum = 0.0f;
						for (int c = 0; c < format.channels; c++)
						{
							const BYTE *at = &data[i * format.block + c * bytes];
							sum += bytes == 1 ? (at[0] - 128) * 256.0f : bytes == 2 ? static_cast<short>(at[0] | at[1] << 8)
								: static_cast<short>(at[1] | at[2] << 8) + at[0] / 256.0f;
						}
						return sum / format.channels;
					};

				auto samples = std::make_shared<std::vector<float>>();
				samples->reserve(static_cast<size_t>(count / step) + 1);
				for (float at = 0.0f; at + step < count; at += step)
				{
					// The mean of all that become one keeps high notes from turning into others.
					float sum = 0.0f;
					const size_t from = static_cast<size_t>(at), to = max(from + 1, static_cast<size_t>(at + step));
					for (size_t i = from; i < to; i++)
						sum += value(i);
					samples->push_back(sum / (to - from));
				}
				return it->second = samples;
			}
			file.seekg(next);
		}
		return nullptr;
	}

	//
	// The way from a sound to the ears
	//
	bool IsOpen(Vector from, Vector to, int entity, Vector *end = nullptr)
	{
		pmtrace_t hit = {};
		gTraces++;
		G::Engine.pEventAPI->EV_SetTraceHull(2);
		G::Engine.pEventAPI->EV_PlayerTrace(from, to, PM_STUDIO_IGNORE, -1, &hit);

		if (end)
			*end = from + (to - from) * hit.fraction;
		if (hit.startsolid || hit.allsolid)
			return false;
		if (hit.fraction >= 1.0f)
			return true;

		// Doors and machines are heard through themselves, and many sounds of the map are
		// inside of the wall that they belong to.
		const auto what = hit.ent > 0 ? G::Engine.pEventAPI->EV_GetPhysent(hit.ent) : nullptr;
		return (what && what->info == entity && entity > 0) || (to - from).Length() * (1.0f - hit.fraction) < 40.0f;
	}

	float Blocked(Vector eyes, Vector source, int entity)
	{
		Vector way = source - eyes;
		const float distance = way.Length();
		if (distance < 48.0f)
			return 0.0f;
		way = way * (1.0f / distance);

		Vector here;
		if (IsOpen(eyes, source, entity, &here))
			return 0.0f;

		// Around an edge, or through a gap
		const float wide = min(56.0f, distance * 0.3f);
		const Vector side = Vector(way.y, -way.x, 0.0f) * wide;
		float open = 0.0f;
		for (const Vector &beside : { side, side * -1.0f, Vector(0.0f, 0.0f, wide * 0.7f) })
		{
			if (IsOpen(eyes, eyes + beside, 0) && IsOpen(eyes + beside, source, entity))
				open = max(open, 0.75f);
			else if (IsOpen(eyes, source + beside, entity))
				open = max(open, 0.6f);
			if (open >= 0.75f)
				break;
		}
		if (open > 0.0f)
			return 1.0f - open;

		// Everything between the first wall from here and the first one from there
		Vector there;
		IsOpen(source, eyes, 0, &there);
		const float between = max(0.0f, distance - (here - eyes).Length() - (there - source).Length()) * UNIT;
		return 0.6f + 0.4f * min(1.0f, between / 7.0f);
	}

	bool Echoes(const Channel_t &channel)
	{
		const char *name = channel.sound->name;
		if (*name == '*' || *name == '!' || *name == '#')
			name++;

		// Steps have an echo of their own.
		if (!_strnicmp(name, "player/footsteps/", 17))
			return !Comfort::IsOn(Comfort::STEP_REFLECTIONS);

		const auto player = G::Engine.GetLocalPlayer();
		if (!player || (channel.entity != player->index && (!gIsCamera || channel.entity != gSelf)))
			return true;

		// The menus, music and thoughts are not in the room.
		return !_strnicmp(name, "weapons", 7) || !_strnicmp(name, "player/", 7) || !_strnicmp(name, "items/", 6);
	}

	// The main menu plays sounds too. Without a map the engine has no entities, and what it
	// returns for any but the first one is not null, but can't be read either.
	bool HasMap()
	{
		const auto world = G::Engine.GetEntityByIndex(0);
		return world && world->model;
	}

	// The padlock, keypad or machine that Simon has in his hands is never behind a wall. The
	// picture can come from a camera then, and its place is often inside of what it belongs to.
	bool IsInUse(const Vector &source, const Vector &eyes)
	{
		return (gIsCamera || Comfort::IsScreenOpen()) && (source - eyes).Length() < 200.0f;
	}

	void Look(int index, Vector eyes, int player)
	{
		const auto &channel = gChannels[index];
		auto &way = gWays[index];

		way.echoes = channel.distance > 0.0f && channel.channel != -1 && Echoes(channel);
		const Vector source(channel.origin[0], channel.origin[1], channel.origin[2]);
		if (channel.distance <= 0.0f || channel.entity == player || IsInUse(source, eyes))
		{
			way.wanted = 0.0f;
			way.send = 1.0f;
			return;
		}

		way.wanted = gMuffle->value > 0.0f ? min(1.0f, Blocked(eyes, source, channel.entity) * gMuffle->value) : 0.0f;

		// The room is as loud everywhere, only the sound itself gets less with the distance.
		// What hums all the time would fill it.
		way.send = 1.0f + 0.6f * min(1.5f, (source - eyes).Length() * UNIT / 15.0f);
		if (index >= 28)
			way.send *= 0.35f;
	}

	bool IsSame(const Way_t &way, const Channel_t &channel)
	{
		return way.sound == channel.sound && way.entity == channel.entity && way.channel == channel.channel;
	}

	//
	// Painting. The engine adds one channel after the other to its buffer: what a channel has
	// added is the difference, and that is all that has to be changed.
	//
	Pair_t gBefore[PIECE * 2];

	bool IsPlain(const Channel_t *channel)
	{
		const auto index = channel - gChannels;
		if (!gIsInstalled || gIsVoice || index < FIRST || index >= CHANNELS || !channel->sound)
			return true;
		if (gEcho->value <= 0.0f && gMuffle->value <= 0.0f)
			return true;

		auto &way = gWays[index];
		if (!IsSame(way, *channel))
		{
			way = {}; // Will be looked at in the next frame.
			return true;
		}
		return way.blocked <= 0.0f && way.wanted <= 0.0f && (!way.echoes || !Acoustics::HasEcho());
	}

	template <typename Paint_t>
	void Around(const Channel_t *channel, Pair_t *out, int offset, int count, Paint_t &&paint)
	{
		const int most = gIsFine ? PIECE : PIECE / 2;
		if (count <= 0 || offset < 0 || offset + count > most || out != gPaint || IsPlain(channel))
			return paint();

		auto &way = gWays[channel - gChannels];
		Pair_t *const at = out + offset;
		memcpy(gBefore, at, count * sizeof(Pair_t));
		paint();

		// A new sound starts as it is, one that goes on changes in about a fifth of a second.
		const float rate = gIsFine ? RATE : RATE / 2;
		if (!way.is_heard)
			way.blocked = way.wanted;
		way.is_heard = true;

		const float from = way.blocked;
		way.blocked += (way.wanted - way.blocked) * min(1.0f, count / (rate * 0.08f));
		if (fabsf(way.blocked - way.wanted) < 0.005f)
			way.blocked = way.wanted;

		// 14000 Hz in the open, 1500 behind a door, 350 behind thick walls
		const float dull = 1.0f - expf(-6.2832f * 14000.0f * expf(-3.7f * way.blocked) / rate);
		const bool is_dull = way.blocked > 0.0f || from > 0.0f;
		const float send = way.echoes && Acoustics::HasEcho() ? way.send * 0.5f : 0.0f;
		float volume = 1.0f - 0.45f * from;
		const float change = (from - way.blocked) * 0.45f / count;

		for (int i = 0; i < count; i++, volume += change)
		{
			float left = static_cast<float>(at[i].left - gBefore[i].left), right = static_cast<float>(at[i].right - gBefore[i].right);
			if (is_dull)
			{
				way.low[0] += (left - way.low[0]) * dull;
				way.low[1] += (way.low[0] - way.low[1]) * dull;
				way.low[2] += (right - way.low[2]) * dull;
				way.low[3] += (way.low[2] - way.low[3]) * dull;
				left = way.low[1] * volume;
				right = way.low[3] * volume;
				at[i].left = gBefore[i].left + static_cast<int>(left);
				at[i].right = gBefore[i].right + static_cast<int>(right);
			}

			const float sent = (left + right) * send;
			if (gIsFine)
				gSend[offset + i] += sent;
			else
			{
				gSend[(offset + i) * 2] += sent;
				gSend[(offset + i) * 2 + 1] += sent;
			}
		}

		if (!is_dull)
		{
			way.low[0] = way.low[1] = static_cast<float>(at[count - 1].left - gBefore[count - 1].left);
			way.low[2] = way.low[3] = static_cast<float>(at[count - 1].right - gBefore[count - 1].right);
		}
		else
			gMuffled++;
		gHasSend = gHasSend || send > 0.0f;
	}

	void(*orgMixChannels)(int, int, int);
	int(*orgPaintWords)(Pair_t *, Channel_t *, void *, int, int, int, int);
	void(*orgPaint8)(Channel_t *, void *, int);
	void(*orgPaint8Fast)(Channel_t *, void *, int);
	void(*orgPaint8At)(Pair_t *, Channel_t *, void *, int, int);
	void(*orgPaint16At)(Pair_t *, Channel_t *, short *, int, int, int);

	void hkMixChannels(int end, int is_fine, int is_voice)
	{
		gIsFine = is_fine != 0;
		gIsVoice = is_voice != 0;
		orgMixChannels(end, is_fine, is_voice);
	}

	int hkPaintWords(Pair_t *out, Channel_t *channel, void *data, int count, int pitch, int shorter, int offset)
	{
		int ret = 0;
		Around(channel, out, offset, count, [&] { ret = orgPaintWords(out, channel, data, count, pitch, shorter, offset); });
		return ret;
	}

	void hkPaint8(Channel_t *channel, void *data, int count)
	{
		Around(channel, gPaint, 0, count, [&] { orgPaint8(channel, data, count); });
	}

	void hkPaint8Fast(Channel_t *channel, void *data, int count)
	{
		Around(channel, gPaint, 0, count, [&] { orgPaint8Fast(channel, data, count); });
	}

	void hkPaint8At(Pair_t *out, Channel_t *channel, void *data, int count, int offset)
	{
		Around(channel, out, offset, count, [&] { orgPaint8At(out, channel, data, count, offset); });
	}

	void hkPaint16At(Pair_t *out, Channel_t *channel, short *data, int count, int offset, int is_voice)
	{
		Around(channel, out, offset, count, [&] { orgPaint16At(out, channel, data, count, offset, is_voice); });
	}

	int RoomType()
	{
		static const auto type = G::Engine.pfnGetCvarPointer("room_type");
		return type ? static_cast<int>(type->value) : 0;
	}

	// The nearest walls answer one by one, from where they are, and then the whole room.
	void SetRoom()
	{
		const auto &space = Steps::Space();
		const float strength = min(2.0f, gEcho->value);
		const float closed = powf(1.0f - space.openness, 1.5f);

		Taps_t taps = {};
		for (size_t i = 0; i < space.count && i < taps.size(); i++)
		{
			const float meters = space.walls[i].meters, side = space.walls[i].side * 0.8f;
			const float loudness = strength * 0.4f * (1.6f / (1.6f + 2.0f * meters)) * (1.0f + space.openness);
			taps[i].delay = std::clamp(static_cast<int>(2.0f * meters / SOUND_SPEED * RATE), 1, LONGEST - PIECE - 1);
			taps[i].left = loudness * sqrtf((1.0f - side) * 0.5f);
			taps[i].right = loudness * sqrtf((1.0f + side) * 0.5f);
		}

		// Small rooms have carpets and curtains, large ones are made of concrete.
		const float swallowed = 0.26f - 0.1f * std::clamp((space.meters - 2.0f) / 6.0f, 0.0f, 1.0f);
		float seconds = min(2.8f, max(0.15f, 0.045f * space.meters / (swallowed + space.openness))), wet = closed * (0.42f / (1.0f + space.meters * 0.025f));

		// Where the map asks for an echo there is at least as much as in the game.
		static constexpr struct { float seconds, wet; } c_kinds[] = {
			{ 0.0f, 0.0f }, { 0.5f, 0.2f }, { 0.5f, 0.3f }, { 0.8f, 0.3f }, { 1.1f, 0.3f }, // None, generic, metal
			{ 1.3f, 0.4f }, { 1.8f, 0.42f }, { 2.4f, 0.45f }, { 0.9f, 0.32f }, { 1.3f, 0.34f }, { 1.8f, 0.36f }, // Tunnel, chamber
			{ 0.8f, 0.3f }, { 1.1f, 0.32f }, { 1.5f, 0.34f }, { 0.0f, 0.0f }, { 0.0f, 0.0f }, { 0.0f, 0.0f }, // Bright, water
			{ 0.8f, 0.3f }, { 1.2f, 0.33f }, { 1.7f, 0.36f }, { 0.6f, 0.12f }, { 0.8f, 0.14f }, { 1.0f, 0.16f }, // Concrete, outside
			{ 1.8f, 0.4f }, { 2.3f, 0.43f }, { 2.8f, 0.46f }, // Cavern
		};
		const int kind = RoomType();
		if (kind > 0 && kind < static_cast<int>(_countof(c_kinds)))
		{
			seconds = max(seconds, c_kinds[kind].seconds);
			wet = max(wet, c_kinds[kind].wet);
		}
		gSeconds = seconds;
		gWet = strength * wet;

		// While the old ones still fade out, the next change waits.
		if (gHasNewTaps)
			return;
		for (size_t i = 0; i < taps.size(); i++)
			if (abs(taps[i].delay - gTaps[i].delay) > 6 || fabsf(taps[i].left - gTaps[i].left) + fabsf(taps[i].right - gTaps[i].right) > 0.01f)
				gHasNewTaps = true;
		if (gHasNewTaps)
			gNewTaps = taps;
	}
}

void Acoustics::Register()
{
	gEcho = Settings::Register("smn_room_echo", "1");
	gMuffle = Settings::Register("smn_muffled_sounds", "1");
}

bool Acoustics::HasEcho()
{
	return gIsInstalled && gEcho->value > 0.0f && !Steps::Space().is_under_water;
}

// The map only says "tunnel" or "hall" for large areas, ours has looked at the walls. The
// strange ones, and those for water, are more than a room.
bool Acoustics::ReplacesRoom()
{
	const int kind = RoomType();
	return HasEcho() && !(kind >= 14 && kind <= 16) && kind < 26;
}

bool Acoustics::IsRinging()
{
	return gIsInstalled && (gHasSend || !gShotsNow.empty() || gPastQuiet < LONGEST || gRoom.IsRinging());
}

void Acoustics::Shot(const char *path)
{
	if (!HasEcho() || gShotsNow.size() >= 12)
		return;

	if (auto samples = Load(path))
	{
		gShotsNow.push_back({ std::move(samples), 0 });
		gShots++;
	}
}

void Acoustics::Mix(float *left, float *right, int count)
{
	for (auto &shot : gShotsNow)
	{
		const size_t size = min(static_cast<size_t>(count), shot.samples->size() - shot.at);
		for (size_t i = 0; i < size; i++)
			gSend[i] += (*shot.samples)[shot.at + i] * 1.5f; // Louder than anything else
		shot.at += size;
	}
	std::erase_if(gShotsNow, [](const Shot_t &shot) { return shot.at >= shot.samples->size(); });

	float loudest = 0.0f;
	for (int i = 0; i < count; i++)
		loudest = max(loudest, fabsf(gSend[i]));
	const bool is_loud = loudest > 1.0f;
	gPastQuiet = is_loud ? 0 : gPastQuiet + count;

	if (gPastQuiet < LONGEST + PIECE)
	{
		const float dull = Dull(6500.0f);
		for (int i = 0; i < count; i++)
		{
			gPastLow += (gSend[i] - gPastLow) * dull;
			gPast[(gPastAt + i) % LONGEST] = gPastLow;
		}

		const auto add = [&](const Taps_t &taps, float from, float to)
			{
				for (const auto &tap : taps)
				{
					if (!tap.delay)
						continue;
					float fade = from;
					const float step = (to - from) / count;
					for (int i = 0; i < count; i++, fade += step)
					{
						const float value = gPast[(gPastAt + i - tap.delay) % LONGEST] * fade;
						left[i] += value * tap.left;
						right[i] += value * tap.right;
					}
				}
			};

		add(gTaps, 1.0f, gHasNewTaps ? 0.0f : 1.0f);
		if (gHasNewTaps)
			add(gNewTaps, 0.0f, 1.0f);
	}
	gPastAt += count;
	if (gHasNewTaps)
		gTaps = gNewTaps;
	gHasNewTaps = false;

	if (is_loud && gWet > 0.01f)
	{
		if (!gRoom.IsRinging())
			gRoom.Set(gSeconds, 4200.0f);
		gRoom.Wake();
	}
	if (gRoom.IsRinging())
	{
		gRoom.Set(gSeconds, 4200.0f);
		for (int i = 0; i < count; i++)
			gSend[i] *= gWet;
		gRoom.Mix(gSend, left, right, count);
	}

	std::fill_n(gSend, PIECE, 0.0f);
	gHasSend = false;
}

void Acoustics::Frame(const ref_params_s *view)
{
	if (!gIsInstalled || (gEcho->value <= 0.0f && gMuffle->value <= 0.0f))
		return;

	gEyes = Vector(view->vieworg[0], view->vieworg[1], view->vieworg[2]);
	if (const auto player = G::Engine.GetLocalPlayer())
		gSelf = player->index;

	// Through a camera the engine plays the sounds of the menus at the camera. The room stays
	// the one where Simon is.
	gIsCamera = view->viewentity > view->maxclients;
	if (gIsCamera)
		gSelf = view->viewentity;
	else if (gEcho->value > 0.0f)
		SetRoom();
	OnStart();

	// A few per frame, one after the other
	const size_t count = max(0, min(Count(), CHANNELS) - FIRST);
	int looks = 0;
	for (size_t i = 0; i < count && looks < 3; i++)
	{
		gNext = (gNext + 1) % count;
		const auto &channel = gChannels[FIRST + gNext];
		if (!channel.sound || (!channel.left && !channel.right))
			continue;

		Look(FIRST + static_cast<int>(gNext), gEyes, gSelf);
		looks++;
	}
}

// Before the first piece of it is mixed
void Acoustics::OnStart()
{
	if (!gIsInstalled || (gEcho->value <= 0.0f && gMuffle->value <= 0.0f))
		return;
	if (!HasMap())
		return;

	for (int i = FIRST; i < min(Count(), CHANNELS); i++)
	{
		const auto &channel = gChannels[i];
		if (!channel.sound || IsSame(gWays[i], channel))
			continue;

		gWays[i] = { channel.sound, channel.entity, channel.channel };
		Look(i, gEyes, gSelf);
	}
}

void Acoustics::Reset()
{
	for (auto &way : gWays)
		way = {};
	gShotsNow.clear();
	gPast.fill(0.0f);
	gPastQuiet = LONGEST + PIECE;
	gRoom.Clear();
	std::fill_n(gSend, PIECE, 0.0f);
	gHasSend = gHasNewTaps = false;
	gTaps = {};
}

void Acoustics::Print()
{
	G::Engine.Con_Printf("Echo: rings for %.2f s at %.0f%%, shots: %u. Muffled: %u pieces, %u looks\n", gSeconds, gWet * 100.0f, gShots, gMuffled, gTraces);
	for (int i = FIRST; i < min(Count(), CHANNELS); i++)
		if (gChannels[i].sound && IsSame(gWays[i], gChannels[i]))
			G::Engine.Con_Printf("  %3i %-40s blocked %.0f%%, echo %s\n", i, gChannels[i].sound->name, gWays[i].wanted * 100.0f, gWays[i].echoes ? "yes" : "no");
}

bool Acoustics::Install(const Fixes::Module &engine)
{
	gEngine = engine.At<BYTE>(0);
	gChannels = engine.At<Channel_t>(0xA64A20);

	const auto code = engine.At<BYTE>(0xCBD78);
	if (code[0] != 0xC7 || code[1] != 0x05 || *engine.At<void *>(0xCC9D3) != gChannels)
		return false;
	gPaint = *reinterpret_cast<Pair_t **>(code + 6);

	orgMixChannels = engine.At<void(int, int, int)>(0xCC9B7);
	orgPaintWords = engine.At<int(Pair_t *, Channel_t *, void *, int, int, int, int)>(0xD033A);
	orgPaint8 = engine.At<void(Channel_t *, void *, int)>(0xCD579);
	orgPaint8Fast = engine.At<void(Channel_t *, void *, int)>(0x113578);
	orgPaint8At = engine.At<void(Pair_t *, Channel_t *, void *, int, int)>(0xCD6F0);
	orgPaint16At = engine.At<void(Pair_t *, Channel_t *, short *, int, int, int)>(0xCD88E);

	return gIsInstalled = engine.Call(0xCD0C7, 0xCC9B7, hkMixChannels) && engine.Call(0xCD4C5, 0xCC9B7, hkMixChannels) && engine.Call(0xCD4F7, 0xCC9B7, hkMixChannels)
		&& engine.Call(0xCCE66, 0xD033A, hkPaintWords) && engine.Call(0xCCE93, 0xCD579, hkPaint8) && engine.Call(0xCCEC8, 0x113578, hkPaint8Fast)
		&& engine.Call(0xCCEE6, 0xCD6F0, hkPaint8At) && engine.Call(0xCCF64, 0xCD88E, hkPaint16At);
}
