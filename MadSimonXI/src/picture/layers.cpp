#include "picture_internal.hpp"
#include "wet_ground.hpp"

#include "core/global.hpp"
#include "utils/clock.hpp"
#include "utils/gfx.hpp"

#include <algorithm>

using namespace Picture;

//
// The dark corners, the wet ground and the air are made in smaller pictures. The corners and the
// ground went over the whole screen one after the other, and looked up the same distances again.
// On a big screen that took longer than all the work before it, so now they go together. The air
// can't, as the plants, the smoke and the water are drawn in between and stand in it.
//
// At 144 pictures in a second nobody sees whether a shade is 7 or 28 ms old, as long as it stays
// where it belongs. So they take turns, and the last one is looked up at the place where the
// point was then. With fewer pictures each is made in every one, as it would lag behind.
//

Layers_t Picture::gLayers = { .shade = COPY_SHADE, .air_far = COPY_FAR };

static struct
{
	bool is_there, has_any;
	float camera[16], lens[4];
	int box[4];
	GLint screen;
	double made;
} gKept[LAYER_COUNT];

int Picture::gFrame, Picture::gTurns = 1;
static cvar_t *gView;
static int gViewBox[2];

static const char *c_helpers = R"(
float least(vec4 v) { return min(min(v.x, v.y), min(v.z, v.w)); }
float most(vec4 v) { return max(max(v.x, v.y), max(v.z, v.w)); }

// Where a point was in the picture, and how far away
vec3 back_then(vec4 a, vec4 b, vec4 c, vec4 then, vec3 here)
{
	vec4 p = vec4(here, 1.0);
	float z = max(-dot(c, p), 1.0);
	return vec3(vec2(dot(a, p), dot(b, p)) * then.xy / z * 0.5 + 0.5, z);
}

vec4 shares(vec2 part) { return vec4((1.0 - part.x) * (1.0 - part.y), part.x * (1.0 - part.y), (1.0 - part.x) * part.y, part.x * part.y); }
)";

static const char *c_over_air = R"(
varying vec2 uv;
uniform sampler2D air_far; // The distances that the air was made with
uniform vec4 way[3], then; // From the eyes now to the ones when it was made
uniform vec2 dot_size;

// Each pixel only takes the four small points around it, and of these the ones as far away as itself
void main()
{
	float z = far_at(uv);
	vec3 was = back_then(way[0], way[1], way[2], then, place(uv, z));
	vec2 spot = was.xy / dot_size - 0.5, corner = (floor(spot) + 1.0) * dot_size;
	vec4 there = four(air_far, corner, dot_size), apart = abs(there - was.z), sum;

	// One look where all of them are
	float much = 6.0 + was.z * 0.06;
	if (most(apart) < much * 0.4 || least(there) > 50000.0)
		sum = texture2D(scene, was.xy);
	else
	{
		vec4 weight = (shares(fract(spot)) + 0.01) * (0.002 + max(1.0 - apart / much, 0.0));
		vec2 low = corner - dot_size * 0.5, high = corner + dot_size * 0.5;
		sum = (texture2D(scene, low) * weight.x + texture2D(scene, vec2(high.x, low.y)) * weight.y
			+ texture2D(scene, vec2(low.x, high.y)) * weight.z + texture2D(scene, high) * weight.w) / (dot(weight, vec4(1.0)) + 0.0001);
	}
	sum.rgb = sum.rgb / (1.0 + max(sum.r, max(sum.g, sum.b)) * 1.1);
	gl_FragColor = vec4(sum.rgb + (grid(gl_FragCoord.xy + 17.0) - 0.5) / 255.0, sum.a);
}
)";

// Where rain gets to the ground
const char *Picture::c_ground = R"(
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

