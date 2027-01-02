#include "picture_internal.hpp"
#include "materials.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "common/settings.hpp"
#include "utils/file_utils.hpp"
#include "utils/gfx.hpp"

using namespace Picture;

//
// The game lets all walls shine in the same way. It does know what they are made of, for
// the sound of steps, so tiles and glass get a small sharp light here, metal a wide one,
// and cloth, earth and plaster hardly any. The light itself is drawn in speed/wall_batches.cpp.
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
			std::ifstream file(U::File::InMod("sound\\materials.txt"));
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
uniform vec4 right, up, back; // The camera, and where it is
uniform vec4 lamp_at[2], lamp_way[2]; // With the reach, and the cone
uniform vec4 others[8]; // Stains beside this one. 1: comes later, 0: earlier, -1: none
uniform float amount, size, age, lit; // Age from 0 to 1, and how much light is there

// Each corner of a box has its own number. All eight at once, as most of it is the same for two
float noise(vec3 p)
{
	vec3 i = floor(p), f = fract(p), a = fract(i * 0.3183 + 0.1) * 17.0, b = fract((i + 1.0) * 0.3183 + 0.1) * 17.0;
	f = f * f * (3.0 - 2.0 * f);
	vec4 both = vec4(a.x, b.x, a.x, b.x) * vec4(a.y, a.y, b.y, b.y), sum = vec4(a.x, b.x, a.x, b.x) + vec4(a.y, a.y, b.y, b.y);
	vec4 h = mix(fract(both * a.z * (sum + a.z)), fract(both * b.z * (sum + b.z)), f.z);
	vec2 v = mix(h.xy, h.zw, f.y);
	return mix(v.x, v.y, f.x);
}

// What is in the picture where the way goes, and if nothing is, what was seen there before
vec3 mirror(vec3 way)
{
	float t = 3.0 * (0.8 + 0.4 * grid(gl_FragCoord.xy));
	for (int i = 0; i < 13; i++, t *= 1.42)
	{
		vec3 p = world + way * t - vec3(right.w, up.w, back.w);
		float z = -dot(p, back.xyz);
		vec2 at = vec2(dot(p, right.xyz), dot(p, up.xyz)) * lens.xy / max(z, 1.0) * 0.5 + 0.5;
		if (z < 2.0 || at.x < 0.0 || at.y < 0.0 || at.x > 1.0 || at.y > 1.0) break;
		float behind = z - small_far(at);
		if (behind > 0.0 && behind < 4.0 + t * 0.45)
		{
			vec2 rim = min(at, 1.0 - at);
			return mix(look_around(way).rgb, texture2D(scene, at).rgb, smoothstep(0.0, 0.06, min(rim.x, rim.y)));
		}
	}
	return look_around(way).rgb;
}

float red(vec3 c)
{
	float other = max(c.g, c.b);
	return smoothstep(1.5, 2.6, c.r / max(other, 0.008)) * smoothstep(0.012, 0.05, c.r);
}
float red(vec2 at) { return red(texture2D(scene, at).rgb); }
float black(vec3 c) { return 1.0 - smoothstep(0.02, 0.06, dot(c, vec3(0.4))); }
float cover(vec2 at) { vec3 c = texture2D(scene, at).rgb; return max(red(c), black(c)); }

