#include "speed_internal.hpp"
#include "log/stutter_log.hpp"
#include "picture/picture.hpp"
#include "picture/materials.hpp"

#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

using namespace Speed;

//
// Walls. The game draws each one with a call of its own, and once more for every
// light that reaches it: up to 9000 calls in a frame. While it draws them, its table
// of OpenGL functions is ours. The walls are collected, and drawn together as soon
// as anything else is about to change. The order stays the same. (B195, B292, B293)
//

static void *gOriginal[SLOT_COUNT], *gOurs[SLOT_COUNT];
static BYTE *gStubs;

static bool gIsDrawing;		// Within the function of the game that draws the walls
static int gIsWaiting;		// Something is collected

static std::vector<GLint> gFirst;
static std::vector<GLsizei> gCount;

// Walls in the light of one lamp. The game turns the space of each wall to the lamp on
// the processor, so no two go together. The shader does that for each corner.
struct LitWall_t
{
	GLuint bumps;
	GLint first;
	GLsizei count;
	const Shine::Gloss_t *gloss;
};

static std::vector<LitWall_t> gLit;
static std::unordered_map<const void *, const Shine::Gloss_t *> gGlosses; // Of the textures of this map
static Vector gLamp;
static float gView[16];

// The first one for lamps, the second one for spotlights
static GLuint gLightProgram, gTangents, gBetter[2];
static GLint gLampAt, gBetterLampAt[2], gBetterFogAt[2], gBetterGlossAt[2];
static int gLightState;		// 0 not tried on this map, 1 works, -1 does not

constexpr GLuint ATTRIBUTE_S = 5, ATTRIBUTE_T = 6, ATTRIBUTE_N = 7;

// What GenerateVertexArray() keeps for each wall.
struct Face_t
{
	int first;
	Vector normal, s, t;
};

struct Tangent_t
{
	Vector s, t, n;
};

// The parts of a wall (msurface_t) and its polygon that are needed, as this engine has them.
struct Polygon_t
{
	Polygon_t *next, *chain;
	int count;
	int flags;				// The number of the Face_t is in the upper half
};

struct Wall_t
{
	int frame;
	mplane_t *plane;
	int flags;
	int unknown[6];
	Polygon_t *polygon;
	void *chain;
	mtexinfo_t *texture;
	int more[2];
	int lightmap;
	int rest[8];
};

static_assert(sizeof(Wall_t) == 0x5C && offsetof(Wall_t, polygon) == 0x24 && offsetof(Wall_t, texture) == 0x2C && offsetof(Wall_t, lightmap) == 0x38);

// What the fixed pipeline does for this pass, with the direction to the lamp made here.
static const char *c_light_shader = R"(#version 110
uniform vec3 lamp;
attribute vec3 wall_s;
attribute vec3 wall_t;
attribute vec3 wall_n;

void main()
{
	gl_Position = ftransform(); // Exactly the depth of the first pass
	vec4 eye = gl_ModelViewMatrix * gl_Vertex;
	gl_ClipVertex = eye;
	gl_FogFragCoord = abs(eye.z);
	gl_FrontColor = gl_Color;
	gl_FrontSecondaryColor = gl_SecondaryColor;

	vec3 way = lamp - gl_Vertex.xyz;
	gl_TexCoord[0] = vec4(dot(wall_s, way), dot(wall_t, way), dot(wall_n, way), 1.0);
	gl_TexCoord[1] = gl_TextureMatrix[1] * gl_MultiTexCoord1;

	vec4 cone = vec4(dot(gl_EyePlaneS[2], eye), dot(gl_EyePlaneT[2], eye), dot(gl_EyePlaneR[2], eye), QCOORD);
	gl_TexCoord[2] = gl_TextureMatrix[2] * cone;
	gl_TexCoord[3] = gl_TextureMatrix[3] * vec4(SCOORD, gl_MultiTexCoord3.tpq);
}
)";

// The same pass, but every pixel has its own light. The pictures of the game for the
// direction and the distance have 256 steps, which show as rings in the dark. This one
// calculates, ends softly instead of at an edge, and lets wet and smooth walls shine.
static const char *c_better_vertex = R"(#version 110
uniform vec3 lamp;
attribute vec3 wall_s;
attribute vec3 wall_t;
attribute vec3 wall_n;
varying vec3 way, look;
varying vec4 in_lamp;
varying vec3 in_room;
uniform vec4 lamp_rows[4], room_rows[3];

