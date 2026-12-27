#include "wet.hpp"
#include "shine.hpp"
#include "picture_internal.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "common/settings.hpp"
#include "utils/gfx.hpp"

using namespace Picture;

//
// Rain only fell down in the game, and nothing got wet by it. Here floors and all else that
// looks up become darker and shine as far as the rain really reaches them, puddles stand in
// between and get rings from the drops, and drops run over the picture while Simon looks up.
// Where it snows, the ground is only damp.
//
// How far the rain reaches is asked from above: for every square of a grid around Simon, a
// line goes down from the height where the game lets its drops start. What lies on the first
// thing that it meets is wet, and all below it is dry. A few squares are asked per frame, and
// only when he walks. Maps without rain cost nothing.
//

namespace
{
	constexpr int GRID = 96;
	constexpr float CELL = 32.0f;
	constexpr int LINES = 80; // Per frame
	constexpr GLuint HEIGHTS = 0x4D572000, NOISE = 0x4D573000;
	constexpr float NEVER = 8191.0f;

	cvar_t *gOn, *gDrops;

	// The rain of the game
	struct Rain_t
	{
		int drips;
		float distance, wind[2], random[2];
		int is_snow;
		float height;
	};
	const Rain_t *gRain;

	float gWet, gTime, gMapTime;
	bool gIsSnow;
	Vector gEyes;

	struct Square_t
	{
		int x, y;
		bool is_known, is_close;
	};
	std::vector<Square_t> gSquares;
	std::vector<unsigned short> gHeights; // Four for each square: how high the world is, how high what lies on it is, nothing, and whether that is wood
	std::vector<std::pair<short, short>> gOrder; // From the middle outwards
	size_t gNext;
	int gMiddle[2];
	float gGridHeight;
	bool gIsNew;

	struct Drop_t
	{
		float x, y, size, speed, born, life, turn;
		float stretch, trail; // Trail: how far until it leaves a small one behind
	};
	std::vector<Drop_t> gOnScreen;
	float gNextDrop;

	bool IsOn() { return gOn && gOn->value > 0.0f; }

	int Wrap(int value) { return ((value % GRID) + GRID) % GRID; }

	// What the ground mirrors, in a smaller picture: the search along the line of sight is by
	// far the most expensive part, and wet stone is no sharp mirror. Then the ground itself.
	const char *c_ground = R"(
varying vec2 uv;
uniform sampler2D heights, noise;
uniform vec4 right, up, back; // The camera, its place in the last numbers
uniform vec4 fog; // Kind, density, start, end
uniform vec4 state; // Wet, rain, time, strength

const float GRID = 96.0, CELL = 32.0;

float boards = 0.0; // Water runs off between them, so they have no puddles

float open(vec3 world)
{
	vec2 t = world.xy / CELL - 0.5, part = fract(t);
	t = (floor(t) + 0.5) / GRID;
	const float STEP = 1.0 / GRID;
	vec4 one = texture2D(heights, t), two = texture2D(heights, t + vec2(STEP, 0.0)), three = texture2D(heights, t + vec2(0.0, STEP)), four = texture2D(heights, t + vec2(STEP));
	vec4 h = vec4(one.r, two.r, three.r, four.r) * 16384.0 - 8192.0;
	boards = max(max(one.a, two.a), max(three.a, four.a));
	vec4 is_open = step(h - 20.0, vec4(world.z));

	// Only the ground. Simon has a wet hood otherwise, with a puddle on it.
	float top = max(max(one.g, two.g), max(three.g, four.g)) * 16384.0 - 8192.0;
	return mix(mix(is_open.x, is_open.y, part.x), mix(is_open.z, is_open.w, part.x), part.y) * (1.0 - smoothstep(10.0, 20.0, world.z - top));
}

vec2 chance(vec2 p) { return fract(sin(vec2(dot(p, vec2(12.9898, 78.233)), dot(p, vec2(39.346, 11.135)))) * vec2(4375.85, 2843.17)); }

)";

	const char *c_mirror = R"(
