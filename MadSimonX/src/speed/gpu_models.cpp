#include "speed_internal.hpp"
#include "log/stutter_log.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <vector>

using namespace Speed;
using Fixes::Member;

//
// Monsters, weapons and everything else with bones. The game moves and lights each
// corner on the processor, and sends it with three calls. Here a model goes to the
// graphics card once, and a shader moves and lights it. (B287, the shader does the
// same as the one of ReCoF)
//
// The function of the game still runs, so it chooses the textures and the blending.
// It gets a copy of the model in which every part is a single corner, and once it
// draws that, the real part is drawn.
//

constexpr int MAX_BONES = 128, MAX_LAMPS = 4;
constexpr int UNIFORMS = 1700;	// What the shader needs
constexpr GLuint ATTRIBUTE_NORMAL = 5, ATTRIBUTE_PICTURE = 6;

static const char *c_shader = R"(
uniform vec4 bones[384];
uniform vec3 ambient;
uniform vec3 shade;
uniform vec3 direction;
uniform float lambert;
uniform int lamp_count;
uniform int scenery;
uniform vec4 lamp_at[4];	// With the radius, squared
uniform vec4 lamp_cone[4];	// Where it points to, and how narrow. 2 is everywhere
uniform vec3 lamp_color[4];
uniform vec4 part;			// How it is lit, its brightness, what that is divided by, opacity
uniform vec2 picture_scale;
attribute vec4 normal;
attribute vec2 picture;
#ifdef PER_PIXEL
varying vec3 spot, upright, base;
#endif

void main()
{
	int b = int(gl_Vertex.w) * 3;
	vec4 v = vec4(gl_Vertex.xyz, 1.0);
	vec4 world = vec4(dot(bones[b], v), dot(bones[b + 1], v), dot(bones[b + 2], v), 1.0);
	vec4 eye = gl_ModelViewMatrix * world;

	gl_Position = gl_ProjectionMatrix * eye;
	gl_ClipVertex = eye;
	gl_FogFragCoord = abs(eye.z);
	gl_TexCoord[0] = gl_TextureMatrix[0] * vec4(picture * picture_scale, 0.0, 1.0);
	gl_TexCoord[1] = gl_TextureMatrix[1] * gl_MultiTexCoord1;
	gl_TexCoord[2] = gl_TextureMatrix[2] * gl_MultiTexCoord2;
	gl_TexCoord[3] = gl_TextureMatrix[3] * gl_MultiTexCoord3;
	gl_FrontSecondaryColor = gl_SecondaryColor;

	vec3 light;
#ifdef PER_PIXEL
	upright = vec3(0.0);
#endif

	if (part.x > 1.5)
	{
		light = vec3(part.y);
	}
	else
	{
		if (part.x > 0.5)
		{
			light = ambient + 0.8 * shade;
		}
		else
		{
			int k = int(normal.w) * 3;
			vec3 n = vec3(dot(bones[k].xyz, normal.xyz), dot(bones[k + 1].xyz, normal.xyz), dot(bones[k + 2].xyz, normal.xyz));

			float angle = (min(dot(n, direction), 1.0) + lambert - 1.0) / lambert;
			light = max(ambient + shade - max(angle, 0.0) * shade, 0.0);

#ifdef PER_PIXEL
			upright = n;
#else
			vec3 bone = vec3(bones[k].w, bones[k + 1].w, bones[k + 2].w);

			for (int i = 0; i < 4; i++)
			{
				if (i < lamp_count)
				{
					vec3 way = bone - lamp_at[i].xyz;
					float far = dot(way, way);
					float power = max(1.0 - far / lamp_at[i].w, 0.0);

					if (far > 0.0)
						way *= 1.0 / sqrt(far);

					if (lamp_cone[i].w < 1.5)
					{
						float cone = dot(lamp_cone[i].xyz, way);
						float beam = max(cone - lamp_cone[i].w, 0.0) / max(1.0 - lamp_cone[i].w, 0.00001);
						power *= beam;
					}

					light += max(-dot(n, way) * power, 0.0) * lamp_color[i];
				}
			}
#endif
		}

#ifndef PER_PIXEL
		light /= max(max(light.x, max(light.y, light.z)), 1.0);
		light /= part.z;
#endif
	}

#ifdef PER_PIXEL
	base = light;
	spot = world.xyz;
#endif
	gl_FrontColor = vec4(light, part.w);
}
)";

// Things that lie or stand around. A newspaper has four corners, and with the light worked
// out for those it stayed dark in the middle of the beam, until the beam touched a corner.
static const char *c_pixels = R"(#version 110
uniform sampler2D paper;
uniform int lamp_count;
uniform int scenery;		// 2 is something flat, that has light from both sides
uniform vec4 lamp_at[4];
uniform vec4 lamp_cone[4];
uniform vec3 lamp_color[4];
uniform vec4 part;
uniform vec2 output_kind;	// How much brighter the game makes it, and the fog
varying vec3 spot, upright, base;
uniform sampler2D beam;
uniform int map_lamp; // The one with shadows, or -1
uniform vec3 room_tile[4]; // The lamps of the map
uniform vec3 room_moved[4]; // Since their pictures were drawn
uniform float has_holes;
SHADOW