void main()
{
	gl_Position = ftransform();
	vec4 eye = gl_ModelViewMatrix * gl_Vertex;
	gl_ClipVertex = eye;
	gl_FogFragCoord = abs(eye.z);
	gl_FrontColor = gl_Color;
	in_lamp = vec4(dot(lamp_rows[0], eye), dot(lamp_rows[1], eye), dot(lamp_rows[2], eye), dot(lamp_rows[3], eye));

	// A little in front of the wall, so that it throws no shadow on itself
	vec4 off = vec4(eye.xyz + normalize(gl_NormalMatrix * wall_n), 1.0);
	in_room = vec3(dot(room_rows[0], off), dot(room_rows[1], off), dot(room_rows[2], off));

	vec3 to_lamp = lamp - gl_Vertex.xyz, to_eye = (gl_ModelViewMatrixInverse * vec4(0.0, 0.0, 0.0, 1.0)).xyz - gl_Vertex.xyz;
	way = vec3(dot(wall_s, to_lamp), dot(wall_t, to_lamp), dot(wall_n, to_lamp));
	look = vec3(dot(wall_s, to_eye), dot(wall_t, to_eye), dot(wall_n, to_eye));

	gl_TexCoord[1] = gl_TextureMatrix[1] * gl_MultiTexCoord1;
	gl_TexCoord[2] = gl_TextureMatrix[2] * vec4(dot(gl_EyePlaneS[2], eye), dot(gl_EyePlaneT[2], eye), dot(gl_EyePlaneR[2], eye), QCOORD);
	gl_TexCoord[3] = gl_TextureMatrix[3] * vec4(SCOORD, 0.0, 0.0, 1.0);
}
)";

static const char *c_better_pixel = R"(#version 110
uniform sampler2D bumps, cookie;
uniform vec4 fog; // Kind, density, start, end
uniform vec4 gloss; // Strength, sharpness, a wide part, more at the edge
varying vec3 way, look;
varying vec4 in_lamp;
varying vec3 in_room;
uniform vec3 room_tile;
SHADOW

void main()
{
	float part = PART;
	if (part <= 0.0 || part >= 1.0) discard;

	vec3 color = COLOR;
	if (max(color.r, max(color.g, color.b)) < 0.002) discard;
	color *= lamp_shadow(in_lamp) * room_shadow(in_room, room_tile);
	color *= (1.0 - part * part) * smoothstep(1.0, 0.75, part) * (1.0 + 0.3 * pow(1.0 - part, 4.0));

	vec3 n = normalize(texture2D(bumps, gl_TexCoord[1].xy).xyz * 2.0 - 1.0);
	vec3 l = normalize(way);
	vec3 e = normalize(look);
	float h = max(dot(n, normalize(l + e)), 0.0), edge = 1.0 - max(dot(n, e), 0.0);
	float shine = (pow(h, gloss.y) * gloss.x + pow(h, 6.0) * gloss.z) * (1.0 + gloss.w * edge * edge * edge) * smoothstep(0.0, 0.2, l.z);
	color *= max(dot(n, l), 0.0) * (1.0 - gloss.z) + shine;

	float clear = fog.x < 0.5 ? 1.0 : fog.x < 1.5 ? clamp((fog.w - gl_FogFragCoord) / max(fog.w - fog.z, 1.0), 0.0, 1.0) : exp(-pow(fog.y * gl_FogFragCoord, fog.x - 1.0));
	color *= clear;

	// Half a step up or down, so that no edge shows between two of them
	float noise = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
	gl_FragColor = vec4(color + (noise - 0.5) / 255.0 * step(0.0005, max(color.r, max(color.g, color.b))), 1.0);
}
)";

static GLuint gSpotProgram;
static GLint gSpotAt;

constexpr int WALL_SKY = 4, WALL_WATER = 16, WALL_BUMPS = 0x200;