void main()
{
	vec2 at = pixel_middle(uv);
	float z = small_far(uv);
	gl_FragColor = vec4(0.0);
	if (z > 1200.0) return;

	vec3 here = place(at, z);
	vec3 world = vec3(right.w, up.w, back.w) + right.xyz * here.x + up.xyz * here.y + back.xyz * here.z;
	if (world.z > back.w - 4.0 || open(world) < 0.01) return;

	vec3 sky = vec3(right.z, up.z, back.z), look = normalize(here);
	vec3 flat_part = place(at + vec2(frame.x * 3.0, 0.0), small_far(uv + vec2(frame.x * 3.0, 0.0))) - here;
	if (abs(dot(flat_part, sky)) > length(flat_part) * 0.75) return; // A wall

	// Nothing to see from above
	float mirror = pow(1.0 - clamp(-dot(look, sky), 0.0, 1.0), 5.0);
	if (mirror < 0.012) return;

	vec2 slope = (texture2D(noise, world.yx / 97.0).gb - 0.5) * 0.05 / (1.0 + z / 500.0);
	vec3 bent = normalize(vec3(slope, 1.0));
	vec3 way = reflect(look, vec3(dot(bent, right.xyz), dot(bent, up.xyz), dot(bent, back.xyz)));
	way = normalize(way + sky * max(0.02 - dot(way, sky), 0.0));

	float seen = 0.0, last = 0.0, step_size = 4.0 + z * 0.016, reach = step_size * (0.4 + 0.8 * grid(gl_FragCoord.xy));
	vec2 found = uv;
	float is_sky = 0.0;
	for (int i = 0; i < 12; i++)
	{
		vec3 p = here + way * reach;
		if (p.z > -4.0) break;
		vec2 q = p.xy * lens.xy / -p.z * 0.5 + 0.5;
		if (q.x < 0.0 || q.x > 1.0 || q.y < 0.0 || q.y > 1.0) break;

		float e = small_far(q);
		if (e > 20000.0) { seen = 1.0; found = q; is_sky = 1.0; }
		else
		{
			is_sky = 0.0;
			float behind = -p.z - e;
			seen = 0.0;
			if (behind > 0.0 && behind < (reach - last) * 1.6 + 14.0)
			{
				float low = last, high = reach;
				found = q;
				for (int k = 0; k < 4; k++)
				{
					float middle = (low + high) * 0.5;
					p = here + way * middle;
					q = p.xy * lens.xy / -p.z * 0.5 + 0.5;
					if (-p.z > small_far(q)) { high = middle; found = q; } else low = middle;
				}
				seen = 1.0;
				break;
			}
		}
		last = reach;
		reach += step_size;
		step_size *= 1.55;
	}

	vec3 shine = vec3(0.0);
	if (seen > 0.0)
	{
		vec2 side = smoothstep(vec2(0.0), vec2(0.08), min(found, 1.0 - found));
		seen = side.x * side.y;
		shine = texture2D(scene, found).rgb;
	}

	// The rest from the surroundings, so that nothing comes and goes with the camera
	vec4 beyond = look_around(vec3(dot(way, vec3(right.x, up.x, back.x)), dot(way, vec3(right.y, up.y, back.y)), dot(way, vec3(right.z, up.z, back.z))));

	// Only puddles are a mirror. Damp boards and stones have an even sheen and show lamps: the
	// railing of a pier crept over its boards as soon as Simon crouched, as a hole in the sky.
	const vec3 GRAY = vec3(0.3, 0.59, 0.11);
	float puddle = smoothstep(0.47, 0.58, texture2D(noise, world.xy / 620.0).r * 0.8 + texture2D(noise, world.yx / 97.0).r * 0.2) * state.y * (1.0 - boards);
	seen *= mix((1.0 - is_sky) * smoothstep(0.2, 0.5, dot(shine, GRAY) - dot(beyond.rgb, GRAY) * beyond.a), 1.0, puddle);
	float sure = max(seen, beyond.a * 0.6);
	gl_FragColor = vec4(mix(beyond.rgb, shine, seen) * sure, sure);
}
)";

	const char *c_wet = R"(
uniform vec2 dot_size;

