#include "light_shafts.hpp"
#include "fire_light.hpp"
#include "picture_internal.hpp"
#include "auto_quality.hpp"

#include "common/settings.hpp"
#include "utils/gfx.hpp"

#include <com_model.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

using namespace Picture;

//
// Light that is seen in the air: the beam of the flashlight, the cones below street lamps,
// the glow around a fire. And the fog, which takes that light on. All of it is drawn at
// half the size into one picture, and put over the game at once.
//
// The lamps are those that the map was lit with. What stands in their way is found out
// once for each of them, with 32 x 32 looks into the world, so that a beam ends at a table
// and not in the room below.
//

namespace
{
	constexpr int MAP = 32; // Points on each side of what a lamp sees
	constexpr size_t MOST = 10; // Lamps at the same time
	constexpr GLuint FIRST_MAP = 0x4D580000;

	cvar_t *gShafts, *gFog;
	const int *gStyles; // How bright each lightstyle is right now, 264 is normal

	struct MapLamp_t
	{
		Vector origin, ahead, right, up;
		Vector color;
		float inner, outer, reach; // Cosines of the cone
		int style;

		int looked = 0; // Rows of its map that are done
		std::unique_ptr<std::array<WORD, MAP * MAP>> sight;
		GLuint texture = 0;

		float strength = 0.0f; // Fades in and out
		bool is_wanted = false, is_open = true;
	};

	std::vector<MapLamp_t> gLamps;
	const void *gWorld;
	std::string gMap;
	GLuint gTextures;

	struct Beam_t
	{
		Vector origin, ahead, right, up, color;
		float inner, outer, reach, core;
		const MapLamp_t *lamp; // Has a map of what it sees
	};

	std::vector<Beam_t> gBeams; // Of this frame

	float gTime, gStep;
	Vector gEyes;

	// Fog
	float gOutside, gGround, gMist;
	Vector gAir;
	size_t gSkyLook;
	int gSkyHits;

	bool IsSky(const Vector &from, const Vector &to)
	{
		pmtrace_t hit = {};
		G::Engine.pEventAPI->EV_SetTraceHull(2);
		G::Engine.pEventAPI->EV_PlayerTrace(const_cast<Vector &>(from), const_cast<Vector &>(to), PM_WORLD_ONLY, -1, &hit);
		const Vector before = Vector(hit.endpos) - (to - from).Normalize() * 2.0f;
		return !hit.startsolid && (hit.fraction >= 1.0f || G::Engine.PM_PointContents(const_cast<Vector &>(before), nullptr) == CONTENTS_SKY);
	}

	float Way(const Vector &from, const Vector &to)
	{
		pmtrace_t hit = {};
		G::Engine.pEventAPI->EV_SetTraceHull(2);
		G::Engine.pEventAPI->EV_PlayerTrace(const_cast<Vector &>(from), const_cast<Vector &>(to), PM_WORLD_ONLY, -1, &hit);
		return hit.startsolid ? 0.0f : hit.fraction;
	}

	//
	// The lamps of the map
	//
	using Keys_t = std::unordered_map<std::string, std::string>;

	bool Read(const char *&text, Keys_t &keys)
	{
		keys.clear();
		text = strchr(text, '{');
		if (!text)
			return false;

		std::string words[2];
		for (int word = 0; *++text && *text != '}';)
		{
			if (*text != '"')
				continue;
			const char *end = strchr(text + 1, '"');
			if (!end)
				return false;
			words[word].assign(text + 1, end);
			text = end;
			if (word ^= 1; !word)
				keys[words[0]] = words[1];
		}
		return *text == '}';
	}

	Vector Numbers(const std::string &text, float *last = nullptr)
	{
		float v[4] = { 0.0f, 0.0f, 0.0f, 200.0f };
		const int count = sscanf_s(text.c_str(), "%f %f %f %f", &v[0], &v[1], &v[2], &v[3]);
		if (count == 1)
			v[1] = v[2] = v[0];
		if (last)
			*last = v[3];
		return Vector(v[0], v[1], v[2]);
	}

