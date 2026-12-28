#include "fire_light.hpp"

#include "light_shafts.hpp"
#include "picture_internal.hpp"
#include "fixes/fixes.hpp"

#include "common/settings.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

using namespace Picture;

//
// A shot was lit with a spot of three meters, that was there for four frames and then
// gone. Now it fills the room, is brightest at once and dies down quickly. Fire had no light
// at all: now it has one that flickers, and a glow around it.
//

namespace
{
	constexpr int SHOT = -7718, FIRST_FIRE = -7720; // Keys of the lamps
	constexpr size_t FIRES = 3; // With a light. Each one draws the walls around it again.
	constexpr float SHOT_TIME = 0.13f, STAR_TIME = 0.045f;

	struct Fire_t
	{
		Vector origin;
		float size, seen, strength;
		float phase;
	};

	cvar_t *gFlames;
	BYTE *gClient;

	Vector gShot;
	cl_entity_t gStar = {}; // The model of the flash
	bool gHasStar, gIsMine;
	const cl_entity_t *gGameStar;
	float gShotAt = -10.0f, gNow;
	unsigned gShots;

	std::vector<Fire_t> gFires;
	std::set<const void *> gFireParticles;

	bool IsOn()
	{
		return gFlames && gFlames->value > 0.0f;
	}

	Light_t *Allocate(int key)
	{
		return reinterpret_cast<Light_t *(__cdecl *)(int)>(gClient + 0x5C0F0)(key);
	}

	void(__cdecl *orgFlash)(const float *);

	void __cdecl hkFlash(const float *origin)
	{
		if (!IsOn())
			return orgFlash(origin);

		gShot = Vector(origin[0], origin[1], origin[2]);
		gShotAt = G::Engine.GetClientTime();
		gShots++;

		// It belongs to the weapon in the hands, and moves along with it.
		const auto weapon = G::Engine.GetViewModel();
		gIsMine = weapon && weapon->model && (weapon->attachment[0] - gShot).Length() < 2.0f;
		gHasStar = gGameStar && gGameStar->model && (gGameStar->origin - gShot).Length() < 2.0f;
		if (gHasStar)
			gStar = *gGameStar;
	}

	void *(__fastcall *orgCreate)(void *, int, int, const char *, int, int, const char *);

	void *__fastcall hkCreate(void *system, int, int entity, const char *file, int is_view, int attachment, const char *model)
	{
		// Another one may have been at the same place.
		gFireParticles.erase(system);
		Fixes::ForgetParticle(system);
		if (file && strstr(file, "fire") && !strstr(file, "smoke"))
			gFireParticles.insert(system);
		return orgCreate(system, 0, entity, file, is_view, attachment, model);
	}

	void LightShot(const ref_params_t *view)
	{
		const float age = gNow - gShotAt;
		if (age < 0.0f || age > SHOT_TIME)
			return;

		if (const auto weapon = G::Engine.GetViewModel(); gIsMine && weapon && weapon->model)
			gShot = weapon->attachment[0];

		// At the muzzle, but not behind the wall that it touches
		const Vector eyes(view->vieworg[0], view->vieworg[1], view->vieworg[2]);
		Vector way = gShot - eyes, from = eyes, to = gShot;
		if (way.Length() < 80.0f)
		{
			pmtrace_t hit = {};
			G::Engine.pEventAPI->EV_SetTraceHull(2);
			G::Engine.pEventAPI->EV_PlayerTrace(from, to, PM_STUDIO_IGNORE, -1, &hit);
			to = eyes + way * max(0.0f, hit.fraction - 0.15f);
		}

		const float left = 1.0f - age / SHOT_TIME, bright = left * left;
		const auto lamp = Allocate(SHOT);
		lamp->origin = to;
		lamp->radius = 460.0f;
		lamp->color = Vector(1.0f, 0.68f, 0.36f) * (0.78f * bright);
		lamp->die = gNow + 0.02f;
		Air::Add(gShot, Vector(1.0f, 0.62f, 0.28f) * (3.0f * bright), 150.0f, 16.0f);
	}

	void LightFires(const ref_params_t *view)
	{
		const Vector eyes(view->vieworg[0], view->vieworg[1], view->vieworg[2]);
		std::erase_if(gFires, [](const Fire_t &fire) { return gNow - fire.seen > 1.0f || fire.seen > gNow + 1.0f; });
		std::sort(gFires.begin(), gFires.end(), [&](const Fire_t &a, const Fire_t &b) { return (a.origin - eyes).Length() < (b.origin - eyes).Length(); });

		for (size_t i = 0; i < gFires.size(); i++)
		{
			auto &fire = gFires[i];
			const bool is_seen = gNow - fire.seen < 0.25f && (fire.origin - eyes).Length() < 1500.0f;
			fire.strength = std::clamp(fire.strength + (is_seen ? 2.5f : -2.5f) * view->frametime, 0.0f, 1.0f);
			if (fire.strength <= 0.0f)
				continue;

			// It breathes slowly, and flickers a little.
			const float t = gNow + fire.phase;
			const float flicker = 0.80f + 0.10f * sinf(t * 5.1f + 1.7f * sinf(t * 2.3f)) + 0.07f * sinf(t * 13.7f + 2.0f * sinf(t * 7.1f)) + 0.05f * sinf(t * 29.0f);
			const float size = std::clamp(fire.size / 40.0f, 0.5f, 2.0f);
			const Vector sway(sinf(t * 6.1f) * 3.0f, cosf(t * 5.3f) * 3.0f, 10.0f * size + sinf(t * 9.0f) * 2.0f);

			if (i < FIRES)
			{
				const auto lamp = Allocate(FIRST_FIRE - static_cast<int>(i));
				lamp->origin = fire.origin + sway;
				lamp->radius = 230.0f * sqrtf(size);
				lamp->color = Vector(1.0f, 0.5f, 0.17f) * (0.55f * flicker * fire.strength);
				lamp->die = gNow + 0.02f;
			}
			Air::Add(fire.origin + sway, Vector(1.0f, 0.46f, 0.14f) * (0.9f * flicker * fire.strength), 130.0f * sqrtf(size), 26.0f * size);
		}
	}
}