// The slope of the rings that the drops make
vec2 rings(vec2 p, float size, float time)
{
	vec2 square = floor(p / size), c = chance(square);
	float age = time * 1.3 + c.x * 7.0;
	c = chance(square + floor(age) * 0.37);
	age = fract(age);
	vec2 way = p - (square + 0.32 + 0.36 * c) * size;
	float d = length(way), from = d - age * size * 0.34;
	return way / max(d, 0.1) * sin(from * 2.6) * exp(-abs(from) * 1.1) * (1.0 - age) * (1.0 - age);
}

void main()
{
	float d = raw(uv);
	if (d >= 0.99999) discard;
	float z = range(d);
	if (z > 1450.0) discard;

	vec3 here = place(uv, z);
	vec3 world = vec3(right.w, up.w, back.w) + right.xyz * here.x + up.xyz * here.y + back.xyz * here.z;
	if (world.z > back.w - 4.0) discard;

	// The shorter way on both sides, so that edges keep the direction of their floor
	vec2 px = vec2(frame.x, 0.0), py = vec2(0.0, frame.y);
	vec3 r = place(uv + px, far_at(uv + px)) - here, l = here - place(uv - px, far_at(uv - px));
	vec3 u = place(uv + py, far_at(uv + py)) - here, b = here - place(uv - py, far_at(uv - py));
	vec3 n = normalize(cross(abs(r.z) < abs(l.z) ? r : l, abs(u.z) < abs(b.z) ? u : b));
	vec3 sky = vec3(right.z, up.z, back.z);
	float flat_ = dot(n, sky), wet = state.x * (1.0 - smoothstep(1000.0, 1450.0, z)) * smoothstep(0.7, 0.92, flat_);
	if (wet < 0.01) discard;
	wet *= open(world);
	if (wet < 0.01) discard;

	vec4 wide = texture2D(noise, world.xy / 620.0), fine = texture2D(noise, world.yx / 97.0);
	float puddle = smoothstep(0.51, 0.6, wide.r * 0.8 + fine.r * 0.2) * smoothstep(0.985, 0.998, flat_) * state.y * (1.0 - boards);

	vec2 slope = (fine.gb - 0.5) * mix(0.16, 0.012, puddle);
	float drops = puddle * (1.0 - smoothstep(260.0, 520.0, z));
	if (drops > 0.0)
		slope += (rings(world.xy, 17.0, state.z) + rings(world.xy + 7.3, 23.0, state.z * 0.9)) * 0.16 * drops;
	slope /= 1.0 + z / 500.0;

	vec3 bent = normalize(vec3(slope, 1.0));
	vec3 normal = vec3(dot(bent, right.xyz), dot(bent, up.xyz), dot(bent, back.xyz));
	float mirror = 0.02 + 0.98 * pow(1.0 - clamp(-dot(normalize(here), normal), 0.0, 1.0), 5.0);
	float clear = fog.x < 0.5 ? 1.0 : fog.x < 1.5 ? clamp((fog.w - z) / max(fog.w - fog.z, 1.0), 0.0, 1.0) : exp(-pow(fog.y * z, fog.x - 1.0));
	float strength = min(mirror * wet * mix(0.58, 1.0, puddle) * state.w, 0.6) * clear;

	vec4 shine = vec4(0.0);
	if (strength > 0.004)
	{
		// Waves move the picture, and a wet stone draws it long from top to bottom
		vec2 at = uv + vec2(dot(slope, right.xy), dot(slope, up.xy)) * 0.35;
		vec2 rough = vec2(0.0, max(0.014 * (1.0 - puddle), dot_size.y * 0.75));
		shine = texture2D(scene, at) * 0.4 + texture2D(scene, at + rough) * 0.3 + texture2D(scene, at - rough) * 0.3;
	}

	// Without the color that is there: one copy of the picture less
	float dark = wet * mix(0.24, 0.38, puddle);
	gl_FragColor = vec4(shine.rgb * strength, (1.0 - dark) * (1.0 - shine.a * strength));
}
)";

	const char *c_drop_corner = R"(
varying vec2 uv;
varying vec4 at; // Place in the drop, how much of it is there, a number of its own
varying float longer;
void main()
{
	uv = gl_Vertex.xy;
	at = vec4(gl_MultiTexCoord0.xy, gl_Color.a, gl_Color.r * 40.0);
	longer = gl_Color.g;
	gl_Position = vec4(gl_Vertex.xy * 2.0 - 1.0, 0.0, 1.0);
}
)";

	// Water on glass shows the picture upside down, small and a bit out of focus, as it is
	// close to the eye. No drop is round, and one that runs down is thinner at the top.
	const char *c_drop = R"(