void main()
{
	// Most of a tree is the air between its leaves. That is not lit first and thrown away then.
	vec4 paint = texture2D(paper, gl_TexCoord[0].xy);
	if (has_holes > 0.5 && paint.a < 0.2) discard;

	vec3 light = base;
	float clear = 1.0;
	if (output_kind.y > 0.5)
	{
		float c = gl_FogFragCoord;
		clear = clamp(output_kind.y < 1.5 ? (gl_Fog.end - c) * gl_Fog.scale : output_kind.y < 2.5 ? exp(-gl_Fog.density * c) : exp(-gl_Fog.density * gl_Fog.density * c * c), 0.0, 1.0);
	}

	if (part.x < 1.5)
	{
		if (part.x < 0.5 && clear > 0.004) // Else the fog hides it
		{
			vec3 n = normalize(upright);

			for (int i = 0; i < 4; i++)
			{
				if (i < lamp_count)
				{
					vec3 way = spot - lamp_at[i].xyz;
					float far = max(dot(way, way), 0.01);
					float power = max(1.0 - far / lamp_at[i].w, 0.0);
					way *= 1.0 / sqrt(far);

					if (i == map_lamp)
					{
						// The same beam as on the walls, and only where nothing is in its way
						vec4 v = vec4(spot + n * 0.7, 1.0);
						vec4 p = vec4(dot(lamp_rows[0], v), dot(lamp_rows[1], v), dot(lamp_rows[2], v), dot(lamp_rows[3], v));
						float part = p.w / sqrt(lamp_at[i].w);
						if (part <= 0.0 || part >= 1.0) continue;
						power = (1.0 - part * part) * smoothstep(1.0, 0.75, part) * (1.0 + 0.3 * pow(1.0 - part, 4.0));
						power *= texture2D(beam, p.xy / p.w * 0.5 + 0.5).g * lamp_shadow(p) * 0.95;
					}
					else if (lamp_cone[i].w < 1.5)
						power *= smoothstep(0.0, 1.0, (dot(lamp_cone[i].xyz, way) - lamp_cone[i].w) / max(1.0 - lamp_cone[i].w, 0.00001));

					float angle = -dot(n, way);
					angle = scenery == 2 ? 0.45 + 0.55 * abs(angle) : max(angle * 0.85 + 0.15, 0.0);
					if (power * angle <= 0.0) continue;

					if (i != map_lamp)
						power *= room_shadow(spot + n * (0.7 + 0.004 * sqrt(far)) - lamp_at[i].xyz + room_moved[i], room_tile[i]);
					light += angle * power * lamp_color[i];
				}
			}
		}

		light /= max(max(light.x, max(light.y, light.z)), 1.0);
		light /= part.z;
	}

	vec4 color = paint * vec4(light, part.w);
	color.rgb = min(color.rgb * output_kind.x, 1.0);

	color.rgb = mix(gl_Fog.color.rgb, color.rgb, clear);
	gl_FragColor = color;
}
)";

// The second one works the lamps out for each pixel.
static struct Program_t
{
	GLuint program;
	GLint bones, ambient, shade, direction, lambert, lamp_count, scenery, lamp_at, lamp_cone, lamp_color, part, picture_scale, output, holes;

	float bones_there[MAX_BONES][3][4]; // What it has already
	int bone_count;
} gPrograms[2];

static Program_t *gAt = gPrograms;

// One corner before the bones move it
struct Corner_t
{
	float at[3], bone;
	float normal[3], normal_bone;
	float picture[2];
};

struct Piece_t
{
	int first = 0, count = 0;
};

namespace // Other files have a Model_t as well
{
	struct Model_t
	{
		const studiohdr_t *header;
		mstudiomodel_t original;	// To notice that another one is at its place
		int length;
		GLuint buffer = 0;
		std::vector<Piece_t> parts;

		mstudiomodel_t copy;
		std::vector<mstudiomesh_t> meshes;

		// Where the corners of each bone are, without the place of the bone
		struct Box_t
		{
			int bone;
			Vector middle, half;
		};
		std::vector<Box_t> boxes;
	};
}

static std::unordered_map<const void *, std::unique_ptr<Model_t>> gModels;

// One strip with one corner for the copy, and none. The picture is at 1, 1, so the game tells the scale.
static short gOneCorner[] = { 1, 0, 0, 1, 1, 0 };
static short gNoCorner[] = { 0 };

static const studiohdr_t *HeaderOf(void *that) { return Member<const studiohdr_t *>(that, 0x44); }
static mstudiomodel_t *&ModelOf(void *that) { return Member<mstudiomodel_t *>(that, 0x4C); }
static cl_entity_t *EntityOf(void *that) { return Member<cl_entity_t *>(that, 0x30); }

template <typename T>
static const T *In(const studiohdr_t *header, int offset)
{
	return reinterpret_cast<const T *>(reinterpret_cast<const BYTE *>(header) + offset);
}

static void ClearPropLights();

void Speed::ResetModels()
{
	ClearPropLights();
	ForgetCasters();
	for (auto &&[key, model] : gModels)
	{
		if (model->buffer)
			gl.DeleteBuffers(1, &model->buffer);
	}

	gModels.clear();
}