static bool MakeTangents()
{
	const auto map = G::Engine.GetEntityByIndex(0);
	const auto world = map ? map->model : nullptr;
	const auto faces = *ClientAt<Face_t *>(0x4CDF90);

	if (!world || !faces || !*ClientAt<GLuint>(0x4CDF88))
		return false;

	const int count = Fixes::Member<int>(world, 0xB0);
	const auto walls = Fixes::Member<Wall_t *>(world, 0xB4);

	std::vector<Tangent_t> tangents;

	for (int i = 0; i < count; i++)
	{
		const Wall_t &wall = walls[i];
		if ((wall.flags & (WALL_SKY | WALL_WATER)) || !wall.polygon || wall.polygon->count <= 0)
			continue;

		const Face_t &face = faces[static_cast<unsigned>(wall.polygon->flags) >> 16];
		const size_t end = face.first + wall.polygon->count;

		if (tangents.size() < end)
			tangents.resize(end);

		std::fill(tangents.begin() + face.first, tangents.begin() + end, Tangent_t{ face.s, face.t, face.normal });
	}

	if (tangents.empty())
		return false;

	if (!gTangents)
		gl.GenBuffers(1, &gTangents);

	gl.BindBuffer(ARRAY_BUFFER, gTangents);
	gl.BufferData(ARRAY_BUFFER, tangents.size() * sizeof(Tangent_t), tangents.data(), STATIC_DRAW);
	gl.BindBuffer(ARRAY_BUFFER, *ClientAt<GLuint>(0x4CDF88));
	return true;
}

static bool HasLightShader()
{
	if (!gLightState)
	{
		gLightState = -1;

		if (!gLightProgram)
		{
			// A spotlight has its picture and its range on two more planes.
			auto make = [](const char *q, const char *s)
				{
					std::string text = c_light_shader;
					text.replace(text.find("QCOORD"), 6, q);
					text.replace(text.find("SCOORD"), 6, s);
					return MakeProgram("light", text.c_str(), { "wall_s", "wall_t", "wall_n" });
				};

			gLightProgram = make("gl_MultiTexCoord2.q", "gl_MultiTexCoord3.s");
			gSpotProgram = make("dot(gl_EyePlaneQ[2], eye)", "dot(gl_EyePlaneS[3], eye)");

			if (gLightProgram && gSpotProgram)
			{
				gLampAt = gl.GetUniformLocation(gLightProgram, "lamp");
				gSpotAt = gl.GetUniformLocation(gSpotProgram, "lamp");
			}
		}

		if (!gBetter[0] && gLightProgram && gSpotProgram)
		{
			for (int i = 0; i < 2; i++)
			{
				std::string vertex = c_better_vertex, pixel = c_better_pixel;
				vertex.replace(vertex.find("QCOORD"), 6, i ? "dot(gl_EyePlaneQ[2], eye)" : "1.0");
				vertex.replace(vertex.find("SCOORD"), 6, i ? "dot(gl_EyePlaneS[3], eye)" : "0.0");
				pixel.replace(pixel.find("PART"), 4, i ? "gl_TexCoord[3].x" : "length(gl_TexCoord[2].xyz - 0.5) * 2.0");
				pixel.replace(pixel.find("COLOR"), 5, i ? "texture2DProj(cookie, gl_TexCoord[2]).rgb" : "gl_Color.rgb");

				pixel.replace(pixel.find("SHADOW"), 6, std::string(c_lamp_shadow) + c_room_shadow);

				gBetter[i] = MakeProgram("better light", vertex.c_str(), { "wall_s", "wall_t", "wall_n" }, pixel.c_str());
				if (!gBetter[i])
					continue;

				gBetterLampAt[i] = gl.GetUniformLocation(gBetter[i], "lamp");
				gBetterFogAt[i] = gl.GetUniformLocation(gBetter[i], "fog");
				gBetterGlossAt[i] = gl.GetUniformLocation(gBetter[i], "gloss");
				gl.UseProgram(gBetter[i]);
				gl.Uniform1i(gl.GetUniformLocation(gBetter[i], "bumps"), 1);
				gl.Uniform1i(gl.GetUniformLocation(gBetter[i], "cookie"), 2);
				gl.UseProgram(0);
			}
		}

		if (gLightProgram && gSpotProgram && MakeTangents())
			gLightState = 1;
	}

	return gLightState > 0;
}

