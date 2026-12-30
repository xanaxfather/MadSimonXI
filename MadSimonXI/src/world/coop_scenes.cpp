#include "world_internal.hpp"

#include <algorithm>
#include <set>
#include <string>

#include "bots/bots.hpp"
#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

using namespace World;

//
// Cutscenes of co-op. The game only lets Simon skip one, by letting the time run faster, and the
// engine does not allow that with more than one player. So the server makes more steps in each
// frame here, until the camera lets go of the player. Everything that a scene starts still
// happens, in the same order: doors, chapters, who stands where.
//

constexpr float Step = 0.05f;		// Seconds of the game, as long as in a slow frame
constexpr int StepsPerFrame = 14;
constexpr float Longest = 420.0f;	// The intro has 250
constexpr int Frozen = 1 << 12;	// Of the flags of a player
constexpr float NoEnd = 666.0f;		// The game writes this for cameras that stay, as at the end

static double *gFrameTime, *gServerTime; // Of the engine
static void(*orgPhysics)();

static bool gIsHurrying, gIsArmed;
static float gDone, gHint;
static ULONGLONG gStartedAt, gEndedAt, gCameraAt;

static void NoSound(edict_t *, int, const char *, float, float, int, int) {}
static void NoAmbientSound(edict_t *, float *, const char *, float, float, int, int) {}

// The game has three kinds of cameras. The engine only knows of the first, the client of the game
// of two. The third is a model that carries the view, which each player remembers.
static int ViewEntity()
{
	static const int *const s_view = []() -> const int *
		{
			const auto client = reinterpret_cast<BYTE *>(M::GetClient().Handle);
			return client && client[0x7271A] == 0x83 && client[0x7271B] == 0x3D ? *reinterpret_cast<int **>(client + 0x7271C) : nullptr;
		}();
	return Camera::ViewEntity() > 1 || !s_view ? Camera::ViewEntity() : *s_view;
}

static edict_t *SceneCamera()
{
	if (!Bots::IsCoop())
		return nullptr;
	if (ViewEntity() > 1)
		return U::Ent::Get(ViewEntity());
	const auto me = U::Ent::Get(1);
	// "mov dword ptr [esi + 5ACh], 0" at the end of such a scene
	static const bool s_is_known = !memcmp(reinterpret_cast<BYTE *>(M::GetModLib().Handle) + 0x9F56E, "\xC7\x86\xAC\x05\x00\x00", 6);
	return s_is_known && me && me->pvPrivateData && me->v.health > 0.0f && Member<void *>(me->pvPrivateData, 0x5AC) ? me : nullptr;
}

// Counted like the engine does.
float CoopScenes::Fade()
{
	screenfade_t fade{};
	G::Engine.pfnGetScreenFade(&fade);
	const float now = G::Engine.GetClientTime();
	if (fade.fadeFlags & 4 /* stays */)
		return fade.fadealpha / 255.0f;
	if (now > fade.fadeReset && now > fade.fadeEnd)
		return 0.0f;
	const float alpha = fade.fadeSpeed * (fade.fadeEnd - now) + (fade.fadeFlags & 1 /* gets darker */ ? fade.fadealpha : 0);
	return std::clamp(alpha, 0.0f, static_cast<float>(fade.fadealpha)) / 255.0f;
}

// Some scenes have a black screen without a camera between two parts, as the intro after its text
static bool IsBetween()
{
	auto me = U::Ent::Get(1);
	return CoopScenes::Fade() > 0.95f || (me && me->v.flags & Frozen);
}

static bool IsEndless(const edict_t *camera)
{
	return camera && camera->pvPrivateData && !strcmp(U::Ent::Str(camera->v.classname), "trigger_camera") && Member<float>(camera->pvPrivateData, 0x104) == NoEnd;
}

static void hkPhysics()
{
	orgPhysics();
	// Between two cameras the time runs as always, as this may be the end
	if (!gIsHurrying || (!SceneCamera() && !IsBetween()))
		return;

	// Speech and noise of four minutes at once is nothing for the ears
	const auto sound = std::exchange(P::Server->pfnEmitSound, NoSound);
	const auto ambient = std::exchange(P::Server->pfnEmitAmbientSound, NoAmbientSound);
	const double frame = *gFrameTime;
	const float passed = (*P::gGlobals)->frametime;
	for (int i = 0; i < StepsPerFrame && gIsHurrying; i++)
	{
		*gServerTime += *gFrameTime;
		*gFrameTime = Step;
		(*P::gGlobals)->frametime = Step;
		orgPhysics();
		gDone += Step;
	}
	*gServerTime += Step - frame; // The engine adds the time of the frame itself
	*gFrameTime = frame;
	(*P::gGlobals)->frametime = passed;
	P::Server->pfnEmitSound = sound;
	P::Server->pfnEmitAmbientSound = ambient;
}

