#include "chaos_internal.hpp"

#include <algorithm>
#include <format>
#include <random>

#include "utils/ent_utils.hpp"

//
// Everything the events may ask for, except of the screen effects.
//

using namespace Chaos;

Frame_t Chaos::gFrame;
const Run_t *Chaos::gRunning;

// Two events may use the same numbers for their lamps and models.
int SlotOf(int slot)
{
	return slot + (gRunning && gRunning->event ? static_cast<int>(gRunning->event - Events().data() + 1) << 10 : 0);
}

// References

Ref_t::Ref_t(const edict_t *ent) : index(ent ? U::Ent::IndexOf(ent) : 0), serial(ent ? ent->serialnumber : 0) {}

edict_t *Ref_t::Get() const
{
	auto ent = index > 0 ? U::Ent::Get(index) : nullptr;
	return ent && ent->serialnumber == serial && !(ent->v.flags & FL_KILLME) ? ent : nullptr;
}

bool Run_t::Every(float seconds)
{
	if (last || t < next)
		return false;

	next = t + seconds;
	return true;
}

// Random

std::mt19937 gRandom(std::random_device{}());

float Chaos::Random(float low, float high)
{
	return std::uniform_real_distribution<float>(low, high)(gRandom);
}

int Chaos::RandomInt(int low, int high)
{
	return std::uniform_int_distribution<int>(low, max(low, high))(gRandom);
}

Vector Chaos::RandomDir()
{
	Vector v(Random(-1.0f, 1.0f), Random(-1.0f, 1.0f), Random(-1.0f, 1.0f));
	return v.Length() > 0.01f ? v.Normalize() : Vector(0.0f, 0.0f, 1.0f);
}

// Held values

template <typename T>
struct Held_t
{
	T *where;
	float before;
	float value;
	bool wanted;
};

static std::vector<Held_t<cvar_t>> gVars;
static std::vector<Held_t<float>> gFloats;

void Chaos::HoldVar(const char *name, float value)
{
	auto var = G::Engine.pfnGetCvarPointer(const_cast<char *>(name));
	if (!var)
		return;

	for (auto &&held : gVars)
	{
		if (held.where == var)
		{
			// Two that want something else from the same variable add up.
			static const char *const c_scales[] = { "sv_gravity", "sv_friction", "sv_accelerate", "sv_maxspeed" };
			const bool adds_up = held.wanted && held.before > 0.0f && std::any_of(std::begin(c_scales), std::end(c_scales), [=](auto scale) { return !strcmp(scale, name); });

			held.value = adds_up ? std::clamp(held.value * value / held.before, held.before * 0.03f, held.before * 6.0f) : value;
			held.wanted = true;
			return;
		}
	}

	gVars.push_back({ var, var->value, value, true });
}

float Chaos::OwnValue(const char *name)
{
	auto var = G::Engine.pfnGetCvarPointer(const_cast<char *>(name));
	for (auto &&held : gVars)
		if (held.where == var)
			return held.before;
	return var ? var->value : 0.0f;
}

void Chaos::HoldFloat(float *where, float value)
{
	for (auto &&held : gFloats)
	{
		if (held.where == where)
		{
			held.value = value;
			held.wanted = true;
			return;
		}
	}

	gFloats.push_back({ where, *where, value, true });
}

void Chaos::HoldLight(const char *pattern)
{
	// The game draws the world with its own renderer, which does not know about
	// light styles, so this is done on the finished picture. See fx.cpp.
	gFrame.ambient = (*pattern - 'a') / 12.0f;
}

static void SetVar(cvar_t *var, float value)
{
	if (var->value != value)
		G::Engine.Cvar_SetValue(const_cast<char *>(var->name), value);
}

void Chaos::PutVarsBack(bool back)
{
	for (auto &&held : gVars)
		SetVar(held.where, back ? held.before : held.value);
}

namespace Chaos
{
	void BeginFrame()
	{
		gFrame = {};
		ForgetPhantoms();
		ForgetShapes();

		for (auto &&held : gVars)
			held.wanted = false;
		for (auto &&held : gFloats)
			held.wanted = false;
	}

	// What is not how the player has set it, for bug reports.
	std::string HeldNames()
	{
		std::string names;
		for (auto &&held : gVars)
			names += std::format(" {}={:g}", held.where->name, held.where->value);
		for (auto &&held : gFloats)
			names += std::format(" float={:g}", *held.where);

		return names.empty() ? " nothing" : names;
	}

	void EndFrame()
	{
		SoundFx::Set(gFrame);

		// The game's own model renderer can not do these two.
		if (gFrame.has_models && (gFrame.models.head != 1.0f || gFrame.models.renderfx >= 0))
			HoldVar("gl_modelrenderer", 0.0f);

		// The bars are not a part of what the game draws in its HUD function.
		if (gFrame.hide_hud)
			HoldVar("hud_draw", 0.0f);

		std::erase_if(gVars, [](auto &&held)
			{
				SetVar(held.where, held.wanted ? held.value : held.before);
				return !held.wanted;
			});

		std::erase_if(gFloats, [](auto &&held)
			{
				*held.where = held.wanted ? held.value : held.before;
				return !held.wanted;
			});

		// The engine forgets it by itself between the maps.
		auto timescale = reinterpret_cast<float *>(reinterpret_cast<BYTE *>(M::GetEngine().Handle) + 0x1BC8D4);
		static bool s_changed = false;

		if (gFrame.timescale != 1.0f || s_changed)
		{
			*timescale = gFrame.timescale;
			s_changed = gFrame.timescale != 1.0f;
		}
	}

	// The player's entity is gone, there is nothing to put back there.
	void ForgetHeld()
	{
		gFloats.clear();
	}
}

// Requests

void Chaos::UseShader(const char *name, float a, float b, float c, float d)
{
	gFrame.shader = name;
	gFrame.sp[0] = a;
	gFrame.sp[1] = b;
	gFrame.sp[2] = c;
	gFrame.sp[3] = d;
}

void Chaos::Tint(float r, float g, float b)
{
	gFrame.has_tint = true;
	gFrame.mul[0] *= r;
	gFrame.mul[1] *= g;
	gFrame.mul[2] *= b;
}

void Chaos::Spot(float x, float y, float radius, float darkness)
{
	gFrame.has_tint = true;
	gFrame.spot_x = x;
	gFrame.spot_y = y;
	gFrame.spot_r = radius;
	gFrame.spot_dark = darkness;
}
