#include "chaos_internal.hpp"

#include <algorithm>
#include <map>

#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"
#include "utils/rendering.hpp"

using namespace Chaos;

// World

float Chaos::Now()
{
	return (*P::gGlobals)->time;
}

Vector Chaos::Trace(const Vector &from, const Vector &to)
{
	TraceResult tr;
	G::Server.pfnTraceLine(from, to, ignore_monsters, Me(), &tr);
	return tr.vecEndPos;
}

float Chaos::FloorBelow(const Vector &from)
{
	return Trace(from, from - Vector(0.0f, 0.0f, 2000.0f)).z;
}

Vector Chaos::OnWall(float range)
{
	const Vector eyes = Eyes();
	return Trace(eyes, eyes + RandomDir() * range);
}

static std::map<int, Light_t> gLights; // By the slot

void Chaos::Light(int slot, const Vector &origin, float radius, const Color &color, float life, bool dark)
{
	gLights[SlotOf(slot)] = { origin, radius, color, dark, G::Engine.GetClientTime(), life };
}

std::vector<Light_t> Chaos::ActiveLights()
{
	const float now = G::Engine.GetClientTime();
	std::erase_if(gLights, [now](auto &&l) { return now < l.second.born || now > l.second.born + l.second.life; });

	std::vector<Light_t> lights;
	for (auto &&[slot, light] : gLights)
		lights.push_back(light);

	// The nearest ones, if there are too many of them.
	const Vector eyes = Eyes();
	std::sort(lights.begin(), lights.end(), [&](auto &&a, auto &&b) { return (a.origin - eyes).Length() - a.radius < (b.origin - eyes).Length() - b.radius; });

	// Those that live longer fade away at the end.
	for (auto &&light : lights)
	{
		if (light.life > 0.15f)
			light.radius *= std::clamp((light.born + light.life - now) / min(light.life, 1.0f), 0.0f, 1.0f) * 0.6f + 0.4f;
	}

	return lights;
}

void Chaos::ForgetLights()
{
	gLights.clear();
}

void Chaos::Beam(const Vector &from, const Vector &to, const Color &color, float width, float noise, float life, const char *sprite)
{
	const int model = ClientModel(sprite);
	if (model)
	{
		G::Engine.pEfxAPI->R_BeamPoints(const_cast<float *>(static_cast<const float *>(from)), const_cast<float *>(static_cast<const float *>(to)),
			model, life, width, noise, 1.0f, 20.0f, 0, 0.0f, color.r / 255.0f, color.g / 255.0f, color.b / 255.0f);
	}
}

// The engine only knows the models that the map uses. Others are loaded when an
// event shows them for the first time.
static model_s *FindModel(const char *name, int &index)
{
	index = -1;
	if (auto model = G::Engine.CL_LoadModel(name, &index); model && index > 0)
		return model;

	static std::map<std::string, int> s_late;

	if (auto it = s_late.find(name); it != s_late.end())
	{
		auto model = U::Ent::LateLoading::ModelAt(index = it->second);
		if (model && !_stricmp(model->name, name))
			return model;
		s_late.erase(it);
	}

	if (!*P::sv_edicts || !U::Ent::LateLoading::HasRoom() || G::Server.pfnGetFileSize(const_cast<char *>(name)) <= 0)
		return nullptr;

	{
		U::Ent::LateLoading loading;
		index = G::Server.pfnPrecacheModel(const_cast<char *>(U::Ent::KeepName(name)));
	}

	s_late[name] = index;
	return U::Ent::LateLoading::ModelAt(index);
}

int Chaos::ClientModel(const char *name)
{
	int index;
	return FindModel(name, index) ? index : 0;
}

model_s *Chaos::ClientModelPtr(const char *name)
{
	int index;
	return FindModel(name, index);
}

