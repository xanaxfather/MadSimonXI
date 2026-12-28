#include "picture_internal.hpp"

#include "common/settings.hpp"
#include "utils/gfx.hpp"

#include <algorithm>
#include <cmath>

using namespace Picture;

//
// What a camera does: things that are not in focus get soft, and the picture smears
// while it moves. Both come after the world and before the weapon, which stays sharp.
//

static cvar_t *gFocus, *gBlur;

// Only what is much farther away than the thing that Simon looks at, or right in front
// of him, is out of focus. From 0 to 1.
#define CIRCLE R"(
varying vec2 uv;
uniform vec2 focus; // Distance, and the largest circle in pixels

float circle(float z)
{
	float behind = clamp((z - focus.x * 1.8 - 220.0) / (focus.x * 2.0 + 900.0), 0.0, 1.0);
	float before = clamp(1.0 - z / (min(focus.x, 400.0) * 0.3), 0.0, 1.0);
	return max(behind, before * 0.7);
}
)"

// In half the size, which is soft anyway and takes a quarter of the work
static const char *c_soften = CIRCLE R"(
void main()
{
	float z = far_at(uv), size = circle(z) * focus.y;
	vec3 sum = texture2D(scene, uv).rgb;
	if (size < 0.3) { gl_FragColor = vec4(sum, 1.0); return; }

	float turn = grid(gl_FragCoord.xy) * 6.2832, weights = 1.0;
	for (int i = 0; i < 12; i++)
	{
		float away = sqrt((float(i) + 0.5) / 12.0) * size, angle = turn + float(i) * 2.39996;
		vec2 p = clamp(uv + vec2(cos(angle), sin(angle)) * away * frame.xy, frame.xy, 1.0 - frame.xy);

		// What is sharp and closer must not run into the soft wall behind it.
		float there = far_at(p);
		float weight = there > z * 0.97 ? 1.0 : clamp(circle(there) * focus.y - away + 1.0, 0.0, 1.0);
		sum += texture2D(scene, p).rgb * weight;
		weights += weight;
	}

	gl_FragColor = vec4(sum / weights, 1.0);
}
)";

static const char *c_focus = CIRCLE R"(
void main()
{
	float part = smoothstep(0.03, 0.35, circle(far_at(uv)));
	if (part <= 0.0) discard;
	gl_FragColor = vec4(texture2D(scene, uv).rgb, part);
}
)";

static const char *c_blur = R"(
varying vec2 uv;
uniform vec4 before[3]; // From this view to the one of the last frame
uniform float amount;

void main()
{
	vec4 p = vec4(place(uv, min(far_at(uv), 6000.0)), 1.0);
	vec3 q = vec3(dot(before[0], p), dot(before[1], p), dot(before[2], p));
	if (q.z > -1.0) discard;

	vec2 way = (uv - (q.xy * lens.xy / -q.z * 0.5 + 0.5)) * amount;
	way *= min(1.0, 0.04 / max(length(way), 0.00001));
	if (length(way / frame.xy) < 1.0) discard;

	float start = grid(gl_FragCoord.xy);
	vec3 sum = vec3(0.0);
	for (int i = 0; i < 10; i++)
		sum += texture2D(scene, clamp(uv + way * ((float(i) + start) / 10.0 - 0.5), frame.xy, 1.0 - frame.xy)).rgb;

	gl_FragColor = vec4(sum / 10.0, 1.0);
}
)";

static float gDistance = 300.0f, gFrameTime;
static bool gIsCut = true;
static float gLast[16];

void Picture::RegisterLens()
{
	gFocus = Settings::Register("smn_depth_of_field", "0");
	gBlur = Settings::Register("smn_motion_blur", "0");
}

// The distance of what Simon looks at. Eyes need a moment for it.
void Picture::Focus(const ref_params_t *view)
{
	gFrameTime = view->paused ? 0.0f : view->frametime;
	if (gFocus->value <= 0.0f)
		return;

	constexpr float RANGE = 3000.0f;
	const auto &at = view->vieworg, &turn = view->viewangles;
	Vector ahead, from(at[0], at[1], at[2]), angles(turn[0], turn[1], turn[2]);
	G::Engine.pfnAngleVectors(angles, ahead, nullptr, nullptr);

	pmtrace_t hit = {};
	G::Engine.pEventAPI->EV_SetTraceHull(2);
	G::Engine.pEventAPI->EV_PlayerTrace(from, from + ahead * RANGE, PM_NORMAL, -1, &hit);

	const float wanted = std::clamp(hit.fraction * RANGE, 40.0f, RANGE);
	gDistance *= powf(wanted / gDistance, 1.0f - expf(-view->frametime * 7.0f));
}

