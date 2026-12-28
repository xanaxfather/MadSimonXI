#include "glowing_eyes.hpp"
#include "picture_internal.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

#include "common/settings.hpp"
#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

//
// Eyes send light back to where it came from, like those of a cat. The flashlight is next to
// the head of Simon, so two faint dots look at him from the dark long before the light is
// strong enough to show the body. Up close they fade, and the face of the model is enough.
//
// The game knows nothing about eyes, so the places are measured from the models, seen from
// the bone of the head. Monsters without eyes that one could see are not in the list.
//

namespace
{
	struct Kind_t
	{
		const char *model;
		BYTE color[3];
		Vector ahead; // Where the face looks
		std::vector<Vector> eyes;
	};

	const std::vector<Kind_t> c_kinds = {
		{ "slower3", { 225, 245, 215 }, { 0.01f, 1.00f, 0.08f }, { { 3.88f, 2.46f, 2.09f }, { 3.76f, 2.77f, -0.75f } } },
		{ "slower2", { 255, 190, 90 }, { -0.13f, 0.99f, 0.05f }, { { 3.75f, 3.69f, -0.69f } } },
		{ "slowerno", { 255, 120, 90 }, { 0.01f, 1.00f, 0.08f }, { { 2.26f, -1.86f, 7.97f }, { 2.20f, -1.05f, 6.43f }, { 2.13f, -0.65f, 4.87f }, { 3.96f, 3.51f, 2.06f }, { 5.18f, 3.72f, 0.58f }, { 3.84f, 3.59f, -0.66f }, { 4.72f, 2.72f, -2.21f }, { 3.54f, 3.41f, -3.71f } } },
		{ "faster", { 225, 245, 215 }, { -0.00f, 0.88f, 0.47f }, { { -2.30f, 5.29f, 5.03f }, { 1.65f, 5.39f, 5.08f } } },
		{ "sawrunner", { 255, 205, 130 }, { 0.33f, 0.92f, 0.21f }, { { 6.95f, 4.30f, 1.70f }, { 9.16f, 4.14f, -0.63f } } },
		{ "taller", { 225, 245, 215 }, { 0.22f, -0.87f, 0.43f }, { { 4.17f, -6.63f, 15.28f }, { -1.45f, -7.41f, 15.45f } } },
		{ "krypande", { 235, 240, 255 }, { 0.14f, 0.90f, 0.42f }, { { 3.81f, 3.37f, 2.14f } } },
		{ "krypandenej", { 225, 245, 215 }, { 0.14f, 0.90f, 0.42f }, { { 4.16f, 5.56f, -1.68f }, { 2.01f, 4.72f, -3.81f } } },
		{ "children", { 235, 240, 255 }, { -0.41f, 0.75f, 0.52f }, { { -3.53f, 2.85f, 1.52f }, { -0.49f, 4.67f, 1.53f } } },
		{ "citalopram", { 225, 245, 215 }, { -0.97f, -0.24f, -0.05f }, { { -6.51f, 0.35f, 7.15f }, { -6.18f, 3.77f, 4.92f } } },
		{ "faceless3", { 225, 245, 215 }, { 0.04f, -0.96f, -0.28f }, { { 2.63f, -8.79f, -0.17f }, { -0.44f, -8.87f, 0.01f } } },
		{ "sewmo", { 225, 245, 215 }, { 0.11f, -0.02f, 0.99f }, { { -1.65f, -1.72f, 7.06f }, { 1.62f, -1.54f, 6.74f } } },
		{ "doctor_boss", { 200, 225, 255 }, { -0.00f, -1.00f, -0.03f }, { { 1.81f, -6.77f, 3.20f }, { -2.01f, -6.70f, 3.20f } } },
		{ "chainsawguy", { 225, 245, 215 }, { 0.00f, 0.95f, 0.30f }, { { -2.38f, 6.38f, 3.98f }, { 2.70f, 6.36f, 3.98f } } },
		{ "hookedhead", { 225, 245, 215 }, { -0.00f, -0.00f, 1.00f }, { { 1.87f, 1.59f, 3.64f }, { -1.38f, 1.59f, 3.54f } } },
		{ "dreamer", { 225, 245, 215 }, { -1.00f, 0.08f, -0.03f }, { { -7.21f, -1.49f, 4.41f }, { -7.49f, 0.83f, 5.07f } } },
		{ "david_monster", { 225, 245, 215 }, { 0.20f, 0.98f, 0.00f }, { { 8.62f, 3.80f, 1.77f }, { 8.83f, 4.15f, -0.64f } } },
		{ "duorunner", { 255, 205, 130 }, { 0.33f, 0.92f, 0.21f }, { { 0.74f, 5.88f, 2.63f }, { 2.63f, 5.81f, 0.37f } } },
		{ "slowerno_boss", { 255, 90, 60 }, { 0.01f, 1.00f, 0.08f }, { { 2.27f, -1.86f, 7.95f }, { 2.21f, -1.04f, 6.42f }, { 2.14f, -0.60f, 4.85f }, { 3.97f, 3.51f, 2.05f }, { 5.18f, 3.72f, 0.57f }, { 3.85f, 3.59f, -0.67f }, { 4.73f, 2.69f, -2.22f }, { 3.55f, 3.41f, -3.71f } } },
	};

