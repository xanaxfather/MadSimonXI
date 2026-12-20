#include "world_internal.hpp"

#include <algorithm>
#include <map>

#include <gl/GL.h>

#include "npc/npc.hpp"
#include "utils/catalog.hpp"
#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"
#include "utils/rendering.hpp"

using namespace World;
using U::Gfx::gl;

//
// Outlines around enemies, items and keys. The triangles of a model are kept when
// it has been drawn. At the end they fill a mask, and their thick edges are drawn
// wherever the mask is empty.
//

enum Group_t
{
	GROUP_ENEMY,
	GROUP_ITEM,
	GROUP_KEY,
	GROUP_COUNT,
	GROUP_NONE = GROUP_COUNT,
};

static const Color c_colors[GROUP_COUNT] = { Color(255, 62, 48), Color(98, 190, 255), Color(255, 208, 66) };

static Option_t gEnemies, gItems, gKeys, gXray, gWidth, gRange, gNames;

static std::vector<Vector> gTriangles[GROUP_COUNT], gLines[GROUP_COUNT];

struct
{
	decltype(&::glStencilFunc) StencilFunc;
	decltype(&::glStencilOp) StencilOp;
	decltype(&::glStencilMask) StencilMask;
	decltype(&::glClearStencil) ClearStencil;
	decltype(&::glClear) Clear;
	decltype(&::glColorMask) ColorMask;
	decltype(&::glPolygonMode) PolygonMode;
	decltype(&::glPolygonOffset) PolygonOffset;
	decltype(&::glGetIntegerv) GetIntegerv;
	decltype(&::glPushClientAttrib) PushClientAttrib;
	decltype(&::glPopClientAttrib) PopClientAttrib;
	decltype(&::glEnableClientState) EnableClientState;
	decltype(&::glDisableClientState) DisableClientState;
	decltype(&::glVertexPointer) VertexPointer;
	decltype(&::glDrawArrays) DrawArrays;
} static mask;

static bool LoadMask()
{
	static int s_state = -1;
	if (s_state >= 0)
		return s_state;

	auto lib = GetModuleHandleA("opengl32.dll");
	bool ok = lib && U::Gfx::IsReady();
	auto load = [&](auto &func, const char *name)
	{
		func = ok ? reinterpret_cast<std::remove_reference_t<decltype(func)>>(GetProcAddress(lib, name)) : nullptr;
		ok = ok && func;
	};

	load(mask.StencilFunc, "glStencilFunc");
	load(mask.StencilOp, "glStencilOp");
	load(mask.StencilMask, "glStencilMask");
	load(mask.ClearStencil, "glClearStencil");
	load(mask.Clear, "glClear");
	load(mask.ColorMask, "glColorMask");
	load(mask.PolygonMode, "glPolygonMode");
	load(mask.PolygonOffset, "glPolygonOffset");
	load(mask.GetIntegerv, "glGetIntegerv");
	load(mask.PushClientAttrib, "glPushClientAttrib");
	load(mask.PopClientAttrib, "glPopClientAttrib");
	load(mask.EnableClientState, "glEnableClientState");
	load(mask.DisableClientState, "glDisableClientState");
	load(mask.VertexPointer, "glVertexPointer");
	load(mask.DrawArrays, "glDrawArrays");

	s_state = ok;
	return ok;
}

// What opens the way. These are no items of the catalog, or not called a key there.
static bool IsKeyClass(const char *name)
{
	static const char *const c_names[] = { "item_key", "item_padlock", "cof_document", "cof_passwordnote", "cof_addcodenote", "cof_computer", "cof_telephone", "tape_recorder" };
	return std::any_of(std::begin(c_names), std::end(c_names), [=](auto key) { return !strcmp(key, name); }) || strstr(name, "keypad");
}

static Group_t GroupOf(const edict_t *ent)
{
	if (!ent || ent->free || !ent->pvPrivateData || (ent->v.effects & EF_NODRAW))
		return GROUP_NONE;

	if (gEnemies.On() && Npc::IsAlive(ent))
		return GROUP_ENEMY;
	if (ent->v.flags & FL_MONSTER)
		return GROUP_NONE;

	if (!gItems.On() && !gKeys.On())
		return GROUP_NONE;

	// Looked up once for each class.
	static std::map<std::string, Group_t> s_groups;
	const char *name = U::Ent::Str(ent->v.classname);
	auto [it, is_new] = s_groups.try_emplace(name, GROUP_NONE);
	if (is_new)
	{
		if (IsKeyClass(name))
			it->second = GROUP_KEY;
		else
		{
			for (auto &&entry : U::Catalog::All())
			{
				if (entry.classname != name)
					continue;
				if (entry.kind == U::Catalog::KIND_QUEST)
					it->second = GROUP_KEY;
				else if (entry.kind == U::Catalog::KIND_WEAPON || entry.kind == U::Catalog::KIND_AMMO || entry.kind == U::Catalog::KIND_ITEM)
					it->second = GROUP_ITEM;
				break;
			}
		}
	}

	const Group_t group = it->second;
	return (group == GROUP_ITEM && gItems.On()) || (group == GROUP_KEY && gKeys.On()) ? group : GROUP_NONE;
}