static const char *c_over_ground = R"(
uniform sampler2D shade, mirror;
uniform vec2 has; // Shade, wet ground
uniform vec4 shade_way[3], wet_way[3], shade_lens, wet_lens; // From the eyes now to the ones when it was made
uniform float strength; // Of the shade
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
	float d = raw(uv), z = range(min(d, 1.0)), keep = 1.0;
	vec3 add = vec3(0.0);
	bool is_sky = d >= 0.99999;

	vec3 here = place(uv, z), world = vec3(right.w, up.w, back.w) + right.xyz * here.x + up.xyz * here.y + back.xyz * here.z;
	vec2 wide_at = world.xy / 620.0, fine_at = world.yx / 97.0;
	bool is_ground = has.y > 0.5 && !is_sky && z < 1450.0 && world.z < back.w - 4.0;
	bool is_dark = false, is_even = false; // Even: no matter which of them
	vec2 corner, part;
	vec3 then;
	vec4 lights, there;
	if (has.x > 0.5 && !is_sky && z < 1800.0)
	{
		// The four small points around it
		then = back_then(shade_way[0], shade_way[1], shade_way[2], shade_lens, here);
		vec2 spot = then.xy / dot_size - 0.5;
		corner = (floor(spot) + 1.0) * dot_size;
		part = fract(spot);
		vec2 low = corner - dot_size * 0.5, high = corner + dot_size * 0.5;
		vec2 a = texture2D(shade, low).rg, b = texture2D(shade, vec2(high.x, low.y)).rg, c = texture2D(shade, vec2(low.x, high.y)).rg, e = texture2D(shade, high).rg;
		lights = vec4(a.r, b.r, c.r, e.r);
		there = vec4(a.g, b.g, c.g, e.g) * 2000.0;
		is_dark = least(lights) < 0.998;
		is_even = most(lights) - least(lights) < 0.01;
	}

	if (is_dark || is_ground)
	{
		float clear = fog.x < 0.5 ? 1.0 : fog.x < 1.5 ? clamp((fog.w - z) / max(fog.w - fog.z, 1.0), 0.0, 1.0) : exp(-pow(fog.y * z, fog.x - 1.0));

		// The shorter way on both sides, so that edges keep the direction of their wall
		vec2 px = vec2(frame.x, 0.0), py = vec2(0.0, frame.y);
		float dr = d, dl = d, du = d, db = d;
		if (is_ground || !is_even)
		{
			dr = raw(uv + px); dl = raw(uv - px);
			du = raw(uv + py); db = raw(uv - py);
		}

		if (is_dark)
		{
			// As far as they are on the same wall
			vec2 slope = vec2(abs(dr - d) < abs(d - dl) ? dr - d : d - dl, abs(du - d) < abs(d - db) ? du - d : d - db);
			vec2 low = slope * (corner - dot_size * 0.5 - then.xy) / frame.xy, high = slope * (corner + dot_size * 0.5 - then.xy) / frame.xy;
			vec4 plane = clamp(d + vec4(low.x + low.y, high.x + low.y, low.x + high.y, high.x + high.y), 0.0, 1.0);
			vec4 apart = abs(there - lens.w / (plane * 2.0 - 1.0 + lens.z) + z - then.z), weight = shares(part) * max(1.0 - apart / (0.7 + z * 0.01), 0.0);
			float weights = dot(weight, vec4(1.0)) + 0.0001, closest = least(apart);

			// At the edge of something thin there may be none. The nearest one then, as light dots
			// along all leaves and chairs glittered.
			float other = apart.x == closest ? lights.x : apart.y == closest ? lights.y : apart.z == closest ? lights.z : lights.w;
			float light = pow(mix(other, dot(weight, lights) / weights, min(weights * 16.0, 1.0)), strength);

			// What stands in the fog has the color of the fog, not of its corner. And no steps in dark corners
			keep = mix(1.0, light, clear);
			if (light < 0.998) keep += (grid(gl_FragCoord.xy) - 0.5) / 255.0;
		}

		if (is_ground)
		{
			vec3 r = place(uv + px, range(min(dr, 1.0))) - here, l = here - place(uv - px, range(min(dl, 1.0)));
			vec3 u = place(uv + py, range(min(du, 1.0))) - here, b = here - place(uv - py, range(min(db, 1.0)));
			vec3 n = normalize(cross(abs(r.z) < abs(l.z) ? r : l, abs(u.z) < abs(b.z) ? u : b));
			float flat_ = dot(n, vec3(right.z, up.z, back.z)), wet = state.x * (1.0 - smoothstep(1000.0, 1450.0, z)) * smoothstep(0.7, 0.92, flat_);
			if (wet >= 0.01) wet *= open(world);
			if (wet >= 0.01)
			{
				vec4 wide = texture2D(noise, wide_at), fine = texture2D(noise, fine_at);
				float puddle = smoothstep(0.51, 0.6, wide.r * 0.8 + fine.r * 0.2) * smoothstep(0.985, 0.998, flat_) * state.y * (1.0 - boards);

				vec2 slope = (fine.gb - 0.5) * mix(0.16, 0.012, puddle);
				float drops = puddle * (1.0 - smoothstep(260.0, 520.0, z));
				if (drops > 0.0)
					slope += (rings(world.xy, 17.0, state.z) + rings(world.xy + 7.3, 23.0, state.z * 0.9)) * 0.16 * drops;
				slope /= 1.0 + z / 500.0;

				vec3 bent = normalize(vec3(slope, 1.0));
				vec3 normal = vec3(dot(bent, right.xyz), dot(bent, up.xyz), dot(bent, back.xyz));
				float bright = 0.02 + 0.98 * pow(1.0 - clamp(-dot(normalize(here), normal), 0.0, 1.0), 5.0);
				bright = min(bright * wet * mix(0.58, 1.0, puddle) * state.w, 0.6) * clear;

				vec4 shine = vec4(0.0);
				if (bright > 0.004)
				{
					// Waves move the picture, and a wet stone draws it long from top to bottom
					vec2 at = back_then(wet_way[0], wet_way[1], wet_way[2], wet_lens, here).xy + vec2(dot(slope, right.xy), dot(slope, up.xy)) * 0.35;
					vec2 rough = vec2(0.0, max(0.014 * (1.0 - puddle), dot_size.y * 0.75));
					shine = texture2D(mirror, at) * 0.4 + texture2D(mirror, at + rough) * 0.3 + texture2D(mirror, at - rough) * 0.3;
				}
				add = shine.rgb * bright;
				keep *= (1.0 - wet * mix(0.24, 0.38, puddle)) * (1.0 - shine.a * bright);
			}
		}
	}

	if (keep >= 1.0 && add == vec3(0.0)) discard;
	gl_FragColor = vec4(add, keep);
}
)";