varying vec2 uv;
varying vec4 at;
varying float longer;
void main()
{
	vec2 p = at.xy;
	p.x *= 1.0 + longer * 1.3 * smoothstep(-0.3, 1.0, p.y);
	float turn = atan(p.y, p.x), s = at.w;
	float r = length(p) * (1.13 + 0.09 * sin(turn * 2.0 + s) + 0.06 * sin(turn * 3.0 + s * 2.3) + 0.035 * sin(turn * 5.0 + s * 4.1));
	if (r >= 1.0) discard;

	vec2 wide = vec2(lens.x / lens.y, 1.0);
	vec2 to = uv - p * (0.085 + 0.13 * r * r * r) * wide;
	vec2 soft = vec2(0.0045, 0.0045) * wide;
	vec3 color = texture2D(scene, clamp(to, frame.xy, 1.0 - frame.xy)).rgb * 0.28;
	color += texture2D(scene, clamp(to + soft, frame.xy, 1.0 - frame.xy)).rgb * 0.18;
	color += texture2D(scene, clamp(to - soft, frame.xy, 1.0 - frame.xy)).rgb * 0.18;
	color += texture2D(scene, clamp(to + vec2(soft.x, -soft.y), frame.xy, 1.0 - frame.xy)).rgb * 0.18;
	color += texture2D(scene, clamp(to + vec2(-soft.x, soft.y), frame.xy, 1.0 - frame.xy)).rgb * 0.18;

	// The upper rim is dark, and light from above gathers in the lower one
	float rim = smoothstep(0.5, 1.0, r);
	color *= 1.0 - rim * (0.20 + 0.16 * p.y);
	color *= 1.0 + 0.22 * smoothstep(0.35, 0.75, r) * (1.0 - smoothstep(0.75, 1.0, r)) * smoothstep(0.1, 0.9, -p.y);
	gl_FragColor = vec4(color, (1.0 - smoothstep(0.72, 1.0, r)) * at.z);
}
)";

	void MakeNoise()
	{
		constexpr int SIZE = 128;
		std::vector<float> height(SIZE * SIZE);

		// Waves in all directions that go on at the border
		unsigned seed = 4211;
		const auto random = [&] { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; };
		for (int i = 0; i < 46; i++)
		{
			const int x = int(random() * 19.0f) - 9, y = int(random() * 19.0f) - 9;
			if (!x && !y)
				continue;
			const float phase = random() * 6.2832f, high = 1.0f / powf(float(x * x + y * y), 0.62f);
			for (int v = 0; v < SIZE; v++)
				for (int u = 0; u < SIZE; u++)
					height[v * SIZE + u] += high * cosf((x * u + y * v) * 6.2832f / SIZE + phase);
		}

		const auto [low, high] = std::ranges::minmax(height);
		std::vector<BYTE> pixels(SIZE * SIZE * 4);
		const auto at = [&](int u, int v) { return height[(v & (SIZE - 1)) * SIZE + (u & (SIZE - 1))]; };
		for (int v = 0; v < SIZE; v++)
			for (int u = 0; u < SIZE; u++)
			{
				BYTE *const out = &pixels[(v * SIZE + u) * 4];
				const float scale = 6.0f / (high - low);
				out[0] = BYTE((at(u, v) - low) / (high - low) * 255.0f);
				out[1] = BYTE(std::clamp(0.5f + (at(u - 1, v) - at(u + 1, v)) * scale, 0.0f, 1.0f) * 255.0f);
				out[2] = BYTE(std::clamp(0.5f + (at(u, v - 1) - at(u, v + 1)) * scale, 0.0f, 1.0f) * 255.0f);
				out[3] = 255;
			}

		const auto &draw = U::Gfx::gl;
		draw.BindTexture(GL_TEXTURE_2D, NOISE);
		draw.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		gl.TexParameterf(GL_TEXTURE_2D, 0x84FE, 4.0f);
		gl.GenerateMipmap(GL_TEXTURE_2D);
	}

	void MakeOrder()
	{
		gOrder.clear();
		for (int y = -GRID / 2; y < GRID / 2; y++)
			for (int x = -GRID / 2; x < GRID / 2; x++)
				gOrder.emplace_back(short(x), short(y));
		std::ranges::sort(gOrder, {}, [](const auto &p) { return p.first * p.first + p.second * p.second; });
	}

	// Where the first thing below the clouds is
	float HeightAt(float x, float y, float &top, bool &is_wood)
	{
		pmtrace_t hit = {};
		Vector from(x, y, gRain->height), to(x, y, gRain->height - 4096.0f);
		G::Engine.pEventAPI->EV_SetTraceHull(2);
		G::Engine.pEventAPI->EV_PlayerTrace(from, to, PM_WORLD_ONLY, -1, &hit);
		is_wood = false;
		top = NEVER;
		if (hit.startsolid || hit.allsolid)
			return NEVER;
		const float height = top = hit.endpos[2];

		// A pier is often a thing of its own and no part of the world. The texture is asked for
		// from right above it, or the answer is the sky, where the way begins.
		G::Engine.pEventAPI->EV_PlayerTrace(from, to, PM_STUDIO_IGNORE, -1, &hit);
		if (!hit.startsolid && hit.fraction < 1.0f)
		{
			top = hit.endpos[2];
			Vector above = Vector(hit.endpos) + Vector(0, 0, 4), below = above - Vector(0, 0, 12);
			if (const auto texture = G::Engine.pEventAPI->EV_TraceTexture(hit.ent, above, below))
				is_wood = Shine::IsWood(texture);
		}
		return height;
	}

	void UpdateGrid()
	{
		if (gOrder.empty())
			MakeOrder();
		if (gSquares.empty() || gGridHeight != gRain->height)
		{
			gSquares.assign(GRID * GRID, {});
			gHeights.assign(GRID * GRID * 4, 0xFFFF);
			gGridHeight = gRain->height;
			gNext = 0;
			gIsNew = true;
		}

		const int x = int(floorf(gEyes.x / CELL)), y = int(floorf(gEyes.y / CELL));
		if (x != gMiddle[0] || y != gMiddle[1])
		{
			gMiddle[0] = x;
			gMiddle[1] = y;
			gNext = 0;
		}

		// Most of them are known already, so looking at them takes no time
		for (int lines = 0, looks = 0; gNext < gOrder.size() && lines < LINES && looks < 3000; gNext++, looks++)
		{
			const int cx = x + gOrder[gNext].first, cy = y + gOrder[gNext].second, slot = Wrap(cy) * GRID + Wrap(cx);
			auto &square = gSquares[slot];
			// Far away things may not have been there yet, so what is close is asked once more
			const auto &[dx, dy] = gOrder[gNext];
			const bool is_close = dx * dx + dy * dy < 100;
			if (square.is_known && square.x == cx && square.y == cy && (square.is_close || !is_close))
				continue;

			square = { cx, cy, true, is_close };
			bool is_wood = false;
			float top = 0.0f;
			const float height = HeightAt((cx + 0.5f) * CELL, (cy + 0.5f) * CELL, top, is_wood);
			const auto pack = [](float z) { return static_cast<unsigned short>(std::clamp((z + 8192.0f) / 16384.0f, 0.0f, 1.0f) * 65535.0f); };
			gHeights[slot * 4] = pack(height);
			gHeights[slot * 4 + 1] = pack(top);
			gHeights[slot * 4 + 3] = is_wood ? 0xFFFF : 0;
			gIsNew = true;
			lines++;
		}
	}

	bool IsInRain() { return Wet::IsOpen(gEyes); }

	void UpdateDrops(const ref_params_t *view, float passed)
	{
		const auto random = G::Engine.pfnRandomFloat;
		const float above = -view->viewangles[0]; // Degrees

		// They run down as far as the picture stands upright. Looking straight up they stay
		// where they are.
		const float upright = cosf(std::clamp(above, 0.0f, 90.0f) * 0.0174533f);

		std::erase_if(gOnScreen, [](const Drop_t &drop) { return gTime - drop.born > drop.life || gTime < drop.born || drop.y < -0.1f || drop.size < 0.0012f; });

		static std::vector<Drop_t> s_left;
		s_left.clear();
		for (auto &drop : gOnScreen)
		{
			// Only the heavy ones move, and they stop and go
			const float speed = drop.speed * upright * upright * std::clamp(sinf(gTime * 1.3f + drop.turn) * 1.6f + 0.2f, 0.0f, 1.0f);
			drop.stretch += (min(speed * 6.0f, 0.85f) - drop.stretch) * min(passed * 5.0f, 1.0f);
			if (speed <= 0.001f)
				continue;

			drop.y -= speed * passed;
			drop.x += sinf(drop.y * 31.0f + drop.turn) * speed * passed * 0.12f;
			drop.trail -= speed * passed;
			if (drop.trail <= 0.0f)
			{
				drop.trail = random(0.018f, 0.05f);
				drop.size *= 0.975f;
				if (gOnScreen.size() + s_left.size() < 130)
					s_left.push_back({ drop.x + random(-0.001f, 0.001f), drop.y + drop.size, drop.size * random(0.16f, 0.36f), 0.0f, gTime - 0.2f, random(1.2f, 3.0f), random(0.0f, 6.28f), 0.0f, 1.0f });
			}
			// It takes the small ones in its way along
			for (auto &other : gOnScreen)
				if (&other != &drop && other.size < drop.size && fabsf(other.x - drop.x) < drop.size * 0.6f && fabsf(other.y - drop.y) < drop.size)
				{
					drop.size = min(drop.size + other.size * 0.08f, 0.02f);
					other.size = 0.0f;
				}
		}
		gOnScreen.insert(gOnScreen.end(), s_left.begin(), s_left.end());

		if (!gDrops || gDrops->value <= 0.0f || gIsSnow || !gRain->drips || above < 12.0f || !IsInRain())
		{
			gNextDrop = gTime;
			return;
		}

		const float much = std::clamp((above - 12.0f) / 50.0f, 0.0f, 1.0f) * std::clamp(gRain->drips / 3000.0f, 0.4f, 1.0f);
		if (gNextDrop > gTime + 1.0f || gNextDrop < gTime - 0.3f)
			gNextDrop = gTime;
		for (; gNextDrop <= gTime; gNextDrop += random(0.5f, 1.5f) / (2.0f + 30.0f * much))
		{
			if (gOnScreen.size() >= 100)
				continue;
			// Many fine ones, a few middle ones, and now and then a heavy one
			const float kind = random(0.0f, 1.0f);
			const float size = kind < 0.74f ? random(0.0020f, 0.0048f) : kind < 0.95f ? random(0.005f, 0.010f) : random(0.011f, 0.017f);
			gOnScreen.push_back({ random(0.0f, 1.0f), random(0.0f, 1.0f), size, size > 0.0085f ? random(0.08f, 0.30f) : 0.0f,
				gTime, size < 0.005f ? random(1.2f, 3.0f) : random(2.5f, 5.5f), random(0.0f, 6.28f), 0.0f, random(0.01f, 0.04f) });
		}
	}
}

