#include "picture_internal.hpp"

#include "common/settings.hpp"
#include "utils/gfx.hpp"

#include <algorithm>

using namespace Picture;

//
// The last touch for the whole picture, weapon included: smooth edges, light that shines
// over its borders, and contrast. All of it comes out of one pass, so that each of them
// costs little once another one is on.
//

static cvar_t *gEdges, *gBloom, *gContrast;

void Picture::RegisterPolish()
{
	gEdges = Settings::Register("smn_antialiasing", "1");
	gBloom = Settings::Register("smn_bloom", "1");
	gContrast = Settings::Register("smn_contrast", "1");
}

static bool IsOn()
{
	return gEdges->value > 0.0f || gBloom->value > 0.0f || gContrast->value > 0.0f;
}

// The game never clears the picture. Where a map has nothing to draw, as above some halls
// of the sewer, the last frame stays, and it got its glow again and again until all was white.
void Picture::StartPolish()
{
	if (!IsOn() || !U::Gfx::IsReady() || !HasGl())
		return;

	const auto lib = GetModuleHandleA("opengl32.dll");
	static const auto pfnClear = reinterpret_cast<decltype(&::glClear)>(GetProcAddress(lib, "glClear"));
	static const auto pfnClearColor = reinterpret_cast<decltype(&::glClearColor)>(GetProcAddress(lib, "glClearColor"));

	const auto &draw = U::Gfx::gl;
	draw.PushAttrib(GL_COLOR_BUFFER_BIT | GL_SCISSOR_BIT);
	draw.Disable(GL_SCISSOR_TEST);
	pfnClearColor(0.0f, 0.0f, 0.0f, 0.0f);
	pfnClear(GL_COLOR_BUFFER_BIT);
	draw.PopAttrib();
}

// What is bright, and in the last channel how bright everything is
static const char *c_pick = R"(
varying vec2 uv;
void main()
{
	vec3 c = (texture2D(scene, uv + frame.xy).rgb + texture2D(scene, uv - frame.xy).rgb
		+ texture2D(scene, uv + frame.xy * vec2(1.0, -1.0)).rgb + texture2D(scene, uv + frame.xy * vec2(-1.0, 1.0)).rgb) * 0.25;
	gl_FragColor = vec4(c * smoothstep(0.42, 0.95, max(c.r, max(c.g, c.b))), dot(c, vec3(0.299, 0.587, 0.114)));
}
)";

static const char *c_shrink = R"(
varying vec2 uv;
void main()
{
	vec2 d = frame.xy * 4.0;
	gl_FragColor = (texture2D(scene, uv + d) + texture2D(scene, uv - d) + texture2D(scene, uv + d * vec2(1.0, -1.0)) + texture2D(scene, uv + d * vec2(-1.0, 1.0))) * 0.25;
}
)";

static const char *c_spread = R"(
varying vec2 uv;
uniform vec2 way;
void main()
{
	gl_FragColor = texture2D(scene, uv) * 0.227027
		+ (texture2D(scene, uv + way * 1.384615) + texture2D(scene, uv - way * 1.384615)) * 0.316216
		+ (texture2D(scene, uv + way * 3.230769) + texture2D(scene, uv - way * 3.230769)) * 0.070270;
}
)";

static const char *c_finish = R"(
varying vec2 uv;
uniform sampler2D glow, wide;
uniform vec4 parts; // Edges, bloom, contrast

const vec3 EYE = vec3(0.299, 0.587, 0.114);

// Along an edge, between its two sides (after FXAA by Timothy Lottes)
vec3 smooth_edges(vec3 middle)
{
	float m = dot(middle, EYE);
	float a = dot(texture2D(scene, uv + vec2(-1.0, -1.0) * frame.xy).rgb, EYE), b = dot(texture2D(scene, uv + vec2(1.0, -1.0) * frame.xy).rgb, EYE);
	float c = dot(texture2D(scene, uv + vec2(-1.0, 1.0) * frame.xy).rgb, EYE), d = dot(texture2D(scene, uv + vec2(1.0, 1.0) * frame.xy).rgb, EYE);
	float low = min(m, min(min(a, b), min(c, d))), high = max(m, max(max(a, b), max(c, d)));
	if (high - low < max(0.02, high * 0.125)) return middle;

	vec2 way = vec2(c + d - a - b, a + c - b - d);
	float less = 1.0 / (min(abs(way.x), abs(way.y)) + max((a + b + c + d) * 0.03125, 0.0078125));
	way = clamp(way * less, -8.0, 8.0) * frame.xy;

	vec3 inner = 0.5 * (texture2D(scene, uv - way / 6.0).rgb + texture2D(scene, uv + way / 6.0).rgb);
	vec3 outer = inner * 0.5 + 0.25 * (texture2D(scene, uv - way * 0.5).rgb + texture2D(scene, uv + way * 0.5).rgb);
	float l = dot(outer, EYE);
	return l < low || l > high ? inner : outer;
}

