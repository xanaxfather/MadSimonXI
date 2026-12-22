#include "speed_internal.hpp"

#include "common/settings.hpp"
#include "picture/picture.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace Speed;

//
// Shadows of the flashlight. The game asked once for each thing whether the lamp sees the
// one point where it stands, and let the light go through everything else: a sofa was lit
// or dark as a whole, and nothing ever threw a shadow. Here the world is drawn once more
// from the place of the lamp, only how far away it is. Then each pixel of a wall or a
// thing knows whether something is in front of it.
//
// Things with bones are the ones of the last frame, as the walls are drawn before them.
//

namespace
{
	constexpr int MAP_SIZE = 1024;
	constexpr float NEAREST = 5.0f; // The hand that holds the lamp is closer
	constexpr GLuint MAP = 0x4D576000;
	constexpr GLenum FRAMEBUFFER = 0x8D40;
	constexpr int MAP_UNIT = 9, BEAM_UNIT = 10;

	struct Lamp_t // DynamicLight of the game
	{
		Vector origin;
		float radius;
		Vector color;
		float die, decay;
		int key;
		Vector angles;
		float cone[2];
		char picture[64];
	};
	static_assert(sizeof(Lamp_t) == 0x7C);

	struct Part_t
	{
		GLuint texture; // Zero if it has no holes
		float scale[2];
		int first, count;
	};
	struct Caster_t
	{
		GLuint buffer;
		int stride, picture_at;
		int bones, bone_count; // Where they start
		int parts, part_count;
	};
	struct Things_t
	{
		std::vector<Caster_t> casters;
		std::vector<float> bones;
		std::vector<Part_t> parts;
		void Clear() { casters.clear(); bones.clear(); parts.clear(); }
	} gNow, gLast;
	float gLastTime;

	// Doors and everything else made of walls that is no part of the world
	struct Built_t
	{
		int index;
		const model_t *model;
	};
	std::vector<Built_t> gBuilt;

	// Each wall of the map
	struct Side_t
	{
		Vector middle;
		float radius;
		GLint first;
		GLsizei count;
		GLuint texture; // With holes in it
	};
	std::vector<Side_t> gSides;
	bool gHasSides;

	struct
	{
		void(APIENTRY *ActiveTexture)(GLenum);
		void(APIENTRY *GenFramebuffers)(GLsizei, GLuint *);
		void(APIENTRY *BindFramebuffer)(GLenum, GLuint);
		void(APIENTRY *FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
		GLenum(APIENTRY *CheckFramebufferStatus)(GLenum);
		decltype(&::glBindTexture) BindTexture;
		decltype(&::glTexImage2D) TexImage2D;
		decltype(&::glTexParameteri) TexParameteri;
		decltype(&::glPushAttrib) PushAttrib;
		decltype(&::glPopAttrib) PopAttrib;
		decltype(&::glPushClientAttrib) PushClientAttrib;
		decltype(&::glPopClientAttrib) PopClientAttrib;
		decltype(&::glEnable) Enable;
		decltype(&::glDisable) Disable;
		decltype(&::glViewport) Viewport;
		decltype(&::glClear) Clear;
		decltype(&::glClearDepth) ClearDepth;
		decltype(&::glDepthRange) DepthRange;
		decltype(&::glDepthMask) DepthMask;
		decltype(&::glDepthFunc) DepthFunc;
		decltype(&::glColorMask) ColorMask;
		decltype(&::glPolygonOffset) PolygonOffset;
		decltype(&::glDrawBuffer) DrawBuffer;
		decltype(&::glReadBuffer) ReadBuffer;
	} more;

	GLuint gProgram, gTarget, gBeam;
	int gState; // 1 works, -1 does not
	cvar_t *gOn;
	const Lamp_t *gLamp;	// The one that has a map in this frame
	int gLampNumber = -1;
	float gRows[4][4];		// From the world to the picture of the lamp