static bool HasShader()
{
	static int state;

	if (!state)
	{
		constexpr GLenum MAX_VERTEX_UNIFORM_COMPONENTS = 0x8B4A;

		state = -1;

		GLint uniforms = 0;
		if (HasGl())
			gl.GetIntegerv(MAX_VERTEX_UNIFORM_COMPONENTS, &uniforms);

		const auto make = [](Program_t &to, const char *name, const char *head, const char *pixels)
			{
				const std::string text = std::string("#version 110\n") + head + c_shader;
				to.program = MakeProgram(name, text.c_str(), { "normal", "picture" }, pixels);
				if (!to.program)
					return false;

				auto at = [&](const char *uniform) { return gl.GetUniformLocation(to.program, uniform); };
				to.bones = at("bones"), to.ambient = at("ambient"), to.shade = at("shade"), to.direction = at("direction"), to.lambert = at("lambert");
				to.lamp_count = at("lamp_count"), to.scenery = at("scenery"), to.lamp_at = at("lamp_at"), to.lamp_cone = at("lamp_cone"), to.lamp_color = at("lamp_color");
				to.part = at("part"), to.picture_scale = at("picture_scale"), to.output = at("output_kind"), to.holes = at("has_holes");
				return true;
			};

		if (uniforms >= UNIFORMS && make(gPrograms[0], "model", "", nullptr))
		{
			std::string pixels = c_pixels;
			pixels.replace(pixels.find("SHADOW"), 6, std::string(c_lamp_shadow) + c_room_shadow);
			make(gPrograms[1], "prop", "#define PER_PIXEL\n", pixels.c_str());
			state = 1;
		}
	}

	return state > 0;
}

// Its strips and fans as single triangles, in the same order and the same way round.
static std::unique_ptr<Model_t> MakeModel(const studiohdr_t *header, const mstudiomodel_t *sub)
{
	auto model = std::make_unique<Model_t>();

	model->header = header;
	model->original = *sub;
	model->length = header->length;

	const auto bones = In<BYTE>(header, sub->vertinfoindex), normal_bones = In<BYTE>(header, sub->norminfoindex);
	const auto corners = In<vec3_t>(header, sub->vertindex), normals = In<vec3_t>(header, sub->normindex);
	const auto meshes = In<mstudiomesh_t>(header, sub->meshindex);

	std::vector<Corner_t> all;

	auto add = [&](const short *c)
		{
			const auto &at = corners[c[0]];
			const auto &normal = normals[c[1]];

			all.push_back({ { at[0], at[1], at[2] }, static_cast<float>(bones[c[0]]), { normal[0], normal[1], normal[2] },
				static_cast<float>(normal_bones[c[1]]), { static_cast<float>(c[2]), static_cast<float>(c[3]) } });
		};

	for (int i = 0; i < sub->nummesh; i++)
	{
		auto command = In<short>(header, meshes[i].triindex);
		Piece_t part;
		part.first = static_cast<int>(all.size());

		while (int count = *command++)
		{
			const bool is_fan = count < 0;
			count = abs(count);

			auto corner = [&](int n) { return command + n * 4; };

			for (int k = 0; k + 2 < count; k++)
			{
				const bool is_odd = !is_fan && (k & 1);

				add(corner(is_fan ? 0 : is_odd ? k + 1 : k));
				add(corner(is_fan ? k + 1 : is_odd ? k : k + 1));
				add(corner(k + 2));
			}

			command += count * 4;
		}

		part.count = static_cast<int>(all.size()) - part.first;
		model->parts.push_back(part);

		auto mesh = meshes[i];
		mesh.numnorms = 0;
		mesh.triindex = (part.count ? reinterpret_cast<const BYTE *>(gOneCorner) : reinterpret_cast<const BYTE *>(gNoCorner)) - reinterpret_cast<const BYTE *>(header);
		model->meshes.push_back(mesh);
	}

	struct Span_t
	{
		Vector low = Vector(1e9f, 1e9f, 1e9f), high = Vector(-1e9f, -1e9f, -1e9f);
	} spans[MAX_BONES];
	for (const auto &corner : all)
	{
		auto &span = spans[std::clamp(static_cast<int>(corner.bone), 0, MAX_BONES - 1)];
		for (int k = 0; k < 3; k++)
		{
			span.low[k] = min(span.low[k], corner.at[k]);
			span.high[k] = max(span.high[k], corner.at[k]);
		}
	}
	for (int i = 0; i < MAX_BONES; i++)
		if (spans[i].low.x <= spans[i].high.x)
			model->boxes.push_back({ i, (spans[i].low + spans[i].high) * 0.5f, (spans[i].high - spans[i].low) * 0.5f });

	model->copy = *sub;
	model->copy.numverts = 0;
	model->copy.meshindex = reinterpret_cast<const BYTE *>(model->meshes.data()) - reinterpret_cast<const BYTE *>(header);

	if (!all.empty())
	{
		gl.GenBuffers(1, &model->buffer);
		gl.BindBuffer(ARRAY_BUFFER, model->buffer);
		gl.BufferData(ARRAY_BUFFER, all.size() * sizeof(Corner_t), all.data(), STATIC_DRAW);
		gl.BindBuffer(ARRAY_BUFFER, 0);
	}

	return model;
}

static Model_t *FindModel(const studiohdr_t *header, const mstudiomodel_t *sub)
{
	auto &model = gModels[sub];

	// The engine can load another model to the same place.
	if (model && (model->header != header || model->length != header->length || std::memcmp(&model->original, sub, sizeof(*sub)) != 0))
	{
		ForgetCasters();
		if (model->buffer)
			gl.DeleteBuffers(1, &model->buffer);

		model.reset();
	}

	if (!model)
		model = MakeModel(header, sub);

	return model.get();
}

//
// The light. The game has worked it out for each bone before, only the lamps
// themselves are missing.
//