void Wet::Register()
{
	gOn = Settings::Register("smn_wet_surfaces", "1");
	gDrops = Settings::Register("smn_rain_drops", "1");
	G::Engine.pfnAddCommand("smn_wet_state", []
		{
			const int known = int(std::ranges::count_if(gSquares, [](const Square_t &square) { return square.is_known; }));
			G::Engine.Con_Printf("Wet: %.2f, %s with %d drops from %.0f, squares asked %d, %s, %d drops on the screen\n", gWet, gIsSnow ? "snow" : "rain", gRain ? gRain->drips : -1, gRain ? gRain->height : 0.0f, known, IsInRain() ? "in the open" : "below a roof", int(gOnScreen.size()));
		});
}

bool Wet::Install(const Fixes::Module &client)
{
	// mov edx, [Rain.dripsPerSecond]; cmp [Rain.weatherMode], 0
	const auto drips = client.At<BYTE>(0x859E9), mode = client.At<BYTE>(0x85AA0);
	if (drips[0] != 0x8B || drips[1] != 0x15 || mode[0] != 0x83 || mode[1] != 0x3D)
		return false;

	const auto rain = *reinterpret_cast<const Rain_t *const *>(drips + 2);
	if (&rain->is_snow != *reinterpret_cast<const int *const *>(mode + 2))
		return false;
	gRain = rain;
	return true;
}