void Picture::WayBack(const float (&then)[16], const float (&now)[16], float (&out)[12])
{
	for (int row = 0; row < 3; row++)
	{
		float away = then[12 + row];
		for (int i = 0; i < 3; i++)
		{
			out[row * 4 + i] = then[row] * now[i] + then[4 + row] * now[4 + i] + then[8 + row] * now[8 + i];
			away -= out[row * 4 + i] * now[12 + i];
		}
		out[row * 4 + 3] = away;
	}
}

void Picture::StartLayers()
{
	static double last;
	static float mean = 0.016f;
	const double now = U::Clock::Seconds();
	mean += (std::clamp(static_cast<float>(now - last), 0.0f, 0.05f) - mean) * 0.05f;
	last = now;

	// A little room between up and down, so that it doesn't change all the time
	if (gTurns > 2 ? mean > 0.0095f : mean > 0.0150f)
		gTurns = mean > 0.0150f ? 1 : 2;
	else if (mean < 0.0085f)
		gTurns = 4;
	else if (mean < 0.0135f)
		gTurns = max(gTurns, 2);
	gFrame++;
}

bool Picture::IsLayerDue(Layer_t layer, const View_t &view)
{
	auto &kept = gKept[layer];
	float now[16], way[12];
	gl.GetFloatv(GL_MODELVIEW_MATRIX, now);
	WayBack(kept.camera, now, way);

	// The ground in every second frame, and the others in between
	const bool is_turn = gTurns == 1 || (layer == LAYER_WET ? gFrame % 2 == 0 : gFrame % gTurns == (layer == LAYER_SHADE ? 1 : gTurns - 1));
	const float moved = way[3] * way[3] + way[7] * way[7] + way[11] * way[11];
	const bool is_near_enough = moved < 24.0f * 24.0f && way[10] > 0.985f && way[5] > 0.985f; // 10 degrees
	if (is_turn || !kept.is_there || !is_near_enough || kept.screen != view.screen || U::Clock::Seconds() - kept.made > 0.06
		|| !std::equal(kept.box, kept.box + 4, view.box) || !std::equal(kept.lens, kept.lens + 4, view.projection))
		return true;

	gLayers.has[layer] = kept.has_any;
	return false;
}

