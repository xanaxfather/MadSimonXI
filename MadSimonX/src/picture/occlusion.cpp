#include "picture_internal.hpp"

#include "utils/gfx.hpp"

#include <algorithm>

using namespace Picture;

//
// Ambient occlusion: less light reaches corners and the ground below things. The first
// pass looks around each point at half the size, the second one smooths that without
// going over edges and darkens the picture.
//

cvar_t *Picture::gOcclusion;

static const char *c_vertex = R"(
varying vec2 uv, spot;
void main() { uv = spot = gl_Vertex.xy; gl_Position = vec4(gl_Vertex.xy * 2.0 - 1.0, 0.0, 1.0); }
)";

static const char *c_find = R"(
varying vec2 spot;
const float RADIUS = 30.0;

// From the middle of a pixel. This pass has half the size, so its own points are on the
// border of two, and rounding to one of them made whole rows look tilted.
vec2 middle(vec2 p) { return (floor(p / frame.xy) + 0.5) * frame.xy; }
vec3 at(vec2 p) { p = middle(p); return place(p, far_at(p)); }

void main()
{
	vec2 uv = middle(spot);
	float d = raw(uv);
	float z = range(min(d, 1.0));
	if (d >= 0.99999 || z > 1800.0) { gl_FragColor = vec4(1.0); return; }

	// The shorter way on both sides, so that edges keep the direction of their wall
	vec3 here = place(uv, z);
	vec3 r = at(uv + vec2(frame.x, 0.0)) - here, l = here - at(uv - vec2(frame.x, 0.0));
	vec3 u = at(uv + vec2(0.0, frame.y)) - here, b = here - at(uv - vec2(0.0, frame.y));
	vec3 n = normalize(cross(abs(r.z) < abs(l.z) ? r : l, abs(u.z) < abs(b.z) ? u : b));

	vec2 reach = min(RADIUS * 0.5 * lens.xy / z, vec2(0.14 * lens.x / lens.y, 0.14));
	float turn = grid(gl_FragCoord.xy) * 6.2832, sum = 0.0;

	for (int i = 0; i < 8; i++)
	{
		float part = (float(i) + 0.5) / 8.0, angle = turn + float(i) * 2.39996;
		vec3 way = at(uv + vec2(cos(angle), sin(angle)) * part * reach) - here;
		float square = dot(way, way), close = max(1.0 - square / (RADIUS * RADIUS), 0.0);
		sum += close * close * max(dot(way, n) - 0.4 - z * 0.002, 0.0) / (sqrt(square) + 0.5);
	}

	float light = 1.0 - min(sum / 8.0 * 2.6, 0.85);
	gl_FragColor = vec4(mix(light, 1.0, smoothstep(900.0, 1800.0, z)));
}
)";

static const char *c_darken = R"(
varying vec2 uv;
uniform float strength, apart;
uniform vec4 fog; // Kind, density, start, end
void main()
{
	float d = raw(uv);
	if (d >= 0.99999) discard;

	// Depth is a straight line over a flat wall. What lies on that line belongs to the
	// same wall, however steep it is, and a gap between two boards does not.
	float r = raw(uv + vec2(frame.x, 0.0)) - d, l = d - raw(uv - vec2(frame.x, 0.0));
	float u = raw(uv + vec2(0.0, frame.y)) - d, b = d - raw(uv - vec2(0.0, frame.y));
	vec2 slope = vec2(abs(r) < abs(l) ? r : l, abs(u) < abs(b) ? u : b);

	float z = range(d), sum = 0.0, weights = 0.0001;
	for (int y = 0; y < 4; y++)
		for (int x = 0; x < 4; x++)
		{
			// Every second one, like on a chess board. The other half would not add much.
			if (mod(float(x + y), 2.0) > 0.5) continue;

			vec2 way = (vec2(float(x), float(y)) - 1.5) * apart;
			vec2 p = uv + way * frame.xy;
			float weight = max(1.0 - abs(far_at(p) - range(clamp(d + dot(slope, way), 0.0, 1.0))) / (0.5 + z * 0.006), 0.0);
			sum += texture2D(scene, p).r * weight;
			weights += weight;
		}

	float light = pow(mix(1.0, sum / weights, min(weights, 1.0)), strength);

	// What stands in the fog has the color of the fog, not of its corner.
	float clear = fog.x < 0.5 ? 1.0 : fog.x < 1.5 ? clamp((fog.w - z) / max(fog.w - fog.z, 1.0), 0.0, 1.0) : exp(-pow(fog.y * z, fog.x - 1.0));
	gl_FragColor = vec4(vec3(mix(1.0, light, clear)), 1.0);
}
)";

void Picture::DrawOcclusion()
{
	constexpr GLenum FRAMEBUFFER = 0x8D40, BINDING = 0x8CA6;
	static GLuint find, darken, target;
	static bool has_failed;

	if (!gOcclusion || gOcclusion->value <= 0.0f || has_failed || !U::Gfx::IsReady() || !HasGl())
		return;

	if (!find)
	{
		find = MakeProgram("corner", c_vertex, c_find);
		darken = MakeProgram("shade", c_vertex, c_darken);
		gl.GenFramebuffers(1, &target);
		if (!find || !darken)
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

	if (DrawInto(COPY_SHADE, view))
	{
		Bind(1, COPY_DEPTH);
		Bind(0, COPY_COLOR);
		gl.UseProgram(find);
		SetView(find, view);
		DrawQuad();
		DrawBack(view);
	}
	else
	{
		has_failed = true;
	}

	if (!has_failed)
	{
		Bind(0, COPY_SHADE);
		Bind(1, COPY_DEPTH);
		draw.Enable(GL_BLEND);
		draw.BlendFunc(GL_ZERO, GL_SRC_COLOR);
		gl.UseProgram(darken);
		SetView(darken, view);
		gl.Uniform1f(gl.GetUniformLocation(darken, "strength"), std::clamp(gOcclusion->value, 0.0f, 300.0f) / 100.0f);
		gl.Uniform4fv(gl.GetUniformLocation(darken, "fog"), 1, fog);
		gl.Uniform1f(gl.GetUniformLocation(darken, "apart"), static_cast<float>(Divide(COPY_SHADE, view)));
		DrawQuad();
	}

	gl.UseProgram(0);
	draw.PopAttrib();
}