void Flames::Register()
{
	gFlames = Settings::Register("smn_better_fire", "1");
}

bool Flames::IsFire(const cl_entity_t *sprite)
{
	const char *name = IsOn() && sprite->model ? sprite->model->name : "";
	return strstr(name, "fire") && !strstr(name, "smoke");
}

void Flames::Seen(const Vector &origin, float size)
{
	if (!IsOn())
		return;

	// Several flames that burn together are one fire.
	for (auto &fire : gFires)
		if ((fire.origin - origin).Length() < 70.0f)
		{
			fire.origin = fire.origin + (origin - fire.origin) * 0.03f;
			fire.size = max(fire.size * 0.998f, size);
			fire.seen = gNow;
			return;
		}

	if (gFires.size() < 24)
		gFires.push_back({ origin, size, gNow, 0.0f, G::Engine.pfnRandomFloat(0.0f, 60.0f) });
}

void Flames::SeenParticles(const void *system)
{
	if (!IsOn() || !IsFire(system))
		return;

	// Particles rise and turn into smoke, but the fire stays where its entity is.
	const auto entity = G::Engine.GetEntityByIndex(*reinterpret_cast<const int *>(static_cast<const BYTE *>(system) + 0xC));
	const bool has_particles = *reinterpret_cast<const void *const *>(static_cast<const BYTE *>(system) + 4) != nullptr;
	if (entity && has_particles && entity->origin.Length() > 1.0f)
		Seen(entity->origin, 30.0f);
}

bool Flames::IsFire(const void *system)
{
	return gFireParticles.contains(system);
}

// The pictures of a fire change ten times a second. Two of them at once, one fading out and
// one fading in, make it burn smoothly.
bool Flames::DrawBetween(cl_entity_t *sprite, void(__cdecl *draw)(cl_entity_t *))
{
	auto &state = sprite->curstate;
	const int frames = sprite->model->numframes;
	const float frame = state.frame, part = frame - floorf(frame);
	if (state.rendermode != kRenderTransAdd || frames < 2 || frame < 0.0f || frame >= frames || part < 0.05f)
		return false;

	const int amount = state.renderamt;
	state.renderamt = static_cast<int>(amount * (1.0f - part));
	draw(sprite);
	state.renderamt = static_cast<int>(amount * part);
	state.frame = fmodf(floorf(frame) + 1.0f, static_cast<float>(frames));
	draw(sprite);
	state.renderamt = amount;
	state.frame = frame;
	return true;
}

// The game draws the flash in one single picture. The faster the computer, the shorter it was.
void Flames::CreateEntities()
{
	const float age = G::Engine.GetClientTime() - gShotAt;
	if (!IsOn() || !gHasStar || age <= 0.0f || age >= STAR_TIME)
		return;

	const float left = 1.0f - age / STAR_TIME;
	gStar.origin = gStar.curstate.origin = gShot;
	gStar.curstate.renderamt = static_cast<int>(100.0f * left);
	G::Engine.CL_CreateVisibleEntity(ET_NORMAL, &gStar);
}

void Flames::Frame(const ref_params_t *view)
{
	gNow = G::Engine.GetClientTime();
	if (!IsOn() || !gClient)
	{
		gFires.clear();
		return;
	}

	// Time starts again on another map.
	if (gShotAt > gNow + 1.0f)
		gShotAt = -10.0f;

	LightShot(view);
	LightFires(view);
}

void Flames::Print()
{
	G::Engine.Con_Printf("Shots with a light: %u, fires: %zu\n", gShots, gFires.size());
	for (const auto &fire : gFires)
		G::Engine.Con_Printf("  at %.0f %.0f %.0f, size %.0f, strength %.0f%%\n", fire.origin.x, fire.origin.y, fire.origin.z, fire.size, fire.strength * 100.0f);
}

bool Flames::Install(const Fixes::Module &client)
{
	gClient = client.At<BYTE>(0);
	if (const auto code = client.At<BYTE>(0x4BF6B); code[0] == 0x68 && code[5] == 0x6A)
		gGameStar = *reinterpret_cast<const cl_entity_t *const *>(code + 1);
	return !memcmp(client.At<BYTE>(0x4BB80), "\x55\x8B\xEC", 3) && !memcmp(client.At<BYTE>(0x81080), "\x55\x8B\xEC", 3)
		&& client.Hook(0x4BB80, hkFlash, &orgFlash) && client.Hook(0x81080, hkCreate, &orgCreate);
}