	const char *c_corner = R"(#version 110
uniform vec4 bones[384], rows[4];
uniform vec2 scale;
attribute vec4 normal;
attribute vec2 picture;

void main()
{
	int b = int(gl_Vertex.w + 0.5) * 3;
	vec4 v = vec4(gl_Vertex.xyz, 1.0);
	vec4 world = vec4(dot(bones[b], v), dot(bones[b + 1], v), dot(bones[b + 2], v), 1.0);
	gl_Position = vec4(dot(rows[0], world), dot(rows[1], world), dot(rows[2], world), dot(rows[3], world));
	gl_TexCoord[0] = vec4(picture * scale, normal.x, 1.0);
}
)";

	const char *c_holes = R"(#version 110
uniform sampler2D paper;
uniform float has_holes;
void main()
{
	if (has_holes > 0.5 && texture2D(paper, gl_TexCoord[0].xy).a < 0.5) discard;
	gl_FragColor = vec4(1.0);
}
)";

	bool IsReady()
	{
		if (gState)
			return gState > 0;
		gState = -1;

		const auto lib = GetModuleHandleA("opengl32.dll");
		const auto get = reinterpret_cast<PROC(WINAPI *)(const char *)>(GetProcAddress(lib, "wglGetProcAddress"));
		bool ok = get != nullptr;
		const auto load = [&](auto &func, const char *name)
			{
				auto proc = GetProcAddress(lib, name);
				if (!proc && get)
					proc = get(name);
				func = reinterpret_cast<std::remove_reference_t<decltype(func)>>(proc);
				ok = ok && proc;
			};
#define LOAD(name) load(more.name, "gl" #name)
		LOAD(ActiveTexture); LOAD(GenFramebuffers); LOAD(BindFramebuffer); LOAD(FramebufferTexture2D); LOAD(CheckFramebufferStatus);
		LOAD(BindTexture); LOAD(TexImage2D); LOAD(TexParameteri); LOAD(PushAttrib); LOAD(PopAttrib); LOAD(PushClientAttrib); LOAD(PopClientAttrib);
		LOAD(Enable); LOAD(Disable); LOAD(Viewport); LOAD(Clear); LOAD(ClearDepth); LOAD(DepthRange); LOAD(DepthMask); LOAD(DepthFunc); LOAD(ColorMask);
		LOAD(PolygonOffset); LOAD(DrawBuffer); LOAD(ReadBuffer);
#undef LOAD
		if (!ok || !(gProgram = MakeProgram("lamp shadow", c_corner, { "normal", "picture" }, c_holes)))
			return false;

		GLint screen = 0;
		gl.GetIntegerv(0x8CA6, &screen);
		more.PushAttrib(GL_ALL_ATTRIB_BITS);
		more.ActiveTexture(TEXTURE0 + MAP_UNIT);
		more.BindTexture(GL_TEXTURE_2D, MAP);
		more.TexImage2D(GL_TEXTURE_2D, 0, 0x81A6, MAP_SIZE, MAP_SIZE, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
		more.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		more.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		more.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
		more.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
		more.TexParameteri(GL_TEXTURE_2D, 0x884C, 0x884E); // COMPARE_R_TO_TEXTURE: the card mixes four answers
		more.TexParameteri(GL_TEXTURE_2D, 0x884D, GL_LEQUAL);
		more.GenFramebuffers(1, &gTarget);
		more.BindFramebuffer(FRAMEBUFFER, gTarget);
		more.FramebufferTexture2D(FRAMEBUFFER, 0x8D00, GL_TEXTURE_2D, MAP, 0);
		more.DrawBuffer(GL_NONE);
		more.ReadBuffer(GL_NONE);
		ok = more.CheckFramebufferStatus(FRAMEBUFFER) == 0x8CD5;
		more.BindFramebuffer(FRAMEBUFFER, screen);
		more.PopAttrib();

		gState = ok ? 1 : -1;
		return ok;
	}

	void FindSides()
	{
		struct Polygon_t
		{
			void *next, *chain;
			int count, flags; // The number of the face is in the upper half
			float at[1][7];
		};
		struct Face_t
		{
			int first;
			Vector normal, s, t;
		};

		gHasSides = true;
		gSides.clear();
		const auto world = G::Engine.GetEntityByIndex(0) ? G::Engine.GetEntityByIndex(0)->model : nullptr;
		const auto faces = *ClientAt<const Face_t *>(0x4CDF90);
		if (!world || !faces)
			return;

		constexpr int WALL_SKY = 4, WALL_WATER = 16, SIZE_OF_WALL = 0x5C;
		const int count = Fixes::Member<int>(world, 0xB0);
		const auto walls = Fixes::Member<BYTE *>(world, 0xB4);
		gSides.resize(count);
		for (int i = 0; i < count; i++)
		{
			auto wall = walls + i * SIZE_OF_WALL;
			auto &side = gSides[i];
			side = {};
			const auto polygon = *reinterpret_cast<const Polygon_t *const *>(wall + 0x24);
			const auto info = *reinterpret_cast<const mtexinfo_t *const *>(wall + 0x2C);
			if ((*reinterpret_cast<const int *>(wall + 8) & (WALL_SKY | WALL_WATER)) || !polygon || polygon->count <= 0 || !info || !info->texture)
				continue;

			Vector low(1e9f, 1e9f, 1e9f), high(-1e9f, -1e9f, -1e9f);
			for (int k = 0; k < polygon->count; k++)
				for (int axis = 0; axis < 3; axis++)
				{
					low[axis] = min(low[axis], polygon->at[k][axis]);
					high[axis] = max(high[axis], polygon->at[k][axis]);
				}
			side.middle = (low + high) * 0.5f;
			side.radius = (high - low).Length() * 0.5f;
			side.first = faces[static_cast<unsigned>(polygon->flags) >> 16].first;
			side.count = polygon->count;
			if (info->texture->name[0] == '{')
				side.texture = *reinterpret_cast<const GLuint *>(reinterpret_cast<const BYTE *>(info->texture) + 0x18);
			else if (!_strnicmp(info->texture->name, "sky", 3) || !_strnicmp(info->texture->name, "aaatrigger", 10) || info->texture->name[0] == '!')
				side.count = 0;
		}
	}

	std::vector<GLint> gFirst;
	std::vector<GLsizei> gCount;
	std::vector<const Side_t *> gHoles;

	// What is in the cone, of one model
	void DrawSides(const model_t *model, const Vector &lamp, const Vector &ahead, float reach, float half)
	{
		const auto numbers = reinterpret_cast<const int *>(reinterpret_cast<const BYTE *>(model) + 0x70);
		const int from = numbers[0], count = numbers[1];
		const float cosine = cosf(half), sine = sinf(half);
		gFirst.clear();
		gCount.clear();
		gHoles.clear();
		for (int i = max(from, 0); i < from + count && i < static_cast<int>(gSides.size()); i++)
		{
			const auto &side = gSides[i];
			if (!side.count)
				continue;
			const Vector way = side.middle - lamp;
			const float along = DotProduct(way, ahead);
			if (along < -side.radius || along > reach + side.radius)
				continue;
			const float across = sqrtf(max(DotProduct(way, way) - along * along, 0.0f));
			if (across * cosine - along * sine > side.radius)
				continue;
			if (side.texture)
			{
				gHoles.push_back(&side);
				continue;
			}
			gFirst.push_back(side.first);
			gCount.push_back(side.count);
		}

		if (!gFirst.empty())
			gl.MultiDrawArrays(GL_POLYGON, gFirst.data(), gCount.data(), static_cast<GLsizei>(gFirst.size()));
		if (gHoles.empty())
			return;
		gl.Uniform1f(gl.GetUniformLocation(gProgram, "has_holes"), 1.0f);
		for (const auto side : gHoles)
		{
			more.BindTexture(GL_TEXTURE_2D, side->texture);
			gl.DrawArrays(GL_POLYGON, side->first, side->count);
		}
		gl.Uniform1f(gl.GetUniformLocation(gProgram, "has_holes"), 0.0f);
	}

	const Lamp_t *FindLamp(float now)
	{
		const auto all = ClientAt<Lamp_t>(0x4CC550);
		for (int i = 0; i < 32; i++)
			if (const auto &lamp = all[i]; (lamp.key == -66 || lamp.key == -8) && lamp.die >= now && lamp.radius > 0.0f && lamp.picture[0] && lamp.cone[0] > 5.0f && lamp.cone[0] < 120.0f)
				return &lamp;
		return nullptr;
	}
}

