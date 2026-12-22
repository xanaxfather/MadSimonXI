#include "picture_internal.hpp"
#include "shine.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "common/settings.hpp"
#include "utils/gfx.hpp"

using namespace Picture;

//
// The game lets all walls shine in the same way. It does know what they are made of, for
// the sound of steps, so tiles and glass get a small sharp light here, metal a wide one,
// and cloth, earth and plaster hardly any. The light itself is drawn in speed/walls.cpp.
//
// Blood that was just spilled catches the light too, until it has dried. Only where the
// picture is red, so that the shine has the shape of the stain.
//

namespace
{
	constexpr float Dry = 75.0f; // Seconds
	constexpr size_t MostSpots = 40;
	constexpr float Size = 26.0f;

	constexpr Shine::Gloss_t c_tile{ 1.4f, 80.0f, 0.12f, 1.8f }, c_glass{ 1.3f, 120.0f, 0.05f, 2.5f }, c_metal{ 0.8f, 34.0f, 0.28f, 0.8f },
		c_wood{ 0.3f, 18.0f, 0.04f, 0.4f }, c_dull{ 0.07f, 10.0f, 0.0f, 0.0f }, c_stone{ 0.26f, 20.0f, 0.0f, 0.3f };

	cvar_t *gOn;

	struct Spot_t
	{
		Vector at, normal;
		float born;
	};
	struct Lamp_t
	{
		Vector origin, ahead;
		float cone, reach; // The cone as a cosine
	};
	std::vector<Spot_t> gSpots;
	std::vector<Lamp_t> gLamps;
	Vector gView, gAhead;
	float gTime;

	bool Has(const std::string &name, std::initializer_list<const char *> parts)
	{
		return std::ranges::any_of(parts, [&](const char *part) { return name.find(part) != name.npos; });
	}

	const std::map<std::string, char> &Types()
	{
		static const std::map<std::string, char> types = []
		{
			std::map<std::string, char> result;
			std::ifstream file(std::string(G::Engine.pfnGetGameDirectory()) + "\\sound\\materials.txt");
			std::string line;
			while (std::getline(file, line))
			{
				char type = 0, name[64] = {};
				if (sscanf_s(line.c_str(), " %c %63s", &type, 1, name, static_cast<unsigned>(sizeof(name))) == 2 && type != '/')
				{
					std::string key(name);
					std::ranges::transform(key, key.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
					result[key.substr(0, 12)] = static_cast<char>(toupper(type));
				}
			}
			return result;
		}();
		return types;
	}

	const char *c_corner = R"(
varying vec3 world;
varying vec4 screen;
void main() { world = gl_Vertex.xyz; screen = ftransform(); gl_Position = screen; }
)";

