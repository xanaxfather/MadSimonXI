#include "picture_internal.hpp"
#include "thrift.hpp"

#include "utils/gfx.hpp"

#include <algorithm>

using namespace Picture;

//
// Ambient occlusion: less light reaches corners and the ground below things. The first
// pass looks around each point in a smaller picture, the second one smooths that without
// going over edges, and the third one darkens the picture in its full size.
//

cvar_t *Picture::gOcclusion;
static cvar_t *gView;
static int gViewBox[2];

static const char *c_vertex = R"(
varying vec2 uv, spot;
void main() { uv = spot = gl_Vertex.xy; gl_Position = vec4(gl_Vertex.xy * 2.0 - 1.0, 0.0, 1.0); }
)";

static const char *c_find = R"(
varying vec2 spot;
const float RADIUS = 30.0;

uniform vec2 dot_size;
uniform float points; // 10, or fewer to save time
uniform float number; // Of the frame. The kept shade is the mean of many, not what one pattern hits

// From the middle of the pixel that the distance is from. The points of a picture with half
// the size are on the border of two, and rounding to one of them made whole rows look tilted.
vec3 at(vec2 p) { p = (floor(p / dot_size) + 0.5) * dot_size; return place(pixel_middle(p), small_far(p)); }

// Each of 4 x 4 pixels gets another one of 16 numbers, so that the mean of any 4 x 4 is
// the same. Numbers without order left a net on flat walls.
float turn_of(vec2 p)
{
	p = mod(floor(p), 4.0);
	vec2 low = mod(p, 2.0), high = floor(p / 2.0);
	return (4.0 * mod(2.0 * low.x + 3.0 * low.y, 4.0) + mod(2.0 * high.x + 3.0 * high.y, 4.0)) / 16.0;
}

void main()
{
	vec2 uv = spot;
	float z = small_far(uv);
	if (z > 1800.0) { gl_FragColor = vec4(1.0, min(z / 2000.0, 1.0), 1.0, 1.0); return; }

	// The shorter way on both sides, so that edges keep the direction of their wall
	vec3 here = place(pixel_middle(uv), z);
	vec3 r = at(uv + vec2(dot_size.x, 0.0)) - here, l = here - at(uv - vec2(dot_size.x, 0.0));
	vec3 u = at(uv + vec2(0.0, dot_size.y)) - here, b = here - at(uv - vec2(0.0, dot_size.y));
	vec3 n = normalize(cross(abs(r.z) < abs(l.z) ? r : l, abs(u.z) < abs(b.z) ? u : b));

	// As far as it goes in the world. A lower limit for walls close by made their shadows
	// shrink and slide while walking up to them.
	vec2 reach = RADIUS * 0.5 * lens.xy / max(z, RADIUS * 1.2);
	float order = turn_of(gl_FragCoord.xy), turn = order * 16.0 * 2.39996 + number * 2.35619, sum = 0.0, seen = 0.0;
	// All 160 points of 4 x 4 pixels are one spiral

	for (int i = 0; i < 10; i++)
	{
		if (float(i) >= points) break;
		float part = (float(i) + fract(order + number * 0.625) + 0.03) / points, angle = turn + float(i) * 38.39936;
		vec2 p = uv + vec2(cos(angle), sin(angle)) * part * reach;
		if (p.x < 0.0 || p.y < 0.0 || p.x > 1.0 || p.y > 1.0) continue; // Nobody knows what is there
		vec3 way = at(p) - here;
		seen += 1.0;
		float square = dot(way, way), close = max(1.0 - square / (RADIUS * RADIUS), 0.0);
		sum += close * close * max(dot(way, n) - 0.4 - z * 0.002, 0.0) / (sqrt(square) + 0.5);
	}

	float light = 1.0 - min(sum / max(seen, 3.0) * 2.6, 0.85);
	gl_FragColor = vec4(mix(light, 1.0, smoothstep(900.0, 1800.0, z)), z / 2000.0, 1.0, 1.0);
}
)";