struct Lamps_t
{
	int count;
	float at[MAX_LAMPS][4], cone[MAX_LAMPS][4];
	float power[MAX_LAMPS]; // 1 unless it fades
	int with_map; // The one with shadows for each pixel, or -1
	float tiles[MAX_LAMPS][3]; // The lamps of the map, see RoomLamp()
	float moved[MAX_LAMPS][3];
	bool has_tiles;
};

static Lamps_t gLamps;
static void *gLitModel; // The renderer, while the game works out the light

// DynamicLight of the game
namespace // Other files have a Lamp_t as well
{
	struct Lamp_t
	{
		Vector origin;
		float radius;
		Vector color;
		float die, decay;
		int key;
		Vector angles;
		float cone_width, cone_height;
		char picture[64];
	};
}

// Props of the map. The game asked whether a lamp sees the one point where a prop stands, which
// is inside of the floor for most sheets of paper, and gave it all of the light or none.
struct PropLamp_t
{
	int key;
	float power;
	bool is_seen;
	float checked;
};

struct Prop_t
{
	const model_t *model;
	float time;
	PropLamp_t lamps[MAX_LAMPS];
	int count;
	float radius;
	bool is_flat;
};

static std::unordered_map<int, Prop_t> gProps;

static void ClearPropLights()
{
	gProps.clear();
}

static bool IsScenery(const cl_entity_t *entity)
{
	return entity && entity->index > 0 && entity->model && !_strnicmp(entity->model->name, "models/props/", 13);
}

// With shadows, the light of the lamp is worked out for each pixel of everything but Simon
static bool TakesShadow(const cl_entity_t *entity)
{
	const auto player = G::Engine.GetLocalPlayer();
	return ((HasFlashlightMap() && BeamUnit() >= 0) || HasRoomLamps()) && entity && entity->index > 0 && entity->model && entity != G::Engine.GetViewModel() && (!player || entity->index != player->index);
}

static bool Sees(const Vector &lamp, Vector prop)
{
	for (const float height : { 3.0f, 14.0f })
	{
		Vector from = lamp, to = prop + Vector(0, 0, height);
		pmtrace_t hit = {};
		G::Engine.pEventAPI->EV_SetTraceHull(2);
		G::Engine.pEventAPI->EV_PlayerTrace(from, to, PM_WORLD_ONLY, -1, &hit);
		if (!hit.startsolid && (hit.fraction >= 1.0f || (Vector(hit.endpos) - to).Length() < 5.0f))
			return true;
	}
	return false;
}

static int FindPropLamps(const cl_entity_t *entity, const studiohdr_t *header, Lamp_t **lamps)
{
	constexpr float FADE = 0.15f, CHECK = 0.05f;
	const float now = G::Engine.GetClientTime();

	auto &prop = gProps[entity->index];
	const float passed = now - prop.time;
	const bool is_new = prop.model != entity->model || passed < 0.0f || passed > 0.3f;

	if (prop.model != entity->model)
	{
		prop = {};
		prop.model = entity->model;

		const auto &sequence = In<mstudioseqdesc_t>(header, header->seqindex)[0];
		const Vector low = sequence.bbmin, high = sequence.bbmax, size = high - low;
		prop.radius = std::clamp(max(low.Length(), high.Length()), 8.0f, 400.0f);
		const float thin = min(size.x, min(size.y, size.z));
		prop.is_flat = size.Length() > 1.0f && thin < 4.0f;
	}
	prop.time = now;

	PropLamp_t found[MAX_LAMPS];
	const auto all = ClientAt<Lamp_t>(0x4CC550);

	// Next to more lamps than fit, the first ones of the list won, and the flashlight could be
	// left out. Now it is the first, and then the ones that shine the most here.
	struct Wish_t
	{
		int number;
		float score;
	} wishes[32];
	int wanted_count = 0;

	for (int i = 0; i < 32; i++)
	{
		Lamp_t &lamp = all[i];
		if (lamp.die < now || lamp.radius <= 0.0f)
			continue;

		const Vector way = entity->origin - lamp.origin;
		const float away = way.Length();
		if (away > lamp.radius + prop.radius)
			continue;

		if (lamp.picture[0])
		{
			Vector ahead, angles = lamp.angles;
			G::Engine.pfnAngleVectors(angles, ahead, nullptr, nullptr);
			const float along = DotProduct(way, ahead), side = sqrtf(max(away * away - along * along, 0.0f));
			const float half = (lamp.cone_width + lamp.cone_height) * 0.3f * 3.14159265f / 180.0f;
			if (along < -prop.radius || side - max(along, 0.0f) * tanf(min(half, 1.4f)) > prop.radius * 1.6f + 8.0f)
				continue;
		}

		float score = max(lamp.color.x, max(lamp.color.y, lamp.color.z)) * max(1.0f - away * away / (lamp.radius * lamp.radius), 0.02f);
		if (IsShadowLamp(&lamp))
			score = 1e9f;
		for (int k = 0; k < prop.count; k++)
			if (prop.lamps[k].key == (lamp.key ? lamp.key : 100000 + i))
				score *= 1.5f; // One that is there stays, or two alike would take turns
		wishes[wanted_count++] = { i, score };
	}
	if (wanted_count > MAX_LAMPS)
		std::partial_sort(wishes, wishes + MAX_LAMPS, wishes + wanted_count, [](const Wish_t &a, const Wish_t &b) { return a.score > b.score; });

	int count = 0;
	for (int w = 0; w < min(wanted_count, int(MAX_LAMPS)); w++)
	{
		const int i = wishes[w].number;
		Lamp_t &lamp = all[i];

		PropLamp_t state = { lamp.key ? lamp.key : 100000 + i, 0.0f, false, -1.0f };
		for (int k = 0; k < prop.count; k++)
			if (prop.lamps[k].key == state.key)
				state = prop.lamps[k];

		const bool is_first = state.checked < 0.0f || now < state.checked;
		if (is_first || now - state.checked > CHECK)
		{
			state.is_seen = IsShadowLamp(&lamp) || RoomLamp(&lamp) > 0.5f || Sees(lamp.origin, entity->origin);
			state.checked = now;
		}

		// It comes and goes softly, but not when Simon only turns around.
		const float wanted = state.is_seen ? 1.0f : 0.0f;
		if (is_new)
			state.power = wanted;
		else
			state.power += std::clamp(wanted - state.power, -passed / FADE, passed / FADE);

		gLamps.power[count] = state.power;
		found[count] = state;
		lamps[count++] = &lamp;
	}

	std::copy_n(found, count, prop.lamps);
	prop.count = count;
	return count;
}