void Picture::KeepLayer(Layer_t layer, const View_t &view, bool has_any)
{
	auto &kept = gKept[layer];
	kept.is_there = true;
	gLayers.has[layer] = kept.has_any = has_any;
	gl.GetFloatv(GL_MODELVIEW_MATRIX, kept.camera);
	std::copy_n(view.projection, 4, kept.lens);
	std::copy_n(view.box, 4, kept.box);
	kept.screen = view.screen;
	kept.made = U::Clock::Seconds();
}

static void SendKept(GLuint program, Layer_t layer, const char *way, const char *then)
{
	float now[16], out[12];
	gl.GetFloatv(GL_MODELVIEW_MATRIX, now);
	WayBack(gKept[layer].camera, now, out);
	gl.Uniform4fv(gl.GetUniformLocation(program, way), 3, out);
	gl.Uniform4fv(gl.GetUniformLocation(program, then), 1, gKept[layer].lens);
}

static void SendDotSize(GLuint program, const View_t &view)
{
	const int divide = Divide(COPY_SHADE, view);
	gl.Uniform2f(gl.GetUniformLocation(program, "dot_size"), 1.0f / ((view.box[2] + divide - 1) / divide), 1.0f / ((view.box[3] + divide - 1) / divide));
}

void Picture::LayAir(const View_t &view)
{
	static GLuint program;
	static bool has_failed;

	if (!std::exchange(gLayers.has[LAYER_AIR], false) || has_failed)
		return;
	if (!program)
	{
		program = MakeProgram("air", c_whole, (std::string(c_helpers) + c_over_air).c_str());
		has_failed = !program;
		if (has_failed)
			return;
	}

	const auto &draw = U::Gfx::gl;
	draw.PushAttrib(GL_ALL_ATTRIB_BITS);
	draw.ActiveTexture(0x84C0);
	Prepare(COPY_DEPTH, view);
	DrawFlat();
	Bind(3, gLayers.air_far);
	Bind(1, COPY_DEPTH);
	Bind(0, COPY_AIR_2);
	draw.Enable(GL_BLEND);
	draw.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	gl.UseProgram(program);
	SetView(program, view);
	gl.Uniform1i(gl.GetUniformLocation(program, "air_far"), 3);
	SendKept(program, LAYER_AIR, "way", "then");
	SendDotSize(program, view);
	DrawQuad();
	gl.UseProgram(0);
	draw.PopAttrib();
}