// Filter along each axis in turn. Ten samples cover the same 5 x 5 area, and
// the two half-weight ends count the 4 x 4 pattern once in each direction.
static const char *c_smooth = R"(
varying vec2 uv;
uniform vec2 axis;
uniform float apart; // The second time further, as edges left faint lines along themselves
float over(vec2 p) { return 1.0 / max(texture2D(scene, p).g * 2000.0, 1.0); }
void main()
{
	vec4 here = texture2D(scene, uv);
	float z = max(here.g * 2000.0, 1.0), o = 1.0 / z;
	if (here.g > 0.9) { gl_FragColor = here; return; }

	// One divided by the distance is a straight line over a flat wall. What lies on that line
	// belongs to the same wall, however steep it is, and a gap between two boards does not.
	float r = over(uv + axis) - o, l = o - over(uv - axis);
	float slope = abs(r) < abs(l) ? r : l;
	float sum = here.r, weights = 1.0;
	for (int i = -2; i <= 2; i++)
	{
		if (i == 0) continue;
		float step_ = float(i) * apart;
		vec2 there = texture2D(scene, uv + axis * step_).rg;
		float plane = 1.0 / max(o + slope * step_, 0.0005);
		float weight = max(1.0 - abs(there.g * 2000.0 - plane) / (0.7 + z * 0.01), 0.0);
		if (i * i == 4) weight *= 0.5;
		sum += there.r * weight;
		weights += weight;
	}
	gl_FragColor = vec4(sum / weights, here.g, 1.0, 1.0);
}
)";

// The shade of the last frame, where the camera sees the same place again, with a little of
// the new one. Each frame looks at other points of small things, so their shade flickered
// as soon as the view moved.
static const char *c_keep = R"(
varying vec2 uv;
uniform sampler2D last;
uniform vec2 dot_size;
uniform vec4 before[3]; // From the eyes now to the eyes of the last frame
uniform vec4 last_lens;
uniform float fresh;
void main()
{
	vec4 here = texture2D(scene, uv);
	gl_FragColor = here;
	float z = small_far(uv);
	if (z > 1800.0) return;

	vec4 spot = vec4(place(pixel_middle(uv), z), 1.0);
	vec3 then = vec3(dot(before[0], spot), dot(before[1], spot), dot(before[2], spot));
	if (then.z > -1.0) return;
	vec2 p = then.xy * last_lens.xy / -then.z * 0.5 + 0.5;
	if (p.x < 0.0 || p.y < 0.0 || p.x > 1.0 || p.y > 1.0) return;

	vec2 at = p / dot_size - 0.5, first = floor(at), part = at - first;
	float sum = 0.0, weights = 0.0;
	for (int i = 0; i < 4; i++)
	{
		vec2 corner = vec2(i == 1 || i == 3 ? 1.0 : 0.0, i > 1 ? 1.0 : 0.0), share = mix(1.0 - part, part, corner);
		vec2 there = texture2D(last, (first + corner + 0.5) * dot_size).rg;
		float weight = (share.x * share.y + 0.0001) * max(1.0 - abs(there.g * 2000.0 + then.z) / (1.0 + z * 0.02), 0.0);
		sum += there.r * weight;
		weights += weight;
	}
	if (weights < 0.00005) return;

	// Something that has moved away takes its shade along
	float low = here.r, high = here.r;
	for (int i = 0; i < 4; i++)
	{
		float beside = texture2D(scene, uv + (i == 0 ? vec2(2.0, 0.0) : i == 1 ? vec2(-2.0, 0.0) : i == 2 ? vec2(0.0, 2.0) : vec2(0.0, -2.0)) * dot_size).r;
		low = min(low, beside);
		high = max(high, beside);
	}
	float old = clamp(sum / weights, low - 0.08, high + 0.08);
	gl_FragColor.r = mix(old, here.r, fresh);
}
)";

