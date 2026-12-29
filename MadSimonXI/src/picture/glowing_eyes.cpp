#include "glowing_eyes.hpp"
#include "eye_faces.hpp"
#include "picture_internal.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

#include "common/settings.hpp"
#include "entities/own_entities.hpp"
#include "skins/skins.hpp"
#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

//
// Eyes send light back to where it came from, like those of a cat. The flashlight is next to
// the head of Simon, so two faint dots look at him from the dark long before the light is
// strong enough to show the body. Up close they fade, and the face of the model is enough.
//
// The game knows nothing about eyes, so the places are measured from the models, seen from
// the bone of the head: eye_faces.hpp has them for the game and the skin packs. Faces without
// eyes that one could see are not in the list.
//

using Eyes::Face_t;
using Eyes::c_faces;

namespace
{
	struct Known_t
	{
		const Face_t *kind;
		int head;
	};

	struct Pair_t
	{
		int index;
		const Face_t *kind;
		Vector ahead;
		Vector eyes[8];
		size_t count;
	};

	struct Lamp_t
	{
		Vector origin, ahead;
		float outer, reach;
	};

	cvar_t *gOn;
	std::map<std::pair<const model_s *, int>, Known_t> gKnown; // With the version of the body
	std::vector<Pair_t> gPairs;
	std::vector<Lamp_t> gLamps;
	Vector gView, gRight, gUp;
	int gShown;
	float gStrongest;
	bool gWantsPlaces;

	bool IsOn() { return gOn && gOn->value > 0.0f; }

	float Smooth(float from, float to, float value)
	{
		const float part = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
		return part * part * (3.0f - 2.0f * part);
	}

	// The same for all files with this shape, whatever they and their pictures are called
	unsigned long long FaceShape(const studiohdr_t *header, const mstudiomodel_t &version)
	{
		const size_t size = version.numverts * sizeof(Vector);
		if (version.numverts <= 0 || version.vertindex <= 0 || version.vertindex + size > static_cast<size_t>(header->length))
			return 0;

		unsigned long long hash = 0xcbf29ce484222325;
		const auto data = reinterpret_cast<const BYTE *>(header) + version.vertindex;
		for (size_t i = 0; i < size; i++)
			hash = (hash ^ data[i]) * 0x100000001b3;
		return hash;
	}

	int HeadOf(const studiohdr_t *header)
	{
		const auto bones = reinterpret_cast<const mstudiobone_t *>(reinterpret_cast<const BYTE *>(header) + header->boneindex);
		for (int i = 0; i < header->numbones; i++)
		{
			std::string bone(bones[i].name, strnlen(bones[i].name, sizeof(bones[i].name)));
			for (char &c : bone)
				c = char(tolower(c));
			if (bone.find("head") != bone.npos && bone.find("nub") == bone.npos)
				return i;
		}
		return -1;
	}

	Known_t Look(const studiohdr_t *header, int body)
	{
		const int head = HeadOf(header);
		if (head < 0)
			return {};

		const auto data = reinterpret_cast<const BYTE *>(header);
		const auto parts = reinterpret_cast<const mstudiobodyparts_t *>(data + header->bodypartindex);
		for (int i = 0; i < header->numbodyparts; i++)
		{
			if (parts[i].nummodels <= 0)
				continue;
			const auto versions = reinterpret_cast<const mstudiomodel_t *>(data + parts[i].modelindex);
			const auto shape = FaceShape(header, versions[max(body, 0) / max(parts[i].base, 1) % parts[i].nummodels]);
			for (const auto &face : c_faces)
				if (shape && face.shape == shape)
					return { &face, head };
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
	G::Engine.pfnAddCommand("smn_eyes_places", [] { gWantsPlaces = true; });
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

	const auto [it, is_new] = gKnown.try_emplace({ model, entity->curstate.body });
	if (is_new)
		it->second = Look(header, entity->curstate.body);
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
	pair.ahead = turn(kind->ahead).Normalize(); // A skin can make the head bigger
	// The same head can have another face painted on it
	const auto skin = Skins::WornSkin(entity->index);
	const auto &eyes = skin && !skin->eyes.empty() ? skin->eyes : kind->eyes;
	pair.count = min(eyes.size(), std::size(pair.eyes));
	for (size_t i = 0; i < pair.count; i++)
		pair.eyes[i] = turn(eyes[i]) + Vector(m[0][3], m[1][3], m[2][3]);
	gPairs.push_back(pair);
}

void Eyes::DrawWorld()
{
	gShown = 0;
	gStrongest = 0.0f;
	if (gWantsPlaces)
	{
		// To see on a picture of the game whether the eyes of a new skin are where its face has them
		gWantsPlaces = false;
		for (const auto &pair : gPairs)
			for (size_t i = 0; i < pair.count; i++)
			{
				float from[3] = { pair.eyes[i].x, pair.eyes[i].y, pair.eyes[i].z }, to[3] = {};
				if (!G::Engine.pTriAPI->WorldToScreen(from, to))
					G::Engine.Con_Printf("Eye of %d: %.4f %.4f, looks at you %.2f\n", pair.index, to[0] * 0.5f + 0.5f, 0.5f - to[1] * 0.5f,
						DotProduct((gView - pair.eyes[i]).Normalize(), pair.ahead));
			}
	}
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

		const size_t count = pair.count;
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
