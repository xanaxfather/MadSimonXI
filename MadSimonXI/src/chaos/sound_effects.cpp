#include "events.hpp"
#include "log/black_box.hpp"
#include "player/movement.hpp"

#include <algorithm>

#include "utils/ent_utils.hpp"
#include "utils/mem_utils.hpp"

//
// Every sound of the game goes through two functions of the engine. Here they
// get another pitch, another place, or become another sound.
//
using namespace Chaos;

static P::Internal::StartSound_t orgStartDynamicSound;
static P::Internal::StartSound_t orgStartStaticSound;

// sound_mix.cpp
extern void SetMix(const Mix_t &mix);

static float gPitch = 1.0f;
static float gWobble;
static int gMode;

// The engine's own structures
struct SoundCache_t
{
	int length;
	int loopstart; // -1 if it is played once
};

struct Sound_t
{
	char name[64];
	SoundCache_t *cache; // Null until it was loaded
	int servercount;
};

struct Echo_t
{
	Sound_t *sound;
	Vector origin;
	float volume, attenuation;
	int pitch;
	float at;
};

static std::vector<Echo_t> gEchoes;
static bool gIsEcho;

// Sounds without an end that were started by an event.
struct Loop_t
{
	const Event_t *event;
	int entity, channel;
	Sound_t *sound;
};

static std::vector<Loop_t> gLoops;
static bool gIsOwn; // The sound comes from an event
static bool gIsLong; // It has to stop together with it, even if it has an end

constexpr int StopFlag = 1 << 5;

constexpr int PlainFlags = 0; // Neither a stop nor a change of one that is already playing
constexpr int StreamChannel = 5;

static Sound_t *Find(const char *name)
{
	return static_cast<Sound_t *>(P::PrecacheSound(name));
}

template <size_t N>
static Sound_t *AnySound(const char *const (&list)[N])
{
	return Find(list[RandomInt(0, static_cast<int>(N) - 1)]);
}

// One that the server has loaded for this map.
static Sound_t *Shuffled()
{
	const auto names = reinterpret_cast<const char **>(reinterpret_cast<BYTE *>(M::GetEngine().Handle) + 0x863FF0);
	const int count = U::Ent::LateLoading::SoundCount();

	for (int i = 0; i < 12 && count > 2; i++)
	{
		const char *name = names[RandomInt(1, count - 1)];

		// Those that never end would stay after the event.
		if (!name || !*name || *name == '!' || *name == '*' || strstr(name, "loop") || strstr(name, "ambience"))
			continue;

		auto sound = Find(name);
		if (sound && (!sound->cache || sound->cache->loopstart < 0))
			return sound;
	}

	return nullptr;
}

static Sound_t *Replace(Sound_t *sound)
{
	static const char *const c_baby[] = { "baby/b_alert1.wav", "baby/b_alert2.wav", "baby/b_alert3.wav", "baby/b_attack1.wav", "baby/b_attack2.wav",
		"baby/b_pain1.wav", "baby/b_pain2.wav", "baby/b_death1.wav", "saker/babylaugh12.wav" };
	static const char *const c_office[] = { "buttons/keyboard_type.wav", "common/page_turn.wav", "phone/telephone_button_press.wav", "phone/telephone_receiver_down.wav",
		"phone/telephone_receiver_up.wav", "buttons/computer_logon.wav", "buttons/computer_deny.wav", "buttons/lightswitch2.wav", "buttons/tape_insert.wav", "ui/buttonclick.wav" };
	static const char *const c_screams[] = { "ambience/dreamer_scream.wav", "ambience/sickscream.wav", "hanger/hangerscream1.wav", "hanger/hangerscream2.wav", "hanger/hangerscream3.wav",
		"slower/scream1.wav", "cutscene/doorscream.wav", "aompa/freakguyscream.wav", "aompa/freakguyscream2.wav", "zombie/zo_pain1.wav", "crazylady/lady_pain1.wav" };

	switch (gMode)
	{
	case SOUND_SHUFFLED: return Shuffled();
	case SOUND_BABY: return AnySound(c_baby);
	case SOUND_OFFICE: return AnySound(c_office);
	case SOUND_SCREAMS: return AnySound(c_screams);
	}

	return sound;
}

// Only while an event wants to show them
static std::vector<SoundFx::Heard_t> gHeard;

const std::vector<SoundFx::Heard_t> &SoundFx::Heard() { return gHeard; }

static void Remember(const char *name)
{
	const float now = G::Engine.GetClientTime();
	if (!gHeard.empty() && gHeard.back().name == name && fabsf(now - gHeard.back().at) < 0.5f)
		return;

	gHeard.push_back({ name, now });
	if (gHeard.size() > 7)
		gHeard.erase(gHeard.begin());
}

static bool IsMonsterSound(int entity)
{
	auto ent = entity > 1 ? U::Ent::Get(entity) : nullptr;
	return ent && (ent->v.flags & FL_MONSTER);
}