static int(__cdecl *orgGetLamps)(Vector at, Vector mins, Vector maxs, Lamp_t **lamps, int is_view_model);

static int __cdecl hkGetLamps(Vector at, Vector mins, Vector maxs, Lamp_t **lamps, int is_view_model)
{
	const auto entity = gLitModel ? EntityOf(gLitModel) : nullptr;
	const auto header = gLitModel ? HeaderOf(gLitModel) : nullptr;

	std::fill_n(gLamps.power, MAX_LAMPS, 1.0f);
	gLamps.with_map = -1;
	std::fill_n(gLamps.tiles[0], MAX_LAMPS * 3, 0.0f);
	std::fill_n(gLamps.moved[0], MAX_LAMPS * 3, 0.0f);
	gLamps.has_tiles = false;
	const int count = gPrograms[1].program && header && header->numseq > 0 && gGpuModels && gGpuModels->value > 0.0f && !is_view_model && (IsScenery(entity) || TakesShadow(entity))
		? FindPropLamps(entity, header, lamps) : orgGetLamps(at, mins, maxs, lamps, is_view_model);

	gLamps.count = min(count, MAX_LAMPS);

	for (int i = 0; i < gLamps.count; i++)
	{
		const Lamp_t &lamp = *lamps[i];
		if (!is_view_model && IsShadowLamp(&lamp))
			gLamps.with_map = i;
		if (!is_view_model)
		{
			gLamps.has_tiles = RoomLamp(&lamp, gLamps.tiles[i]) > 0.0f || gLamps.has_tiles;
			if (const Vector moved = RoomMoved(&lamp); moved.x || moved.y || moved.z)
				for (int k = 0; k < 3; k++)
					gLamps.moved[i][k] = moved[k];
		}
		Vector origin = lamp.origin, forward(0, 0, 0), right;

		// The flashlight comes from behind the weapon, whatever its angle is.
		if (is_view_model && lamp.key == -666)
		{
			const auto weapon = G::Engine.GetViewModel();
			Vector angles = weapon->angles;
			angles.x = -angles.x;
			G::Engine.pfnAngleVectors(angles, forward, right, nullptr);
			origin = weapon->origin - forward * 13.0f + right * 5.0f;
		}

		float cone = 2.0f;
		if (lamp.picture[0])
		{
			Vector angles = lamp.angles;
			G::Engine.pfnAngleVectors(angles, forward, nullptr, nullptr);
			cone = static_cast<float>(cos((lamp.cone_width + lamp.cone_height) * 0.3 * (3.14159265358979 * 2.0 / 360.0)));
		}

		const float range[4] = { origin.x, origin.y, origin.z, lamp.radius * lamp.radius };
		const float spot[4] = { forward.x, forward.y, forward.z, cone };
		std::memcpy(gLamps.at[i], range, sizeof(range));
		std::memcpy(gLamps.cone[i], spot, sizeof(spot));
	}

	return count;
}

//
// What the game draws goes here while it draws a model.
//

static struct
{
	Model_t *model;
	void *that;
	int part;
	bool has_begun, is_caster, is_scenery;
	float scale[2], color[4];
} gDraw;

// How the light is told from a fixed brightness: those are the same in red, green and blue.
static const Vector c_lit(1.0f, 2.0f, 3.0f);

// Whether the picture is only multiplied with the light, as our shader for pixels does it
static bool CanTakePixels(float (&output)[2])
{
	static const auto pfnGetTexEnv = reinterpret_cast<decltype(&::glGetTexEnviv)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glGetTexEnviv"));
	constexpr GLint COMBINE = 0x8570;
	constexpr GLenum RGB_SCALE = 0x8573, NVIDIA_COMBINERS = 0x8522;

	GLint mode = 0, scale = 1, has_fog = 0, fog = 0, has_combiners = 0;

	// The game has a way of its own for these cards.
	static const bool is_nvidia = []
		{
			const auto pfnGetString = reinterpret_cast<decltype(&::glGetString)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glGetString"));
			const auto names = reinterpret_cast<const char *>(pfnGetString(GL_EXTENSIONS));
			return names && strstr(names, "GL_NV_register_combiners");
		}();
	if (is_nvidia)
		gl.GetIntegerv(NVIDIA_COMBINERS, &has_combiners);

	if (has_combiners)
	{
		scale = 2;
	}
	else
	{
		pfnGetTexEnv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, &mode);
		if (mode == COMBINE)
			pfnGetTexEnv(GL_TEXTURE_ENV, RGB_SCALE, &scale);
		else if (mode != GL_MODULATE)
			return false;
	}

	gl.GetIntegerv(GL_FOG, &has_fog);
	if (has_fog)
		gl.GetIntegerv(GL_FOG_MODE, &fog);

	output[0] = static_cast<float>(scale);
	output[1] = !has_fog ? 0.0f : fog == GL_LINEAR ? 1.0f : fog == GL_EXP ? 2.0f : 3.0f;
	return true;
}