	void LoadLamps(const model_t *world)
	{
		gLamps.clear();
		if (!world || !world->entities)
			return;

		std::vector<Vector> glows;
		Keys_t keys;
		for (const char *text = world->entities; Read(text, keys);)
		{
			const auto &name = keys["classname"], &model = keys["model"];
			if ((name == "env_sprite" || name == "env_glow") && (model.find("glow") != std::string::npos || model.find("fog") != std::string::npos))
				glows.push_back(Numbers(keys["origin"]));
			if (name != "light_spot" || gLamps.size() >= 400)
				continue;

			MapLamp_t lamp = {};
			float power = 200.0f;
			lamp.origin = Numbers(keys["origin"]);
			lamp.color = Numbers(keys["_light"], &power);

			Vector angles = Numbers(keys["angles"]);
			angles.x = keys.contains("pitch") ? static_cast<float>(-atof(keys["pitch"].c_str())) : 90.0f;
			G::Engine.pfnAngleVectors(angles, lamp.ahead, lamp.right, lamp.up);

			const float inner = static_cast<float>(atof(keys["_cone"].c_str())), outer = static_cast<float>(atof(keys["_cone2"].c_str()));
			const float wide = std::clamp(max(outer, inner > 0.0f ? inner : 10.0f), 8.0f, 72.0f);
			lamp.outer = cosf(wide * 0.01745f);
			lamp.inner = cosf(min(inner > 0.0f ? inner : 10.0f, wide * 0.75f) * 0.5f * 0.01745f);
			lamp.style = atoi(keys["style"].c_str());

			// The color of the lamp, and only a little of how strong the map wants it
			const float high = max(lamp.color.x, max(lamp.color.y, lamp.color.z));
			if (high < 1.0f || power < 1.0f)
				continue;
			const float bright = min(1.0f, high / 160.0f) * min(1.3f, sqrtf(power / 200.0f));
			lamp.color = lamp.color * ((0.35f + 0.65f * bright) / high);
			lamp.reach = 300.0f;
			gLamps.push_back(std::move(lamp));
		}

		// Some of them have no lamp at all, and only make a room brighter. A beam out of
		// nothing would look wrong.
		std::erase_if(gLamps, [&](const MapLamp_t &lamp)
			{
				for (const auto &glow : glows)
					if ((glow - lamp.origin).Length() < 80.0f)
						return false;
				return Way(lamp.origin, lamp.origin - lamp.ahead * 48.0f) >= 1.0f;
			});
	}

	// What a lamp can see, a few rows per frame
	void Look(MapLamp_t &lamp)
	{
		if (!lamp.sight)
			lamp.sight = std::make_unique<std::array<WORD, MAP * MAP>>();

		const float wide = sqrtf(1.0f - lamp.outer * lamp.outer) / lamp.outer;
		for (int rows = 0; rows < 6 && lamp.looked < MAP; rows++, lamp.looked++)
			for (int x = 0; x < MAP; x++)
			{
				const float u = ((x + 0.5f) / MAP * 2.0f - 1.0f) * wide, v = ((lamp.looked + 0.5f) / MAP * 2.0f - 1.0f) * wide;
				const Vector way = (lamp.ahead + lamp.right * u + lamp.up * v).Normalize();

				// Many are inside of their own housing.
				float start = 2.0f, part = 0.0f;
				for (; start <= 26.0f && part <= 0.0f; start += 8.0f)
					part = Way(lamp.origin + way * start, lamp.origin + way * lamp.reach);
				start -= 8.0f;
				const float length = part > 0.0f ? start + part * (lamp.reach - start) : 0.0f;
				(*lamp.sight)[lamp.looked * MAP + x] = static_cast<WORD>(min(1.0f, length / lamp.reach) * 65535.0f);
			}
	}

