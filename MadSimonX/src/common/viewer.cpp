#include "viewer.hpp"

#include "common/entedit.hpp"
#include "common/simon.h"

#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"
#include "utils/rendering.hpp"

using U::Gfx::gl;

static cvar_t *gTriggers;
static cvar_t *gHitboxes;
static cvar_t *gDistance;
static cvar_t *gXray;

static void DrawBox(const Vector (&p)[8], const Color &c, BYTE fill)
{
	static const int c_faces[6][4] = { {0,1,3,2}, {4,5,7,6}, {0,1,5,4}, {2,3,7,6}, {0,2,6,4}, {1,3,7,5} };
	static const int c_edges[12][2] = { {0,1}, {2,3}, {4,5}, {6,7}, {0,2}, {1,3}, {4,6}, {5,7}, {0,4}, {1,5}, {2,6}, {3,7} };

	if (fill)
	{
		gl.Color4ub(c.r, c.g, c.b, fill);
		gl.Begin(GL_QUADS);
		for (auto &&face : c_faces)
			for (int i : face)
				gl.Vertex3fv(&p[i].x);
		gl.End();
	}

	gl.Color4ub(c.r, c.g, c.b, 255);
	gl.Begin(GL_LINES);
	for (auto &&edge : c_edges)
		for (int i : edge)
			gl.Vertex3fv(&p[i].x);
	gl.End();
}

// Bits of the corner's number choose between the two bounds.
static Vector GetCorner(const Vector &mins, const Vector &maxs, int i)
{
	return Vector((i & 1) ? maxs.x : mins.x, (i & 2) ? maxs.y : mins.y, (i & 4) ? maxs.z : mins.z);
}

static void DrawAlignedBox(const Vector &mins, const Vector &maxs, const Color &c, BYTE fill)
{
	Vector p[8];
	for (int i = 0; i < 8; i++)
		p[i] = GetCorner(mins, maxs, i);

	DrawBox(p, c, fill);
}

static void DrawHitboxes(edict_t *ent)
{
	// Same order as HITGROUP_*: generic, head, chest, stomach, arms, legs.
	static const Color c_colors[] =
	{
		{ 200, 200, 200 }, { 255, 60, 60 }, { 70, 160, 255 }, { 90, 220, 220 },
		{ 250, 170, 60 }, { 250, 170, 60 }, { 110, 220, 110 }, { 110, 220, 110 },
	};

	auto hdr = static_cast<studiohdr_t *>(G::Server.pfnGetModelPtr(ent));
	if (!hdr)
		return;

	auto boxes = reinterpret_cast<mstudiobbox_t *>(reinterpret_cast<byte *>(hdr) + hdr->hitboxindex);

	for (int i = 0; i < hdr->numhitboxes; i++)
	{
		auto &&box = boxes[i];

		if (box.bone < 0 || box.bone >= MAXSTUDIOBONES)
			continue;

		// Poses the bone the same way as when a shot is tested against it.
		Vector origin, angles;
		G::Server.pfnGetBonePosition(ent, box.bone, origin, angles);

		auto &&m = P::sv_bonetransform[box.bone];

		Vector p[8];
		for (int k = 0; k < 8; k++)
		{
			const Vector local = GetCorner(Vector(box.bbmin), Vector(box.bbmax), k);
			for (int a = 0; a < 3; a++)
				p[k][a] = local.x * m[a][0] + local.y * m[a][1] + local.z * m[a][2] + m[a][3];
		}

		const int group = (box.group >= 0 && box.group < ARRAYSIZE(c_colors)) ? box.group : 0;
		DrawBox(p, c_colors[group], 30);
	}
}

static Color GetTriggerColor(const edict_t *ent)
{
	const char *name = U::Ent::Str(ent->v.classname);

	if (ent->v.solid == SOLID_NOT) return { 130, 130, 130 }; // Switched off or already used
	if (strstr(name, "changelevel") || strstr(name, "transition")) return { 220, 90, 230 };
	if (strstr(name, "hurt")) return { 240, 70, 60 };
	if (strstr(name, "push") || strstr(name, "teleport") || strstr(name, "gravity")) return { 70, 150, 250 };
	if (strstr(name, "save")) return { 90, 220, 120 };

	return { 245, 200, 60 };
}