// The space that the model takes in the world right now
static void FindBounds(const Model_t &model, const float *bones, int count, Vector &low, Vector &high)
{
	low = Vector(1e9f, 1e9f, 1e9f);
	high = Vector(-1e9f, -1e9f, -1e9f);
	for (const auto &box : model.boxes)
	{
		if (box.bone >= count)
			continue;
		for (int k = 0; k < 3; k++)
		{
			const float *row = bones + box.bone * 12 + k * 4;
			const float middle = row[0] * box.middle.x + row[1] * box.middle.y + row[2] * box.middle.z + row[3];
			const float half = fabsf(row[0]) * box.half.x + fabsf(row[1]) * box.half.y + fabsf(row[2]) * box.half.z;
			low[k] = min(low[k], middle - half);
			high[k] = max(high[k], middle + half);
		}
	}
}

static void BeginModel()
{
	const auto entity = EntityOf(gDraw.that);
	const auto light = ClientAt<float>(0x4D26F4);
	const int lamps = min(*ClientAt<int>(0x4CE4B0), gLamps.count);

	// Only what a lamp reaches needs the second program.
	float output[2] = { 1.0f, 0.0f };
	const bool is_scenery = lamps > 0 && gPrograms[1].program && (IsScenery(entity) || ((gLamps.with_map >= 0 || gLamps.has_tiles) && TakesShadow(entity))) && CanTakePixels(output);
	gAt = &gPrograms[is_scenery];
	gl.UseProgram(gAt->program);

	const int count = HeaderOf(gDraw.that)->numbones;
	const auto bones = Member<float *>(gDraw.that, 0x40A8);

	// The parts of one model share them.
	if (gAt->bone_count != count || std::memcmp(gAt->bones_there, bones, count * sizeof(gAt->bones_there[0])) != 0)
	{
		gAt->bone_count = count;
		std::memcpy(gAt->bones_there, bones, count * sizeof(gAt->bones_there[0]));
		gl.Uniform4fv(gAt->bones, count * 3, bones);
	}

	float colors[MAX_LAMPS * 3];
	for (int i = 0; i < lamps * 3; i++)
		colors[i] = ClientAt<float>(0x4E0518)[i] * gLamps.power[i / 3] * (is_scenery ? 1.3f : 1.0f);

	if (is_scenery)
	{
		gl.Uniform1i(gAt->scenery, IsScenery(entity) && gProps[entity->index].is_flat ? 2 : 1);
		const int unit = BeamUnit();
		gl.Uniform1i(gl.GetUniformLocation(gAt->program, "beam"), max(unit, 0));
		gl.Uniform1i(gl.GetUniformLocation(gAt->program, "map_lamp"), unit >= 0 && gLamps.with_map < lamps ? gLamps.with_map : -1);
		SendLampShadow(gAt->program, gLamps.with_map >= 0);
		gl.Uniform3fv(gl.GetUniformLocation(gAt->program, "room_tile"), MAX_LAMPS, gLamps.tiles[0]);
		gl.Uniform3fv(gl.GetUniformLocation(gAt->program, "room_moved"), MAX_LAMPS, gLamps.moved[0]);
		BindRoomMap(gAt->program);
		gl.Uniform2f(gAt->output, output[0], output[1]);
	}

	gl.Uniform3fv(gAt->ambient, 1, light);
	gl.Uniform3fv(gAt->shade, 1, light + 3);
	gl.Uniform3fv(gAt->direction, 1, light + 6);
	gl.Uniform1f(gAt->lambert, max((*ClientAt<cvar_t *>(0x4CD53C))->value, 1.0f));
	gl.Uniform1i(gAt->lamp_count, lamps);

	if (lamps > 0)
	{
		gl.Uniform4fv(gAt->lamp_at, lamps, gLamps.at[0]);
		gl.Uniform4fv(gAt->lamp_cone, lamps, gLamps.cone[0]);
		gl.Uniform3fv(gAt->lamp_color, lamps, colors);
	}

	auto offset = [](size_t bytes) { return reinterpret_cast<void *>(bytes); };

	gl.BindBuffer(ARRAY_BUFFER, gDraw.model->buffer);
	gl.VertexPointer(4, GL_FLOAT, sizeof(Corner_t), offset(0));
	gl.EnableClientState(GL_VERTEX_ARRAY);
	gl.VertexAttribPointer(ATTRIBUTE_NORMAL, 4, GL_FLOAT, GL_FALSE, sizeof(Corner_t), offset(offsetof(Corner_t, normal)));
	gl.VertexAttribPointer(ATTRIBUTE_PICTURE, 2, GL_FLOAT, GL_FALSE, sizeof(Corner_t), offset(offsetof(Corner_t, picture)));
	gl.EnableVertexAttribArray(ATTRIBUTE_NORMAL);
	gl.EnableVertexAttribArray(ATTRIBUTE_PICTURE);

	// What is solid throws a shadow in the next frame
	const auto player = G::Engine.GetLocalPlayer();
	gDraw.is_caster = WantsCasters() && entity != G::Engine.GetViewModel() && (!player || entity->index != player->index) && (entity->curstate.rendermode == kRenderNormal || entity->curstate.renderamt > 200);
	if (gDraw.is_caster)
	{
		Vector low, high;
		FindBounds(*gDraw.model, bones, count, low, high);
		StartCaster(entity, gDraw.model->buffer, sizeof(Corner_t), offsetof(Corner_t, picture), bones, count, low, high);
	}
}