void Speed::RegisterLampShadow()
{
	gOn = Settings::Register("smn_flashlight_shadows", "1");
}

bool Speed::HasLampShadows()
{
	return gOn && gOn->value > 0.0f && gState >= 0 && Picture::HasBetterLight();
}

void Speed::ResetLampShadow()
{
	gNow.Clear();
	gLast.Clear();
	gBuilt.clear();
	gSides.clear();
	gHasSides = false;
	gLamp = nullptr;
	gBeam = 0;
}

void Speed::ForgetCasters()
{
	gNow.Clear();
	gLast.Clear();
}

bool Speed::IsShadowLamp(const void *lamp)
{
	return lamp && lamp == gLamp;
}

void Speed::DrawLampShadow()
{
	const float now = G::Engine.GetClientTime();
	gLamp = nullptr;

	if (!gNow.casters.empty() || now - gLastTime > 0.2f || now < gLastTime)
	{
		std::swap(gNow, gLast);
		gNow.Clear();
		gLastTime = now;
	}

	const GLuint walls = *ClientAt<GLuint>(0x4CDF88);
	const auto lamp = gOn && gOn->value > 0.0f && HasGl() && walls ? FindLamp(now) : nullptr;
	if (!lamp || !IsReady())
	{
		gBuilt.clear();
		return;
	}
	if (!gHasSides)
		FindSides();
	const auto world = G::Engine.GetEntityByIndex(0);
	if (gSides.empty() || !world || !world->model)
		return;

	// The same way to the picture as the game has for the beam itself
	Vector ahead, right, up, angles = lamp->angles;
	G::Engine.pfnAngleVectors(angles, ahead, right, up);
	const float wide = tanf(lamp->cone[0] * 3.14159265f / 360.0f), high = tanf(lamp->cone[1] * 3.14159265f / 360.0f), reach = lamp->radius;
	const auto row = [&](int i, const Vector &way, float scale, float more_by)
		{
			gRows[i][0] = way.x * scale, gRows[i][1] = way.y * scale, gRows[i][2] = way.z * scale;
			gRows[i][3] = -DotProduct(way, lamp->origin) * scale + more_by;
		};
	row(0, right, 1.0f / wide, 0.0f);
	row(1, up, 1.0f / high, 0.0f);
	row(2, ahead, (reach + NEAREST) / (reach - NEAREST), -2.0f * reach * NEAREST / (reach - NEAREST));
	row(3, ahead, 1.0f, 0.0f);

	GLint screen = 0;
	gl.GetIntegerv(0x8CA6, &screen);
	more.PushAttrib(GL_ALL_ATTRIB_BITS);
	more.PushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);

	more.BindFramebuffer(FRAMEBUFFER, gTarget);
	more.Viewport(0, 0, MAP_SIZE, MAP_SIZE);
	more.DepthRange(1e-9, 1.0); // The opengl32.dll of the game makes 0.8 of the 1 if this is zero
	more.DepthMask(GL_TRUE);
	more.DepthFunc(GL_LESS);
	more.ColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
	more.ClearDepth(1.0);
	for (const GLenum off : { GL_BLEND, GL_ALPHA_TEST, GL_CULL_FACE, GL_SCISSOR_TEST, GL_FOG, GL_STENCIL_TEST })
		more.Disable(off);
	more.Enable(GL_DEPTH_TEST);
	more.Enable(GL_POLYGON_OFFSET_FILL);
	more.PolygonOffset(2.5f, 6.0f);
	more.Clear(GL_DEPTH_BUFFER_BIT);
	more.ActiveTexture(TEXTURE0);

	gl.UseProgram(gProgram);
	const auto at = [](const char *name) { return gl.GetUniformLocation(gProgram, name); };
	static const GLint bones = at("bones"), scale = at("scale"), holes = at("has_holes"), paper = at("paper"), rows = at("rows");
	gl.Uniform4fv(rows, 4, gRows[0]);
	gl.Uniform1i(paper, 0);
	gl.Uniform1f(holes, 0.0f);

	constexpr GLuint PICTURE = 6;
	const auto offset = [](size_t bytes) { return reinterpret_cast<void *>(bytes); };
	gl.EnableClientState(GL_VERTEX_ARRAY);
	gl.EnableVertexAttribArray(PICTURE);

	// Walls. Three numbers for the place, so the number of the bone is 1.
	const float still[24] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };
	gl.Uniform4fv(bones, 6, still);
	gl.Uniform2f(scale, 1.0f, 1.0f);
	gl.BindBuffer(ARRAY_BUFFER, walls);
	gl.VertexPointer(3, GL_FLOAT, 28, nullptr);
	gl.VertexAttribPointer(PICTURE, 2, GL_FLOAT, GL_FALSE, 28, offset(12));
	const float half = atanf(max(wide, high) * 1.42f);
	DrawSides(world->model, lamp->origin, ahead, reach, half);

	for (const auto &built : gBuilt)
	{
		const auto entity = G::Engine.GetEntityByIndex(built.index);
		if (!entity || entity->model != built.model || (entity->curstate.effects & EF_NODRAW))
			continue;

		// Into its own space, where its walls are
		Vector f, r, u, turn = entity->angles;
		G::Engine.pfnAngleVectors(turn, f, r, u);
		const Vector way = lamp->origin - entity->origin;
		const Vector local(DotProduct(way, f), -DotProduct(way, r), DotProduct(way, u)), to(DotProduct(ahead, f), -DotProduct(ahead, r), DotProduct(ahead, u));
		const float turned[12] = { f.x, -r.x, u.x, entity->origin.x, f.y, -r.y, u.y, entity->origin.y, f.z, -r.z, u.z, entity->origin.z };
		gl.Uniform4fv(gl.GetUniformLocation(gProgram, "bones[3]"), 3, turned);
		DrawSides(built.model, local, to, reach, half);
	}
	gBuilt.clear();

	for (const auto &caster : gLast.casters)
	{
		gl.Uniform4fv(bones, caster.bone_count * 3, &gLast.bones[caster.bones]);
		gl.BindBuffer(ARRAY_BUFFER, caster.buffer);
		gl.VertexPointer(4, GL_FLOAT, caster.stride, nullptr);
		gl.VertexAttribPointer(PICTURE, 2, GL_FLOAT, GL_FALSE, caster.stride, offset(caster.picture_at));
		for (int i = caster.parts; i < caster.parts + caster.part_count; i++)
		{
			const auto &part = gLast.parts[i];
			if (part.texture)
			{
				gl.Uniform1f(holes, 1.0f);
				gl.Uniform2f(scale, part.scale[0], part.scale[1]);
				more.BindTexture(GL_TEXTURE_2D, part.texture);
			}
			gl.DrawArrays(GL_TRIANGLES, part.first, part.count);
			if (part.texture)
				gl.Uniform1f(holes, 0.0f);
		}
	}

	gl.DisableVertexAttribArray(PICTURE);
	gl.BindBuffer(ARRAY_BUFFER, 0);
	gl.UseProgram(0);
	more.BindFramebuffer(FRAMEBUFFER, screen);
	more.PopClientAttrib();
	more.PopAttrib();

	gLamp = lamp;
}