void Chaos::Explosion(const Vector &origin, float scale, bool with_sound)
{
	auto efx = G::Engine.pEfxAPI;
	Vector at = origin;

	if (const int model = ClientModel("sprites/fexplo.spr"))
		efx->R_Explosion(at, model, scale, 18.0f, 4 /* no sound */);

	efx->R_SparkShower(at);

	static int s_slot = 0;
	Light(100 + s_slot++ % 8, at, 260.0f + scale * 60.0f, Color(255, 170, 70), 0.35f);

	if (with_sound)
		SoundAt(RandomInt(0, 1) ? "weapons/explode3.wav" : "weapons/explode4.wav", origin, 0.9f);
}

// The engine mixes a limited number of sounds, more than that only cut each other off.
static bool IsTooLoud()
{
	static float s_since;
	static int s_count;

	const float now = G::Engine.GetClientTime();
	if (fabsf(now - s_since) > 0.25f)
	{
		s_since = now;
		s_count = 0;
	}
	return ++s_count > 12;
}

static void Play(const char *name, float volume, int pitch, bool is_long = false)
{
	SoundFx::Own(true, is_long);
	if (pitch == 100)
		G::Engine.pfnPlaySoundByName(const_cast<char *>(name), volume);
	else
		G::Engine.pfnPlaySoundByNameAtPitch(const_cast<char *>(name), volume, pitch);
	SoundFx::Own(false);
}

void Chaos::Sound(const char *name, float volume, int pitch)
{
	if (!IsTooLoud() && !SoundFx::IsLooping(name))
		Play(name, volume, pitch);
}

void Chaos::Loop(const char *name, float volume, int pitch)
{
	if (!SoundFx::IsLooping(name))
		Play(name, volume, pitch, true);
}

void Chaos::SoundAt(const char *name, const Vector &origin, float volume)
{
	if (IsTooLoud() || SoundFx::IsLooping(name))
		return;

	SoundFx::Own(true);
	G::Engine.pfnPlaySoundByNameAtLocation(const_cast<char *>(name), volume, const_cast<float *>(static_cast<const float *>(origin)));
	SoundFx::Own(false);
}

Color Chaos::Hue(float turn, float brightness)
{
	auto channel = [=](float shift)
		{
			const float x = fabsf((turn + shift - floorf(turn + shift)) * 6.0f - 3.0f) - 1.0f;
			return static_cast<uint8_t>(std::clamp(x, 0.0f, 1.0f) * brightness * 255.0f);
		};

	return Color(channel(0.0f), channel(0.667f), channel(0.333f));
}

float Chaos::ScreenScale()
{
	return U::Gfx::Scale();
}

void Chaos::Spark(const Vector &at, const Vector &velocity, const Color &color, float life, bool falls)
{
	auto efx = G::Engine.pEfxAPI;
	auto p = efx->R_AllocParticle(nullptr);
	if (!p)
		return;

	p->org = at;
	p->vel = velocity;
	p->color = efx->R_LookupColor(color.r, color.g, color.b);
	efx->R_GetPackedColor(&p->packedColor, p->color);
	p->type = falls ? pt_grav : pt_static;
	p->die = G::Engine.GetClientTime() + life;
}

float Chaos::YawTo(const Vector &from, const Vector &to)
{
	return atan2f(to.y - from.y, to.x - from.x) * 57.2958f;
}

Vector Chaos::Middle(const edict_t *ent)
{
	return (ent->v.absmin + ent->v.absmax) * 0.5f;
}

void Chaos::Toss(edict_t *ent, const Vector &velocity)
{
	ent->v.flags &= ~FL_ONGROUND;
	ent->v.groundentity = nullptr;
	G::Server.pfnSetOrigin(ent, ent->v.origin + Vector(0.0f, 0.0f, 2.0f));
	ent->v.velocity = velocity;
}

bool Chaos::ToPage(const Vector &at, float &x, float &y)
{
	float screen[3] = {};
	if (!U::Draw::ToScreen(at, screen))
		return false;
	x = screen[0] / ScreenScale();
	y = screen[1] / ScreenScale();
	return true;
}