static bool IsInRange(const Vector &place)
{
	auto me = U::Ent::Get(1);
	return me && (place - me->v.origin).Length() < gRange.Value();
}

static bool IsAnyOn()
{
	return gEnemies.On() || gItems.On() || gKeys.On();
}

static void AddModel(std::vector<Vector> &to, const studiohdr_t *hdr, const float (*bones)[3][4], int body)
{
	static std::vector<Vector> s_points;
	auto base = reinterpret_cast<const byte *>(hdr);
	auto parts = reinterpret_cast<const mstudiobodyparts_t *>(base + hdr->bodypartindex);

	for (int i = 0; i < hdr->numbodyparts; i++)
	{
		auto &&part = parts[i];
		auto &&model = reinterpret_cast<const mstudiomodel_t *>(base + part.modelindex)[body / max(part.base, 1) % max(part.nummodels, 1)];
		auto points = reinterpret_cast<const vec3_t *>(base + model.vertindex);
		auto owners = base + model.vertinfoindex;

		s_points.resize(model.numverts);
		for (int j = 0; j < model.numverts; j++)
		{
			auto &&m = bones[owners[j]];
			auto &&p = points[j];
			for (int k = 0; k < 3; k++)
				s_points[j][k] = m[k][0] * p[0] + m[k][1] * p[1] + m[k][2] * p[2] + m[k][3];
		}

		auto meshes = reinterpret_cast<const mstudiomesh_t *>(base + model.meshindex);
		for (int j = 0; j < model.nummesh; j++)
		{
			// Strips and fans. Four numbers for each corner, the first is the point.
			auto command = reinterpret_cast<const short *>(base + meshes[j].triindex);
			while (int count = *command++)
			{
				const bool is_fan = count < 0;
				count = abs(count);
				for (int k = 2; k < count; k++)
				{
					to.push_back(s_points[command[is_fan ? 0 : (k - 2) * 4]]);
					to.push_back(s_points[command[(k - 1) * 4]]);
					to.push_back(s_points[command[k * 4]]);
				}
				command += count * 4;
			}
		}
	}
}

void Highlight::OnModelDrawn(const cl_entity_t *drawn, const studiohdr_t *hdr, const float (*bones)[3][4])
{
	if (!IsAnyOn() || !drawn || !hdr || !bones || drawn->index < 2 || hdr->numbones > MAXSTUDIOBONES)
		return;

	auto ent = U::Ent::Get(drawn->index);
	const Group_t group = GroupOf(ent);

	// A lot of them at once would only be slow.
	if (group == GROUP_NONE || !IsInRange(ent->v.origin) || gTriangles[group].size() > 200000)
		return;

	AddModel(gTriangles[group], hdr, bones, drawn->curstate.body);
}

static void AddBox(std::vector<Vector> &to, const Vector &mins, const Vector &maxs)
{
	static const int c_edges[12][2] = { {0,1}, {2,3}, {4,5}, {6,7}, {0,2}, {1,3}, {4,6}, {5,7}, {0,4}, {1,5}, {2,6}, {3,7} };
	for (auto &&edge : c_edges)
		for (int i : edge)
			to.push_back(Vector(i & 1 ? maxs.x : mins.x, i & 2 ? maxs.y : mins.y, i & 4 ? maxs.z : mins.z));
}

// What the file of a puzzle item is called in the catalog
static const U::Catalog::Entry_t *FindKey(std::string script)
{
	const size_t from = script.find_last_of("/\\");
	script = script.substr(from == std::string::npos ? 0 : from + 1);
	return U::Catalog::Find(("key_" + script.substr(0, script.find('.'))).c_str());
}

// A door that still needs its key. Most of the locked ones belong to the scenery,
// nothing in the game opens them.
static const U::Catalog::Entry_t *KeyOfDoor(const edict_t *ent)
{
	if (!ent || ent->free || !ent->pvPrivateData || strcmp(U::Ent::Str(ent->v.classname), "inter_door"))
		return nullptr;

	const string_t key = Member<string_t>(ent->pvPrivateData, 0x190);
	if (!key)
		return nullptr;

	static std::map<std::string, const U::Catalog::Entry_t *> s_keys;
	auto [it, is_new] = s_keys.try_emplace(U::Ent::Str(key), nullptr);
	if (is_new)
		it->second = FindKey(it->first);
	return it->second;
}

static void Draw(const std::vector<Vector> &points, GLenum mode)
{
	if (points.empty())
		return;

	// In one call, a model has thousands of them.
	mask.PushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
	mask.DisableClientState(GL_COLOR_ARRAY);
	mask.DisableClientState(GL_TEXTURE_COORD_ARRAY);
	mask.DisableClientState(GL_NORMAL_ARRAY);
	mask.EnableClientState(GL_VERTEX_ARRAY);
	mask.VertexPointer(3, GL_FLOAT, sizeof(Vector), points.data());
	mask.DrawArrays(mode, 0, static_cast<GLsizei>(points.size()));
	mask.PopClientAttrib();
}

