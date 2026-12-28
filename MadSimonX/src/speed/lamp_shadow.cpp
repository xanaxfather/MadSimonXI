#include "speed_internal.hpp"

#include "common/settings.hpp"
#include "picture/picture.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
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
// The lamps of the map (env_dynlight, burning flares) shine in all directions, so each of
// them has six pictures. They only change when something moves in the light, which is rare,
// so most frames draw none of them again.
//

namespace
{
	constexpr int MAP_SIZE = 1024;
	constexpr float NEAREST = 5.0f; // The hand that holds the lamp is closer
	constexpr GLuint MAP = 0x4D576000;
	constexpr GLenum FRAMEBUFFER = 0x8D40;
	constexpr int MAP_UNIT = 9, BEAM_UNIT = 10, ROOM_UNIT = 11;
	constexpr GLuint ROOM_MAP = 0x4D576001;

	// Eight lamps with six sides each, in one texture
	constexpr int LAMPS = 12, TILE = 512, ROOM_WIDTH = TILE * 6, ROOM_HEIGHT = TILE * LAMPS;
	constexpr float ROOM_NEAR = 2.0f, ROOM_FAR = 8192.0f;
	constexpr float EDGE = 1.024f; // A bit more than 90 degrees, so the soft edge stays inside of one side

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
		Vector normal; // To where it can be seen from
		float distance;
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
		decltype(&::glScissor) Scissor;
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

	GLuint gProgram, gTarget, gBeam, gRoomTarget;
	int gState; // 1 works, -1 does not
	cvar_t *gOn, *gRoomOn;
	bool gHasRoom; // The pictures for the lamps of the map work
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
		LOAD(Enable); LOAD(Disable); LOAD(Viewport); LOAD(Scissor); LOAD(Clear); LOAD(ClearDepth); LOAD(DepthRange); LOAD(DepthMask); LOAD(DepthFunc); LOAD(ColorMask);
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

		// The same for the lamps of the map. Without it, only the flashlight has shadows.
		GLint largest = 0;
		gl.GetIntegerv(GL_MAX_TEXTURE_SIZE, &largest);
		if (ok && largest >= ROOM_HEIGHT)
		{
			more.BindTexture(GL_TEXTURE_2D, ROOM_MAP);
			more.TexImage2D(GL_TEXTURE_2D, 0, 0x81A6, ROOM_WIDTH, ROOM_HEIGHT, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
			more.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			more.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			more.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
			more.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
			more.TexParameteri(GL_TEXTURE_2D, 0x884C, 0x884E);
			more.TexParameteri(GL_TEXTURE_2D, 0x884D, GL_LEQUAL);
			more.GenFramebuffers(1, &gRoomTarget);
			more.BindFramebuffer(FRAMEBUFFER, gRoomTarget);
			more.FramebufferTexture2D(FRAMEBUFFER, 0x8D00, GL_TEXTURE_2D, ROOM_MAP, 0);
			more.DrawBuffer(GL_NONE);
			more.ReadBuffer(GL_NONE);
			gHasRoom = more.CheckFramebufferStatus(FRAMEBUFFER) == 0x8CD5;
		}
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

			constexpr int WALL_BACK = 2; // It looks to the other side of its plane
			const auto plane = *reinterpret_cast<const mplane_t *const *>(wall + 4);
			const float sign = (*reinterpret_cast<const int *>(wall + 8) & WALL_BACK) ? -1.0f : 1.0f;
			side.normal = plane->normal * sign;
			side.distance = plane->dist * sign;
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
	void DrawSides(const model_t *model, const Vector &lamp, const Vector &ahead, float reach, float half, bool only_front = false)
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
			// A lamp of the map is often inside of its own case or of the ceiling. Seen from the
			// back, a wall is not there.
			if (only_front && DotProduct(side.normal, lamp) - side.distance < 0.1f)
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

	// What all of these pictures have in common
	struct
	{
		GLint bones, door, scale, holes, paper, rows;
		bool is_known;
	} gAt;
	GLint gScreen;
	constexpr GLuint PICTURE = 6;

	void StartDepth(GLuint target)
	{
		if (!gAt.is_known)
		{
			const auto at = [](const char *name) { return gl.GetUniformLocation(gProgram, name); };
			gAt = { at("bones"), at("bones[3]"), at("scale"), at("has_holes"), at("paper"), at("rows"), true };
		}

		gScreen = 0;
		gl.GetIntegerv(0x8CA6, &gScreen);
		more.PushAttrib(GL_ALL_ATTRIB_BITS);
		more.PushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);

		more.BindFramebuffer(FRAMEBUFFER, target);
		more.DepthRange(1e-9, 1.0); // The opengl32.dll of the game makes 0.8 of the 1 if this is zero
		more.DepthMask(GL_TRUE);
		more.DepthFunc(GL_LESS);
		more.ColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
		more.ClearDepth(1.0);
		for (const GLenum off : { GL_BLEND, GL_ALPHA_TEST, GL_CULL_FACE, GL_SCISSOR_TEST, GL_FOG, GL_STENCIL_TEST, GL_CLIP_PLANE0, GL_CLIP_PLANE0 + 1, GL_CLIP_PLANE0 + 2, GL_CLIP_PLANE0 + 3 })
			more.Disable(off);
		more.Enable(GL_DEPTH_TEST);
		more.Enable(GL_POLYGON_OFFSET_FILL);
		more.PolygonOffset(2.5f, 6.0f);
		more.ActiveTexture(TEXTURE0);

		gl.UseProgram(gProgram);
		gl.Uniform1i(gAt.paper, 0);
		gl.Uniform1f(gAt.holes, 0.0f);
		gl.EnableClientState(GL_VERTEX_ARRAY);
		gl.EnableVertexAttribArray(PICTURE);
	}

