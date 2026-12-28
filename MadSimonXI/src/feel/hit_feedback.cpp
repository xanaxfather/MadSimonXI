#include "feel.hpp"

#include "controller.hpp"

#include "common/console_commands.hpp"
#include "common/settings.hpp"
#include "fixes/patch.hpp"
#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

//
// What a hit looks like. The monster gives way to the blow, the hands stop for a moment
// when they meet something, the camera feels it, and a little of what was hit flies off.
// Nothing of this is known to the server: aim, damage and the time between two swings stay
// what they were.
//

namespace
{
	cvar_t *gHits;

	struct Jolt_t
	{
		int index;
		float start, angle;
		Vector way;
	};

	struct Bit_t
	{
		Vector origin, speed, color;
		float born, life, size, grow, alpha, gravity;
		bool is_glowing, is_lit; // Lit once, where it starts
	};

	constexpr size_t MOST_JOLTS = 8, MOST_BITS = 160;

	std::vector<Jolt_t> gJolts;
	std::vector<Bit_t> gBits;

	// The last thing that a shot or a swing of the player has met
	struct
	{
		const edict_t *victim;
		Vector spot, way;
		float time;
		bool is_swing;
	} gLast;

	float gSwingTime = -1.0f; // One swing looks several times, but hits once

	float gHandStart = -10.0f, gHandHold;
	float gKickStart = -10.0f, gKickPitch, gKickRoll, gKickShake;

	int gMonsters, gWalls; // For smn_feel
	char gMaterial = '-';

	char(__cdecl *gFindTexture)(char *name);

	float Strength()
	{
		static constexpr float c_strengths[] = { 0.0f, 0.55f, 1.0f, 1.5f };
		return gHits ? c_strengths[std::clamp(static_cast<int>(gHits->value), 0, 3)] : 0.0f;
	}

	// Up quickly, and back slowly: 1 after "peak" seconds, and nearly nothing after eight times that.
	float Pulse(float time, float peak)
	{
		if (time <= 0.0f || time > peak * 9.0f)
			return 0.0f;
		return time / peak * expf(1.0f - time / peak);
	}

	float Any(float low, float high)
	{
		return G::Engine.pfnRandomFloat(low, high);
	}

	Vector AnyWay()
	{
		return Vector(Any(-1.0f, 1.0f), Any(-1.0f, 1.0f), Any(-1.0f, 1.0f));
	}