	struct Known_t
	{
		const Kind_t *kind;
		int head;
	};

	struct Pair_t
	{
		int index;
		const Kind_t *kind;
		Vector ahead;
		Vector eyes[8];
	};

	struct Lamp_t
	{
		Vector origin, ahead;
		float outer, reach;
	};

	cvar_t *gOn;
	std::unordered_map<const model_s *, Known_t> gKnown;
	std::vector<Pair_t> gPairs;
	std::vector<Lamp_t> gLamps;
	Vector gView, gRight, gUp;
	int gShown;
	float gStrongest;

	bool IsOn() { return gOn && gOn->value > 0.0f; }

	float Smooth(float from, float to, float value)
	{
		const float part = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
		return part * part * (3.0f - 2.0f * part);
	}

	Known_t Look(const model_s *model, const studiohdr_t *header)
	{
		std::string name = model->name;
		if (const size_t slash = name.find_last_of("/\\"); slash != name.npos)
			name.erase(0, slash + 1);
		if (name.size() > 4)
			name.resize(name.size() - 4);

		for (const auto &kind : c_kinds)
		{
			if (_stricmp(kind.model, name.c_str()))
				continue;

			const auto bones = reinterpret_cast<const mstudiobone_t *>(reinterpret_cast<const BYTE *>(header) + header->boneindex);
			for (int i = 0; i < header->numbones; i++)
			{
				std::string bone(bones[i].name, strnlen(bones[i].name, sizeof(bones[i].name)));
				for (char &c : bone)
					c = char(tolower(c));
				if (bone.find("head") != bone.npos && bone.find("nub") == bone.npos)
					return { &kind, i };
			}
		}
		return {};
	}

	// Closed for a moment every few seconds, each monster at its own times
	bool IsBlinking(int index, float time)
	{
		const float pause = 3.1f + (index * 37 % 29) * 0.13f;
		return fmodf(time + index * 1.7f, pause) < 0.13f;
	}
}

void Eyes::Register()
{
	gOn = Settings::Register("smn_eyes", "1");
	G::Engine.pfnAddCommand("smn_eyes_state", []
		{
			G::Engine.Con_Printf("Eyes: %d heads drawn, %d lamps, %d eyes shine, the brightest %.2f\n", int(gPairs.size()), int(gLamps.size()), gShown, gStrongest);
		});
}

void Eyes::Reset()
{
	gKnown.clear();
	gPairs.clear();
	gLamps.clear();
}

bool Eyes::IsUsed()
{
	return IsOn();
}

void Eyes::StartFrame(const ref_params_s *view)
{
	gView = Vector(view->vieworg[0], view->vieworg[1], view->vieworg[2]);
	Vector ahead, angles(view->viewangles[0], view->viewangles[1], view->viewangles[2]);
	G::Engine.pfnAngleVectors(angles, ahead, gRight, gUp);

	gPairs.clear();
	gLamps.clear();
}

void Eyes::AddLamp(const Vector &origin, const Vector &angles, float degrees, float reach)
{
	Lamp_t lamp;
	lamp.origin = origin;
	G::Engine.pfnAngleVectors(angles, lamp.ahead, nullptr, nullptr);
	lamp.outer = std::clamp(degrees, 10.0f, 150.0f) * 0.5f * 0.0174533f;
	lamp.reach = reach;
	gLamps.push_back(lamp);
}

void Eyes::Seen(const cl_entity_s *entity, const model_s *model, const studiohdr_t *header, const float (*bones)[3][4])
{
	if (gLamps.empty() || !IsOn() || !entity || !model || !header || !bones || entity->index <= G::Engine.GetMaxClients())
		return;

	const auto [it, is_new] = gKnown.try_emplace(model);
	if (is_new)
		it->second = Look(model, header);
	const auto [kind, head] = it->second;
	if (!kind || head >= header->numbones)
		return;

	// Those that fade in or out, and pictures of monsters
	if (entity->curstate.rendermode != kRenderNormal && entity->curstate.renderamt < 200)
		return;
	if (const auto ent = U::Ent::Get(entity->index); ent && (*P::gGlobals)->maxClients == 1 && (ent->v.deadflag != DEAD_NO || ent->v.health <= 0.0f))
		return;
	for (const auto &pair : gPairs)
		if (pair.index == entity->index)
			return;

	const auto &m = bones[head];
	const auto turn = [&](const Vector &v) { return Vector(DotProduct(v, Vector(m[0][0], m[0][1], m[0][2])), DotProduct(v, Vector(m[1][0], m[1][1], m[1][2])), DotProduct(v, Vector(m[2][0], m[2][1], m[2][2]))); };

	Pair_t pair;
	pair.index = entity->index;
	pair.kind = kind;
	pair.ahead = turn(kind->ahead);
	for (size_t i = 0; i < kind->eyes.size() && i < std::size(pair.eyes); i++)
		pair.eyes[i] = turn(kind->eyes[i]) + Vector(m[0][3], m[1][3], m[2][3]);
	gPairs.push_back(pair);
}