void main()
{
	vec3 color = texture2D(scene, uv).rgb;
	if (parts.x > 0.0) color = smooth_edges(color);

	vec4 far_glow = texture2D(wide, uv);

	if (parts.z > 0.0)
	{
		// Things stand out from what is around them, so that dark places keep their details.
		float l = dot(color, EYE) + 0.0001;
		float wanted = l * pow(clamp((l + 0.05) / (far_glow.a + 0.05), 0.5, 2.0), 0.22 * parts.z);

		// Then a gentle curve: darker below a dark gray, brighter above it
		float bend = 1.0 + 0.10 * parts.z;
		wanted = wanted < 0.16 ? 0.16 * pow(wanted / 0.16, bend) : 1.0 - 0.84 * pow(max(1.0 - wanted, 0.0) / 0.84, bend);
		color *= wanted / l;
		color = max(mix(vec3(dot(color, EYE)), color, 1.0 + 0.06 * parts.z), 0.0);
	}

	if (parts.y > 0.0)
	{
		vec3 light = (texture2D(glow, uv).rgb * 0.35 + far_glow.rgb * 0.75) * parts.y;
		color = 1.0 - (1.0 - min(color, 1.0)) * (1.0 - min(light, 1.0));
	}

	gl_FragColor = vec4(color + (grid(gl_FragCoord.xy) - 0.5) / 255.0, 1.0);
}
)";

static bool Pass(GLuint program, Copy_t from, Copy_t to, const View_t &view, float x = 0.0f, float y = 0.0f)
{
	if (!DrawInto(to, view))
		return false;

	Bind(0, from);
	gl.UseProgram(program);
	SetView(program, view);
	gl.Uniform2f(gl.GetUniformLocation(program, "way"), x / view.box[2], y / view.box[3]);
	DrawQuad();
	DrawBack(view);
	return true;
}

void Picture::DrawPolish()
{
	static GLuint pick, shrink, spread, finish;
	static bool has_failed;

	const float parts[] = { gEdges->value > 0.0f ? 1.0f : 0.0f, std::clamp(gBloom->value, 0.0f, 3.0f), std::clamp(gContrast->value, 0.0f, 3.0f), 0.0f };
	if (!IsOn() || has_failed || !U::Gfx::IsReady() || !HasGl())
		return;

	if (!finish)
	{
		pick = MakeProgram("glow", c_whole, c_pick);
		shrink = MakeProgram("smaller glow", c_whole, c_shrink);
		spread = MakeProgram("wider glow", c_whole, c_spread);
		finish = MakeProgram("finish", c_whole, c_finish);
		if (!pick || !shrink || !spread || !finish)
		{
			has_failed = true;
			return;
		}
	}

	const auto &draw = U::Gfx::gl;
	draw.PushAttrib(GL_ALL_ATTRIB_BITS);
	draw.Disable(GL_DEPTH_TEST);
	draw.Disable(GL_CULL_FACE);
	draw.Disable(GL_ALPHA_TEST);
	draw.Disable(GL_BLEND);
	draw.Disable(GL_SCISSOR_TEST);
	draw.DepthMask(GL_FALSE);

	const auto view = GetView();
	Prepare(COPY_COLOR, view);

	if (parts[1] > 0.0f || parts[2] > 0.0f)
	{
		const bool ok = Pass(pick, COPY_COLOR, COPY_GLOW, view)
			&& Pass(shrink, COPY_GLOW, COPY_WIDE, view)
			&& Pass(spread, COPY_GLOW, COPY_GLOW_2, view, 4, 0) && Pass(spread, COPY_GLOW_2, COPY_GLOW, view, 0, 4)
			&& Pass(spread, COPY_WIDE, COPY_WIDE_2, view, 16, 0) && Pass(spread, COPY_WIDE_2, COPY_WIDE, view, 0, 16)
			&& Pass(spread, COPY_WIDE, COPY_WIDE_2, view, 32, 0) && Pass(spread, COPY_WIDE_2, COPY_WIDE, view, 0, 32);
		has_failed = !ok;
	}

	if (!has_failed)
	{
		Bind(3, COPY_WIDE);
		Bind(2, COPY_GLOW);
		Bind(0, COPY_COLOR);
		gl.UseProgram(finish);
		SetView(finish, view);
		gl.Uniform1i(gl.GetUniformLocation(finish, "glow"), 2);
		gl.Uniform1i(gl.GetUniformLocation(finish, "wide"), 3);
		gl.Uniform4fv(gl.GetUniformLocation(finish, "parts"), 1, parts);
		DrawQuad();
	}

	gl.UseProgram(0);
	draw.PopAttrib();
}