	void Upload(MapLamp_t &lamp)
	{
		const auto &draw = U::Gfx::gl;
		lamp.texture = FIRST_MAP + gTextures++ % 512;
		draw.BindTexture(GL_TEXTURE_2D, lamp.texture);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
		draw.TexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE16, MAP, MAP, 0, GL_LUMINANCE, GL_UNSIGNED_SHORT, lamp.sight->data());
		lamp.sight.reset();
	}

	void ChooseLamps(const Vector &ahead)
	{
		static size_t next;
		std::vector<std::pair<float, MapLamp_t *>> order;

		for (auto &lamp : gLamps)
		{
			lamp.is_wanted = false;
			const Vector middle = lamp.origin + lamp.ahead * (lamp.reach * 0.5f), way = middle - gEyes;
			const float distance = way.Length();
			if (distance < 1800.0f && (distance < 260.0f || DotProduct(way, ahead) > -160.0f))
				order.push_back({ distance * (lamp.is_open ? 1.0f : 4.0f), &lamp });
		}
		std::sort(order.begin(), order.end(), [](const auto &a, const auto &b) { return a.first < b.first; });

		// Those behind walls make room for others.
		if (!order.empty())
		{
			for (int i = 0; i < 2; i++)
			{
				auto &lamp = *order[next++ % min(order.size(), MOST * 3)].second;
				lamp.is_open = Way(gEyes, lamp.origin + lamp.ahead * 24.0f) >= 0.97f || Way(gEyes, lamp.origin + lamp.ahead * 110.0f) >= 0.97f;
			}
		}

		for (size_t i = 0; i < order.size() && i < MOST; i++)
			order[i].second->is_wanted = order[i].first < 1800.0f;

		bool has_looked = false;
		for (auto &lamp : gLamps)
		{
			if (lamp.is_wanted && lamp.looked < MAP)
			{
				if (!has_looked)
					Look(lamp);
				has_looked = true;
				continue;
			}
			lamp.strength = std::clamp(lamp.strength + (lamp.is_wanted ? gStep : -gStep) * 3.0f, 0.0f, 1.0f);
		}
	}

	void UpdateFog()
	{
		// Is there a sky over Simon?
		constexpr int LOOKS = 16;
		const float turn = gSkyLook * 2.39996f, lean = 0.75f * sqrtf((gSkyLook % LOOKS + 0.5f) / LOOKS);
		gSkyHits += IsSky(gEyes, gEyes + Vector(cosf(turn) * lean, sinf(turn) * lean, 1.0f - lean * 0.6f) * 6000.0f);
		if (++gSkyLook % LOOKS == 0)
		{
			gOutside += (gSkyHits / static_cast<float>(LOOKS) - gOutside) * (gSkyLook == LOOKS ? 1.0f : 0.2f);
			gSkyHits = 0;
		}

		// How bright it is here
		float light[3] = {};
		Vector here = gEyes;
		G::Engine.pTriAPI->LightAtPoint(here, light);
		const float scale = max(light[0], max(light[1], light[2])) > 1.0f ? 1.0f / 255.0f : 1.0f;
		gAir = gAir + (Vector(light[0], light[1], light[2]) * scale - gAir) * min(1.0f, gStep);

		const Vector down = gEyes - Vector(0.0f, 0.0f, 400.0f);
		const float ground = gEyes.z - Way(gEyes, down) * 400.0f;
		gGround = fabsf(ground - gGround) > 500.0f ? ground : gGround + (ground - gGround) * min(1.0f, gStep * 1.5f);
	}
}

void Picture::RegisterAir()
{
	gShafts = Settings::Register("smn_light_shafts", "1");
	gFog = Settings::Register("smn_better_fog", "1");
	G::Engine.pfnAddCommand("smn_lights", [] { Air::Print(); Flames::Print(); });
}

bool Air::HasBeams()
{
	return gShafts && gShafts->value > 0.0f;
}

void Air::Add(const Vector &origin, const Vector &color, float reach, float core)
{
	if (gBeams.size() < 32)
		gBeams.push_back({ origin, Vector(1, 0, 0), Vector(0, 1, 0), Vector(0, 0, 1), color, -2.0f, -2.0f, reach, core, nullptr });
}