static void OnSound(P::Internal::StartSound_t play, int entity, int channel, void *sfx, float *origin, float volume, float attenuation, int flags, int pitch)
{
	auto sound = static_cast<Sound_t *>(sfx);
	if (sound && !(flags & StopFlag) && Movement::QuietBreathing() && G::Engine.GetLocalPlayer()
		&& entity == G::Engine.GetLocalPlayer()->index
		&& !_strnicmp(sound->name, "player/", 7) && strstr(sound->name, "breath"))
		return;
	if (sound && !gIsEcho && flags == PlainFlags && *sound->name && volume > 0.02f)
		Remember(sound->name), BlackBox::OnSound(entity, sound->name);

	const bool is_changed = gPitch != 1.0f || gWobble > 0.0f || gMode;

	if (gIsOwn && sound && gRunning && flags == PlainFlags)
	{
		play(entity, channel, sfx, origin, volume, attenuation, flags, pitch);

		// It is in memory now.
		if (gIsLong || (sound->cache && sound->cache->loopstart >= 0))
			gLoops.push_back({ gRunning->event, entity, channel, sound });
		return;
	}

	// Music and speech are streamed, and a loop would stay changed for too long.
	if (!is_changed || gIsEcho || !sound || !origin || flags != PlainFlags || channel == StreamChannel || *sound->name == '*' || *sound->name == '!'
		|| (sound->cache && sound->cache->loopstart >= 0))
	{
		play(entity, channel, sfx, origin, volume, attenuation, flags, pitch);
		return;
	}

	const int me = G::Engine.GetLocalPlayer() ? G::Engine.GetLocalPlayer()->index : 1;

	if ((gMode == SOUND_NO_MONSTERS && IsMonsterSound(entity)) || (gMode == SOUND_NO_PLAYER && entity == me))
		return;

	Vector at(origin[0], origin[1], origin[2]);
	const Vector eyes = Eyes();
	const Vector to = at - eyes;

	// They belong to nobody then, otherwise they would move back to their owner.
	if (gMode == SOUND_MIRRORED)
	{
		if (entity != me)
		{
			at = at - Right() * (DotProduct(to, Right()) * 2.0f);
			entity = channel = 0;
		}
	}
	else if (gMode == SOUND_BEHIND)
	{
		at = eyes - FlatForward() * std::clamp(to.Length(), 60.0f, 600.0f);
		entity = channel = 0;
	}
	else if (gMode == SOUND_FAR)
	{
		volume *= 0.3f;
		at = eyes + (to.Length() > 10.0f ? to.Normalize() : FlatForward()) * max(to.Length(), 500.0f);
		entity = channel = 0;
	}
	else if (auto other = Replace(sound); other && other != sound)
	{
		sound = other;
		entity = channel = 0;
	}

	if (gPitch != 1.0f || gWobble > 0.0f)
		pitch = std::clamp(static_cast<int>(pitch * (gPitch + Random(-gWobble, gWobble))), 30, 250);

	play(entity, channel, sound, at, volume, attenuation, flags, pitch);

	if (gMode >= SOUND_TWICE && gMode <= SOUND_LONG_ECHO && gEchoes.size() < 32)
	{
		const int count = gMode == SOUND_TWICE ? 1 : gMode == SOUND_STUTTER ? 3 : 4;
		const float step = gMode == SOUND_TWICE ? 0.55f : gMode == SOUND_STUTTER ? 0.11f : 0.45f;
		const float fade = gMode == SOUND_LONG_ECHO ? 0.6f : 0.95f;

		float left = volume;
		for (int i = 1; i <= count; i++)
			gEchoes.push_back({ sound, at, left *= fade, attenuation, pitch, G::Engine.GetClientTime() + step * i });
	}
}

static void __cdecl hkStartDynamicSound(int entity, int channel, void *sfx, float *origin, float volume, float attenuation, int flags, int pitch)
{
	OnSound(orgStartDynamicSound, entity, channel, sfx, origin, volume, attenuation, flags, pitch);
}

static void __cdecl hkStartStaticSound(int entity, int channel, void *sfx, float *origin, float volume, float attenuation, int flags, int pitch)
{
	OnSound(orgStartStaticSound, entity, channel, sfx, origin, volume, attenuation, flags, pitch);
}

void SoundFx::Init()
{
	U::Memory::Splice(P::StartDynamicSound, hkStartDynamicSound, &orgStartDynamicSound, false);
	U::Memory::Splice(P::StartStaticSound, hkStartStaticSound, &orgStartStaticSound, false);
}

void SoundFx::Own(bool is_own, bool is_long)
{
	gIsOwn = is_own;
	gIsLong = is_long;
}

bool SoundFx::IsLooping(const char *name)
{
	return std::any_of(gLoops.begin(), gLoops.end(), [=](auto &&loop) { return gRunning && loop.event == gRunning->event && !_stricmp(loop.sound->name, name); });
}

void SoundFx::StopLoops(const Event_t *event)
{
	std::erase_if(gLoops, [=](auto &&loop)
		{
			if (event && loop.event != event)
				return false;

			Vector nowhere(0.0f, 0.0f, 0.0f);
			orgStartDynamicSound(loop.entity, loop.channel, loop.sound, nowhere, 0.0f, 0.0f, StopFlag, 100);
			return true;
		});
}

void SoundFx::Remove()
{
	U::Memory::Unsplice(orgStartDynamicSound);
	U::Memory::Unsplice(orgStartStaticSound);
}

void SoundFx::Set(const Frame_t &frame)
{
	gPitch = frame.sound_pitch;
	gWobble = frame.sound_wobble;
	gMode = frame.sound_mode;
	SetMix(frame.mix);

	const float now = G::Engine.GetClientTime();
	std::erase_if(gEchoes, [=](auto &&echo)
		{
			// The time jumps when a game is loaded.
			if (echo.at - now > 5.0f)
				return true;
			if (now < echo.at)
				return false;

			gIsEcho = true;
			orgStartDynamicSound(0, 0, echo.sound, echo.origin, echo.volume, echo.attenuation, PlainFlags, echo.pitch);
			gIsEcho = false;
			return true;
		});
}

void SoundFx::Reset()
{
	gEchoes.clear();
	gHeard.clear();
	gLoops.clear(); // The engine stops them together with the map
	gPitch = 1.0f;
	gWobble = 0.0f;
	gMode = SOUND_NORMAL;
	SetMix({});
}