void main()
{
	vec2 at = screen.xy / screen.w * 0.5 + 0.5;
	float own = length(world - middle), edge = (1.0 - smoothstep(size * 0.75, size, own)) * amount;
	if (edge < 0.002) discard;

	// Each point belongs to one stain: the last one that it is well inside of, or else the closest
	for (int i = 0; i < 8; i++)
	{
		if (others[i].w < 0.0) break;
		float apart = length(world - others[i].xyz);
		if (apart < size * 0.74 ? others[i].w > 0.5 || own >= size * 0.74 : apart < own) discard;
	}

	vec3 color = texture2D(scene, at).rgb;
	float there = red(color), dark = black(color);
	if (there + dark < 0.05) discard;

	// A film of blood lies flat, only its edge is round. A stain is as thick as there is blood
	// around, measured in the world and not in pixels, so it looks the same from everywhere.
	vec3 look = eye - world;
	float away = length(look);
	look /= away;
	vec2 near_ = clamp(0.35 * lens.xy * 0.5 / away, frame.xy, frame.xy * 9.0), wide_ = near_ * 3.2;
	vec2 x = vec2(near_.x, 0.0), y = vec2(0.0, near_.y);
	float corners = (red(at + wide_) + red(at - wide_) + red(at + vec2(wide_.x, -wide_.y)) + red(at + vec2(-wide_.x, wide_.y))) * 0.25;
	float close = (red(at + near_) + red(at - near_)) * 0.5;
	// Only a dark place without any blood around. Most of a forest at night is
	if (there < 0.05 && max(corners, close) <= 0.10) discard;
	// Where a lot of it lies it is nearly black, only what is around tells that it is blood
	there = max(there, dark * smoothstep(0.10, 0.35, max(corners, close)));
	// From two distances, or every pixel of the stain would be a hill
	float e = cover(at + x) + cover(at + x * 2.4), w = cover(at - x) + cover(at - x * 2.4);
	float t = cover(at + y) + cover(at + y * 2.4), b = cover(at - y) + cover(at - y * 2.4);
	there = max(there, smoothstep(0.62, 0.85, (e + w + t + b) / 8.0) * smoothstep(0.15, 0.4, max(corners, close))); // No holes in it
	if (there < 0.05) discard;
	float thick = (there + e + w + t + b) / 9.0 * mix(0.75, 1.0, corners);
	vec3 side = normalize(dFdx(world)), top = normalize(dFdy(world));
	vec3 wave = vec3(noise(world * 0.21), noise(world * 0.21 + 31.0), noise(world * 0.21 + 67.0)) - 0.5;
	vec3 n = normalize(normal - (side * (e - w) + top * (t - b)) * 0.22 + wave * 0.16);

	// The thin edges dry first, from outside to inside, and lose their shine
	float spots = noise(world * 0.9) * 0.3;
	float wet = 1.0 - smoothstep(thick - 0.15, thick + 0.35, age * 1.35 + spots - 0.3);

	float sharp = 0.0, wide = 0.0;
	for (int i = 0; i < 2; i++)
	{
		vec3 way = lamp_at[i].xyz - world;
		float far = length(way);
		way /= max(far, 0.01);
		float light = max(1.0 - far / lamp_at[i].w, 0.0) * smoothstep(lamp_way[i].w, mix(lamp_way[i].w, 1.0, 0.4), -dot(way, lamp_way[i].xyz)) * step(0.0, dot(way, normal));
		float h = max(dot(n, normalize(way + look)), 0.0);
		sharp += light * pow(h, 420.0);
		wide += light * pow(h, 38.0);
	}

	// Wet blood is darker and deeper red, the more of it the darker, with a dark rim where it
	// has dried. What is around mirrors in it, most of all from the side.
	float rim = 4.0 * there * (1.0 - there);
	color *= mix(vec3(1.0), vec3(0.95, 0.60, 0.58) * (1.0 - 0.15 * thick), wet);
	color *= 1.0 - 0.25 * rim * (1.0 - 0.5 * wet);
	color = mix(color, color * vec3(0.78, 0.86, 0.80), 1.0 - wet); // Brown when it is dry
	float grazing = 0.17 + 0.83 * pow(1.0 - max(dot(n, look), 0.0), 2.2);
	float shiny = wet * smoothstep(0.35, 0.85, thick);
	if (shiny > 0.003)
	{
		vec3 mirrored = mirror(reflect(-look, n));
		mirrored *= 2.0 * smoothstep(0.05, 0.34, dot(mirrored, vec3(0.3, 0.59, 0.11))); // Only what is bright is seen in it
		// Most rooms are too dark for that. Soft patches of light from above then make it look wet, bent
		// by its surface: they glide over it as one walks by
		vec3 back_ = reflect(-look, n);
		float soft = smoothstep(0.60, 0.88, noise(back_ * 5.0 + 5.0)) + 0.7 * smoothstep(0.70, 0.80, noise(back_ * 13.0 + 9.0));
		mirrored = max(mirrored * grazing, vec3(1.0, 0.95, 0.92) * lit * soft * (0.26 + 1.1 * grazing));
		color += shiny * (mirrored + vec3(0.85, 0.78, 0.74) * min(sharp, 1.0) + vec3(0.10, 0.018, 0.014) * wide);
	}

	gl_FragColor = vec4(color, there * edge);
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

int Shine::CountBlood() { return static_cast<int>(gSpots.size()); }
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
		gProgram = MakeProgram("wet blood", c_corner, (std::string(c_look_around) + c_blood).c_str());
		has_failed = !gProgram;
	}
	return gProgram != 0;
}