void Highlight::DrawWorld()
{
	const bool is_on = IsAnyOn() && LoadMask() && !Camera::IsPhoto();

	if (is_on && gKeys.On())
	{
		for (int i = 2; i < U::Ent::Count(); i++)
		{
			if (auto ent = U::Ent::Get(i); KeyOfDoor(ent) && IsInRange((ent->v.absmin + ent->v.absmax) * 0.5f))
				AddBox(gLines[GROUP_KEY], ent->v.absmin, ent->v.absmax);
		}
	}

	for (int i = 0; is_on && i < GROUP_COUNT; i++)
	{
		if (gTriangles[i].empty() && gLines[i].empty())
			continue;

		U::Gfx::Begin();
		gl.PushAttrib(GL_ALL_ATTRIB_BITS);

		int bits = 0;
		mask.GetIntegerv(GL_STENCIL_BITS, &bits);

		gl.DepthMask(GL_FALSE);
		if (gXray.On())
			gl.Disable(GL_DEPTH_TEST);
		else
		{
			gl.Enable(GL_DEPTH_TEST);
			gl.DepthFunc(GL_LEQUAL);
		}
		gl.Disable(GL_CULL_FACE);
		gl.Color4ub(c_colors[i].r, c_colors[i].g, c_colors[i].b, 235);

		if (bits > 0)
		{
			gl.Enable(GL_STENCIL_TEST);
			mask.StencilMask(0xFF);
			mask.ClearStencil(0);
			mask.Clear(GL_STENCIL_BUFFER_BIT);

			// The inside counts behind a wall as well, or its edge would be drawn there.
			mask.ColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
			mask.StencilFunc(GL_ALWAYS, 1, 0xFF);
			mask.StencilOp(GL_REPLACE, GL_REPLACE, GL_REPLACE);
			Draw(gTriangles[i], GL_TRIANGLES);

			mask.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
			mask.StencilFunc(GL_EQUAL, 0, 0xFF);
			mask.StencilOp(GL_KEEP, GL_KEEP, GL_INCR); // Every pixel once
		}
		else
		{
			gl.Enable(GL_POLYGON_OFFSET_LINE);
			mask.PolygonOffset(4.0f, 4.0f);
		}

		mask.PolygonMode(GL_FRONT_AND_BACK, GL_LINE);
		gl.LineWidth(std::clamp(gWidth.Value(), 1.0f, 8.0f) * 2.0f * U::Gfx::Scale());
		Draw(gTriangles[i], GL_TRIANGLES);

		gl.LineWidth(std::clamp(gWidth.Value(), 1.0f, 8.0f) * U::Gfx::Scale());
		Draw(gLines[i], GL_LINES);

		gl.PopAttrib();
		U::Gfx::End();
	}

	for (int i = 0; i < GROUP_COUNT; i++)
	{
		gTriangles[i].clear();
		gLines[i].clear();
	}
}

void Highlight::DrawLabels()
{
	if (!IsAnyOn() || !gNames.On() || Camera::IsPhoto())
		return;

	auto me = U::Ent::Get(1);
	for (int i = 2; me && i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);
		const auto needed = gKeys.On() ? KeyOfDoor(ent) : nullptr;
		const bool is_door = needed != nullptr;
		const Group_t group = is_door ? GROUP_KEY : GroupOf(ent);
		if (group == GROUP_NONE || ent->v.owner == me)
			continue;

		const Vector middle = is_door ? (ent->v.absmin + ent->v.absmax) * 0.5f : Vector(ent->v.origin.x, ent->v.origin.y, ent->v.absmax.z + 8.0f);
		Vector2D screen;
		if (!IsInRange(middle) || !U::Draw::ToScreen(middle, &screen.x))
			continue;

		// Behind a wall only if the outline is there as well.
		if (!gXray.On())
		{
			TraceResult tr;
			G::Server.pfnTraceLine(me->v.origin + me->v.view_ofs, middle, ignore_monsters, me, &tr);
			if (tr.flFraction < 0.95f && tr.pHit != ent)
				continue;
		}

		const char *classname = U::Ent::Str(ent->v.classname);
		const auto entry = !strcmp(classname, "item_key") ? FindKey(U::Ent::Str(ent->v.message)) : U::Catalog::Find(classname);
		std::string text = is_door ? "Door, needs: " + needed->name : entry ? entry->name : classname;
		text += "  " + std::to_string(static_cast<int>((middle - me->v.origin).Length() / 39.4f)) + " m";
		U::Gfx::Text(screen.x / U::Gfx::Scale() - U::Gfx::TextWidth(text.c_str(), 12) / 2.0f, screen.y / U::Gfx::Scale() - 6.0f, text.c_str(), 12, c_colors[group]);
	}
}

void Highlight::Register()
{
	gEnemies = MakeOption("smn_outline_enemies", "0");
	gItems = MakeOption("smn_outline_items", "0");
	gKeys = MakeOption("smn_outline_keys", "0");
	gXray = MakeOption("smn_outline_xray", "1");
	gNames = MakeOption("smn_outline_names", "0");
	gWidth = MakeOption("smn_outline_width", "2");
	gRange = MakeOption("smn_outline_range", "2000");
}