void Air::AddBeam(const Vector &origin, const Vector &angles, const Vector &color, float degrees, float reach)
{
	Beam_t beam = {};
	Vector turned = angles;
	G::Engine.pfnAngleVectors(turned, beam.ahead, beam.right, beam.up);
	beam.origin = origin;
	beam.color = color;
	beam.inner = cosf(degrees * 0.12f * 0.01745f);
	beam.outer = cosf(degrees * 0.5f * 0.01745f);
	beam.reach = reach;
	beam.core = 90.0f;
	gBeams.push_back(beam);
}

// How much of a lamp of the map is replaced by a beam, so that the flat pictures that the
// game has for it can step back
float Air::Covers(const Vector &origin)
{
	float most = 0.0f;
	if (HasBeams())
		for (const auto &lamp : gLamps)
			if (lamp.strength > most && lamp.texture && (lamp.origin - origin).Length() < 110.0f)
				most = lamp.strength;
	return most;
}

void Air::Frame(const ref_params_s *view)
{
	gBeams.clear();
	gStep = std::clamp(view->frametime, 0.0f, 0.1f);
	gTime = view->time;
	gEyes = Vector(view->vieworg[0], view->vieworg[1], view->vieworg[2]);

	const auto world = G::Engine.GetEntityByIndex(0);
	const char *map = G::Engine.pfnGetLevelName();
	if (!world || !world->model || !map)
		return;

	if (gWorld != world->model || gMap != map)
	{
		gWorld = world->model;
		gMap = map;
		gSkyLook = gSkyHits = 0;
		gOutside = 0.0f;
		LoadLamps(world->model);
	}

	if (HasBeams() || gFog->value > 0.0f)
		ChooseLamps(Vector(view->forward[0], view->forward[1], view->forward[2]));
	if (gFog->value > 0.0f)
		UpdateFog();
}

namespace
{
	const char *c_place = R"(
varying vec2 uv;
uniform vec4 part; // The part of the picture that the light can reach
void main() { uv = mix(part.xy, part.zw, gl_Vertex.xy); gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0); }
)";

	const char *c_beam = R"(
varying vec2 uv;
uniform sampler2D sight;
uniform vec4 lamp, ahead, right, up, color, eye, across, upward, back;
uniform float steps; // 14, or fewer to save time
// Everything as seen from the eyes. Place, reach. Direction, cosine of the outer cone. The
// inner one. Size of the core. Color, 1 with a map of what it sees.

float dust(vec3 p)
{
	return 0.72 + 0.28 * sin(p.x * 0.045 + sin(p.y * 0.031 + eye.w * 0.35) * 2.0) * sin(p.y * 0.038 - eye.w * 0.22 + sin(p.z * 0.052) * 2.0) + 0.16 * sin(p.z * 0.11 - eye.w * 0.5 + p.x * 0.07);
}

