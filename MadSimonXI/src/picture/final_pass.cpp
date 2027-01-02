#include "picture_internal.hpp"

#include "common/settings.hpp"
#include "fixes/patch.hpp"
#include "utils/gfx.hpp"

#include <algorithm>
#include <utility>

using namespace Picture;

//
// The last touch for the whole picture, weapon included: smooth edges, light that shines
// over its borders, and contrast. All of it comes out of one pass, so that each of them
// costs little once another one is on.
//

static cvar_t *gEdges, *gBloom, *gContrast, *gGradients;

void Picture::RegisterPolish()
{
	gEdges = Settings::Register("smn_antialiasing", "1");
	gBloom = Settings::Register("smn_bloom", "1");
	gContrast = Settings::Register("smn_contrast", "1");
	gGradients = Settings::Register("smn_smooth_gradients", "1");
}

static bool IsOn()
{
	return gEdges->value > 0.0f || gBloom->value > 0.0f || gContrast->value > 0.0f || gGradients->value > 0.0f;
}

// The game never clears the picture. Where a map has nothing to draw, as above some halls
// of the sewer, the last frame stays, and it got its glow again and again until all was white.
void Picture::StartPolish()
{
	if ((!IsOn() && !IsPart()) || !U::Gfx::IsReady() || !HasGl())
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

static const char *c_small = R"(
varying vec2 uv;
void main()
{
	gl_FragColor = (texture2D(scene, uv + frame.xy) + texture2D(scene, uv - frame.xy) + texture2D(scene, uv + frame.xy * vec2(1.0, -1.0)) + texture2D(scene, uv + frame.xy * vec2(-1.0, 1.0))) * 0.25;
}
)";