void Wet::Reset()
{
	gWet = 0.0f;
	gMapTime = 0.0f;
	gSquares.clear();
	gOnScreen.clear();
	gNextDrop = 0.0f;
}

void Wet::Frame(const ref_params_t *view)
{
	const float passed = std::clamp(view->time - gTime, 0.0f, 0.2f);
	gTime = view->time;
	gEyes = Vector(view->vieworg[0], view->vieworg[1], view->vieworg[2]);

	if (!gRain || !IsOn())
	{
		gWet = gMapTime = 0.0f;
		gOnScreen.clear();
		return;
	}

	// The ground is wet at once when a map begins with rain, but later it takes a while
	gMapTime += passed;
	float wanted = 0.0f;
	if (gRain->drips > 0)
	{
		gIsSnow = gRain->is_snow != 0;
		wanted = gIsSnow ? 0.45f : std::clamp(0.6f + gRain->drips / 5000.0f, 0.6f, 1.0f);
	}
	if (gMapTime < 3.0f)
		gWet = wanted;
	else if (wanted > gWet)
		gWet = min(wanted, gWet + passed / 15.0f);
	else
		gWet = max(wanted, gWet - passed / 90.0f);

	if (gWet > 0.01f)
	{
		UpdateGrid();
		UpdateDrops(view, passed);
	}
}