// Of the square that it is drawn with, one after the other
static void CornersOf(const Spot_t &spot, Vector (&corners)[4])
{
	const Vector up = fabsf(spot.normal.z) > 0.7f ? Vector(1, 0, 0) : Vector(0, 0, 1);
	const Vector right = CrossProduct(up, spot.normal).Normalize(), top = CrossProduct(spot.normal, right);
	const Vector middle = spot.at + spot.normal * 0.6f;
	constexpr int SIDES[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
	for (int i = 0; i < 4; i++)
		corners[i] = middle + right * (SIDES[i][0] * Size) + top * (SIDES[i][1] * Size);
}

// The stains only look at the picture close by. What they mirror may be one frame old.
using Part_t = int[4];
static const Part_t &WhereOnScreen(const std::vector<const Spot_t *> &seen, const View_t &view)
{
	static Part_t part;
	float m[16], low[2] = { 1.0f, 1.0f }, high[2] = { 0.0f, 0.0f };
	gl.GetFloatv(GL_MODELVIEW_MATRIX, m);
	for (const auto *spot : seen)
	{
		Vector corners[4], eyes[4];
		CornersOf(*spot, corners);
		for (int i = 0; i < 4; i++)
			for (int k = 0; k < 3; k++)
				(&eyes[i].x)[k] = m[k] * corners[i].x + m[k + 4] * corners[i].y + m[k + 8] * corners[i].z + m[k + 12];

		// What is behind the eyes has no place on the screen, so the sides end just before them
		const auto add = [&](const Vector &p)
		{
			for (int i = 0; i < 2; i++)
			{
				const float at = 0.5f - 0.5f * view.projection[i] * (i ? p.y : p.x) / p.z;
				low[i] = min(low[i], at);
				high[i] = max(high[i], at);
			}
		};
		constexpr float FRONT = -3.0f;
		for (int i = 0; i < 4; i++)
		{
			const Vector &a = eyes[i], &b = eyes[(i + 1) % 4];
			if (a.z <= FRONT)
				add(a);
			if ((a.z <= FRONT) != (b.z <= FRONT))
				add(a + (b - a) * ((FRONT - a.z) / (b.z - a.z)));
		}
	}

	constexpr int ROOM = 34; // As far as the shader looks around, in pixels
	for (int i = 0; i < 2; i++)
	{
		part[i] = static_cast<int>(std::clamp(low[i], 0.0f, 1.0f) * view.box[2 + i]) - ROOM;
		part[i + 2] = static_cast<int>(std::clamp(high[i], 0.0f, 1.0f) * view.box[2 + i]) + ROOM;
	}
	return part;
}

void Shine::DrawBlood()
{
	if (gSpots.empty() || !IsOn() || !U::Gfx::IsReady() || !HasGl())
		return;

	// Usually none is in the picture, and then nothing has to be copied
	static std::vector<const Spot_t *> s_seen;
	s_seen.clear();
	for (const auto &spot : gSpots)
	{
		const Vector way = spot.at - gView;
		const float distance = way.Length();
		if (distance > 520.0f || DotProduct(way, gAhead) < distance * 0.3f - Size || DotProduct(way, spot.normal) > 0.0f)
			continue;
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
	PreparePart(view, WhereOnScreen(s_seen, view));
	Prepare(COPY_DEPTH, view);
	PaintAround(view);
	if (!ReadyDistances(view))
	{
		draw.PopAttrib();
		return;
	}
	Bind(1, COPY_DEPTH);
	Bind(0, COPY_COLOR);

	draw.Enable(GL_DEPTH_TEST);
	draw.DepthFunc(GL_LEQUAL);
	draw.DepthMask(GL_FALSE);
	draw.Disable(GL_CULL_FACE);
	draw.Disable(GL_ALPHA_TEST);
	draw.Disable(GL_FOG);
	draw.Enable(GL_BLEND);
	// Each gives the whole color, not only what is added: so two on each other are not brighter
	draw.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	gl.UseProgram(program);
	SetView(program, view);
	BindAround(program);
	SendCamera(program);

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

	const auto how_much = [&](const Spot_t &spot) { return std::clamp(gOn->value, 0.0f, 1.0f) * std::clamp((1.0f - (gTime - spot.born) / Dry) * 4.0f, 0.0f, 1.0f); };
	static std::vector<std::pair<float, size_t>> s_others;
	for (size_t n = 0; n < s_seen.size(); n++)
	{
		const auto spot = s_seen[n];
		const Vector middle = spot->at + spot->normal * 0.6f;

		three("normal", spot->normal);
		three("middle", middle);

		// Where a wall was hit many times, each pixel was made up to ten times
		constexpr size_t MOST = 8;
		s_others.clear();
		for (size_t k = 0; k < s_seen.size(); k++)
			if (const float apart = (s_seen[k]->at - spot->at).Length(); k != n && apart < Size * 2.0f && DotProduct(s_seen[k]->normal, spot->normal) > 0.99f && how_much(*s_seen[k]) > 0.99f)
				s_others.push_back({ apart, k });
		std::ranges::sort(s_others);
		float others[MOST][4] = {};
		for (size_t k = 0; k < MOST; k++)
		{
			others[k][3] = -1.0f;
			if (k >= s_others.size())
				break;
			const auto &other = *s_seen[s_others[k].second];
			const Vector at = other.at + other.normal * 0.6f;
			const float four[] = { at.x, at.y, at.z, s_others[k].second > n ? 1.0f : 0.0f };
			std::copy_n(four, 4, others[k]);
		}
		gl.Uniform4fv(gl.GetUniformLocation(program, "others"), MOST, others[0]);

		const float age = (gTime - spot->born) / Dry;
		gl.Uniform1f(gl.GetUniformLocation(program, "amount"), how_much(*spot));
		gl.Uniform1f(gl.GetUniformLocation(program, "age"), std::clamp(age, 0.0f, 1.0f));
		float light[3] = { 60.0f, 60.0f, 60.0f };
		Vector above = spot->at + spot->normal * 4.0f;
		G::Engine.pTriAPI->LightAtPoint(above, light);
		gl.Uniform1f(gl.GetUniformLocation(program, "lit"), std::clamp((light[0] + light[1] + light[2]) / 765.0f, 0.03f, 0.8f));

		draw.Begin(GL_QUADS);
		Vector corners[4];
		CornersOf(*spot, corners);
		for (const auto &corner : corners)
			draw.Vertex3f(corner.x, corner.y, corner.z);
		draw.End();
	}

	gl.UseProgram(0);
	draw.PopAttrib();
}