	uint8_t Byte(float v)
	{
		return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f);
	}

	void Throw(Bit_t bit)
	{
		if (gBits.size() >= MOST_BITS)
			return;
		bit.born = G::Engine.GetClientTime();
		gBits.push_back(bit);
	}

	void Mist(const Vector &spot, const Vector &way, const Vector &color, float size, float alpha)
	{
		Throw({ spot + way * 2.0f, way * 14.0f + AnyWay() * 5.0f, color, 0, Any(0.28f, 0.42f), size * 3.0f, size * 17.0f, alpha, 60.0f, false, false });
	}

	void Drops(const Vector &spot, const Vector &way, const Vector &color, int count, float speed, float size)
	{
		for (int i = 0; i < count; i++)
			Throw({ spot, (way + AnyWay() * 0.75f) * Any(speed * 0.4f, speed) + Vector(0, 0, speed * 0.25f), color, 0, Any(0.25f, 0.5f), Any(size * 1.8f, size * 3.4f), 0.0f, 1.0f, 620.0f, false, false });
	}

	void Sparks(const Vector &spot, const Vector &way, int count)
	{
		for (int i = 0; i < count; i++)
			Throw({ spot + way, (way + AnyWay() * 0.8f) * Any(60.0f, 210.0f), Vector(1.0f, Any(0.55f, 0.8f), 0.28f), 0, Any(0.12f, 0.32f), Any(1.1f, 1.9f), 0.0f, 1.0f, 480.0f, true, true });
		Throw({ spot + way * 1.5f, Vector(0, 0, 0), Vector(1.0f, 0.75f, 0.4f), 0, 0.08f, 14.0f, 60.0f, 0.6f, 0.0f, true, true });
	}

	void KickCamera(float pitch, float roll, float shake)
	{
		if (C::noviewpunch && C::noviewpunch->value > 0.0f)
			return;
		gKickStart = G::Engine.GetClientTime();
		gKickPitch = pitch;
		gKickRoll = Any(0.0f, 1.0f) < 0.5f ? roll : -roll;
		gKickShake = shake;
	}

	void StopHands(float seconds)
	{
		gHandStart = G::Engine.GetClientTime();
		gHandHold = seconds;
	}

	// What a wall is made of: a letter of the game, C for concrete
	char Material(const Vector &start, const Vector &end, const TraceResult &tr)
	{
		const char *found = tr.pHit ? G::Server.pfnTraceTexture(tr.pHit, start, end) : nullptr;
		if (!found || !gFindTexture)
			return 'C';

		if (*found == '-' || *found == '+')
			found += 2;
		if (*found == '{' || *found == '!' || *found == '~' || *found == ' ')
			found++;

		char name[17] = {};
		strncpy_s(name, found, 12); // The game knows them by their first twelve letters
		return gFindTexture(name);
	}

	void HitWall(const Vector &start, const Vector &end, const TraceResult &tr, bool is_swing, float strength)
	{
		const char material = Material(start, end, tr);
		gWalls++;
		gMaterial = material;
		const Vector &way = tr.vecPlaneNormal, &spot = tr.vecEndPos;
		const bool is_metal = material == 'M' || material == 'V' || material == 'G' || material == 'P';
		const bool is_wood = material == 'W', is_soft = material == 'D' || material == 'S' || material == 'F';

		if (is_swing)
		{
			StopHands((is_metal ? 0.07f : is_soft ? 0.03f : 0.05f) * strength);
			KickCamera((is_soft ? -0.5f : -1.1f) * strength, 0.9f * strength, (is_metal ? 0.55f : 0.0f) * strength);
			Pad::Rumble(is_soft ? 0.25f : 0.5f, is_metal ? 0.8f : 0.3f, 0.12f);
		}

		if (is_metal)
			Sparks(spot, way, static_cast<int>((is_swing ? 12 : 6) * min(strength, 1.2f)));
		else if (is_wood)
		{
			Drops(spot, way, Vector(0.42f, 0.30f, 0.18f), is_swing ? 7 : 4, 110.0f, 0.55f);
			Mist(spot, way, Vector(0.40f, 0.33f, 0.24f), 2.0f, 0.16f);
		}
		else if (material != 'Y') // Glass has its own
		{
			Drops(spot, way, Vector(0.38f, 0.36f, 0.34f), is_swing ? 5 : 3, 90.0f, 0.5f);
			Mist(spot, way, Vector(0.45f, 0.43f, 0.41f), is_swing ? 2.6f : 2.0f, 0.2f);
		}
	}
}

void Feel::OnTrace(const Vector &start, const Vector &end, const TraceResult &tr, const edict_t *skip, bool is_swing)
{
	const float strength = Strength();
	if (strength <= 0.0f || tr.flFraction >= 1.0f || !tr.pHit || skip != U::Ent::Get(1))
		return;

	const float now = (*P::gGlobals)->time;
	gLast = { tr.pHit, tr.vecEndPos, (end - start).Normalize(), now, is_swing };

	// Living things answer when they are hurt
	if (tr.pHit->v.flags & (FL_MONSTER | FL_CLIENT) || tr.pHit->v.solid != SOLID_BSP)
		return;

	if (is_swing)
	{
		if (now - gSwingTime < 0.1f && now >= gSwingTime)
			return;
		gSwingTime = now;
	}
	HitWall(start, end, tr, is_swing, strength);
}