void Wet::Draw()
{
	static GLuint program, mirror;
	static bool has_failed;

	if (gWet <= 0.01f || !IsOn() || gSquares.empty() || has_failed || !U::Gfx::IsReady() || !HasGl())
		return;

	const auto &draw = U::Gfx::gl;
	draw.PushAttrib(GL_ALL_ATTRIB_BITS);
	draw.ActiveTexture(0x84C0);

	if (!program)
	{
		program = MakeProgram("wet", c_whole, (std::string(c_ground) + c_wet).c_str());
		mirror = MakeProgram("mirror", c_whole, (std::string(c_ground) + c_look_around + c_mirror).c_str());
		if (!program || !mirror)
		{
			has_failed = true;
			draw.PopAttrib();
			return;
		}
		MakeNoise();
	}

	if (gIsNew)
	{
		gIsNew = false;
		draw.BindTexture(GL_TEXTURE_2D, HEIGHTS);
		draw.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16, GRID, GRID, 0, GL_RGBA, GL_UNSIGNED_SHORT, gHeights.data());
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	}

	float fog[4] = {};
	if (gl.IsEnabled(GL_FOG))
	{
		GLint kind = 0;
		gl.GetIntegerv(GL_FOG_MODE, &kind);
		fog[0] = kind == GL_LINEAR ? 1.0f : kind == GL_EXP ? 2.0f : 3.0f;
		gl.GetFloatv(GL_FOG_DENSITY, &fog[1]);
		gl.GetFloatv(GL_FOG_START, &fog[2]);
		gl.GetFloatv(GL_FOG_END, &fog[3]);
	}

	const auto view = GetView();
	PrepareWorld(view);
	Prepare(COPY_DEPTH, view);
	PaintAround(view);

	draw.Disable(GL_DEPTH_TEST);
	draw.Disable(GL_CULL_FACE);
	draw.Disable(GL_ALPHA_TEST);
	draw.Disable(GL_BLEND);
	draw.Disable(GL_SCISSOR_TEST);
	draw.DepthMask(GL_FALSE);

	const int divide = Divide(COPY_WET, view);
	const float state[] = { min(gWet, 1.0f), gIsSnow ? 0.0f : 1.0f, fmodf(gTime, 512.0f), std::clamp(gOn->value, 0.0f, 2.0f) * 1.2f };
	const auto pass = [&](GLuint what, Copy_t from)
	{
		draw.ActiveTexture(0x84C5);
		draw.BindTexture(GL_TEXTURE_2D, HEIGHTS);
		draw.ActiveTexture(0x84C3);
		draw.BindTexture(GL_TEXTURE_2D, NOISE);
		Bind(1, COPY_DEPTH);
		Bind(0, from);
		gl.UseProgram(what);
		SetView(what, view);
		SendCamera(what);
		BindAround(what);
		gl.Uniform1i(gl.GetUniformLocation(what, "heights"), 5);
		gl.Uniform1i(gl.GetUniformLocation(what, "noise"), 3);
		gl.Uniform4fv(gl.GetUniformLocation(what, "fog"), 1, fog);
		gl.Uniform4fv(gl.GetUniformLocation(what, "state"), 1, state);
		gl.Uniform2f(gl.GetUniformLocation(what, "dot_size"), static_cast<float>(divide) / view.box[2], static_cast<float>(divide) / view.box[3]);
		DrawQuad();
	};

	has_failed = !ReadyDistances(view) || !DrawInto(COPY_WET, view);
	if (!has_failed)
	{
		pass(mirror, COPY_COLOR);
		DrawBack(view);
		draw.Enable(GL_BLEND);
		draw.BlendFunc(GL_ONE, GL_SRC_ALPHA);
		pass(program, COPY_WET);
	}

	gl.UseProgram(0);
	draw.PopAttrib();
}