// Distance from the eyes to the box, 0 if they are inside of it.
static float GetDistance(const edict_t *ent)
{
	const Vector eyes = CSimon::Instance().GetEyes();

	Vector delta;
	for (int i = 0; i < 3; i++)
		delta[i] = max(max(ent->v.absmin[i] - eyes[i], eyes[i] - ent->v.absmax[i]), 0.0f);

	return delta.Length();
}

static bool HasHitboxes(const edict_t *ent)
{
	if (ent->v.solid != SOLID_BBOX && ent->v.solid != SOLID_SLIDEBOX)
		return false;

	if (ent == CSimon::Instance().GetEntity())
		return false;

	const char *ext = strrchr(U::Ent::Str(ent->v.model), '.');
	return ext && !_stricmp(ext, ".mdl");
}

bool Viewer::AreTriggersVisible()
{
	return gTriggers->value > 0.0f;
}

bool Viewer::IsTriggerVolume(const edict_t *ent)
{
	if (!strncmp(U::Ent::Str(ent->v.classname), "trigger_", 8))
		return true;

	return ent->v.solid == SOLID_TRIGGER && *U::Ent::Str(ent->v.model) == '*';
}

void Viewer::DrawWorld()
{
	auto selected = EntEdit::GetSelected();

	const bool triggers = AreTriggersVisible();
	const bool hitboxes = gHitboxes->value > 0.0f;

	if (!U::Gfx::IsReady() || (!triggers && !hitboxes && !selected))
		return;

	U::Gfx::Begin();
	gl.LineWidth(1.5f);

	if (gXray->value <= 0.0f)
	{
		gl.Enable(GL_DEPTH_TEST);
		gl.DepthFunc(GL_LEQUAL);
	}

	for (int i = 1; (triggers || hitboxes) && i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);
		if (!ent || ent->v.size == G::ZeroVec)
			continue;

		const float distance = GetDistance(ent);
		if (distance > gDistance->value)
			continue;

		if (triggers && IsTriggerVolume(ent))
		{
			// Filling the box we are in would only tint the whole screen.
			DrawAlignedBox(ent->v.absmin, ent->v.absmax, GetTriggerColor(ent), distance > 0.0f ? 28 : 0);
		}

		if (hitboxes && HasHitboxes(ent))
		{
			// The box that collides with the world, then the parts that can be shot.
			DrawAlignedBox(ent->v.origin + ent->v.mins, ent->v.origin + ent->v.maxs, { 235, 235, 235 }, 0);
			DrawHitboxes(ent);
		}
	}

	if (selected)
	{
		gl.Disable(GL_DEPTH_TEST);
		gl.LineWidth(2.5f);
		DrawAlignedBox(selected->v.absmin, selected->v.absmax, { 255, 255, 255 }, 0);
	}

	U::Gfx::End();
}

void Viewer::DrawLabels()
{
	if (!AreTriggersVisible())
		return;

	for (int i = 1; i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);
		if (!ent || ent->v.size == G::ZeroVec || !IsTriggerVolume(ent) || GetDistance(ent) > gDistance->value)
			continue;

		const Vector center = (ent->v.absmin + ent->v.absmax) * 0.5f;

		Vector2D screen;
		if (!U::Draw::ToScreen(center, &screen.x))
			continue;

		const char *target = U::Ent::Str(ent->v.target);

		char buf[160];
		snprintf(buf, sizeof(buf), "%s%s%s", U::Ent::Str(ent->v.classname), *target ? " -> " : "", target);

		const Color c = GetTriggerColor(ent);
		U::Gfx::Text(screen.x / U::Gfx::Scale() - U::Gfx::TextWidth(buf, 12) / 2.0f, screen.y / U::Gfx::Scale(), buf, 12, c);
	}
}

void Viewer::Register()
{
	gTriggers = G::Engine.pfnRegisterVariable("smn_show_triggers", "0", 0);
	gHitboxes = G::Engine.pfnRegisterVariable("smn_show_hitboxes", "0", 0);
	gDistance = G::Engine.pfnRegisterVariable("smn_show_distance", "1500", 0);
	gXray = G::Engine.pfnRegisterVariable("smn_show_xray", "0", 0);
}