static void EndModel()
{
	gl.DisableVertexAttribArray(ATTRIBUTE_NORMAL);
	gl.DisableVertexAttribArray(ATTRIBUTE_PICTURE);
	gl.DisableClientState(GL_VERTEX_ARRAY);
	gl.BindBuffer(ARRAY_BUFFER, 0);
	gl.UseProgram(0);
}

// The flags of the texture that a part has with the current skin
static const mstudiotexture_t &TextureOf(void *that, int skin_reference)
{
	const auto header = Member<const studiohdr_t *>(that, 0x40B0);
	const int skin = EntityOf(that)->curstate.skin;

	auto skins = In<short>(header, header->skinindex);
	if (skin != 0 && skin < header->numskinfamilies)
		skins += skin * header->numskinref;

	return In<mstudiotexture_t>(header, header->textureindex)[skins[skin_reference]];
}

static void APIENTRY partBegin(GLenum) {}
static void APIENTRY partVertex3f(GLfloat, GLfloat, GLfloat) {}

static void APIENTRY partTexCoord2f(GLfloat s, GLfloat t)
{
	gDraw.scale[0] = s;
	gDraw.scale[1] = t;
}

static void APIENTRY partColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a)
{
	const float color[4] = { r, g, b, a };
	std::memcpy(gDraw.color, color, sizeof(color));
}

static void APIENTRY partEnd()
{
	auto &parts = gDraw.model->parts;

	// The game leaves out the ones without a corner.
	while (gDraw.part < static_cast<int>(parts.size()) && !parts[gDraw.part].count)
		gDraw.part++;

	if (gDraw.part >= static_cast<int>(parts.size()))
		return;

	if (!gDraw.has_begun)
	{
		gDraw.has_begun = true;
		BeginModel();
	}

	const Piece_t &part = parts[gDraw.part];
	const bool is_lit = gDraw.color[0] != gDraw.color[1];
	const auto &paint = TextureOf(gDraw.that, gDraw.model->meshes[gDraw.part].skinref);
	const bool is_flat = (paint.flags & STUDIO_NF_FLATSHADE) != 0;
	if (gDraw.is_scenery)
		UseSmallPicture(paint.index, (paint.flags & 0x40) != 0);

	gl.Uniform4f(gAt->part, !is_lit ? 2.0f : is_flat ? 1.0f : 0.0f, gDraw.color[0], is_lit ? c_lit.x / gDraw.color[0] : 1.0f, gDraw.color[3]);
	gl.Uniform2f(gAt->picture_scale, gDraw.scale[0], gDraw.scale[1]);
	if (gAt == &gPrograms[1])
		gl.Uniform1f(gAt->holes, (TextureOf(gDraw.that, gDraw.model->meshes[gDraw.part].skinref).flags & 0x40) ? 1.0f : 0.0f);
	gl.DrawArrays(GL_TRIANGLES, part.first, part.count);
	if (gDraw.is_caster)
	{
		const auto &texture = TextureOf(gDraw.that, gDraw.model->meshes[gDraw.part].skinref);
		if (!(texture.flags & 0x20)) // Additive: light, no thing
			AddCasterPart(part.first, part.count, (texture.flags & 0x40) ? texture.index : 0, gDraw.scale[0], gDraw.scale[1]);
	}

	gDraw.part++;
	gCounts.gpu_meshes++;
	gCounts.triangles += part.count / 3;
}

static void(__fastcall *orgDrawPoints)(void *that);

// Parts of the body that are cut off, and the hand that is hidden with two weapons: the game
// leaves out single corners there.
static bool HidesCorners(void *that)
{
	if (EntityOf(that)->curstate.playerclass & 0x7FE)
		return true;

	const auto weapon = *ClientAt<BYTE *>(0x18D578);

	return weapon && Member<int>(weapon, 0x9C) == 15
		&& (EntityOf(that) == G::Engine.GetViewModel() || *ClientAt<int>(0x556B48));
}

static bool CanUseCard(void *that)
{
	const auto header = HeaderOf(that);
	const auto sub = ModelOf(that);

	if (!header || !sub || !Member<void *>(that, 0x40B0) || header->numbones > MAX_BONES || !sub->nummesh || HidesCorners(that))
		return false;

	const auto meshes = In<mstudiomesh_t>(header, sub->meshindex);

	for (int i = 0; i < sub->nummesh; i++)
	{
		const auto &texture = TextureOf(that, meshes[i].skinref);

		// Chrome moves with the view, and a corona flickers at each corner.
		if ((texture.flags & STUDIO_NF_CHROME) || strstr(texture.name, "corona_"))
			return false;
	}

	return true;
}