	const char *c_blood = R"(
varying vec3 world;
varying vec4 screen;
uniform vec3 eye, normal, middle;
uniform vec4 lamp_at[2], lamp_way[2]; // With the reach, and the cone
uniform float amount, size;

float hash(vec3 p) { p = fract(p * 0.3183 + 0.1); p *= 17.0; return fract(p.x * p.y * p.z * (p.x + p.y + p.z)); }
float noise(vec3 p)
{
	vec3 i = floor(p), f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(mix(hash(i), hash(i + vec3(1, 0, 0)), f.x), mix(hash(i + vec3(0, 1, 0)), hash(i + vec3(1, 1, 0)), f.x), f.y),
		mix(mix(hash(i + vec3(0, 0, 1)), hash(i + vec3(1, 0, 1)), f.x), mix(hash(i + vec3(0, 1, 1)), hash(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}

float red(vec2 at)
{
	vec3 c = texture2D(scene, at).rgb;
	float other = max(c.g, c.b);
	return smoothstep(1.5, 2.6, c.r / max(other, 0.008)) * smoothstep(0.012, 0.05, c.r);
}

void main()
{
	vec2 at = screen.xy / screen.w * 0.5 + 0.5;
	float there = red(at);
	if (there < 0.05) discard;

	// It is thicker in the middle of each stain, so its surface leans at the edges
	vec2 step_size = frame.xy * 2.5;
	vec2 slope = vec2(red(at + vec2(step_size.x, 0.0)) - red(at - vec2(step_size.x, 0.0)), red(at + vec2(0.0, step_size.y)) - red(at - vec2(0.0, step_size.y)));
	vec3 side = normalize(dFdx(world)), top = normalize(dFdy(world));
	vec3 wave = vec3(noise(world * 0.55), noise(world * 0.55 + 31.0), noise(world * 0.55 + 67.0)) - 0.5;
	vec3 n = normalize(normal - (side * slope.x + top * slope.y) * 0.45 + wave * 0.55);

	vec3 look = normalize(eye - world);
	float sharp = 0.0, wide = 0.0;
	for (int i = 0; i < 2; i++)
	{
		vec3 way = lamp_at[i].xyz - world;
		float far = length(way);
		way /= max(far, 0.01);
		float light = max(1.0 - far / lamp_at[i].w, 0.0) * smoothstep(lamp_way[i].w, mix(lamp_way[i].w, 1.0, 0.4), -dot(way, lamp_way[i].xyz)) * step(0.0, dot(way, normal));
		float h = max(dot(n, normalize(way + look)), 0.0);
		sharp += light * pow(h, 260.0);
		wide += light * pow(h, 24.0);
	}
	float edge = 1.0 - smoothstep(size * 0.75, size, length(world - middle));
	// The whole pixel, not only what is added: where stains lie on each other, the brighter one stays
	gl_FragColor = vec4(texture2D(scene, at).rgb + (vec3(0.62, 0.52, 0.48) * min(sharp, 1.0) + vec3(0.11, 0.012, 0.01) * wide) * there * edge * amount, 1.0);
}
)";
}

const Shine::Gloss_t Shine::Plain{ 0.4f, 26.0f, 0.0f, 0.0f };

void Shine::Register()
{
	gOn = Settings::Register("smn_shiny_materials", "1");
	G::Engine.pfnAddCommand("smn_shine_state", []
		{
			G::Engine.Con_Printf("Shine: %d wet stains, %d lamps\n", int(gSpots.size()), int(gLamps.size()));
		});
}

bool Shine::IsOn() { return gOn && gOn->value > 0.0f; }

void Shine::Reset()
{
	gSpots.clear();
	gLamps.clear();
}

const Shine::Gloss_t &Shine::GlossOf(const char *texture)
{
	std::string name;
	for (int i = 0; i < 16 && texture[i]; i++)
		name += static_cast<char>(tolower(static_cast<unsigned char>(texture[i])));

	// As the game does it for the steps: without the marks at the start, and only 12 letters
	if (name.size() > 2 && (name[0] == '-' || name[0] == '+'))
		name.erase(0, 2);
	if (!name.empty() && (name[0] == '{' || name[0] == '!' || name[0] == '~' || name[0] == ' '))
		name.erase(0, 1);

	// Tiles have no letter in the list of the game, so their names come first
	if (Has(name, { "tile", "kakel", "klinker" }))
		return c_tile;
	if (Has(name, { "carpet", "matta", "curtain", "gardin", "paper", "grass", "dirt", "mud", "cave", "asfalt" }))
		return c_dull;

	const auto known = Types().find(name.substr(0, 12));
	switch (known != Types().end() ? known->second : 0)
	{
	case 'M': case 'V': case 'G': return c_metal;
	case 'Y': case 'P': return c_glass;
	case 'T': return c_tile;
	case 'W': return c_wood;
	case 'Z': case 'U': case 'D': case 'I': case 'O': case 'H': case 'B': return c_dull;
	case 'R': return c_stone;
	}

	if (Has(name, { "metal", "metdoor", "mobmet", "submove", "esclst", "pipe", "rust" }))
		return c_metal;
	if (Has(name, { "glas", "window" }))
		return c_glass;
	if (Has(name, { "wood", "plank", "lwo", "bmwo", "bm_wo" })) // The boards of the lake and the harbor
		return c_wood;
	if (Has(name, { "brick", "crete", "sten" }))
		return c_stone;
	return Plain;
}

bool Shine::IsWood(const char *texture) { return GlossOf(texture) == c_wood; }

void Shine::OnBlood(const Vector &at, const Vector &normal)
{
	if (!IsOn())
		return;
	// One shotgun hit paints many at one place
	for (auto &spot : gSpots)
		if ((spot.at - at).Length() < 10.0f && DotProduct(spot.normal, normal) > 0.9f)
		{
			spot.born = gTime;
			return;
		}
	if (gSpots.size() >= MostSpots)
		gSpots.erase(gSpots.begin());
	gSpots.push_back({ at, normal, gTime });
}

bool Shine::NeedsLamps() { return IsOn() && !gSpots.empty(); }

void Shine::StartFrame(const ref_params_t *view)
{
	gView = Vector(view->vieworg[0], view->vieworg[1], view->vieworg[2]);
	Vector angles(view->viewangles[0], view->viewangles[1], view->viewangles[2]);
	G::Engine.pfnAngleVectors(angles, gAhead, nullptr, nullptr);
	gTime = view->time;
	gLamps.clear();
	std::erase_if(gSpots, [](const Spot_t &spot) { return gTime - spot.born > Dry || gTime < spot.born - 1.0f; });
}

void Shine::AddLamp(const Vector &origin, const Vector &angles, float degrees, float reach)
{
	if (gLamps.size() >= 2 || gSpots.empty())
		return;
	Lamp_t lamp{ origin, {}, cosf(std::clamp(degrees, 10.0f, 150.0f) * 0.5f * 0.0174533f), max(reach, 1.0f) };
	G::Engine.pfnAngleVectors(angles, lamp.ahead, nullptr, nullptr);
	gLamps.push_back(lamp);
}

static GLuint gProgram;

bool Shine::Ready()
{
	static bool has_failed;
	if (!gProgram && !has_failed && IsOn() && U::Gfx::IsReady() && HasGl())
	{
		gProgram = MakeProgram("wet blood", c_corner, c_blood);
		has_failed = !gProgram;
	}
	return gProgram != 0;
}

void Shine::DrawBlood()
{
	if (gSpots.empty() || gLamps.empty() || !IsOn() || !U::Gfx::IsReady() || !HasGl())
		return;

	// Usually none is in the light, and then nothing has to be copied
	static std::vector<const Spot_t *> s_seen;
	s_seen.clear();
	for (const auto &spot : gSpots)
	{
		const Vector way = spot.at - gView;
		const float distance = way.Length();
		if (distance > 520.0f || DotProduct(way, gAhead) < distance * 0.3f - Size || DotProduct(way, spot.normal) > 0.0f)
			continue;
		if (std::ranges::any_of(gLamps, [&](const Lamp_t &lamp)
			{
				const Vector ray = spot.at - lamp.origin;
				const float length = ray.Length();
				return length < lamp.reach && DotProduct(ray, lamp.ahead) > length * lamp.cone - Size;
			}))
			s_seen.push_back(&spot);
	}
	if (s_seen.empty())
		return;

	if (!Ready())
		return;
	const GLuint program = gProgram;

	const auto &draw = U::Gfx::gl;
	draw.PushAttrib(GL_ALL_ATTRIB_BITS);
	draw.ActiveTexture(0x84C0);
	const auto view = GetView();
	Prepare(COPY_COLOR, view);
	Bind(0, COPY_COLOR);

	draw.Enable(GL_DEPTH_TEST);
	draw.DepthFunc(GL_LEQUAL);
	draw.DepthMask(GL_FALSE);
	draw.Disable(GL_CULL_FACE);
	draw.Disable(GL_ALPHA_TEST);
	draw.Disable(GL_FOG);
	draw.Enable(GL_BLEND);
	draw.BlendFunc(GL_ONE, GL_ONE);
	gl.BlendEquation(0x8008); // GL_MAX

	gl.UseProgram(program);
	SetView(program, view);

	const auto place = [&](const char *name, const Vector &v, float w)
	{
		const float four[] = { v.x, v.y, v.z, w };
		gl.Uniform4fv(gl.GetUniformLocation(program, name), 1, four);
	};
	const auto three = [&](const char *name, const Vector &v) { gl.Uniform3f(gl.GetUniformLocation(program, name), v.x, v.y, v.z); };

	three("eye", gView);
	gl.Uniform1f(gl.GetUniformLocation(program, "size"), Size);
	const char *const at[] = { "lamp_at[0]", "lamp_at[1]" }, *const ways[] = { "lamp_way[0]", "lamp_way[1]" };
	for (int i = 0; i < 2; i++)
	{
		const bool is_there = i < static_cast<int>(gLamps.size());
		place(at[i], is_there ? gLamps[i].origin : Vector(0, 0, 0), is_there ? gLamps[i].reach : 0.001f);
		place(ways[i], is_there ? gLamps[i].ahead : Vector(1, 0, 0), is_there ? gLamps[i].cone : 0.9f);
	}

	for (const auto spot : s_seen)
	{
		const Vector up = fabsf(spot->normal.z) > 0.7f ? Vector(1, 0, 0) : Vector(0, 0, 1);
		const Vector right = CrossProduct(up, spot->normal).Normalize(), top = CrossProduct(spot->normal, right);
		const Vector middle = spot->at + spot->normal * 0.6f;

		three("normal", spot->normal);
		three("middle", middle);
		const float age = (gTime - spot->born) / Dry;
		gl.Uniform1f(gl.GetUniformLocation(program, "amount"), std::clamp(gOn->value, 0.0f, 2.0f) * std::clamp((1.0f - age) * 2.0f, 0.0f, 1.0f));

		draw.Begin(GL_QUADS);
		for (const auto [x, y] : { std::pair(-1, -1), std::pair(1, -1), std::pair(1, 1), std::pair(-1, 1) })
		{
			const Vector corner = middle + right * (x * Size) + top * (y * Size);
			draw.Vertex3f(corner.x, corner.y, corner.z);
		}
		draw.End();
	}

	gl.UseProgram(0);
	gl.BlendEquation(0x8006); // GL_FUNC_ADD
	draw.PopAttrib();
}