// What was being said when the scene was skipped goes on for up to a minute. Rain and wind are
// loops, and stay.
static void Silence()
{
	constexpr int NotLooping = 32, FromPlayer = 64, Stop = 1 << 5;
	for (int i = (*P::gGlobals)->maxClients + 1; i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);
		if (!ent || !ent->pvPrivateData)
			continue;
		if (!strcmp(U::Ent::Str(ent->v.classname), "ambient_generic") && (ent->v.spawnflags & NotLooping) && ent->v.message)
		{
			if (ent->v.spawnflags & FromPlayer)
				P::Server->pfnEmitSound(U::Ent::Get(1), CHAN_STATIC, U::Ent::Str(ent->v.message), 0.0f, 0.0f, Stop, 100);
			else
				P::Server->pfnEmitAmbientSound(ent, ent->v.origin, U::Ent::Str(ent->v.message), 0.0f, 0.0f, Stop, 100);
		}
		else if (!strcmp(U::Ent::Str(ent->v.classname), "cof_simonspeak") && ent->v.noise)
		{
			P::Server->pfnEmitSound(U::Ent::Get(1), ent->v.iuser1, U::Ent::Str(ent->v.noise), 0.0f, 0.0f, Stop, 100);
		}
		else if (!strcmp(U::Ent::Str(ent->v.classname), "subtitle_multiple") && ent->v.nextthink > 0.0f)
		{
			reinterpret_cast<void(__thiscall *)(void *)>(Fixes::Module(M::GetModLib()).At(0x17AD0))(ent->pvPrivateData); // DontThink
		}
		else if (ent->v.flags & FL_MONSTER)
		{
			P::Server->pfnEmitSound(ent, CHAN_VOICE, "common/null.wav", 1.0f, ATTN_NORM, 0, 100);
		}
	}
}

//
// The game leaves a scene by letting go of the camera. The multi_managers that run it go on, and
// have the rest said when nobody is there any more. So the speech that they would still start is
// left out, until the scene would have been over. What the player starts himself is heard.
//

static std::set<std::string> gHushed; // Names of entities
static float gHushedUntil;
static void(__cdecl *orgFireTargets)(const char *, void *, void *, int, float);

static bool IsSpeech(const edict_t *ent)
{
	const char *const name = U::Ent::Str(ent->v.classname);
	return (!strcmp(name, "ambient_generic") && ent->v.spawnflags & 32 /* not looping */) || !strcmp(name, "cof_simonspeak") || !strncmp(name, "subtitle_", 9);
}

static void CollectSpeech(const char *name, std::set<int> &seen);

static void CollectFrom(edict_t *ent, std::set<int> &seen)
{
	if (!ent->pvPrivateData || !seen.insert(U::Ent::IndexOf(ent)).second)
		return;
	const char *const kind = U::Ent::Str(ent->v.classname);
	if (!strcmp(kind, "multi_manager"))
	{
		for (int i = 0; i < min(Member<int>(ent->pvPrivateData, 0xE0), 16); i++)
			CollectSpeech(U::Ent::Str(Member<string_t>(ent->pvPrivateData, 0xEC + i * 4)), seen);
	}
	else if (!strcmp(kind, "trigger_relay"))
	{
		CollectSpeech(U::Ent::Str(ent->v.target), seen);
	}
}

static void CollectSpeech(const char *name, std::set<int> &seen)
{
	if (name && (*name == '+' || *name == '-'))
		name++;
	if (!name || !*name)
		return;
	for (int i = (*P::gGlobals)->maxClients + 1; i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);
		if (!ent || !ent->pvPrivateData || !ent->v.targetname || strcmp(U::Ent::Str(ent->v.targetname), name))
			continue;
		if (IsSpeech(ent))
			gHushed.insert(name);
		else
			CollectFrom(ent, seen);
	}
}

static void __cdecl hkFireTargets(const char *name, void *activator, void *caller, int type, float value)
{
	if (!gHushed.empty() && name)
	{
		if ((*P::gGlobals)->time > gHushedUntil)
			gHushed.clear();
		else if (gHushed.contains(*name == '+' || *name == '-' ? name + 1 : name))
			return;
	}
	orgFireTargets(name, activator, caller, type, value);
}

void CoopScenes::Hush(edict_t *camera)
{
	if (!camera || !camera->pvPrivateData || strcmp(U::Ent::Str(camera->v.classname), "trigger_camera") || IsEndless(camera))
		return;
	Silence();
	if (!orgFireTargets)
		return;
	const float now = (*P::gGlobals)->time, end = Member<float>(camera->pvPrivateData, 0x108);
	if (now > gHushedUntil)
		gHushed.clear();
	gHushedUntil = max(gHushedUntil, std::clamp(end, now, now + Longest));
	std::set<int> seen;
	for (int i = (*P::gGlobals)->maxClients + 1; i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);
		if (ent && ent->pvPrivateData && ent->v.nextthink > 0.0f && !strcmp(U::Ent::Str(ent->v.classname), "multi_manager"))
			CollectFrom(ent, seen);
	}
}