static const char *c_darken = R"(
varying vec2 uv;
uniform float strength;
uniform vec2 dot_size;
uniform vec4 fog; // Kind, density, start, end
void main()
{
	float d = raw(uv);
	if (d >= 0.99999 || range(d) > 1800.0) discard;

	float r = raw(uv + vec2(frame.x, 0.0)) - d, l = d - raw(uv - vec2(frame.x, 0.0));
	float u = raw(uv + vec2(0.0, frame.y)) - d, b = d - raw(uv - vec2(0.0, frame.y));
	vec2 slope = vec2(abs(r) < abs(l) ? r : l, abs(u) < abs(b) ? u : b);

	// The four small points around this one, as far as they are on the same wall
	float z = range(d), sum = 0.0, weights = 0.0001, closest = 100000.0, other = 1.0;
	vec2 spot = uv / dot_size - 0.5, first = floor(spot), part = spot - first;
	for (int i = 0; i < 4; i++)
	{
		vec2 corner = vec2(mod(float(i), 2.0), floor(float(i) / 2.0));
		vec2 p = (first + corner + 0.5) * dot_size;
		vec2 there = texture2D(scene, p).rg, share = mix(1.0 - part, part, corner);
		float plane = range(clamp(d + dot(slope, (p - uv) / frame.xy), 0.0, 1.0));
		float apart = abs(there.g * 2000.0 - plane), weight = share.x * share.y * max(1.0 - apart / (0.7 + z * 0.01), 0.0);
		if (apart < closest) { closest = apart; other = there.r; }
		sum += there.r * weight;
		weights += weight;
	}

	// At the edge of something thin there may be none. The nearest one then, as light dots
	// along all leaves and chairs glittered.
	float light = pow(mix(other, sum / weights, min(weights * 16.0, 1.0)), strength);

	// What stands in the fog has the color of the fog, not of its corner.
	float clear = fog.x < 0.5 ? 1.0 : fog.x < 1.5 ? clamp((fog.w - z) / max(fog.w - fog.z, 1.0), 0.0, 1.0) : exp(-pow(fog.y * z, fog.x - 1.0));
	gl_FragColor = vec4(vec3(mix(1.0, light, clear) + (light < 0.998 ? (grid(gl_FragCoord.xy) - 0.5) / 255.0 : 0.0)), 1.0); // Without steps in dark corners
}
)";