void main()
{
	vec3 way = normalize(place(uv, 1.0));
	float seen = small_far(uv) / -way.z, last = seen, first = 4.0;

	// Little air is in front of a wall close by. With all of the light there, the beams looked
	// like bright patches and shadows on the wall that slid along while walking.
	float share = smoothstep(90.0, 480.0, seen);
	if (share <= 0.0) discard;

	// The part of the way that is inside of the reach
	vec3 o = -lamp.xyz;
	float b = dot(o, way), c = dot(o, o) - lamp.w * lamp.w, root = b * b - c;
	if (root <= 0.0) discard;
	root = sqrt(root);
	first = max(first, -b - root);
	last = min(last, -b + root);

	// And inside of the cone
	if (ahead.w > 0.05)
	{
		float cc = ahead.w * ahead.w, dv = dot(way, ahead.xyz), co = dot(o, ahead.xyz);
		float qa = dv * dv - cc, qb = dv * co - b * cc, qc = co * co - dot(o, o) * cc, q = qb * qb - qa * qc;
		if (q <= 0.0) { if (qa < 0.0) discard; }
		else if (abs(qa) > 0.00001)
		{
			q = sqrt(q);
			float t1 = (-qb - q) / qa, t2 = (-qb + q) / qa;
			float low = min(t1, t2), high = max(t1, t2);
			if (qa < 0.0)
			{
				if (co + dv * (low + high) * 0.5 < 0.0) discard;
				first = max(first, low);
				last = min(last, high);
			}
			else if (dv > 0.0) first = max(first, high);
			else last = min(last, low);
		}
	}
	if (last <= first) discard;

	float size = (last - first) / steps, t = first + size * grid(gl_FragCoord.xy), sum = 0.0;
	for (int i = 0; i < 14; i++, t += size)
	{
		if (float(i) >= steps) break;
		vec3 p = way * t - lamp.xyz;
		float r = length(p), a = dot(p, ahead.xyz) / max(r, 0.01);
		float light = 1.0 - r / lamp.w;
		light *= light / (1.0 + r * r / (up.w * up.w));
		if (ahead.w > -1.0) light *= smoothstep(ahead.w, right.w, a);

		if (color.w > 0.5)
		{
			vec2 s = vec2(dot(p, right.xyz), dot(p, up.xyz)) / (max(a * r, 0.01) * sqrt(1.0 - ahead.w * ahead.w) / ahead.w) * 0.5 + 0.5;
			light *= clamp((texture2D(sight, s).r * lamp.w - r) / 14.0 + 1.0, 0.0, 1.0);
		}

		// Right in front of the eyes it would be a white wall.
		light *= clamp((t - 6.0) / 60.0, 0.0, 1.0);
		vec3 v = way * t;
		sum += light * dust(eye.xyz + vec3(dot(v, across.xyz), dot(v, upward.xyz), dot(v, back.xyz)));
	}

	// Dust sends more light on than back.
	float g = dot(way, normalize(lamp.xyz - way * min(last, max(first, -b))));
	gl_FragColor = vec4(color.rgb * (sum * share * size * 0.0062 * (0.85 + 0.6 * max(g, 0.0))), 0.0);
}
)";

	const char *c_mist = R"(
varying vec2 uv;
uniform vec4 eye, across, upward, back, color, layer; // Density, height of the ground below the eyes, how high it goes, how far it is seen

float billow(vec3 p)
{
	float a = sin(p.x * 0.011 + eye.w * 0.11 + sin(p.y * 0.008) * 1.7) * sin(p.y * 0.013 - eye.w * 0.07 + sin(p.x * 0.006 + 1.3) * 2.1);
	float b = sin(p.x * 0.029 - eye.w * 0.16 + p.z * 0.02) * sin(p.y * 0.033 + eye.w * 0.13 + sin(p.x * 0.017) * 1.4);
	return 1.0 + 0.42 * a + 0.24 * b;
}

void main()
{
	vec3 seen = normalize(place(uv, 1.0));
	float last = min(small_far(uv) / -seen.z, layer.w);
	vec3 way = vec3(dot(seen, across.xyz), dot(seen, upward.xyz), dot(seen, back.xyz));

	// All that is between here and there, thinner with every step up
	float fall = way.z / layer.z, amount = layer.x * exp(-layer.y / layer.z);
	amount *= abs(fall * last) < 0.001 ? last : (1.0 - exp(-clamp(fall * last, -8.0, 40.0))) / fall;

	float shape = 0.0, at = last * (0.1 + 0.2 * grid(gl_FragCoord.xy));
	for (int i = 0; i < 4; i++, at += last * 0.22)
		shape += billow(eye.xyz + way * min(at, 900.0));

	float thick = 1.0 - exp(-amount * shape * 0.25);
	thick = min(thick, 0.85);
	gl_FragColor = vec4(color.rgb * thick, thick);
}
)";

	// In the size of the air. The grid repeats after four points, so their mean has no
	// pattern. Points of another distance would let the light shine over edges.
	const char *c_calm = R"(