	void EndDepth()
	{
		gl.DisableVertexAttribArray(PICTURE);
		gl.BindBuffer(ARRAY_BUFFER, 0);
		gl.UseProgram(0);
		more.BindFramebuffer(FRAMEBUFFER, gScreen);
		more.PopClientAttrib();
		more.PopAttrib();
	}

	// Walls have three numbers for the place, so the number of the bone is 1.
	constexpr float c_still[24] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };

	void StartWalls(GLuint walls)
	{
		gl.Uniform4fv(gAt.bones, 6, c_still);
		gl.Uniform2f(gAt.scale, 1.0f, 1.0f);
		gl.BindBuffer(ARRAY_BUFFER, walls);
		gl.VertexPointer(3, GL_FLOAT, 28, nullptr);
		gl.VertexAttribPointer(PICTURE, 2, GL_FLOAT, GL_FALSE, 28, reinterpret_cast<void *>(12));
	}

	// Into the space of a door, where its walls are
	void TurnInto(const cl_entity_t *entity, const Vector &lamp, Vector &local, Vector *ways, int count)
	{
		Vector f, r, u, turn = entity->angles;
		G::Engine.pfnAngleVectors(turn, f, r, u);
		const auto into = [&](const Vector &way) { return Vector(DotProduct(way, f), -DotProduct(way, r), DotProduct(way, u)); };
		local = into(lamp - entity->origin);
		for (int i = 0; i < count; i++)
			ways[i] = into(ways[i]);
		const float turned[12] = { f.x, -r.x, u.x, entity->origin.x, f.y, -r.y, u.y, entity->origin.y, f.z, -r.z, u.z, entity->origin.z };
		gl.Uniform4fv(gAt.door, 3, turned);
	}

	void StartThing(GLuint buffer, int stride, int picture_at, const float *bones, int bone_count)
	{
		gl.Uniform4fv(gAt.bones, bone_count * 3, bones);
		gl.BindBuffer(ARRAY_BUFFER, buffer);
		gl.VertexPointer(4, GL_FLOAT, stride, nullptr);
		gl.VertexAttribPointer(PICTURE, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void *>(static_cast<size_t>(picture_at)));
	}

	void DrawParts(const Part_t *parts, int count)
	{
		for (int i = 0; i < count; i++)
		{
			const auto &part = parts[i];
			if (part.texture)
			{
				gl.Uniform1f(gAt.holes, 1.0f);
				gl.Uniform2f(gAt.scale, part.scale[0], part.scale[1]);
				more.BindTexture(GL_TEXTURE_2D, part.texture);
			}
			gl.DrawArrays(GL_TRIANGLES, part.first, part.count);
			if (part.texture)
				gl.Uniform1f(gAt.holes, 0.0f);
		}
	}

	//
	// The lamps of the map
	//

	// What throws a shadow, as it was drawn last. It stays when Simon looks away, or the
	// shadow of a crate behind him would vanish while he turns around.
	struct Kept_t
	{
		int entity;
		const model_t *model;
		Caster_t thing;
		std::vector<float> bones;
		std::vector<Part_t> parts;
		Vector low, high, origin;
		int frame;
	};
	std::unordered_map<uint64_t, Kept_t> gKept;
	std::unordered_map<int, int> gDrawnAt; // Per entity
	Kept_t *gFilling;
	int gFrame;

	struct Slot_t
	{
		int key; // Zero if it is free
		Vector origin;
		float reach, strength;
		const Lamp_t *lamp; // Null while it is dark
		float seen;
		uint64_t state; // Of all that is in its light
		int drawn; // In which frame
		float score;
	};
	Slot_t gSlots[LAMPS];
	bool gHasLamps;
	std::unordered_map<int, std::pair<Vector, bool>> gBoxed;
	std::unordered_map<int, float> gLitAt; // When a lamp was on last

	// Across, up and ahead of each side. The shader takes them apart in the same way.
	const Vector c_sides[6][3] = {
		{ { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, { { 0, 1, 0 }, { 0, 0, 1 }, { -1, 0, 0 } },
		{ { 1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 } }, { { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } },
		{ { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, -1 } },
	};

	bool HasRoomShadows()
	{
		return gRoomOn && gRoomOn->value > 0.0f && Picture::HasBetterLight() && HasGl() && IsReady() && gHasRoom;
	}

	// A lamp in a closed case only shines because nothing stopped it. It stays as it was.
	bool IsBoxedIn(int key, const Vector &origin)
	{
		const auto known = gBoxed.find(key);
		if (known != gBoxed.end() && (known->second.first - origin).Length() < 1.0f)
			return known->second.second;

		int open = 0, all = 0, solid = 0;
		for (int x = -1; x <= 1; x++)
			for (int y = -1; y <= 1; y++)
				for (int z = -1; z <= 1; z++)
				{
					if (!x && !y && !z)
						continue;
					Vector from = origin, to = origin + Vector(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)).Normalize() * 24.0f;
					pmtrace_t hit = {};
					G::Engine.pEventAPI->EV_SetTraceHull(2);
					G::Engine.pEventAPI->EV_PlayerTrace(from, to, PM_STUDIO_IGNORE, -1, &hit);
					all++;
					solid += hit.startsolid != 0;
					open += !hit.startsolid && hit.fraction >= 1.0f;
				}

		const bool is_boxed = !solid && open * 8 < all;
		gBoxed[key] = { origin, is_boxed };
		return is_boxed;
	}

	void Mix(uint64_t &hash, const void *data, size_t size)
	{
		const auto words = static_cast<const uint32_t *>(data);
		for (size_t i = 0; i < size / 4; i++)
			hash = (hash ^ words[i]) * 1099511628211ull;
	}

	bool Touches(const Vector &low, const Vector &high, const Vector &at, float reach)
	{
		float sum = 0.0f;
		for (int i = 0; i < 3; i++)
		{
			const float away = max(max(low[i] - at[i], at[i] - high[i]), 0.0f);
			sum += away * away;
		}
		return sum < reach * reach;
	}

	// The case of a lamp would only put out its light. A figure is no case: when the boss with
	// the chainsaw stood under a lamp, his arms reached above it and his shadow was gone.
	bool IsAround(const Kept_t &kept, const Vector &at)
	{
		constexpr int FIGURE = 12;
		return kept.thing.bone_count < FIGURE && Touches(kept.low, kept.high, at, 3.0f);
	}

	struct Door_t
	{
		cl_entity_t *entity;
		Vector low, high;
	};
	std::vector<Door_t> gDoors;

	void FindDoors(int message)
	{
		gDoors.clear();
		const int count = P::sv_numedicts && *P::sv_numedicts > 0 ? *P::sv_numedicts : 1024;
		for (int i = 1; i < count; i++)
		{
			const auto entity = G::Engine.GetEntityByIndex(i);
			if (!entity || !entity->model || entity->model->type != mod_brush || entity->curstate.messagenum != message || (entity->curstate.effects & EF_NODRAW))
				continue;
			const auto &state = entity->curstate;
			if ((state.rendermode != kRenderNormal && state.rendermode != kRenderTransAlpha) || (state.rendermode == kRenderTransAlpha && state.renderamt < 128)
				|| state.skin < 0 || state.renderfx == 70 || state.renderfx == 137 || state.renderfx == 184)
				continue;

			Door_t door = { entity, entity->origin + entity->model->mins, entity->origin + entity->model->maxs };
			if (entity->angles.Length() > 0.0f)
			{
				const Vector all(entity->model->radius, entity->model->radius, entity->model->radius);
				door.low = entity->origin - all;
				door.high = entity->origin + all;
			}
			gDoors.push_back(door);
		}
	}

	// Which lamps have pictures. One that has them keeps them, so that shadows don't come and go.
	void ChooseLamps(float now, float passed, const Vector &eyes, const Vector &ahead, bool is_cut)
	{
		constexpr float FADE = 0.35f, STAY = 4.0f;

		for (auto &slot : gSlots)
			slot.lamp = nullptr;

		struct Wish_t
		{
			const Lamp_t *lamp;
			float score;
			bool is_new; // It was dark until now
		} wishes[32];
		int count = 0;

		const auto all = ClientAt<Lamp_t>(0x4CC550);
		for (int i = 0; i < 32; i++)
		{
			const auto &lamp = all[i];
			// Not the ones that Simon holds: they go with his eyes, which never see behind things anyway
			if (lamp.die < now || lamp.radius < 16.0f || lamp.key <= G::Engine.GetMaxClients() || max(lamp.color.x, max(lamp.color.y, lamp.color.z)) <= 0.0f)
				continue;

			// The closer and the larger, the better. What is behind Simon can wait.
			const Vector way = lamp.origin - eyes;
			const float away = way.Length();
			float score = lamp.radius / max(away, 64.0f);
			if (DotProduct(way, ahead) < -lamp.radius)
				score *= 0.1f;

			// Somebody who stands in its light is what one looks at
			for (const auto &[key, kept] : gKept)
				if (kept.thing.bone_count >= 12 && Touches(kept.low, kept.high, lamp.origin, lamp.radius * 0.8f))
				{
					score *= 2.0f;
					break;
				}

			auto &lit = gLitAt[lamp.key];
			const bool is_new = now - lit > 0.2f || now < lit;
			lit = now;

			bool has_slot = false;
			for (auto &slot : gSlots)
				if (slot.key == lamp.key && !is_cut)
				{
					slot.lamp = &lamp;
					slot.seen = now;
					slot.score = score;
					has_slot = true;
				}
			if (!has_slot && !IsBoxedIn(lamp.key, lamp.origin))
				wishes[count++] = { &lamp, score, is_new };
		}
		std::sort(wishes, wishes + count, [](const Wish_t &a, const Wish_t &b) { return a.score > b.score; });

		// Another camera shows another picture anyway: everything changes at once, nothing fades
		if (is_cut)
		{
			const auto end = wishes + min(count, LAMPS);
			for (auto &slot : gSlots)
			{
				const auto wish = std::find_if(wishes, end, [&](const Wish_t &w) { return w.lamp && w.lamp->key == slot.key; });
				if (wish == end)
				{
					slot = {};
					continue;
				}
				slot.lamp = wish->lamp;
				slot.seen = now;
				slot.score = wish->score;
				slot.strength = 1.0f;
				wish->lamp = nullptr;
			}
			count = static_cast<int>(std::remove_if(wishes, end, [](const Wish_t &w) { return !w.lamp; }) - wishes);
			for (int i = 0; i < count; i++)
				wishes[i].is_new = true;
		}

		for (int i = 0; i < count; i++)
		{
			Slot_t *best = nullptr;
			for (auto &slot : gSlots)
			{
				// A lamp that flickers is dark for a moment only
				const float worth = !slot.key || (!slot.lamp && now - slot.seen > STAY) ? -1.0f : slot.lamp ? slot.score * 1.5f : slot.score * 0.5f;
				slot.score = worth < 0.0f ? -1.0f : slot.score;
				if (worth < wishes[i].score && (!best || slot.score < best->score))
					best = &slot;
			}
			if (!best)
				break;

			// The old one goes softly. Its place is taken when nobody sees that any more.
			if (best->key && best->lamp && best->strength > 0.0f)
			{
				best->strength = max(best->strength - passed * 2.0f / FADE, 0.0f);
				if (best->strength > 0.0f)
				{
					best->score = 1e9f; // Not for the next in line as well
					continue;
				}
			}
			const float score = wishes[i].score;
			*best = {};
			best->key = wishes[i].lamp->key;
			best->lamp = wishes[i].lamp;
			best->origin = best->lamp->origin;
			best->seen = now;
			best->score = score;
			best->drawn = -1;
			best->strength = passed > 0.0f && !wishes[i].is_new ? 0.01f : 1.0f; // Softly if it already shone
		}

		for (auto &slot : gSlots)
			if (slot.lamp && slot.score < 1e8f)
				slot.strength = min(slot.strength + passed / FADE, 1.0f);
	}

	uint64_t StateOf(const Slot_t &slot)
	{
		uint64_t hash = 14695981039346656037ull;
		Mix(hash, &slot.origin, sizeof(Vector));
		Mix(hash, &slot.reach, sizeof(float));
		for (const auto &door : gDoors)
			if (Touches(door.low, door.high, slot.origin, slot.reach))
			{
				const int number = door.entity->index;
				Mix(hash, &number, sizeof(number));
				Mix(hash, &door.entity->origin, sizeof(Vector));
				Mix(hash, &door.entity->angles, sizeof(Vector));
			}
		// Without an order of their own, so it must not matter
		uint64_t things = 0;
		for (const auto &[key, kept] : gKept)
			if (Touches(kept.low, kept.high, slot.origin, slot.reach) && !IsAround(kept, slot.origin))
			{
				uint64_t one = key + 1;
				Mix(one, kept.bones.data(), kept.bones.size() * sizeof(float));
				things += one * 0x9E3779B97F4A7C15ull;
			}
		return hash ^ things;
	}

	void DrawSlot(int number, Slot_t &slot, GLuint walls, const model_t *world)
	{
		const float half = atanf(EDGE * 1.4143f), cosine = cosf(half), sine = sinf(half);
		const int left = (number % 2) * TILE * 3, low = (number / 2) * TILE * 2;

		more.Enable(GL_SCISSOR_TEST);
		more.Scissor(left, low, TILE * 3, TILE * 2);
		more.Clear(GL_DEPTH_BUFFER_BIT);

		const auto start = [&](int side)
			{
				float rows[4][4];
				const auto row = [&](int i, const Vector &way, float scale, float more_by)
					{
						rows[i][0] = way.x * scale, rows[i][1] = way.y * scale, rows[i][2] = way.z * scale;
						rows[i][3] = -DotProduct(way, slot.origin) * scale + more_by;
					};
				row(0, c_sides[side][0], 1.0f / EDGE, 0.0f);
				row(1, c_sides[side][1], 1.0f / EDGE, 0.0f);
				row(2, c_sides[side][2], (ROOM_FAR + ROOM_NEAR) / (ROOM_FAR - ROOM_NEAR), -2.0f * ROOM_FAR * ROOM_NEAR / (ROOM_FAR - ROOM_NEAR));
				row(3, c_sides[side][2], 1.0f, 0.0f);
				more.Viewport(left + (side % 3) * TILE, low + (side / 3) * TILE, TILE, TILE);
				gl.Uniform4fv(gAt.rows, 4, rows[0]);
			};

		StartWalls(walls);
		for (int side = 0; side < 6; side++)
		{
			start(side);
			DrawSides(world, slot.origin, c_sides[side][2], slot.reach, half, true);
		}

		for (const auto &door : gDoors)
		{
			if (!Touches(door.low, door.high, slot.origin, slot.reach))
				continue;
			Vector local, ways[6];
			for (int side = 0; side < 6; side++)
				ways[side] = c_sides[side][2];
			TurnInto(door.entity, slot.origin, local, ways, 6);
			for (int side = 0; side < 6; side++)
			{
				start(side);
				DrawSides(door.entity->model, local, ways[side], slot.reach, half, true);
			}
		}

		for (const auto &[key, kept] : gKept)
		{
			if (!Touches(kept.low, kept.high, slot.origin, slot.reach) || IsAround(kept, slot.origin))
				continue;
			StartThing(kept.thing.buffer, kept.thing.stride, kept.thing.picture_at, kept.bones.data(), kept.thing.bone_count);
			const Vector way = (kept.low + kept.high) * 0.5f - slot.origin;
			const float radius = (kept.high - kept.low).Length() * 0.5f;
			for (int side = 0; side < 6; side++)
			{
				const float along = DotProduct(way, c_sides[side][2]), across = sqrtf(max(DotProduct(way, way) - along * along, 0.0f));
				if (along < -radius || across * cosine - along * sine > radius)
					continue;
				start(side);
				DrawParts(kept.parts.data(), static_cast<int>(kept.parts.size()));
			}
		}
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
	gRoomOn = Settings::Register("smn_lamp_shadows", "1");
	G::Engine.pfnAddCommand("smn_lamps", [] { G::Engine.Con_Printf("%s", DescribeLamps().c_str()); });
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
	gDoors.clear();
	gBoxed.clear();
	gLitAt.clear();
	for (auto &slot : gSlots)
		slot = {};
	ForgetCasters();
}

void Speed::ForgetCasters()
{
	gKept.clear();
	gDrawnAt.clear();
	gFilling = nullptr;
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

	StartDepth(gTarget);
	more.Viewport(0, 0, MAP_SIZE, MAP_SIZE);
	more.Clear(GL_DEPTH_BUFFER_BIT);
	gl.Uniform4fv(gAt.rows, 4, gRows[0]);
	StartWalls(walls);
	const float half = atanf(max(wide, high) * 1.42f);
	DrawSides(world->model, lamp->origin, ahead, reach, half);

	for (const auto &built : gBuilt)
	{
		const auto entity = G::Engine.GetEntityByIndex(built.index);
		if (!entity || entity->model != built.model || (entity->curstate.effects & EF_NODRAW))
			continue;

		Vector local, to[1] = { ahead };
		TurnInto(entity, lamp->origin, local, to, 1);
		DrawSides(built.model, local, to[0], reach, half);
	}
	gBuilt.clear();

	for (const auto &caster : gLast.casters)
	{
		StartThing(caster.buffer, caster.stride, caster.picture_at, &gLast.bones[caster.bones], caster.bone_count);
		DrawParts(&gLast.parts[0] + caster.parts, caster.part_count);
	}

	EndDepth();

	gLamp = lamp;
}

void Speed::DrawRoomShadows()
{
	static float last;
	const float now = G::Engine.GetClientTime();
	const auto world = G::Engine.GetEntityByIndex(0);
	const auto player = G::Engine.GetLocalPlayer();
	const GLuint walls = *ClientAt<GLuint>(0x4CDF88);

	if (!HasRoomShadows() || !world || !world->model || !player || !walls)
	{
		if (gHasLamps || !gKept.empty())
		{
			gHasLamps = false;
			gKept.clear();
			gDrawnAt.clear();
			for (auto &slot : gSlots)
				slot = {};
		}
		return;
	}

	// A second view of the same moment has the same shadows
	if (now == last)
		return;
	const float passed = now > last && now - last < 0.5f ? now - last : 0.0f;
	last = now;
	gFrame++;
	gFilling = nullptr;

	if (!gHasSides)
		FindSides();
	if (gSides.empty())
		return;

	float view[16];
	gl.GetFloatv(GL_MODELVIEW_MATRIX, view);
	Vector eyes;
	for (int i = 0; i < 3; i++)
		eyes[i] = -(view[12] * view[i * 4] + view[13] * view[i * 4 + 1] + view[14] * view[i * 4 + 2]);
	static Vector before;
	const bool is_cut = (eyes - before).Length() > 40.0f + 1000.0f * passed;
	before = eyes;
	ChooseLamps(now, passed, eyes, Vector(-view[2], -view[6], -view[10]), is_cut);

	gHasLamps = false;
	for (const auto &slot : gSlots)
		gHasLamps = gHasLamps || slot.lamp;
	if (!gHasLamps)
		return;

	// What is gone, or was not drawn although its entity was, throws no shadow any more
	const int message = player->curstate.messagenum;
	for (auto i = gKept.begin(); i != gKept.end();)
	{
		auto &kept = i->second;
		const auto entity = G::Engine.GetEntityByIndex(kept.entity);
		if (!entity || entity->model != kept.model || entity->curstate.messagenum != message || (entity->curstate.effects & EF_NODRAW) || kept.frame < gDrawnAt[kept.entity]
			|| (entity->curstate.rendermode != kRenderNormal && entity->curstate.renderamt <= 200))
		{
			i = gKept.erase(i);
			continue;
		}

		// It went on after its last picture
		const Vector way = entity->origin - kept.origin;
		if (way.Length() > 0.01f)
		{
			for (int bone = 0; bone < kept.thing.bone_count; bone++)
				for (int k = 0; k < 3; k++)
					kept.bones[bone * 12 + k * 4 + 3] += way[k];
			kept.low = kept.low + way;
			kept.high = kept.high + way;
			kept.origin = entity->origin;
		}
		++i;
	}
	FindDoors(message);

	// At most this many in one frame. The one that waits the longest goes first.
	constexpr int MOST = 3;
	int order[LAMPS], count = 0;
	uint64_t states[LAMPS];
	for (int i = 0; i < LAMPS; i++)
	{
		auto &slot = gSlots[i];
		if (!slot.lamp)
			continue;

		// The light of many lamps flickers, and their pictures should not depend on it
		if (slot.lamp->radius > slot.reach || slot.lamp->radius < slot.reach * 0.5f)
			slot.reach = min(slot.lamp->radius * 1.25f, ROOM_FAR);

		// The lantern swings with every step and would need new pictures all the time. With
		// many frames per second every other one is enough, see RoomMoved().
		const bool can_wait = slot.drawn == gFrame - 1 && passed > 0.0f && passed < 0.012f && (slot.origin - slot.lamp->origin).Length() < 8.0f;
		if (can_wait)
			continue;
		if ((slot.origin - slot.lamp->origin).Length() > 0.05f)
			slot.origin = slot.lamp->origin;
		states[i] = StateOf(slot);
		if (slot.drawn < 0 || states[i] != slot.state)
			order[count++] = i;
	}
	if (!count)
		return;
	std::sort(order, order + count, [](int a, int b) { return gSlots[a].drawn < gSlots[b].drawn; });

	Picture::Cost cost("lamp shadows");
	StartDepth(gRoomTarget);
	for (int k = 0; k < count; k++)
	{
		auto &slot = gSlots[order[k]];
		if (k >= MOST && slot.drawn >= 0)
			break;
		DrawSlot(order[k], slot, walls, world->model);
		slot.state = states[order[k]];
		slot.drawn = gFrame;
	}
	EndDepth();
}

float Speed::RoomLamp(const void *lamp, float *tile)
{
	if (gHasLamps && lamp)
		for (int i = 0; i < LAMPS; i++)
			if (gSlots[i].lamp == lamp && gSlots[i].drawn >= 0)
			{
				if (tile)
				{
					tile[0] = static_cast<float>(i % 2) * 3.0f;
					tile[1] = static_cast<float>(i / 2) * 2.0f;
					tile[2] = gSlots[i].strength;
				}
				return gSlots[i].strength;
			}
	if (tile)
		tile[0] = tile[1] = tile[2] = 0.0f;
	return 0.0f;
}

// How far a lamp has gone since its pictures were drawn
Vector Speed::RoomMoved(const void *lamp)
{
	if (gHasLamps && lamp)
		for (const auto &slot : gSlots)
			if (slot.lamp == lamp && slot.drawn >= 0)
				return static_cast<const Lamp_t *>(lamp)->origin - slot.origin;
	return Vector(0.0f, 0.0f, 0.0f);
}

bool Speed::HasRoomLamps()
{
	return gHasLamps;
}

void Speed::BindRoomMap(GLuint program)
{
	gl.Uniform1i(gl.GetUniformLocation(program, "room_map"), ROOM_UNIT);
	if (!gHasLamps)
		return;
	GLint active = 0;
	gl.GetIntegerv(0x84E0, &active);
	more.ActiveTexture(TEXTURE0 + ROOM_UNIT);
	more.BindTexture(GL_TEXTURE_2D, ROOM_MAP);
	more.ActiveTexture(active);
}

// For places in front of the eyes: the way from the lamp, along the axes of the world
void Speed::SendRoomLamp(GLuint program, const void *lamp, const float *view)
{
	float tile[3];
	if (RoomLamp(lamp, tile) > 0.0f)
	{
		const Vector origin = static_cast<const Lamp_t *>(lamp)->origin - RoomMoved(lamp);
		float rows[3][4];
		for (int i = 0; i < 3; i++)
		{
			for (int k = 0; k < 3; k++)
				rows[i][k] = view[i * 4 + k];
			rows[i][3] = -(view[12] * view[i * 4] + view[13] * view[i * 4 + 1] + view[14] * view[i * 4 + 2]) - origin[i];
		}
		gl.Uniform4fv(gl.GetUniformLocation(program, "room_rows"), 3, rows[0]);
	}
	gl.Uniform3fv(gl.GetUniformLocation(program, "room_tile"), 1, tile);
	BindRoomMap(program);
}

// Which side of the lamp it is on, and then the same as for the flashlight
const char *Speed::c_room_shadow = R"(
uniform sampler2DShadow room_map;

float room_shadow(vec3 v, vec3 tile)
{
	if (tile.z <= 0.0) return 1.0;
	vec3 a = abs(v), p;
	vec2 side;
	float ahead;
	if (a.x >= a.y && a.x >= a.z) { ahead = a.x; p.xy = v.yz; side = vec2(v.x > 0.0 ? 0.0 : 1.0, 0.0); }
	else if (a.y >= a.z) { ahead = a.y; p.xy = v.xz; side = v.y > 0.0 ? vec2(2.0, 0.0) : vec2(0.0, 1.0); }
	else { ahead = a.z; p.xy = v.xy; side = vec2(v.z > 0.0 ? 1.0 : 2.0, 1.0); }
	if (ahead < 2.5) return 1.0;

	const vec2 S = vec2(1.0 / 6.0, 1.0 / 12.0); // ROOM_HEIGHT
	p.xy = (tile.xy + side + p.xy / (ahead * 1.024) * 0.5 + 0.5) * S;
	p.z = 0.5 * (8194.0 / 8190.0 - 2.0 * 8192.0 * 2.0 / 8190.0 / ahead) + 0.5;

	vec2 R = S * (2.2 / 512.0);
	float sum = shadow2D(room_map, p + vec3(vec2(-0.84, -0.07) * R, 0.0)).r + shadow2D(room_map, p + vec3(vec2(0.96, -0.19) * R, 0.0)).r +
		shadow2D(room_map, p + vec3(vec2(-0.20, 0.62) * R, 0.0)).r + shadow2D(room_map, p + vec3(vec2(-0.32, -0.93) * R, 0.0)).r +
		shadow2D(room_map, p + vec3(vec2(0.02, 0.10) * R, 0.0)).r;
	if (sum < 0.001 || sum > 4.999 || ahead > 900.0) return mix(1.0, sum / 5.0, tile.z);
	sum += shadow2D(room_map, p + vec3(vec2(-0.33, -0.40) * R, 0.0)).r + shadow2D(room_map, p + vec3(vec2(-0.70, 0.46) * R, 0.0)).r +
		shadow2D(room_map, p + vec3(vec2(0.47, -0.48) * R, 0.0)).r + shadow2D(room_map, p + vec3(vec2(0.52, 0.77) * R, 0.0)).r +
		shadow2D(room_map, p + vec3(vec2(0.19, -0.89) * R, 0.0)).r + shadow2D(room_map, p + vec3(vec2(0.51, 0.06) * R, 0.0)).r +
		shadow2D(room_map, p + vec3(vec2(0.90, 0.41) * R, 0.0)).r;
	return mix(1.0, sum / 12.0, tile.z);
}
)";