static void DrawLit()
{
	std::sort(gLit.begin(), gLit.end(), [](const LitWall_t &a, const LitWall_t &b) { return a.gloss != b.gloss ? a.gloss < b.gloss : a.bumps < b.bumps; });

	const auto lamp = *ClientAt<BYTE *>(0x4CD4D0);
	const bool is_spot = lamp[0x3C] != 0, is_better = Picture::HasBetterLight() && gBetter[is_spot];
	const Shine::Gloss_t *gloss = nullptr;

	if (is_better)
	{
		float fog[4] = {};
		GLint kind = 0;

		// A shader has to do the fog as well.
		if (gl.IsEnabled(GL_FOG))
		{
			gl.GetIntegerv(GL_FOG_MODE, &kind);
			fog[0] = kind == GL_LINEAR ? 1.0f : kind == GL_EXP ? 2.0f : 3.0f;
			gl.GetFloatv(GL_FOG_DENSITY, &fog[1]);
			gl.GetFloatv(GL_FOG_START, &fog[2]);
			gl.GetFloatv(GL_FOG_END, &fog[3]);
		}

		gl.UseProgram(gBetter[is_spot]);
		gl.Uniform3fv(gBetterLampAt[is_spot], 1, &gLamp.x);
		gl.Uniform4fv(gBetterFogAt[is_spot], 1, fog);

		// A door has a space of its own, so the way goes over the eyes
		const bool has_map = is_spot && IsShadowLamp(lamp);
		if (has_map)
			KeepBeam();
		SendLampShadow(gBetter[is_spot], has_map, gView);
		SendRoomLamp(gBetter[is_spot], lamp, gView);
	}
	else
	{
		gl.UseProgram(is_spot ? gSpotProgram : gLightProgram);
		gl.Uniform3fv(is_spot ? gSpotAt : gLampAt, 1, &gLamp.x);
	}

	gl.BindBuffer(ARRAY_BUFFER, gTangents);

	for (GLuint i = 0; i < 3; i++)
	{
		gl.VertexAttribPointer(ATTRIBUTE_S + i, 3, GL_FLOAT, GL_FALSE, sizeof(Tangent_t), reinterpret_cast<void *>(i * sizeof(Vector)));
		gl.EnableVertexAttribArray(ATTRIBUTE_S + i);
	}

	gl.BindBuffer(ARRAY_BUFFER, *ClientAt<GLuint>(0x4CDF88));

	const auto bind = reinterpret_cast<void(__cdecl *)(GLenum, GLuint)>(ClientAt(0x60E10));

	for (size_t i = 0; i < gLit.size();)
	{
		const GLuint bumps = gLit[i].bumps;
		if (gloss != gLit[i].gloss)
		{
			gloss = gLit[i].gloss;
			if (is_better)
				gl.Uniform4f(gBetterGlossAt[is_spot], gloss->strength, gloss->power, gloss->wide, gloss->edge);
		}

		gFirst.clear();
		gCount.clear();

		for (; i < gLit.size() && gLit[i].bumps == bumps && gLit[i].gloss == gloss; i++)
		{
			gFirst.push_back(gLit[i].first);
			gCount.push_back(gLit[i].count);
		}

		bind(TEXTURE0 + 1, bumps);
		gl.MultiDrawArrays(GL_POLYGON, gFirst.data(), gCount.data(), static_cast<GLsizei>(gFirst.size()));
		gCounts.wall_calls++;
	}

	for (GLuint i = 0; i < 3; i++)
		gl.DisableVertexAttribArray(ATTRIBUTE_S + i);

	gl.UseProgram(0);

	gLit.clear();
	gFirst.clear();
	gCount.clear();
}

//
// The walls come in the order of the map, and change their texture all the time. Those
// with the same one go first together. Solid walls don't care about the order.
//

struct SortedWall_t
{
	uint64_t key;
	Wall_t *wall;
};

static std::vector<SortedWall_t> gSorted;
static bool gCanSort;

static void DrawWall(Wall_t *wall)
{
	reinterpret_cast<void(__cdecl *)(Wall_t *)>(ClientAt(0x61CF0))(wall);
}

static void __cdecl hkDrawFirstPass(Wall_t *wall)
{
	if (!gCanSort)
	{
		DrawWall(wall);
		return;
	}

	const uint64_t is_flat = (wall->flags & WALL_BUMPS) ? 0 : 1;
	const uint64_t texture = reinterpret_cast<uintptr_t>(wall->texture->texture);

	gSorted.push_back({ is_flat << 40 | texture << 8 | (wall->lightmap & 0xFF), wall });
	gIsWaiting = 1;
}