varying vec2 uv;
uniform vec2 texel;
void main()
{
	float z = small_far(uv), weights = 0.0001;
	vec4 sum = vec4(0.0);
	for (int y = 0; y < 4; y++)
		for (int x = 0; x < 4; x++)
		{
			vec2 p = uv + (vec2(float(x), float(y)) - 1.5) * texel;
			float weight = 0.002 + max(1.0 - abs(small_far(p) - z) / (6.0 + z * 0.06), 0.0);
			sum += texture2D(scene, p) * weight;
			weights += weight;
		}
	gl_FragColor = sum / weights;
}
)";

	// Four times the points in the full size was the most expensive part of the picture. Now
	// each pixel only takes the four around it, and of these the ones as far away as itself.
	const char *c_over = R"(
varying vec2 uv;
uniform vec2 texel;
void main()
{
	float z = far_at(uv), weights = 0.0001;
	vec2 at = uv / texel - 0.5, part = fract(at), first = (floor(at) + 0.5) * texel;
	vec4 sum = vec4(0.0);
	for (int i = 0; i < 4; i++)
	{
		vec2 side = vec2(i == 1 || i == 3 ? 1.0 : 0.0, i > 1 ? 1.0 : 0.0), p = first + side * texel, share = mix(1.0 - part, part, side);
		float weight = (share.x * share.y + 0.01) * (0.002 + max(1.0 - abs(small_far(p) - z) / (6.0 + z * 0.06), 0.0));
		sum += texture2D(scene, p) * weight;
		weights += weight;
	}
	sum /= weights;
	sum.rgb = sum.rgb / (1.0 + max(sum.r, max(sum.g, sum.b)) * 1.1);
	gl_FragColor = vec4(sum.rgb + (grid(gl_FragCoord.xy + 17.0) - 0.5) / 255.0, sum.a);
}
)";

	struct Turn_t
	{
		float m[16];

		Vector Place(const Vector &p) const
		{
			return Vector(m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12], m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13], m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]);
		}

		Vector Way(const Vector &p) const
		{
			return Vector(m[0] * p.x + m[4] * p.y + m[8] * p.z, m[1] * p.x + m[5] * p.y + m[9] * p.z, m[2] * p.x + m[6] * p.y + m[10] * p.z);
		}
	};

	void Send(GLuint program, const char *name, const Vector &v, float w)
	{
		const float values[] = { v.x, v.y, v.z, w };
		gl.Uniform4fv(gl.GetUniformLocation(program, name), 1, values);
	}

	// Around what can be lit, so that small lights cost little. False if it is out of sight.
	bool FindPart(const Beam_t &beam, const Turn_t &turn, const View_t &view, float *part)
	{
		part[0] = part[1] = 0.0f;
		part[2] = part[3] = 1.0f;

		// A ball around the cone
		Vector middle = beam.origin;
		float radius = beam.reach;
		if (beam.outer > 0.3f)
		{
			const float half = beam.reach * 0.5f, side = beam.reach * sqrtf(1.0f - beam.outer * beam.outer);
			middle = beam.origin + beam.ahead * half;
			radius = sqrtf(half * half + side * side);
		}

		const Vector p = turn.Place(middle);
		const float depth = -p.z;
		if (depth < -radius)
			return false;
		if (depth < radius * 1.05f + 8.0f)
			return true;

		const float closest = depth - radius;
		for (int i = 0; i < 2; i++)
		{
			const float at = (i ? p.y : p.x) * view.projection[i], size = radius * view.projection[i];
			const float low = min((at - size) / closest, (at - size) / (depth + radius)), high = max((at + size) / closest, (at + size) / (depth + radius));
			part[i] = std::clamp(low * 0.5f + 0.5f, 0.0f, 1.0f);
			part[i + 2] = std::clamp(high * 0.5f + 0.5f, 0.0f, 1.0f);
		}
		return part[2] > part[0] && part[3] > part[1];
	}
}

bool Picture::NeedsDepth()
{
	return gShafts && (gShafts->value > 0.0f || gFog->value > 0.0f);
}