void Eyes::DrawWorld()
{
	gShown = 0;
	gStrongest = 0.0f;
	if (gPairs.empty() || !IsOn())
		return;

	// The puffs are drawn without the fog of the game, so it has to be in their strength
	float fog_kind = 0.0f, fog_density = 0.0f, fog_start = 0.0f, fog_end = 0.0f;
	if (Picture::HasGl() && Picture::gl.IsEnabled(GL_FOG))
	{
		Picture::gl.GetFloatv(GL_FOG_MODE, &fog_kind);
		Picture::gl.GetFloatv(GL_FOG_DENSITY, &fog_density);
		Picture::gl.GetFloatv(GL_FOG_START, &fog_start);
		Picture::gl.GetFloatv(GL_FOG_END, &fog_end);
	}

	static std::vector<U::Gfx::Puff_t> s_puffs;
	s_puffs.clear();

	const float time = G::Engine.GetClientTime();
	for (const auto &pair : gPairs)
	{
		if (IsBlinking(pair.index, time))
			continue;

		// Eyes shine in the dark, not under a lamp
		float around[3] = {};
		Vector place_of = pair.eyes[0];
		G::Engine.pTriAPI->LightAtPoint(place_of, around);
		const float high = max(around[0], max(around[1], around[2]));
		const float dark = 1.0f - 0.7f * Smooth(0.15f, 0.6f, high > 1.0f ? high / 255.0f : high);

		const size_t count = min(pair.kind->eyes.size(), std::size(pair.eyes));
		for (size_t i = 0; i < count; i++)
		{
			const Vector &eye = pair.eyes[i];
			Vector to_view = gView - eye;
			const float away = to_view.Length();
			if (away < 60.0f || away > 2200.0f)
				continue;
			to_view = to_view * (1.0f / away);

			// Looks this way at all?
			const float facing = Smooth(0.12f, 0.6f, DotProduct(to_view, pair.ahead));
			if (facing <= 0.0f)
				continue;

			float light = 0.0f;
			for (const auto &lamp : gLamps)
			{
				Vector to_lamp = lamp.origin - eye;
				const float distance = to_lamp.Length();
				if (distance < 1.0f)
					continue;
				to_lamp = to_lamp * (1.0f / distance);

				// The stray light beside the beam is enough for an eye
				const float angle = acosf(std::clamp(-DotProduct(to_lamp, lamp.ahead), -1.0f, 1.0f));
				const float inside = 1.0f - Smooth(lamp.outer * 0.8f, lamp.outer * 2.0f, angle);
				const float back = Smooth(0.90f, 0.995f, DotProduct(to_lamp, to_view));
				const float reach = lamp.reach * 2.4f, left = std::clamp(1.0f - distance / reach, 0.0f, 1.0f);
				light = max(light, inside * back * sqrtf(left));
			}

			float shown = light * dark * facing * Smooth(90.0f, 260.0f, away);
			if (fog_kind == GL_LINEAR && fog_end > fog_start)
				shown *= std::clamp((fog_end - away) / (fog_end - fog_start), 0.0f, 1.0f);
			else if (fog_kind != 0.0f)
				shown *= expf(-(fog_kind == GL_EXP ? fog_density * away : fog_density * away * fog_density * away));
			shown *= min(gOn->value, 2.0f);
			if (shown < 0.02f)
				continue;

			// A little in front of the face, and never smaller than a dot on the screen,
			const Vector place = eye + to_view * 2.0f;
			// but two eyes stay two
			const float apart = count > 1 ? (pair.eyes[1] - pair.eyes[0]).Length() : 4.0f;
			const float size = min(max(count > 2 ? 1.8f : 3.0f, away * 0.0055f), apart * 1.35f);
			const auto &c = pair.kind->color;
			const auto add = [&](float times, float alpha) { s_puffs.push_back({ { place.x, place.y, place.z }, size * times, { c[0], c[1], c[2] }, min(alpha, 1.0f) }); };
			add(1.0f, shown);
			add(0.6f, shown);
			add(2.4f, shown * 0.14f);
			gShown++;
			gStrongest = max(gStrongest, shown);
		}
	}

	if (!s_puffs.empty())
		U::Gfx::Puffs(s_puffs, &gRight.x, &gUp.x, true);
}