void Picture::DrawGround()
{
	static GLuint program;
	static bool has_failed;

	const bool has_shade = std::exchange(gLayers.has[LAYER_SHADE], false), has_wet = std::exchange(gLayers.has[LAYER_WET], false);
	if (has_failed || (!has_shade && !has_wet))
		return;
	if (!program)
	{
		program = MakeProgram("over the ground", c_whole, (std::string(c_ground) + c_helpers + c_over_ground).c_str());
		has_failed = !program;
		if (has_failed)
			return;
	}

	const auto &draw = U::Gfx::gl;
	draw.PushAttrib(GL_ALL_ATTRIB_BITS);
	draw.ActiveTexture(0x84C0);

	float fog[4];
	ReadFog(fog);
	const auto view = GetView();
	Prepare(COPY_DEPTH, view);
	DrawFlat();

	const auto begin = [&]
	{
		Bind(6, COPY_WET);
		Bind(1, COPY_DEPTH);
		Bind(0, gLayers.shade);
		gl.UseProgram(program);
		SetView(program, view);
		SendCamera(program);
		Wet::BindGround(program, fog);
		gl.Uniform1i(gl.GetUniformLocation(program, "shade"), 0);
		gl.Uniform1i(gl.GetUniformLocation(program, "mirror"), 6);
		gl.Uniform1f(gl.GetUniformLocation(program, "strength"), gLayers.strength);
		gl.Uniform2f(gl.GetUniformLocation(program, "has"), has_shade, has_wet);
		SendDotSize(program, view);
		SendKept(program, LAYER_SHADE, "shade_way", "shade_lens");
		SendKept(program, LAYER_WET, "wet_way", "wet_lens");
	};

	begin();
	draw.Enable(GL_BLEND);
	draw.BlendFunc(GL_ONE, GL_SRC_ALPHA);
	DrawQuad();

	// Once more, on white. What comes later in the frame can't cover it then
	if (has_shade)
		gViewBox[0] = 0;
	if (has_shade && gView && gView->value > 0.0f && DrawInto(COPY_VIEW, view))
	{
		static const auto pfnClear = reinterpret_cast<decltype(&::glClear)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glClear"));
		static const auto pfnClearColor = reinterpret_cast<decltype(&::glClearColor)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glClearColor"));
		pfnClearColor(1.0f, 1.0f, 1.0f, 1.0f);
		pfnClear(GL_COLOR_BUFFER_BIT);
		begin();
		gl.Uniform2f(gl.GetUniformLocation(program, "has"), 1.0f, 0.0f);
		DrawQuad();
		DrawBack(view);
		gViewBox[0] = view.box[2];
		gViewBox[1] = view.box[3];
	}

	gl.UseProgram(0);
	draw.PopAttrib();
}

//
// smn_occlusion_view: the shade alone, dark on white. 2 also shows it four times as strong, for
// what is too faint to notice otherwise.
//
void Picture::DrawOcclusionView()
{
	static GLuint program;
	if (!gView || gView->value <= 0.0f || !gViewBox[0] || !U::Gfx::IsReady() || !HasGl())
		return;
	if (!program)
		program = MakeProgram("shade alone", c_whole, R"(
varying vec2 uv;
uniform float power;
void main() { gl_FragColor = vec4(vec3(pow(texture2D(scene, uv).r, power)), 1.0); }
)");
	if (!program)
		return;

	const auto &draw = U::Gfx::gl;
	draw.PushAttrib(GL_ALL_ATTRIB_BITS);
	draw.Disable(GL_DEPTH_TEST);
	draw.Disable(GL_CULL_FACE);
	draw.Disable(GL_ALPHA_TEST);
	draw.Disable(GL_BLEND);
	draw.DepthMask(GL_FALSE);
	Bind(0, COPY_VIEW);
	gl.UseProgram(program);
	gl.Uniform1i(gl.GetUniformLocation(program, "scene"), 0);
	gl.Uniform1f(gl.GetUniformLocation(program, "power"), gView->value >= 2.0f ? 4.0f : 1.0f);
	DrawQuad();
	gl.UseProgram(0);
	draw.PopAttrib();
	gViewBox[0] = 0;
}

void Picture::RegisterOcclusionView()
{
	gView = G::Engine.pfnRegisterVariable("smn_occlusion_view", "0", 0); // Not remembered
}