void Speed::AddBuilt(const cl_entity_t *entity)
{
	if (gOn && gOn->value > 0.0f && entity && entity->index > 0 && entity->model && gBuilt.size() < 512)
		gBuilt.push_back({ entity->index, entity->model });
}

bool Speed::WantsCasters()
{
	return gLamp != nullptr;
}

void Speed::StartCaster(GLuint buffer, int stride, int picture_at, const float *bones, int count)
{
	gNow.casters.push_back({ buffer, stride, picture_at, static_cast<int>(gNow.bones.size()), count, static_cast<int>(gNow.parts.size()), 0 });
	gNow.bones.insert(gNow.bones.end(), bones, bones + count * 12);
}

void Speed::AddCasterPart(int first, int count, GLuint texture, float s, float t)
{
	if (gNow.casters.empty())
		return;
	gNow.parts.push_back({ texture, { s, t }, first, count });
	gNow.casters.back().part_count++;
}

// A soft edge from twelve points. The card mixes the four around each.
const char *Speed::c_lamp_shadow = R"(
uniform sampler2DShadow lamp_map;
uniform vec4 lamp_rows[4];
uniform float has_map;

float lamp_shadow(vec4 at)
{
	if (has_map < 0.5 || at.w < 1.0) return 1.0;
	vec3 p = at.xyz / at.w * 0.5 + 0.5;
	if (p.x < 0.0 || p.y < 0.0 || p.x > 1.0 || p.y > 1.0) return 1.0;
	const float S = 2.2 / 1024.0;
	float sum = shadow2D(lamp_map, p + vec3(-0.33, -0.40, 0.0) * S).r + shadow2D(lamp_map, p + vec3(-0.84, -0.07, 0.0) * S).r
		+ shadow2D(lamp_map, p + vec3(-0.70, 0.46, 0.0) * S).r + shadow2D(lamp_map, p + vec3(-0.20, 0.62, 0.0) * S).r
		+ shadow2D(lamp_map, p + vec3(0.96, -0.19, 0.0) * S).r + shadow2D(lamp_map, p + vec3(0.47, -0.48, 0.0) * S).r
		+ shadow2D(lamp_map, p + vec3(0.52, 0.77, 0.0) * S).r + shadow2D(lamp_map, p + vec3(0.19, -0.89, 0.0) * S).r
		+ shadow2D(lamp_map, p + vec3(0.51, 0.06, 0.0) * S).r + shadow2D(lamp_map, p + vec3(0.90, 0.41, 0.0) * S).r
		+ shadow2D(lamp_map, p + vec3(-0.32, -0.93, 0.0) * S).r + shadow2D(lamp_map, p + vec3(0.02, 0.10, 0.0) * S).r;
	return sum / 12.0;
}
)";