// What DrawNormalPoly() does for one wall after the other
static void DrawInTwoSteps(const std::vector<SortedWall_t> &walls)
{
	const auto animate = reinterpret_cast<void *(__cdecl *)(void *)>(ClientAt(0x62650));
	const auto bind = reinterpret_cast<void(__cdecl *)(GLenum, GLuint)>(ClientAt(0x60E10));
	const auto set_mode = reinterpret_cast<void(__cdecl *)(int, int, int, int)>(ClientAt(0x62F10));
	const auto draw = reinterpret_cast<void(__cdecl *)(Wall_t *)>(ClientAt(0x61D80));
	const auto add_second_pass = reinterpret_cast<void(__cdecl *)(Wall_t *)>(ClientAt(0x60DE0));
	const auto color_mask = reinterpret_cast<decltype(&::glColorMask)>(gTable[SLOT_COLOR_MASK]);
	const auto depth_func = reinterpret_cast<decltype(&::glDepthFunc)>(gTable[SLOT_DEPTH_FUNC]);

	const int first_light = *ClientAt<int>(0x1CBF70);

	color_mask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
	set_mode(1, 1, 0, 0);

	for (auto &&sorted : walls)
	{
		bind(TEXTURE0, sorted.wall->lightmap + first_light);
		bind(TEXTURE0 + 1, Fixes::Member<GLuint>(animate(sorted.wall->texture->texture), 0x18));
		draw(sorted.wall);
	}

	color_mask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
	depth_func(GL_EQUAL);
	set_mode(1, 0, 0, 0);

	for (auto &&sorted : walls)
	{
		bind(TEXTURE0, sorted.wall->lightmap + first_light);
		draw(sorted.wall);
	}

	depth_func(GL_LEQUAL);

	for (auto &&sorted : walls)
		add_second_pass(sorted.wall);
}

static void DrawSorted()
{
	static std::vector<SortedWall_t> walls;

	// Drawing them comes back here.
	walls.swap(gSorted);
	gSorted.clear();

	std::stable_sort(walls.begin(), walls.end(), [](const SortedWall_t &a, const SortedWall_t &b) { return a.key < b.key; });

	const auto ent = *ClientAt<cl_entity_t *>(0x4CDDC8);
	const bool has_lamps = *ClientAt<int>(0x4CDF98) != 0;

	// Each leaf first decides which of its dots are there, then gets its light.
	if (has_lamps && ent->curstate.rendermode != kRenderNormal)
	{
		const auto special = std::stable_partition(walls.begin(), walls.end(), [](const SortedWall_t &sorted) {
			return !(sorted.wall->flags & (WALL_SKY | WALL_WATER | WALL_BUMPS)); });

		for (auto i = special; i != walls.end(); ++i)
			DrawWall(i->wall);

		walls.erase(special, walls.end());

		if (!walls.empty())
			DrawInTwoSteps(walls);

		return;
	}

	for (auto &&sorted : walls)
		DrawWall(sorted.wall);
}

static void __cdecl Flush()
{
	gIsWaiting = 0;

	if (!gSorted.empty())
	{
		DrawSorted();
		gIsWaiting = 0;
	}

	if (!gLit.empty())
	{
		DrawLit();
	}
	else if (!gFirst.empty())
	{
		gl.MultiDrawArrays(GL_POLYGON, gFirst.data(), gCount.data(), static_cast<GLsizei>(gFirst.size()));
		gCounts.wall_calls++;

		gFirst.clear();
		gCount.clear();
	}
}

static void APIENTRY ourDrawArrays(GLenum mode, GLint first, GLsizei count)
{
	if (mode != GL_POLYGON)
	{
		Flush();
		gl.DrawArrays(mode, first, count);
		return;
	}

	if (count <= 0 || first < 0)
		return;

	if (!gLit.empty())
		Flush();

	gFirst.push_back(first);
	gCount.push_back(count);
	gIsWaiting = 1;
	gCounts.polygons++;
}

//
// The game sets the size of a texture again for every wall, although it is the same.
//

struct TextureSize_t
{
	int x, y;
	bool is_known;
};

static TextureSize_t gSizes[4];
static bool gIsSettingSize;

static void(__cdecl *orgSetTextureMatrix)(int unit, int x, int y);

static void __cdecl hkSetTextureMatrix(int unit, int x, int y)
{
	if (!gIsDrawing || unit < 0 || unit > 3)
	{
		orgSetTextureMatrix(unit, x, y);
		return;
	}

	auto &size = gSizes[unit];
	if (size.is_known && size.x == x && size.y == y)
		return;

	gIsSettingSize = true;
	orgSetTextureMatrix(unit, x, y);
	gIsSettingSize = false;

	size = { x, y, true };
}