void Speed::AddBuilt(const cl_entity_t *entity)
{
	if (gOn && gOn->value > 0.0f && entity && entity->index > 0 && entity->model && gBuilt.size() < 512)
		gBuilt.push_back({ entity->index, entity->model });
}

bool Speed::HasFlashlightMap()
{
	return gLamp != nullptr;
}

bool Speed::WantsCasters()
{
	return gLamp || gHasLamps;
}

void Speed::StartCaster(const cl_entity_t *entity, GLuint buffer, int stride, int picture_at, const float *bones, int count, const Vector &low, const Vector &high)
{
	if (gLamp)
	{
		gNow.casters.push_back({ buffer, stride, picture_at, static_cast<int>(gNow.bones.size()), count, static_cast<int>(gNow.parts.size()), 0 });
		gNow.bones.insert(gNow.bones.end(), bones, bones + count * 12);
	}

	gFilling = nullptr;
	if (gHasLamps && entity->index > 0 && entity == G::Engine.GetEntityByIndex(entity->index))
	{
		auto &kept = gKept[static_cast<uint64_t>(entity->index) << 32 | buffer];
		kept.entity = entity->index;
		kept.model = entity->model;
		kept.thing = { buffer, stride, picture_at, 0, count, 0, 0 };
		kept.bones.assign(bones, bones + count * 12);
		kept.parts.clear();
		kept.low = low;
		kept.high = high;
		kept.origin = entity->origin;
		kept.frame = gDrawnAt[entity->index] = gFrame;
		gFilling = &kept;
	}
}