// Dark gradients have only a few steps, which show as rings and stripes. Where the picture
// goes up or down evenly, the mean of points around has the steps in between. They are far
// from each other and slow to read, so this is done in a small picture with finer steps.
static const char *c_steps = R"(
varying vec2 uv;
void main()
{
	vec3 color = texture2D(scene, uv).rgb;
	float turn = grid(gl_FragCoord.xy + 5.0) * 6.2832, size = 1.0 / (720.0 * frame.y), even = 0.0;
	for (int i = 0; i < 3; i++)
	{
		float reach = (i == 0 ? 6.0 : i == 1 ? 15.0 : 34.0) * size * (0.6 + 0.4 * grid(gl_FragCoord.yx + float(i) * 11.0));
		vec2 way = vec2(cos(turn), sin(turn)) * reach * frame.xy, side = vec2(-way.y * frame.x / frame.y, way.x * frame.y / frame.x);
		vec3 a = texture2D(scene, uv + way).rgb, b = texture2D(scene, uv - way).rgb, c = texture2D(scene, uv + side).rgb, d = texture2D(scene, uv - side).rgb;

		vec3 most = max(max(abs(a - color), abs(b - color)), max(abs(c - color), abs(d - color)));
		vec3 bend = max(abs((a + b) * 0.5 - color), abs((c + d) * 0.5 - color));
		if (max(most.r, max(most.g, most.b)) < 3.2 / 255.0 && max(bend.r, max(bend.g, bend.b)) < 1.6 / 255.0)
		{
			color = (a + b + c + d) * 0.2 + color * 0.2;
			even = 1.0;
		}
		turn += 2.39996;
	}
	gl_FragColor = vec4(color, even);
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
uniform sampler2D glow, wide, small;
uniform vec4 parts; // Edges, bloom, contrast, gradients
uniform float gray; // What the game adds itself while the night vision is on
uniform float larger; // The screen has more pixels than the picture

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

// See c_steps. Whatever stands out from the even picture stays as it is.
vec3 smooth_steps(vec3 color)
{
	vec4 even = texture2D(small, uv);
	vec3 apart = abs(even.rgb - color);
	return mix(color, even.rgb, even.a * smoothstep(3.4 / 255.0, 2.2 / 255.0, max(apart.r, max(apart.g, apart.b))));
}

// Catmull-Rom: 4 x 4 pixels with five looks. The plain mean of two pixels is blurred.
vec3 enlarge()
{
	vec2 p = uv / frame.xy, middle = floor(p - 0.5) + 0.5, f = p - middle;
	vec2 a = f * (-0.5 + f * (1.0 - 0.5 * f)), b = 1.0 + f * f * (-2.5 + 1.5 * f), c = f * (0.5 + f * (2.0 - 1.5 * f)), d = f * f * (-0.5 + 0.5 * f);
	vec2 inner = b + c, at = (middle + c / inner) * frame.xy, low = (middle - 1.0) * frame.xy, high = (middle + 2.0) * frame.xy;
	vec3 here = texture2D(scene, at).rgb;
	vec3 left = texture2D(scene, vec2(low.x, at.y)).rgb, right = texture2D(scene, vec2(high.x, at.y)).rgb;
	vec3 below = texture2D(scene, vec2(at.x, low.y)).rgb, above = texture2D(scene, vec2(at.x, high.y)).rgb;
	vec4 parts = vec4(a.x * inner.y, d.x * inner.y, inner.x * a.y, inner.x * d.y);
	float most = inner.x * inner.y;
	vec3 color = (here * most + left * parts.x + right * parts.y + below * parts.z + above * parts.w) / (most + dot(parts, vec4(1.0)));
	return clamp(color, min(here, min(min(left, right), min(below, above))), max(here, max(max(left, right), max(below, above))));
}

void main()
{
	vec3 color = larger > 0.5 ? enlarge() : texture2D(scene, uv).rgb;
	if (parts.x > 0.0) color = smooth_edges(color);
	if (parts.w > 0.0) color = smooth_steps(color);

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

		// Around a lamp the glow is weak and stays as it is. A white wall in the flashlight has so
		// much of it that the wall and all that stood before it became one white spot.
		float most = max(light.r, max(light.g, light.b));
		if (most > 0.001) light *= 0.65 * (1.0 - exp(-most / 0.65)) / most;
		color = 1.0 - (1.0 - min(color, 1.0)) * (1.0 - min(light, 1.0));
	}

	color = mix(color, vec3(dot(clamp(color, 0.0, 1.0), vec3(0.32, 0.59, 0.09))), gray);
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

//
// The game takes the color out of the picture while the night vision is on. It copied the
// whole screen for that once more, half of what the mask took from the graphics card.
//

static BYTE *gClient;
static bool gIsGray;
static void(__cdecl *orgApplyPostEffects)();

static void __cdecl hkApplyPostEffects()
{
	if (!std::exchange(gIsGray, false))
		orgApplyPostEffects();
}

static float NightVisionGray()
{
	constexpr float MASK = 0.6f; // Other reasons have other strengths, and stay with the game
	return gClient && G::Engine.pfnGetCvarFloat(const_cast<char *>("gl_posteffects")) != 0.0f
		&& reinterpret_cast<float(__cdecl *)()>(gClient + 0x5E230)() == MASK ? MASK : 0.0f;
}

bool Picture::InstallPolish()
{
	const Fixes::Module client(M::GetClient());
	if (memcmp(client.At<BYTE>(0x5E230), "\x55\x8B\xEC\x83\xEC\x0C", 6) || memcmp(client.At<BYTE>(0x5D7A0), "\x55\x8B\xEC\x83\xEC\x30", 6)
		|| !client.Hook(0x5D7A0, hkApplyPostEffects, &orgApplyPostEffects))
		return false;
	gClient = client.At<BYTE>(0);
	return true;
}

static bool gHasFailed;

bool Picture::CanEnlarge()
{
	return !gHasFailed;
}

void Picture::DrawPolish()
{
	static GLuint pick, lessen, steps, shrink, spread, finish;
	bool &has_failed = gHasFailed;
	if (IsPolished())
		return;
	const bool is_part = IsPart();

	gIsGray = false;
	const float parts[] = { gEdges->value > 0.0f ? 1.0f : 0.0f, std::clamp(gBloom->value, 0.0f, 3.0f), std::clamp(gContrast->value, 0.0f, 3.0f), gGradients->value > 0.0f ? 1.0f : 0.0f };
	if ((!IsOn() && !is_part) || has_failed || !U::Gfx::IsReady() || !HasGl())
		return;

	if (!finish)
	{
		pick = MakeProgram("glow", c_whole, c_pick);
		lessen = MakeProgram("small picture", c_whole, c_small);
		steps = MakeProgram("even picture", c_whole, c_steps);
		shrink = MakeProgram("smaller glow", c_whole, c_shrink);
		spread = MakeProgram("wider glow", c_whole, c_spread);
		finish = MakeProgram("finish", c_whole, c_finish);
		if (!pick || !lessen || !steps || !shrink || !spread || !finish)
		{
			has_failed = true;
			return;
		}
	}

	const auto &draw = U::Gfx::gl;
	draw.PushAttrib(GL_ALL_ATTRIB_BITS);
	DrawFlat();

	const auto view = GetView();
	Prepare(COPY_COLOR, view);

	// The wide glow is so soft, and the even picture only counts where it fits, that with many
	// frames in a second one of them in each is enough.
	static int last_box[2], last_frame;
	const bool is_new = gTurns == 1 || gFrame != last_frame + 1 || last_box[0] != view.box[2] || last_box[1] != view.box[3];
	const bool needs_wide = is_new || gFrame % 2 == 0, needs_even = is_new || !needs_wide;
	last_frame = gFrame;
	last_box[0] = view.box[2];
	last_box[1] = view.box[3];

	if (parts[1] > 0.0f || parts[2] > 0.0f)
	{
		// The same part of the screen in every size. It was the same number of pixels, and so the
		// contrast got weaker the larger the picture was.
		const float reach = view.box[3] / 720.0f;
		const bool ok = Pass(pick, COPY_COLOR, COPY_GLOW, view)
			&& (!needs_wide || Pass(shrink, COPY_GLOW, COPY_WIDE, view))
			&& Pass(spread, COPY_GLOW, COPY_GLOW_2, view, 4 * reach, 0) && Pass(spread, COPY_GLOW_2, COPY_GLOW, view, 0, 4 * reach);
		const bool ok_wide = !ok || !needs_wide || (Pass(spread, COPY_WIDE, COPY_WIDE_2, view, 16 * reach, 0) && Pass(spread, COPY_WIDE_2, COPY_WIDE, view, 0, 16 * reach)
			&& Pass(spread, COPY_WIDE, COPY_WIDE_2, view, 32 * reach, 0) && Pass(spread, COPY_WIDE_2, COPY_WIDE, view, 0, 32 * reach));
		has_failed = !ok || !ok_wide;
	}

	if (parts[3] > 0.0f && needs_even && !has_failed)
		has_failed = !Pass(lessen, COPY_COLOR, COPY_SMALL, view) || !Pass(steps, COPY_SMALL, COPY_STEPS, view);

	if (!has_failed)
	{
		Bind(1, COPY_STEPS);
		Bind(3, COPY_WIDE);
		Bind(2, COPY_GLOW);
		Bind(0, COPY_COLOR);
		gl.UseProgram(finish);
		SetView(finish, view);
		gl.Uniform1i(gl.GetUniformLocation(finish, "glow"), 2);
		gl.Uniform1i(gl.GetUniformLocation(finish, "wide"), 3);
		gl.Uniform1i(gl.GetUniformLocation(finish, "small"), 1);
		gl.Uniform4fv(gl.GetUniformLocation(finish, "parts"), 1, parts);
		const float gray = NightVisionGray();
		gl.Uniform1f(gl.GetUniformLocation(finish, "gray"), gray);
		gl.Uniform1f(gl.GetUniformLocation(finish, "larger"), is_part ? 1.0f : 0.0f);
		if (const int *whole = WholeBox(); is_part)
			gl.Viewport(whole[0], whole[1], whole[2], whole[3]);
		DrawQuad();
		gIsGray = gray > 0.0f;
	}

	gl.UseProgram(0);
	draw.PopAttrib();
}