// Enter in the story lets the time run faster. The game starts nothing new then, but what is being
// said goes on.
static void WatchStory()
{
	static bool s_was_fast;
	const bool is_fast = !Bots::IsCoop() && Camera::ViewEntity() > 1 && G::Engine.pfnGetCvarFloat("host_framerate") == 2.0f;
	if (is_fast != s_was_fast)
		Silence();
	s_was_fast = is_fast;
}

bool CoopScenes::IsOn() { return SceneCamera() != nullptr; }

bool World::InstallCoopScenes()
{
	const auto engine = GetModuleHandleA("hw.dll");
	if (!engine)
		return false;
	const Fixes::Module hw(engine), server(M::GetModLib());
	// FireTargets, and the function that takes the next step from an entity
	if (!memcmp(server.At(0x101FF0), "\x55\x8B\xEC\x83\xEC\x68\xA1", 7) && !server.Hook(0x101FF0, hkFireTargets, &orgFireTargets))
		orgFireTargets = nullptr;
	// "fadd qword ptr [host_frametime]" and "fstp qword ptr [sv.time]", right behind the call
	const auto code = hw.At<BYTE>(0xE3618);
	if (code[0] != 0xE8 || code[5] != 0xDD || code[6] != 0x05 || code[11] != 0xDC || code[12] != 0x05)
		return false;
	gServerTime = *reinterpret_cast<double **>(code + 7);
	gFrameTime = *reinterpret_cast<double **>(code + 13);
	orgPhysics = hw.At<void()>(0xE8FDA);
	return hw.Call(0xE3618, 0xE8FDA, hkPhysics);
}

bool CoopScenes::Skip()
{
	auto camera = SceneCamera();
	if (!camera || gIsHurrying || !orgPhysics || IsEndless(camera))
		return false;
	gIsHurrying = true;
	gDone = 0.0f;
	gStartedAt = gCameraAt = GetTickCount64();
	Silence();
	Hush(camera);
	return true;
}

void CoopScenes::Update()
{
	WatchStory();
	if (!gIsHurrying)
	{
		// The next part of the same scene, after a longer break
		if (gIsArmed && GetTickCount64() - gEndedAt > 8000)
			gIsArmed = false;
		else if (gIsArmed && SceneCamera())
			gIsArmed = Skip();
		return;
	}
	// The cameras of a scene follow each other, sometimes with a moment between them.
	auto camera = SceneCamera();
	if (camera || IsBetween())
		gCameraAt = GetTickCount64();
	if (IsEndless(camera) || !Bots::IsCoop() || GetTickCount64() - gCameraAt > 1500 || gDone > Longest || GetTickCount64() - gStartedAt > 30000)
	{
		G::Engine.Con_Printf("Skipped %.0f seconds.\n", gDone);
		gIsHurrying = false;
		gIsArmed = Bots::IsCoop() && !camera;
		gEndedAt = GetTickCount64();
	}
}

void CoopScenes::Reset()
{
	gIsHurrying = gIsArmed = false;
	gHushed.clear();
	gHushedUntil = 0.0f;
}

bool CoopScenes::ProcessInput(UINT msg, WPARAM wParam)
{
	return msg == WM_KEYDOWN && wParam == VK_RETURN && Skip();
}

void CoopScenes::Draw()
{
	const float now = G::Engine.GetClientTime();
	if (gIsHurrying)
	{
		U::Gfx::SetOpacity(1.0f);
		U::Gfx::Rect(0.0f, 0.0f, U::Gfx::Width(), U::Gfx::Height, Color(0, 0, 0), 1.0f);
		U::Gfx::Text(U::Gfx::Width() / 2.0f - U::Gfx::TextWidth("Skipping...", 20) / 2.0f, U::Gfx::Height / 2.0f - 10.0f, "Skipping...", 20, U::Gfx::Dim);
		return;
	}
	// The text of an intro takes two seconds to fade, and that looks better on black
	if (const float since = (GetTickCount64() - gEndedAt) / 1000.0f; since < 2.4f)
		U::Gfx::Rect(0.0f, 0.0f, U::Gfx::Width(), U::Gfx::Height, Color(0, 0, 0), std::clamp(2.4f - since, 0.0f, 1.0f));

	auto camera = SceneCamera();
	static int s_scene = 0;
	if (!camera || IsEndless(camera) || !orgPhysics)
	{
		s_scene = 0;
		return;
	}
	if (!s_scene || now < gHint)
		gHint = now;
	s_scene = 1;
	const float shown = now - gHint;
	if (shown > 7.0f)
		return;
	const char *const text = "Enter: skip";
	U::Gfx::SetOpacity(std::clamp(min(shown, 7.0f - shown), 0.0f, 1.0f) * 0.8f);
	U::Gfx::Text(U::Gfx::Width() - U::Gfx::TextWidth(text, 16) - 32.0f, U::Gfx::Height - 44.0f, text, 16, U::Gfx::White);
	U::Gfx::SetOpacity(1.0f);
}