void Feel::OnDamage(const edict_t *victim, float amount, float health_before, bool bleeds)
{
	const float strength = Strength();
	if (strength <= 0.0f || amount <= 0.0f || !victim || victim != gLast.victim || gLast.time != (*P::gGlobals)->time)
		return;

	gMonsters++;
	const bool is_dead = health_before > 0.0f && victim->v.health <= 0.0f, is_body = health_before <= 0.0f;
	const float height = victim->v.maxs.z - victim->v.mins.z;

	// Big ones hardly move
	float angle = std::clamp(2.0f + amount * 0.09f, 2.0f, 5.5f) + (gLast.is_swing ? 2.0f : 0.0f) + (is_dead ? 2.5f : 0.0f);
	if (height > 90.0f || victim->v.health > 400.0f)
		angle *= 0.4f;

	Vector way = gLast.way;
	way.z = 0.0f;
	if (!is_body && (victim->v.flags & FL_MONSTER) && way.Length() > 0.1f)
	{
		const int index = U::Ent::IndexOf(victim);
		auto jolt = std::find_if(gJolts.begin(), gJolts.end(), [&](const Jolt_t &j) { return j.index == index; });
		if (jolt == gJolts.end())
		{
			if (gJolts.size() >= MOST_JOLTS)
				gJolts.erase(gJolts.begin());
			jolt = gJolts.insert(gJolts.end(), Jolt_t());
		}
		*jolt = { index, G::Engine.GetClientTime(), angle * strength, way.Normalize() };
	}

	const Vector back = gLast.way * -1.0f;
	if (bleeds)
	{
		const Vector color(0.44f, 0.03f, 0.025f);
		Mist(gLast.spot, back, color, gLast.is_swing || is_dead ? 3.0f : 2.2f, 0.6f);
		Mist(gLast.spot, gLast.way, color, 2.4f, 0.4f);
		Drops(gLast.spot, back, color, static_cast<int>((is_dead ? 18 : gLast.is_swing ? 12 : 8) * strength), 150.0f, 0.75f);
	}
	else
		Mist(gLast.spot, back, Vector(0.40f, 0.38f, 0.36f), 2.4f, 0.22f);

	if (gLast.is_swing)
	{
		gSwingTime = gLast.time;
		StopHands((is_dead ? 0.095f : 0.06f) * strength);
		KickCamera((is_dead ? 1.7f : 1.1f) * strength, (is_dead ? 1.5f : 0.9f) * strength, 0.0f);
		Pad::Rumble(is_dead ? 1.0f : 0.7f, 0.35f, is_dead ? 0.22f : 0.14f);
	}
	else if (is_dead)
		Pad::Rumble(0.5f, 0.2f, 0.12f);
}

void Feel::MoveMonster(int index, float(*place)[4])
{
	if (gJolts.empty())
		return;

	const auto jolt = std::find_if(gJolts.begin(), gJolts.end(), [&](const Jolt_t &j) { return j.index == index; });
	if (jolt == gJolts.end())
		return;

	const float time = G::Engine.GetClientTime() - jolt->start;
	if (time < 0.0f || time > 0.45f)
	{
		gJolts.erase(jolt);
		return;
	}

	// Leans away from the blow, around the place where it stands
	const float angle = jolt->angle * 0.01745f * Pulse(time, 0.05f), s = sinf(angle), c = cosf(angle);
	const Vector axis(-jolt->way.y, jolt->way.x, 0.0f);
	for (int i = 0; i < 3; i++)
	{
		const Vector v(place[0][i], place[1][i], place[2][i]);
		const Vector turned = v * c + CrossProduct(axis, v) * s + axis * (DotProduct(axis, v) * (1.0f - c));
		for (int row = 0; row < 3; row++)
			place[row][i] = turned[row];
	}
}

float Feel::HandDelay(float animtime)
{
	const float time = G::Engine.GetClientTime() - gHandStart;
	if (time < 0.0f || time > 0.8f || animtime > gHandStart) // Another animation has begun
		return 0.0f;
	return time < gHandHold ? time : gHandHold * expf((gHandHold - time) / 0.09f);
}

void Feel::OnCalcRefdef(ref_params_t *params)
{
	const float time = G::Engine.GetClientTime() - gKickStart, push = Pulse(time, 0.045f);
	if (push <= 0.0f || params->paused)
		return;

	params->viewangles[0] += gKickPitch * push + gKickShake * push * sinf(time * 95.0f);
	params->viewangles[2] += gKickRoll * push;
}