static void __fastcall hkDrawPoints(void *that)
{
	const Timer timer(PART_MODELS);
	const Stutter::Span span(Stutter::PROPS);

	if (!gGpuModels || gGpuModels->value <= 0.0f || !HasShader() || gDraw.model || !CanUseCard(that))
	{
		if (ModelOf(that))
			gCounts.cpu_meshes += ModelOf(that)->nummesh;

		orgDrawPoints(that);
		return;
	}

	const auto sub = ModelOf(that);

	gDraw = {};
	gDraw.model = FindModel(HeaderOf(that), sub);
	gDraw.that = that;
	gDraw.is_scenery = IsScenery(EntityOf(that));

	if (!gDraw.model->buffer)
	{
		gDraw.model = nullptr;
		orgDrawPoints(that);
		return;
	}

	const std::pair<Slot_t, void *> ours[] = {
		{ SLOT_BEGIN, reinterpret_cast<void *>(&partBegin) },
		{ SLOT_END, reinterpret_cast<void *>(&partEnd) },
		{ SLOT_COLOR4F, reinterpret_cast<void *>(&partColor4f) },
		{ SLOT_TEX_COORD2F, reinterpret_cast<void *>(&partTexCoord2f) },
		{ SLOT_VERTEX3F, reinterpret_cast<void *>(&partVertex3f) },
	};

	void *originals[std::size(ours)];

	for (size_t i = 0; i < std::size(ours); i++)
	{
		originals[i] = gTable[ours[i].first];
		gTable[ours[i].first] = ours[i].second;
	}

	// The light of the first corner, the game only passes it on.
	(*ClientAt<Vector *>(0x4CE4AC))[0] = c_lit;

	ModelOf(that) = &gDraw.model->copy;
	orgDrawPoints(that);
	ModelOf(that) = sub;

	for (size_t i = 0; i < std::size(ours); i++)
		gTable[ours[i].first] = originals[i];

	if (gDraw.has_begun)
		EndModel();

	gDraw.model = nullptr;
}

//
// The game draws trees and other props in the order of their numbers. From the closest to the
// farthest, the graphics card can leave out what is behind another one before it lights it.
// Only props that are solid or have holes: with those the order can't be seen.
//

static bool HasOrder(const model_t *model)
{
	static std::unordered_map<const model_t *, std::pair<const void *, bool>> known;

	const auto header = static_cast<const studiohdr_t *>(ClientAt<engine_studio_api_t>(0x5457B0)->Mod_Extradata(const_cast<model_t *>(model)));
	auto &one = known[model];
	if (one.first == header)
		return one.second;

	one = { header, false };
	if (!header || _strnicmp(model->name, "models/props/", 13) || strstr(model->name, "sky"))
		return false;
	const auto textures = In<mstudiotexture_t>(header, header->textureindex);
	for (int i = 0; i < header->numtextures; i++)
		if (textures[i].flags & ~(0x40 | STUDIO_NF_FLATSHADE | STUDIO_NF_CHROME | 0x4 | 0x8))
			return false;
	return one.second = header->numtextures > 0;
}

static int *gVisibleCount;
static cl_entity_t **gVisible;
static void(*orgDrawEntities)();

static void hkDrawEntities()
{
	struct Prop_t
	{
		float away;
		cl_entity_t *entity;
	};
	static std::vector<Prop_t> props;
	static std::vector<int> places;
	props.clear();
	places.clear();

	// In the main menu nothing is loaded yet
	if (gGpuModels && gGpuModels->value > 0.0f && gl.GetFloatv)
	{
		float view[16];
		gl.GetFloatv(GL_MODELVIEW_MATRIX, view);
		Vector eyes;
		for (int i = 0; i < 3; i++)
			eyes[i] = -(view[12] * view[i * 4] + view[13] * view[i * 4 + 1] + view[14] * view[i * 4 + 2]);

		for (int i = 0; i < *gVisibleCount; i++)
		{
			const auto entity = gVisible[i];
			if (!entity || !entity->model || entity->model->type != mod_studio || entity->player || entity->curstate.rendermode != kRenderNormal
				|| entity->curstate.movetype == MOVETYPE_FOLLOW || !HasOrder(entity->model))
				continue;
			props.push_back({ (entity->origin - eyes).Length(), entity });
			places.push_back(i);
		}
		std::ranges::sort(props, {}, &Prop_t::away);
		for (size_t i = 0; i < props.size(); i++)
			gVisible[places[i]] = props[i].entity;
	}
	orgDrawEntities();
}

bool Speed::InstallOrder(const Fixes::Module &engine)
{
	gVisible = engine.At<cl_entity_t *>(0x10D4860);
	gVisibleCount = engine.At<int>(0x1296CF8);
	orgDrawEntities = engine.At<void()>(0x68A9C);
	return engine.Call(0x6ACC5, 0x68A9C, hkDrawEntities);
}

static void(__fastcall *orgSetupLighting)(void *);

static void __fastcall hkSetupLighting(void *that)
{
	gLitModel = that;
	orgSetupLighting(that);
	gLitModel = nullptr;
}

bool Speed::InstallModels(const Fixes::Module &client)
{
	orgGetLamps = client.At<int(Vector, Vector, Vector, Lamp_t **, int)>(0x5BD90);

	return client.Hook(0x678D0, hkSetupLighting, &orgSetupLighting) && client.Call(0x681EC, 0x5BD90, hkGetLamps)
		&& client.Hook(0x65EF0, hkDrawPoints, &orgDrawPoints);
}