static void APIENTRY ourMatrixMode(GLenum mode)
{
	if (gIsWaiting)
		Flush();

	// Somebody else changes it.
	if (mode == GL_TEXTURE && !gIsSettingSize)
	{
		for (auto &size : gSizes)
			size.is_known = false;
	}

	reinterpret_cast<decltype(&::glMatrixMode)>(gOriginal[SLOT_MATRIX_MODE])(mode);
}

// One wall in the light of a lamp
static void(__cdecl *orgLightDrawPoly)(Wall_t *wall);

static void __cdecl hkLightDrawPoly(Wall_t *wall)
{
	// Sky and water have fewer than no points. With one of them the driver refused to draw all
	// the others of its call, and they stayed dark.
	if (wall->polygon->count <= 0)
		return;

	const bool is_two_passes = *ClientAt<int>(0x4CD4D8) != 0;

	if (!gIsDrawing || is_two_passes || !HasLightShader())
	{
		orgLightDrawPoly(wall);
		return;
	}

	if (!gFirst.empty())
		Flush();

	if (gLit.empty())
		gLamp = *ClientAt<Vector>(0x4CC4A0);

	GLuint bumps = *ClientAt<GLuint>(0x4CDDC4);

	// The game keeps its own data of a texture here.
	const auto texture = wall->texture->texture;
	if (Fixes::Member<int>(texture, 0x24) == -666)
	{
		if (const GLuint own = Fixes::Member<GLuint>(Fixes::Member<void *>(texture, 0x2C), 0x10))
			bumps = own;
	}

	const auto &face = (*ClientAt<Face_t *>(0x4CDF90))[static_cast<unsigned>(wall->polygon->flags) >> 16];

	const Shine::Gloss_t *gloss = &Shine::Plain;
	if (Shine::IsOn())
	{
		auto &known = gGlosses[texture];
		if (!known)
			known = &Shine::GlossOf(wall->texture->texture->name);
		gloss = known;
	}

	gLit.push_back({ bumps, face.first, wall->polygon->count, gloss });
	gIsWaiting = 1;
	gCounts.polygons++;
}

//
// The table. In front of each function there is a piece of code that looks whether
// something is waiting. It keeps all registers and arguments.
//