void Feel::DrawWorld()
{
	if (gBits.empty())
		return;

	const float now = G::Engine.GetClientTime();
	static float s_last;
	const float step = std::clamp(now - s_last, 0.0f, 0.05f);
	s_last = now;

	std::erase_if(gBits, [&](const Bit_t &bit) { return now < bit.born || now - bit.born >= bit.life; });
	if (gBits.empty())
		return;

	static std::vector<U::Gfx::Puff_t> s_soft, s_glowing;
	s_soft.clear();
	s_glowing.clear();

	for (auto &bit : gBits)
	{
		if (!bit.is_lit)
		{
			// As bright as the place, and never black: the player mostly has a light on it
			float light[3] = {};
			Vector here = bit.origin;
			G::Engine.pTriAPI->LightAtPoint(here, light);
			const float high = max(light[0], max(light[1], light[2])), bright = std::clamp((high > 1.0f ? high / 255.0f : high) * 1.5f, 0.4f, 1.0f);
			bit.color = bit.color * bright;
			bit.is_lit = true;
		}

		const Vector before = bit.origin;
		bit.speed.z -= bit.gravity * step;
		bit.origin = bit.origin + bit.speed * step;

		const float age = (now - bit.born) / bit.life, left = 1.0f - age * age;
		U::Gfx::Puff_t puff = { { bit.origin.x, bit.origin.y, bit.origin.z }, bit.size + bit.grow * (now - bit.born), { Byte(bit.color.x), Byte(bit.color.y), Byte(bit.color.z) }, bit.alpha * left };
		auto &list = bit.is_glowing ? s_glowing : s_soft;
		list.push_back(puff);

		// Quick ones are longer
		if (bit.is_glowing && bit.gravity > 0.0f)
			for (int i = 1; i <= 3; i++)
			{
				const Vector tail = before - bit.speed * (0.0035f * i);
				puff.origin[0] = tail.x; puff.origin[1] = tail.y; puff.origin[2] = tail.z;
				puff.alpha *= 0.75f;
				list.push_back(puff);
			}
	}

	Vector angles, ahead, right, up;
	G::Engine.GetViewAngles(angles);
	G::Engine.pfnAngleVectors(angles, ahead, right, up);
	if (!s_soft.empty())
		U::Gfx::Puffs(s_soft, &right.x, &up.x, false);
	if (!s_glowing.empty())
		U::Gfx::Puffs(s_glowing, &right.x, &up.x, true);
}

void Feel::Reset()
{
	gJolts.clear();
	gBits.clear();
	gLast = {};
	gSwingTime = -1.0f;
	gHandStart = gKickStart = -10.0f;
}

bool Feel::Install()
{
	const Fixes::Module server(M::GetModLib());
	if (memcmp(server.At<BYTE>(0xFEDC0), "\x55\x8B\xEC", 3))
		return false;
	gFindTexture = server.At<char __cdecl(char *)>(0xFEDC0);
	return true;
}

extern void RegisterBuffer();
extern int CountKept();

void Feel::Register()
{
	gHits = Settings::Register("smn_hit_feedback", "2");
	RegisterBuffer();

	G::Engine.pfnAddCommand("smn_feel", []
		{
			G::Engine.Con_Printf("Hits: %d on living things, %d on walls, the last one of material %c. Buttons kept: %d\n", gMonsters, gWalls, gMaterial, CountKept());
			if (const auto me = U::Ent::Get(1); me && me->pvPrivateData)
				G::Engine.Con_Printf("Simon: at %.1f %.1f %.1f, speed %.0f %.0f %.0f, breath %.0f, looks %.1f %.1f, height %.0f\n", me->v.origin.x, me->v.origin.y, me->v.origin.z,
					me->v.velocity.x, me->v.velocity.y, me->v.velocity.z, Fixes::Member<float>(me->pvPrivateData, 0x21F0), me->v.v_angle.x, me->v.v_angle.y, me->v.view_ofs.z);
		});
}