void Speed::AddCasterPart(int first, int count, GLuint texture, float s, float t)
{
	if (gLamp && !gNow.casters.empty())
	{
		gNow.parts.push_back({ texture, { s, t }, first, count });
		gNow.casters.back().part_count++;
	}
	if (gFilling)
		gFilling->parts.push_back({ texture, { s, t }, first, count });
}

// A soft edge from twelve points. The card mixes the four around each. Most of the light is not at
// an edge, and far away an edge is as wide as a pixel: there the first five say it all.
const char *Speed::c_lamp_shadow = R"(
uniform sampler2DShadow lamp_map;
uniform vec4 lamp_rows[4];
uniform float has_map;

float lamp_shadow(vec4 at)
{
	if (has_map < 0.5 || at.w < 1.0) return 1.0;
	vec3 p = at.xyz / at.w * 0.5 + 0.5;
	if (p.x < 0.0 || p.y < 0.0 || p.x > 1.0 || p.y > 1.0) return 1.0;

	// A little closer to the lamp than it is, or a wall right in front of it throws lines on
	// itself: there a hair's breadth is a lot of depth, more than the numbers are exact.
	float per_unit = length(lamp_rows[2].xyz);
	p.z -= 0.5 * (per_unit * at.w - at.z) / (at.w * at.w) * (0.12 + 0.004 * at.w);
	const float S = 2.2 / 1024.0;
	float sum = shadow2D(lamp_map, p + vec3(-0.84, -0.07, 0.0) * S).r + shadow2D(lamp_map, p + vec3(0.96, -0.19, 0.0) * S).r +
		shadow2D(lamp_map, p + vec3(-0.20, 0.62, 0.0) * S).r + shadow2D(lamp_map, p + vec3(-0.32, -0.93, 0.0) * S).r +
		shadow2D(lamp_map, p + vec3(0.02, 0.10, 0.0) * S).r;
	if (sum < 0.001 || sum > 4.999 || at.w > 900.0) return sum / 5.0;
	sum += shadow2D(lamp_map, p + vec3(-0.33, -0.40, 0.0) * S).r + shadow2D(lamp_map, p + vec3(-0.70, 0.46, 0.0) * S).r +
		shadow2D(lamp_map, p + vec3(0.47, -0.48, 0.0) * S).r + shadow2D(lamp_map, p + vec3(0.52, 0.77, 0.0) * S).r +
		shadow2D(lamp_map, p + vec3(0.19, -0.89, 0.0) * S).r + shadow2D(lamp_map, p + vec3(0.51, 0.06, 0.0) * S).r +
		shadow2D(lamp_map, p + vec3(0.90, 0.41, 0.0) * S).r;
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

// What shines right now, and why something has no shadow
std::string Speed::DescribeLamps()
{
	std::string text;
	char line[300];
	const float now = G::Engine.GetClientTime();
	const auto all = ClientAt<Lamp_t>(0x4CC550);
	int count = 0;
	for (int i = 0; i < 32; i++)
	{
		const auto &lamp = all[i];
		if (lamp.die < now || lamp.radius <= 0.0f)
			continue;
		count++;
		float strength = 0.0f;
		for (const auto &slot : gSlots)
			if (slot.lamp == &lamp)
				strength = slot.strength;
		const auto boxed = gBoxed.find(lamp.key);
		sprintf_s(line, "  Lamp %d: at %.0f %.0f %.0f, reach %.0f, color %.2f %.2f %.2f, cone %.0f, shadows %.2f%s\n", lamp.key, lamp.origin.x, lamp.origin.y, lamp.origin.z,
			lamp.radius, lamp.color.x, lamp.color.y, lamp.color.z, lamp.cone[0], strength,
			boxed != gBoxed.end() && boxed->second.second ? ", in a closed case" : "");
		text += line;
	}
	sprintf_s(line, "  %d lamps, %d things that throw shadows:", count, static_cast<int>(gKept.size()));
	text += line;
	for (const auto &[key, kept] : gKept)
	{
		sprintf_s(line, " %s at %.0f %.0f %.0f,", kept.model ? kept.model->name : "none", kept.origin.x, kept.origin.y, kept.origin.z);
		text += line;
	}
	text.back() = '.';
	return text + "\n";
}