static bool MakeStubs()
{
	constexpr int SIZE = 32;

	gStubs = static_cast<BYTE *>(VirtualAlloc(nullptr, SLOT_COUNT * SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
	if (!gStubs)
		return false;

	for (int i = 0; i < SLOT_COUNT; i++)
	{
		BYTE *code = gStubs + i * SIZE;

		auto byte = [&](std::initializer_list<BYTE> bytes) { for (auto b : bytes) *code++ = b; };
		auto address = [&](const void *to) { std::memcpy(code, &to, sizeof(to)); code += sizeof(to); };

		byte({ 0x83, 0x3D }); address(&gIsWaiting); byte({ 0x00 });	// cmp [gIsWaiting], 0
		byte({ 0x74, 0x07 });											// je to the jump
		byte({ 0x60, 0xE8 });											// pushad, call Flush
		address(reinterpret_cast<void *>(reinterpret_cast<BYTE *>(&Flush) - (code + 4)));
		byte({ 0x61 });													// popad
		byte({ 0xFF, 0x25 }); address(&gOriginal[i]);					// jmp [gOriginal[i]]
	}

	return true;
}

// There are numbers between the functions, they have to stay.
static bool IsCode(const void *pointer)
{
	MEMORY_BASIC_INFORMATION info;

	return reinterpret_cast<uintptr_t>(pointer) > 0xFFFF && VirtualQuery(pointer, &info, sizeof(info))
		&& info.State == MEM_COMMIT && (info.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}

// Replace only the high-quality wall gloss pass. The original direction
// lightmap is coarse, so a narrow moving peak can reveal individual texels.
static constexpr GLenum FragmentARB = 0x8804;
static struct
{
	void(APIENTRY *generate)(GLsizei, GLuint *);
	void(APIENTRY *bind)(GLenum, GLuint);
	void(APIENTRY *upload)(GLenum, GLenum, GLsizei, const void *);
	void(APIENTRY *query)(GLenum, GLenum, GLint *);
	void(APIENTRY *read)(GLenum, GLenum, void *);
} arb;
static GLuint gGlossSource, gSoftGloss;
static std::vector<GLuint> gChecked;
static bool gGlossReady;

static void InspectGloss(GLuint id)
{
	if (std::find(gChecked.begin(), gChecked.end(), id) != gChecked.end())
		return;
	GLint length = 0;
	arb.query(FragmentARB, 0x8627, &length); // PROGRAM_LENGTH_ARB
	// A new program is bound once before the game uploads its source.
	if (length < 1)
		return;
	gChecked.push_back(id);
	if (length > 4096)
		return;
	std::string code(length, '\0');
	arb.read(FragmentARB, 0x8628, code.data()); // PROGRAM_STRING_ARB
	const char peak[] = "POW specdot.a, specdot.a, scaler.r;";
	const auto at = code.find(peak);
	if (at == std::string::npos || code.find("MUL_SAT color, color, specdot.a;") == std::string::npos || code.find("TEMP ") == std::string::npos || code.find("ADD halfvec, halfvec, vec;") == std::string::npos ||
		code.find("TEX vec, tex_face, texture[3], 2D;") == std::string::npos)
		return;

	// Broader, lower peak. Suppress grazing light from adjacent walls and
	// directions that cancel when the baked light vectors interpolate.
	code.replace(at, sizeof(peak) - 1,
		"POW specdot.a, specdot.a, soft.r;\n"
		"MUL specdot.a, specdot.a, specdot.x;");
	code.insert(code.find("ADD halfvec, halfvec, vec;"),
		"MAD_SAT specdot.x, vec.z, soft.g, soft.b;\n");
	// Fade weak highlights using the direct light already sampled here.
	// Bright emitters saturate this weight and keep their local shine.
	code.insert(code.find("MUL_SAT color, color, specdot.a;"),
		"DP3_SAT specdot.y, color, soft.wwww;\n"
		"MUL specdot.a, specdot.a, specdot.y;\n");
	code.insert(code.find("TEMP "), "PARAM soft = { 10, 0.72, 0.08, 1.4 };\n");

	gGlossSource = id;
	if (!gSoftGloss)
		arb.generate(1, &gSoftGloss);
	if (!gSoftGloss)
		return;
	arb.bind(FragmentARB, gSoftGloss);
	arb.upload(FragmentARB, 0x8875, static_cast<GLsizei>(code.size()), code.data());
	GLint error = 0;
	gl.GetIntegerv(0x864B, &error); // PROGRAM_ERROR_POSITION_ARB
	gGlossReady = error == -1;
	if (!gGlossReady)
		G::Engine.Con_Printf("Wall shader error at %d: %.48s\n", error, code.c_str() + min(static_cast<size_t>(error), code.size()));
	arb.bind(FragmentARB, id);
	G::Engine.Con_Printf("Soft wall highlights: %s\n", gGlossReady ? "ready" : "using original shader");
}

static void APIENTRY BindWallProgram(GLenum target, GLuint id)
{
	if (gIsWaiting)
		Flush();
	const bool enabled = target == FragmentARB && id && gSoftHighlights && gSoftHighlights->value > 0;
	if (enabled && !gGlossSource)
	{
		arb.bind(target, id);
		InspectGloss(id);
		if (id != gGlossSource || !gGlossReady)
			return;
	}
	arb.bind(target, enabled && gGlossReady && id == gGlossSource ? gSoftGloss : id);
}

static void TakeTable()
{
	static void *last[SLOT_COUNT];

	std::memcpy(gOriginal, gTable, sizeof(gOriginal));

	if (std::memcmp(last, gOriginal, sizeof(last)) != 0)
	{
		std::memcpy(last, gOriginal, sizeof(last));

		for (int i = 0; i < SLOT_COUNT; i++)
			gOurs[i] = IsCode(gOriginal[i]) ? gStubs + i * 32 : gOriginal[i];

		// Match the extension entry points once, leaving the stock path on
		// drivers without ARB fragment programs.
		auto get = reinterpret_cast<PROC(WINAPI *)(const char *)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "wglGetProcAddress"));
		if (get)
		{
			auto load = [&](auto &fn, const char *name) {
				fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(get(name));
				return IsCode(reinterpret_cast<void *>(fn));
			};
			if (load(arb.bind, "glBindProgramARB") && load(arb.generate, "glGenProgramsARB") &&
				load(arb.upload, "glProgramStringARB") && load(arb.query, "glGetProgramivARB") && load(arb.read, "glGetProgramStringARB"))
				for (int i = 0; i < SLOT_COUNT; ++i)
					if (gOriginal[i] == reinterpret_cast<void *>(arb.bind))
						gOurs[i] = reinterpret_cast<void *>(&BindWallProgram);
		}
		gOurs[SLOT_DRAW_ARRAYS] = reinterpret_cast<void *>(&ourDrawArrays);
		gOurs[SLOT_MATRIX_MODE] = reinterpret_cast<void *>(&ourMatrixMode);
	}

	std::memcpy(gTable, gOurs, sizeof(gOurs));
}

static void __cdecl hkDrawWorld(mnode_t *node)
{
	gCanSort = gIsDrawing;
	reinterpret_cast<void(__cdecl *)(mnode_t *)>(ClientAt(0x5FCA0))(node);
	gCanSort = false;

	if (gIsWaiting)
		Flush();
}

// Leaves, fences and everything else that is no part of the world itself
static void(__cdecl *orgDrawBrushModel)(cl_entity_t *ent, int is_first_pass);

static void __cdecl hkDrawBrushModel(cl_entity_t *ent, int is_first_pass)
{
	const int mode = ent->curstate.rendermode;
	if (mode == kRenderNormal || mode == kRenderTransAlpha)
		AddBuilt(ent);

	// Glass needs its order. All others put back their position at the end, which draws them.
	gCanSort = gIsDrawing && is_first_pass && (mode == kRenderNormal || mode == kRenderTransAlpha);
	orgDrawBrushModel(ent, is_first_pass);
	gCanSort = false;

	if (gIsWaiting)
		Flush();
}

static void APIENTRY countDrawArrays(GLenum mode, GLint first, GLsizei count)
{
	gCounts.polygons++;
	gCounts.wall_calls++;
	reinterpret_cast<decltype(&::glDrawArrays)>(gOriginal[SLOT_DRAW_ARRAYS])(mode, first, count);
}

static void(__cdecl *orgDrawBump)();

static void __cdecl hkDrawBump()
{
	const Timer timer(PART_WALLS);
	const Stutter::Span span(Stutter::WALLS);
	Picture::StartWorld();

	const bool is_ours = (gBatchWalls && gBatchWalls->value > 0.0f) || Picture::HasBetterLight();
	if (!is_ours || gIsDrawing || !gStubs || !HasGl())
	{
		gOriginal[SLOT_DRAW_ARRAYS] = gTable[SLOT_DRAW_ARRAYS];

		if (timer.IsOn())
			gTable[SLOT_DRAW_ARRAYS] = reinterpret_cast<void *>(&countDrawArrays);

		orgDrawBump();
		gTable[SLOT_DRAW_ARRAYS] = gOriginal[SLOT_DRAW_ARRAYS];
		return;
	}

	for (auto &size : gSizes)
		size.is_known = false;

	if (Picture::HasBetterLight())
	{
		gl.GetFloatv(GL_MODELVIEW_MATRIX, gView);
		DrawLampShadow();
		DrawRoomShadows();
	}

	TakeTable();
	gIsDrawing = true;

	orgDrawBump();

	Flush();
	gIsDrawing = false;
	std::memcpy(gTable, gOriginal, sizeof(gOriginal));
}

static void(__cdecl *orgDrawDynamicLights)();

static void __cdecl hkDrawDynamicLights()
{
	const Timer timer(PART_LIGHTS);
	orgDrawDynamicLights();
}

void Speed::ResetWalls()
{
	gLightState = 0;
	gGlosses.clear();
	gChecked.clear();
	gGlossSource = 0;
	gGlossReady = false;
}

// The walls of a new map go to the graphics card.
static void(__cdecl *orgGenerateVertexArray)();

static void __cdecl hkGenerateVertexArray()
{
	orgGenerateVertexArray();
	OnNewMap();
}

bool Speed::InstallWalls(const Fixes::Module &client)
{
	return MakeStubs()
		&& client.Hook(0x61EB0, hkGenerateVertexArray, &orgGenerateVertexArray)
		&& client.Hook(0x630E0, hkSetTextureMatrix, &orgSetTextureMatrix)
		&& client.Hook(0x5C080, hkLightDrawPoly, &orgLightDrawPoly)
		&& client.Hook(0x5B300, hkDrawDynamicLights, &orgDrawDynamicLights)
		&& client.Call(0x5FE29, 0x61CF0, hkDrawFirstPass)
		&& client.Call(0x5FAC2, 0x61CF0, hkDrawFirstPass)
		&& client.Hook(0x5F570, hkDrawBrushModel, &orgDrawBrushModel)
		&& client.Call(0x5EF57, 0x5FCA0, hkDrawWorld)
		&& client.Hook(0x5EEB0, hkDrawBump, &orgDrawBump);
}