static GLuint gDropProgram;

bool Wet::Ready()
{
	static bool has_failed;
	if (!gDropProgram && !has_failed && gDrops->value > 0.0f && U::Gfx::IsReady() && HasGl())
	{
		gDropProgram = MakeProgram("rain drop", c_drop_corner, c_drop);
		has_failed = !gDropProgram;
	}
	return gDropProgram != 0;
}

bool Wet::IsOpen(const Vector &at)
{
	if (gSquares.empty())
		return false;
	const int x = int(floorf(at.x / CELL)), y = int(floorf(at.y / CELL)), slot = Wrap(y) * GRID + Wrap(x);
	const auto &square = gSquares[slot];
	return square.is_known && square.x == x && square.y == y && gHeights[slot * 4] / 65535.0f * 16384.0f - 8192.0f < at.z;
}

void Wet::DrawDrops()
{
	if (gOnScreen.empty() || !U::Gfx::IsReady() || !HasGl())
		return;

	if (!Ready())
		return;
	const GLuint program = gDropProgram;

	const auto &draw = U::Gfx::gl;
	draw.PushAttrib(GL_ALL_ATTRIB_BITS);
	draw.ActiveTexture(0x84C0);
	draw.Disable(GL_DEPTH_TEST);
	draw.Disable(GL_CULL_FACE);
	draw.Disable(GL_ALPHA_TEST);
	draw.Disable(GL_SCISSOR_TEST);
	draw.Enable(GL_BLEND);
	draw.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	draw.DepthMask(GL_FALSE);

	const auto view = GetView();
	const float wide = float(view.box[3]) / max(view.box[2], 1);

	Prepare(COPY_COLOR, view);
	Bind(0, COPY_COLOR);
	gl.UseProgram(program);
	SetView(program, view);

	draw.Begin(GL_QUADS);
	for (const auto &drop : gOnScreen)
	{
		const float age = gTime - drop.born, left = std::clamp((drop.life - age) / (drop.life * 0.35f), 0.0f, 1.0f);
		// It lands wide and pulls itself together, and later dries away
		const float landed = std::clamp(age / 0.12f, 0.0f, 1.0f), size = drop.size * (1.55f - 0.55f * landed) * (0.6f + 0.4f * left);
		draw.Color4ub(BYTE(drop.turn * 40.0f), BYTE(drop.stretch * 255.0f), 0, BYTE((0.45f + 0.55f * landed) * left * 250.0f));
		const float w = size * wide * 1.1f, h = size * (1.1f + drop.stretch * 0.9f);
		for (const auto [x, y] : { std::pair(-1, -1), std::pair(1, -1), std::pair(1, 1), std::pair(-1, 1) })
		{
			draw.TexCoord2f(float(x), float(y));
			draw.Vertex2f(drop.x + x * w, drop.y + y * h);
		}
	}
	draw.End();

	gl.UseProgram(0);
	draw.PopAttrib();
}
