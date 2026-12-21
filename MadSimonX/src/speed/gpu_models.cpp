#include "speed_internal.hpp"

#include <cmath>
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

static const char *c_shader = R"(#version 110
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

			// Large props can have many sheets of paper sharing one bone.
			vec3 bone = vec3(bones[k].w, bones[k + 1].w, bones[k + 2].w);

			for (int i = 0; i < 4; i++)
			{
				if (i < lamp_count)
				{
					vec3 way = (scenery != 0 ? world.xyz : bone) - lamp_at[i].xyz;
					float far = dot(way, way);
					float power = max(1.0 - far / lamp_at[i].w, 0.0);

					if (far > 0.0)
						way *= 1.0 / sqrt(far);

					if (lamp_cone[i].w < 1.5)
					{
						float cone = dot(lamp_cone[i].xyz, way);
						float beam = max(cone - lamp_cone[i].w, 0.0) / max(1.0 - lamp_cone[i].w, 0.00001);
						power *= scenery != 0 ? smoothstep(0.0, 1.0, beam) : beam;
					}

					light += max(-dot(n, way) * power, 0.0) * lamp_color[i];
				}
			}
		}

		light /= max(max(light.x, max(light.y, light.z)), 1.0);
		light /= part.z;
	}

	gl_FrontColor = vec4(light, part.w);
}
)";

static struct
{
	GLint bones, ambient, shade, direction, lambert, lamp_count, scenery, lamp_at, lamp_cone, lamp_color, part, picture_scale;
} gAt;

static GLuint gProgram;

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

		if (uniforms >= UNIFORMS && (gProgram = MakeProgram("model", c_shader, { "normal", "picture" })) != 0)
		{
			auto at = [](const char *name) { return gl.GetUniformLocation(gProgram, name); };

			gAt = { at("bones"), at("ambient"), at("shade"), at("direction"), at("lambert"), at("lamp_count"), at("scenery"),
				at("lamp_at"), at("lamp_cone"), at("lamp_color"), at("part"), at("picture_scale") };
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
};

static Lamps_t gLamps;

// The engine visibility trace can reject every light on a prop for a frame.
// Fade the previous sample out briefly, keeping its original world position.
struct PropLight
{
	model_t *model;
	float time;
	Lamps_t lamps;
	float colors[MAX_LAMPS][3];
};

static std::unordered_map<int, PropLight> gPropLights;

static void ClearPropLights()
{
	gPropLights.clear();
}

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

static int(__cdecl *orgGetLamps)(Vector at, Vector mins, Vector maxs, Lamp_t **lamps, int is_view_model);

static int __cdecl hkGetLamps(Vector at, Vector mins, Vector maxs, Lamp_t **lamps, int is_view_model)
{
	const int count = orgGetLamps(at, mins, maxs, lamps, is_view_model);

	gLamps.count = min(count, MAX_LAMPS);

	for (int i = 0; i < gLamps.count; i++)
	{
		const Lamp_t &lamp = *lamps[i];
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
	bool has_begun;
	float scale[2], color[4];
} gDraw;

// How the light is told from a fixed brightness: those are the same in red, green and blue.
static const Vector c_lit(1.0f, 2.0f, 3.0f);

static float gBones[MAX_BONES][3][4];
static int gBoneCount;

static void BeginModel()
{
	gl.UseProgram(gProgram);

	const int count = HeaderOf(gDraw.that)->numbones;
	const auto bones = Member<float *>(gDraw.that, 0x40A8);

	// The parts of one model share them.
	if (gBoneCount != count || std::memcmp(gBones, bones, count * sizeof(gBones[0])) != 0)
	{
		gBoneCount = count;
		std::memcpy(gBones, bones, count * sizeof(gBones[0]));
		gl.Uniform4fv(gAt.bones, count * 3, bones);
	}

	const auto light = ClientAt<float>(0x4D26F4);
	int lamps = min(*ClientAt<int>(0x4CE4B0), gLamps.count);
	const auto entity = EntityOf(gDraw.that);
	const bool scenery = entity->model && !_strnicmp(entity->model->name, "models/props/", 13);
	const Lamps_t *positions = &gLamps;
	const float *colors = ClientAt<float>(0x4E0518);
	float faded[MAX_LAMPS * 3];

	if (scenery && entity->index > 0)
	{
		auto &last = gPropLights[entity->index];
		const float now = G::Engine.GetClientTime();
		const float age = now - last.time;
		if (lamps > 0)
		{
			last.model = entity->model;
			last.time = now;
			last.lamps = gLamps;
			last.lamps.count = lamps;
			std::memcpy(last.colors, colors, lamps * sizeof(last.colors[0]));
		}
		else if (last.model == entity->model && age >= 0 && age < 0.10f)
		{
			positions = &last.lamps;
			lamps = positions->count;
			for (int i = 0; i < lamps * 3; ++i)
				faded[i] = last.colors[i / 3][i % 3] * (1.0f - age / 0.10f);
			colors = faded;
		}
	}
	gl.Uniform1i(gAt.scenery, scenery);

	gl.Uniform3fv(gAt.ambient, 1, light);
	gl.Uniform3fv(gAt.shade, 1, light + 3);
	gl.Uniform3fv(gAt.direction, 1, light + 6);
	gl.Uniform1f(gAt.lambert, max((*ClientAt<cvar_t *>(0x4CD53C))->value, 1.0f));
	gl.Uniform1i(gAt.lamp_count, lamps);

	if (lamps > 0)
	{
		gl.Uniform4fv(gAt.lamp_at, lamps, positions->at[0]);
		gl.Uniform4fv(gAt.lamp_cone, lamps, positions->cone[0]);
		gl.Uniform3fv(gAt.lamp_color, lamps, colors);
	}

	auto offset = [](size_t bytes) { return reinterpret_cast<void *>(bytes); };

	gl.BindBuffer(ARRAY_BUFFER, gDraw.model->buffer);
	gl.VertexPointer(4, GL_FLOAT, sizeof(Corner_t), offset(0));
	gl.EnableClientState(GL_VERTEX_ARRAY);
	gl.VertexAttribPointer(ATTRIBUTE_NORMAL, 4, GL_FLOAT, GL_FALSE, sizeof(Corner_t), offset(offsetof(Corner_t, normal)));
	gl.VertexAttribPointer(ATTRIBUTE_PICTURE, 2, GL_FLOAT, GL_FALSE, sizeof(Corner_t), offset(offsetof(Corner_t, picture)));
	gl.EnableVertexAttribArray(ATTRIBUTE_NORMAL);
	gl.EnableVertexAttribArray(ATTRIBUTE_PICTURE);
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
	const bool is_flat = (TextureOf(gDraw.that, gDraw.model->meshes[gDraw.part].skinref).flags & STUDIO_NF_FLATSHADE) != 0;

	gl.Uniform4f(gAt.part, !is_lit ? 2.0f : is_flat ? 1.0f : 0.0f, gDraw.color[0], is_lit ? c_lit.x / gDraw.color[0] : 1.0f, gDraw.color[3]);
	gl.Uniform2f(gAt.picture_scale, gDraw.scale[0], gDraw.scale[1]);
	gl.DrawArrays(GL_TRIANGLES, part.first, part.count);

	gDraw.part++;
	gCounts.gpu_meshes++;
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

bool Speed::InstallModels(const Fixes::Module &client)
{
	orgGetLamps = client.At<int(Vector, Vector, Vector, Lamp_t **, int)>(0x5BD90);

	return client.Call(0x681EC, 0x5BD90, hkGetLamps)
		&& client.Hook(0x65EF0, hkDrawPoints, &orgDrawPoints);
}