static void DrawScreen(GLuint program, const View_t &view)
{
	Prepare(COPY_COLOR, view);
	Bind(1, COPY_DEPTH);
	Bind(0, COPY_COLOR);
	SetView(program, view);

	DrawQuad();
}

void Picture::DrawLens()
{
	static GLuint soften, focus, blur;
	static bool has_failed;

	const bool has_focus = gFocus->value > 0.0f;
	bool has_blur = gBlur->value > 0.0f;
	if ((!has_focus && !has_blur) || has_failed || !U::Gfx::IsReady() || !HasGl())
	{
		gIsCut = true;
		return;
	}

	if (!focus)
	{
		soften = MakeProgram("soft focus", c_whole, c_soften);
		focus = MakeProgram("focus", c_whole, c_focus);
		blur = MakeProgram("motion blur", c_whole, c_blur);
		if (!soften || !focus || !blur)
		{
			has_failed = true;
			return;
		}
	}

	// "The view of the last frame" times "this view, the other way around"
	float now[16], before[3][4];
	gl.GetFloatv(GL_MODELVIEW_MATRIX, now);
	float moved = 0.0f;
	for (int row = 0; row < 3; row++)
	{
		for (int i = 0; i < 3; i++)
			before[row][i] = gLast[row] * now[i] + gLast[4 + row] * now[4 + i] + gLast[8 + row] * now[8 + i];

		before[row][3] = gLast[12 + row] - before[row][0] * now[12] - before[row][1] * now[13] - before[row][2] * now[14];
		moved += before[row][3] * before[row][3];
	}
	memcpy(gLast, now, sizeof(now));

	// Another camera or place, no movement
	if (gIsCut || moved > 80.0f * 80.0f || before[2][2] < 0.5f || gFrameTime <= 0.0f)
		has_blur = false;
	gIsCut = false;

	if (!has_focus && !has_blur)
		return;

	const auto &draw = U::Gfx::gl;
	draw.PushAttrib(GL_ALL_ATTRIB_BITS);

	const auto view = GetView();
	Prepare(COPY_DEPTH, view);

	draw.Disable(GL_DEPTH_TEST);
	draw.Disable(GL_CULL_FACE);
	draw.Disable(GL_ALPHA_TEST);
	draw.Disable(GL_BLEND);
	draw.DepthMask(GL_FALSE);

	if (has_focus)
	{
		Prepare(COPY_COLOR, view);
		const float size = std::clamp(gFocus->value, 0.0f, 3.0f) * 4.0f * view.box[3] / 1080.0f;

		if (DrawInto(COPY_HALF, view))
		{
			gl.UseProgram(soften);
			gl.Uniform2f(gl.GetUniformLocation(soften, "focus"), gDistance, size);
			Bind(1, COPY_DEPTH);
			Bind(0, COPY_COLOR);
			SetView(soften, view);
			DrawQuad();
			DrawBack(view);

			draw.Enable(GL_BLEND);
			draw.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
			gl.UseProgram(focus);
			gl.Uniform2f(gl.GetUniformLocation(focus, "focus"), gDistance, size);
			Bind(0, COPY_HALF);
			SetView(focus, view);
			DrawQuad();
			draw.Disable(GL_BLEND);
		}
	}

	if (has_blur)
	{
		// As long as the shutter of a film camera is open, however many frames fit into that.
		constexpr float SHUTTER = 1.0f / 48.0f;
		gl.UseProgram(blur);
		gl.Uniform4fv(gl.GetUniformLocation(blur, "before"), 3, before[0]);
		gl.Uniform1f(gl.GetUniformLocation(blur, "amount"), std::clamp(gBlur->value, 0.0f, 3.0f) * min(SHUTTER / gFrameTime, 8.0f));
		DrawScreen(blur, view);
	}

	gl.UseProgram(0);
	draw.PopAttrib();
}