void Picture::DrawOcclusion()
{
	static GLuint find, smooth, darken, keep;
	static bool has_failed;

	if (!gOcclusion || gOcclusion->value <= 0.0f || has_failed || !U::Gfx::IsReady() || !HasGl())
		return;

	if (!find)
	{
		find = MakeProgram("corner", c_vertex, c_find);
		darken = MakeProgram("shade", c_vertex, c_darken);
		smooth = MakeProgram("smooth shade", c_vertex, c_smooth);
		keep = MakeProgram("kept shade", c_vertex, c_keep);
		if (!find || !smooth || !darken || !keep)
		{
			has_failed = true;
			return;
		}
	}

	const auto &draw = U::Gfx::gl;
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

	draw.PushAttrib(GL_ALL_ATTRIB_BITS);

	const auto view = GetView();
	Prepare(COPY_DEPTH, view);

	draw.Disable(GL_DEPTH_TEST);
	draw.Disable(GL_CULL_FACE);
	draw.Disable(GL_ALPHA_TEST);
	draw.Disable(GL_BLEND);
	draw.Disable(GL_SCISSOR_TEST);
	draw.DepthMask(GL_FALSE);

	const int divide = Divide(COPY_SHADE, view);
	const float dot_size[] = { 1.0f / ((view.box[2] + divide - 1) / divide), 1.0f / ((view.box[3] + divide - 1) / divide) };
	static int frames;
	const float number = static_cast<float>(++frames % 8);
	const auto pass = [&](Copy_t to, Copy_t from, GLuint program, float apart = 1.0f)
	{
		if (!DrawInto(to, view))
			return false;
		Bind(1, COPY_DEPTH);
		Bind(0, from);
		gl.UseProgram(program);
		SetView(program, view);
		if (program == smooth)
		{
			const bool horizontal = to == COPY_SHADE_2;
			gl.Uniform2f(gl.GetUniformLocation(program, "axis"), horizontal ? dot_size[0] : 0.0f, horizontal ? 0.0f : dot_size[1]);
			gl.Uniform1f(gl.GetUniformLocation(program, "apart"), apart);
		}
		else
		{
			gl.Uniform2f(gl.GetUniformLocation(program, "dot_size"), dot_size[0], dot_size[1]);
			gl.Uniform1f(gl.GetUniformLocation(program, "number"), number);
			gl.Uniform1f(gl.GetUniformLocation(program, "points"), static_cast<float>(Thrift::Steps(10, 5)));
		}
		DrawQuad();
		return true;
	};

	// The way back to the last frame: its camera, and the opposite of this one
	static float last_view[16], last_lens[4], last_time;
	static Copy_t kept = COPY_SHADE_OLD;
	static int last_box[2];
	float now[16], before[12];
	gl.GetFloatv(GL_MODELVIEW_MATRIX, now);
	for (int row = 0; row < 3; row++)
	{
		float away = last_view[12 + row];
		for (int i = 0; i < 3; i++)
		{
			before[row * 4 + i] = last_view[row] * now[i] + last_view[4 + row] * now[4 + i] + last_view[8 + row] * now[8 + i];
			away -= before[row * 4 + i] * now[12 + i];
		}
		before[row * 4 + 3] = away;
	}
	static LARGE_INTEGER frequency, last_count;
	LARGE_INTEGER count;
	if (!frequency.QuadPart)
		QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&count);
	last_time = static_cast<float>(count.QuadPart - last_count.QuadPart) / frequency.QuadPart;
	last_count = count;
	const bool is_same = last_time < 0.3f && last_box[0] == view.box[2] && last_box[1] == view.box[3];

	const auto keep_shade = [&]
	{
		const Copy_t to = kept == COPY_SHADE_OLD ? COPY_SHADE_NEW : COPY_SHADE_OLD;
		if (!is_same) // Both have to exist
			Prepare(kept, view);
		if (!DrawInto(to, view))
			return false;
		Bind(5, kept);
		Bind(1, COPY_DEPTH);
		Bind(0, COPY_SHADE);
		gl.UseProgram(keep);
		SetView(keep, view);
		gl.Uniform1i(gl.GetUniformLocation(keep, "last"), 5);
		gl.Uniform2f(gl.GetUniformLocation(keep, "dot_size"), dot_size[0], dot_size[1]);
		gl.Uniform4fv(gl.GetUniformLocation(keep, "before"), 3, before);
		gl.Uniform4fv(gl.GetUniformLocation(keep, "last_lens"), 1, last_lens);
		gl.Uniform1f(gl.GetUniformLocation(keep, "fresh"), is_same ? std::clamp(last_time * 3.5f, 0.02f, 0.5f) : 1.0f);
		DrawQuad();
		kept = to;
		std::copy_n(now, 16, last_view);
		std::copy_n(view.projection, 4, last_lens);
		last_box[0] = view.box[2];
		last_box[1] = view.box[3];
		return true;
	};

	const auto filter = [&](float apart)
	{
		return pass(COPY_SHADE_2, COPY_SHADE, smooth, apart) && pass(COPY_SHADE, COPY_SHADE_2, smooth, apart);
	};
	has_failed = !ReadyDistances(view) || !pass(COPY_SHADE, COPY_COLOR, find) || !filter(1.0f) || !filter(3.0f) || !keep_shade();
	DrawBack(view);
	if (!has_failed)
	{
		Bind(1, COPY_DEPTH);
		Bind(0, kept);
		draw.Enable(GL_BLEND);
		draw.BlendFunc(GL_ZERO, GL_SRC_COLOR);
		gl.UseProgram(darken);
		SetView(darken, view);
		gl.Uniform1f(gl.GetUniformLocation(darken, "strength"), std::clamp(gOcclusion->value, 0.0f, 300.0f) / 100.0f);
		gl.Uniform4fv(gl.GetUniformLocation(darken, "fog"), 1, fog);
		gl.Uniform2f(gl.GetUniformLocation(darken, "dot_size"), dot_size[0], dot_size[1]);
		DrawQuad();

		// Once more, on white. What comes later in the frame can't cover it then
		gViewBox[0] = 0;
		if (gView && gView->value > 0.0f && DrawInto(COPY_VIEW, view))
		{
			static const auto pfnClear = reinterpret_cast<decltype(&::glClear)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glClear"));
			static const auto pfnClearColor = reinterpret_cast<decltype(&::glClearColor)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glClearColor"));
			pfnClearColor(1.0f, 1.0f, 1.0f, 1.0f);
			pfnClear(GL_COLOR_BUFFER_BIT);
			draw.Disable(GL_BLEND);
			Bind(1, COPY_DEPTH);
			Bind(0, kept);
			DrawQuad();
			DrawBack(view);
			gViewBox[0] = view.box[2];
			gViewBox[1] = view.box[3];
		}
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