// The rows for places in the world, or for places in front of the eyes
void Speed::SendLampShadow(GLuint program, bool has_map, const float *view)
{
	float rows[4][4];
	std::copy_n(gRows[0], 16, rows[0]);
	if (view)
		for (int i = 0; i < 4; i++)
		{
			for (int k = 0; k < 3; k++)
				rows[i][k] = view[k] * gRows[i][0] + view[4 + k] * gRows[i][1] + view[8 + k] * gRows[i][2];
			rows[i][3] = gRows[i][3] - rows[i][0] * view[12] - rows[i][1] * view[13] - rows[i][2] * view[14];
		}

	// The game puts back what was bound after the walls, so this can't be done once for the frame
	if (has_map && gLamp)
	{
		GLint active = 0;
		gl.GetIntegerv(0x84E0, &active);
		more.ActiveTexture(TEXTURE0 + MAP_UNIT);
		more.BindTexture(GL_TEXTURE_2D, MAP);
		more.ActiveTexture(TEXTURE0 + BEAM_UNIT);
		more.BindTexture(GL_TEXTURE_2D, gBeam);
		more.ActiveTexture(active);
	}

	gl.Uniform1i(gl.GetUniformLocation(program, "lamp_map"), MAP_UNIT);
	gl.Uniform1f(gl.GetUniformLocation(program, "has_map"), has_map && gLamp ? 1.0f : 0.0f);
	gl.Uniform4fv(gl.GetUniformLocation(program, "lamp_rows"), 4, rows[0]);
}

// The picture of the beam, which the game has on its unit 2 while it lights the walls
void Speed::KeepBeam()
{
	if (gBeam)
		return;
	GLint active = 0, id = 0;
	gl.GetIntegerv(0x84E0, &active);
	more.ActiveTexture(TEXTURE0 + 2);
	gl.GetIntegerv(GL_TEXTURE_BINDING_2D, &id);
	more.ActiveTexture(active);
	gBeam = id;
}

int Speed::BeamUnit()
{
	return gBeam && gLamp ? BEAM_UNIT : -1;
}