void Picture::DrawAir()
{
	static GLuint beams, mist, calm, over;
	static bool has_failed;

	if (has_failed || !gShafts || !U::Gfx::IsReady() || !HasGl())
		return;

	// In the fog of the game even a player without beams sees the lamps shine.
	const bool has_fog = gl.IsEnabled(GL_FOG) != 0;
	float color[4] = {}, end = 0.0f;
	if (has_fog)
	{
		gl.GetFloatv(GL_FOG_COLOR, color);
		gl.GetFloatv(GL_FOG_END, &end);
	}

	const float fog = std::clamp(gFog->value, 0.0f, 3.0f), foggy = has_fog && end > 1.0f ? std::clamp(1500.0f / end, 0.3f, 2.0f) : 0.0f;
	const float wanted = fog * max(foggy, gOutside * 0.55f);
	gMist += (wanted - gMist) * min(1.0f, gStep * 1.2f);

	const float strength = min(3.0f, gShafts->value) + 0.7f * gMist;
	if (strength > 0.0f)
		for (const auto &lamp : gLamps)
			if (lamp.strength > 0.0f && gBeams.size() < 32)
			{
				const float style = gStyles && lamp.style > 0 && lamp.style < 64 ? min(1.5f, gStyles[lamp.style] / 264.0f) : 1.0f;
				if (style > 0.02f)
					gBeams.push_back({ lamp.origin, lamp.ahead, lamp.right, lamp.up, lamp.color * (lamp.strength * strength * style), lamp.inner, lamp.outer, lamp.reach, 95.0f, &lamp });
			}

	const bool has_mist = gMist > 0.01f;
	if (gBeams.empty() && !has_mist)
		return;

	if (!beams)
	{
		beams = MakeProgram("beam", c_place, c_beam);
		mist = MakeProgram("mist", c_whole, c_mist);
		calm = MakeProgram("calm air", c_whole, c_calm);
		over = MakeProgram("air", c_whole, c_over);
		if (!beams || !mist || !calm || !over)
		{
			has_failed = true;
			return;
		}
	}

	const auto &draw = U::Gfx::gl;
	draw.PushAttrib(GL_ALL_ATTRIB_BITS);

	const auto view = GetView();
	Turn_t turn;
	gl.GetFloatv(GL_MODELVIEW_MATRIX, turn.m);
	Prepare(COPY_DEPTH, view);

	draw.Disable(GL_DEPTH_TEST);
	draw.Disable(GL_CULL_FACE);
	draw.Disable(GL_ALPHA_TEST);
	draw.Disable(GL_SCISSOR_TEST);
	draw.Disable(GL_FOG);
	draw.Enable(GL_BLEND);
	draw.DepthMask(GL_FALSE);

	draw.Disable(GL_BLEND);
	has_failed = !ReadyDistances(view);

	// New maps of what lamps see. The texture unit is the first one here.
	for (auto &lamp : gLamps)
		if (lamp.strength > 0.0f && !lamp.texture && lamp.sight)
			Upload(lamp);

	if (!has_failed && DrawInto(COPY_AIR, view))
	{
		// What a way in the world is, for the eyes
		const Vector across(turn.m[0], turn.m[1], turn.m[2]), upward(turn.m[4], turn.m[5], turn.m[6]), back(turn.m[8], turn.m[9], turn.m[10]);
		const float time = fmodf(gTime, 3600.0f);

		Bind(1, COPY_DEPTH);
		U::Gfx::gl.ActiveTexture(0x84C0);

		draw.Disable(GL_BLEND);
		if (has_mist)
		{
			// Fog of the game that is black only makes things dark. This one is a little
			// brighter than the place, as fog is at night.
			const float around = 0.012f + 0.55f * (gAir.x + gAir.y + gAir.z) / 3.0f;
			const Vector tint = Vector(max(color[0], around * 0.92f), max(color[1], around * 0.98f), max(color[2], around * 1.06f));

			gl.UseProgram(mist);
			SetView(mist, view);
			Send(mist, "eye", gEyes, time);
			Send(mist, "across", across, 0.0f);
			Send(mist, "upward", upward, 0.0f);
			Send(mist, "back", back, 0.0f);
			Send(mist, "color", tint, 0.0f);
			const float layer[] = { gMist * 0.0011f, max(0.0f, gEyes.z - gGround), 85.0f, has_fog ? max(end, 300.0f) : 2600.0f };
			gl.Uniform4fv(gl.GetUniformLocation(mist, "layer"), 1, layer);
			DrawQuad();
		}
		else
		{
			static const auto pfnClear = reinterpret_cast<decltype(&::glClear)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glClear"));
			static const auto pfnClearColor = reinterpret_cast<decltype(&::glClearColor)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glClearColor"));
			pfnClearColor(0.0f, 0.0f, 0.0f, 0.0f);
			pfnClear(GL_COLOR_BUFFER_BIT);
		}

		draw.Enable(GL_BLEND);
		draw.BlendFunc(GL_ONE, GL_ONE);
		gl.UseProgram(beams);
		SetView(beams, view);
		gl.Uniform1i(gl.GetUniformLocation(beams, "sight"), 0);
		Send(beams, "eye", gEyes, time);
		gl.Uniform1f(gl.GetUniformLocation(beams, "steps"), static_cast<float>(Thrift::Steps(14, 7)));
		Send(beams, "across", across, 0.0f);
		Send(beams, "upward", upward, 0.0f);
		Send(beams, "back", back, 0.0f);

		for (const auto &beam : gBeams)
		{
			float part[4];
			if ((beam.lamp && !beam.lamp->texture) || !FindPart(beam, turn, view, part))
				continue;
			if (beam.lamp)
				draw.BindTexture(GL_TEXTURE_2D, beam.lamp->texture);
			gl.Uniform4fv(gl.GetUniformLocation(beams, "part"), 1, part);
			Send(beams, "lamp", turn.Place(beam.origin), beam.reach);
			Send(beams, "ahead", turn.Way(beam.ahead), beam.outer);
			Send(beams, "right", turn.Way(beam.right), beam.inner);
			Send(beams, "up", turn.Way(beam.up), beam.core);
			Send(beams, "color", beam.color, beam.lamp ? 1.0f : 0.0f);
			DrawQuad();
		}
		DrawBack(view);

		const int divide = Divide(COPY_AIR, view);
		const float texel[] = { 1.0f / ((view.box[2] + divide - 1) / divide), 1.0f / ((view.box[3] + divide - 1) / divide) };

		draw.Disable(GL_BLEND);
		if (!DrawInto(COPY_AIR_2, view))
			has_failed = true;
		Bind(0, COPY_AIR);
		gl.UseProgram(calm);
		SetView(calm, view);
		gl.Uniform2f(gl.GetUniformLocation(calm, "texel"), texel[0], texel[1]);
		if (!has_failed)
			DrawQuad();
		DrawBack(view);

		Bind(0, COPY_AIR_2);
		draw.Enable(GL_BLEND);
		draw.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		gl.UseProgram(over);
		SetView(over, view);
		gl.Uniform2f(gl.GetUniformLocation(over, "texel"), texel[0], texel[1]);
		DrawQuad();
	}
	else
	{
		has_failed = true;
	}

	gl.UseProgram(0);
	draw.PopAttrib();
}

void Air::Print()
{
	size_t shown = 0, ready = 0;
	for (const auto &lamp : gLamps)
	{
		shown += lamp.strength > 0.0f;
		ready += lamp.texture != 0;
	}
	G::Engine.Con_Printf("Lamps with a beam: %zu, seen now: %zu, looked at: %zu. Mist %.2f, outside %.0f%%\n", gLamps.size(), shown, ready, gMist, gOutside * 100.0f);
}

bool Air::Install(const Fixes::Module &engine)
{
	const auto code = engine.At<BYTE>(0x66A44);
	if (code[0] != 0xC7 || code[1] != 0x04 || code[2] != 0x95)
		return false;

	gStyles = *reinterpret_cast<const int **>(code + 3);
	return true;
}
