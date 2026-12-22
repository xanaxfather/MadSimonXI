#include "picture_internal.hpp"

#include "utils/gfx.hpp"

using namespace Picture;

//
// What is far away around the player: the sky, and the trees and houses in front of it. A
// reflection can only show what is on the screen, so the sky in a lake came and went while
// Simon crouched or looked down. This remembers it for every direction, as a round picture
// with the sky above in the middle and the horizon at the rim. Each frame paints the part
// that the camera sees, and what nobody has seen yet takes the colors next to it.
//

static const char *c_around = R"(
varying vec2 uv;
uniform vec4 right, up, back;

void main()
{
	vec2 p = uv * 2.0 - 1.0;
	float r = length(p);
	if (r > 1.0) discard;
	vec3 world = vec3(p / max(r, 0.0001) * sqrt(max(1.0 - (1.0 - r * r) * (1.0 - r * r), 0.0)), 1.0 - r * r);
	vec3 way = vec3(dot(world, right.xyz), dot(world, up.xyz), dot(world, back.xyz));
	if (way.z > -0.05) discard;

	vec2 q = way.xy * lens.xy / -way.z * 0.5 + 0.5;
	if (q.x < 0.01 || q.y < 0.01 || q.x > 0.99 || q.y > 0.99) discard;

	vec3 color = vec3(0.0);
	for (int i = 0; i < 4; i++)
	{
		vec2 side = q + (i == 0 ? vec2(5.0, 1.0) : i == 1 ? vec2(-1.0, 5.0) : i == 2 ? vec2(-5.0, -1.0) : vec2(1.0, -5.0)) * frame.xy;
		float d = raw(side);
		if (d < 0.99999 && range(d) < 900.0) discard;
		color += texture2D(scene, side).rgb;
	}
	gl_FragColor = vec4(color * 0.25, 1.0);
}
)";

const char *Picture::c_look_around = R"(
uniform sampler2D around;

// With how sure it is
vec4 look_around(vec3 world)
{
	vec2 at = world.xy / max(length(world.xy), 0.0001) * sqrt(1.0 - clamp(world.z, 0.0, 1.0)) * 0.497 + 0.5;
	vec4 seen = texture2D(around, at);
	seen += (1.0 - seen.a) * texture2D(around, at, 2.5);
	seen += (1.0 - min(seen.a, 1.0)) * texture2D(around, at, 5.0);
	return vec4(seen.rgb / max(seen.a, 0.001), smoothstep(0.004, 0.06, seen.a));
}
)";

static bool gIsEmpty = true, gIsPainted;

void Picture::ResetAround()
{
	gIsEmpty = true;
}

void Picture::StartAround()
{
	gIsPainted = false;
}

// The copies of the color and the depth have to be there.
bool Picture::PaintAround(const View_t &view)
{
	constexpr int SIZE = 160;
	constexpr GLuint TEXTURE = 0x4D575000;
	constexpr GLenum FRAMEBUFFER = 0x8D40;
	static GLuint program, target;
	static bool has_failed;

	if (has_failed || gIsPainted)
		return !has_failed;

	const auto &draw = U::Gfx::gl;
	static const auto pfnClear = reinterpret_cast<decltype(&::glClear)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glClear"));
	static const auto pfnClearColor = reinterpret_cast<decltype(&::glClearColor)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glClearColor"));

	draw.PushAttrib(GL_ALL_ATTRIB_BITS);
	draw.ActiveTexture(0x84C0);

	if (!program)
	{
		program = MakeProgram("around", c_whole, c_around);
		draw.BindTexture(GL_TEXTURE_2D, TEXTURE);
		draw.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		gl.GenFramebuffers(1, &target);
		gl.BindFramebuffer(FRAMEBUFFER, target);
		gl.FramebufferTexture2D(FRAMEBUFFER, 0x8CE0, GL_TEXTURE_2D, TEXTURE, 0);
		has_failed = !program || gl.CheckFramebufferStatus(FRAMEBUFFER) != 0x8CD5;
	}

	if (!has_failed)
	{
		draw.Disable(GL_DEPTH_TEST);
		draw.Disable(GL_CULL_FACE);
		draw.Disable(GL_ALPHA_TEST);
		draw.Disable(GL_BLEND);
		draw.Disable(GL_SCISSOR_TEST);
		draw.DepthMask(GL_FALSE);

		Bind(1, COPY_DEPTH);
		Bind(0, COPY_COLOR);
		gl.BindFramebuffer(FRAMEBUFFER, target);
		gl.Viewport(0, 0, SIZE, SIZE);
		if (gIsEmpty)
		{
			pfnClearColor(0.0f, 0.0f, 0.0f, 0.0f);
			pfnClear(GL_COLOR_BUFFER_BIT);
			gIsEmpty = false;
		}
		gl.UseProgram(program);
		SetView(program, view);
		SendCamera(program);
		DrawQuad();
		gl.UseProgram(0);
	}
	DrawBack(view);

	if (!has_failed)
	{
		draw.ActiveTexture(0x84C0);
		draw.BindTexture(GL_TEXTURE_2D, TEXTURE);
		gl.GenerateMipmap(GL_TEXTURE_2D);
	}
	draw.PopAttrib();
	gIsPainted = true;
	return !has_failed;
}

void Picture::BindAround(GLuint program)
{
	U::Gfx::gl.ActiveTexture(0x84C4);
	U::Gfx::gl.BindTexture(GL_TEXTURE_2D, 0x4D575000);
	U::Gfx::gl.ActiveTexture(0x84C0);
	gl.Uniform1i(gl.GetUniformLocation(program, "around"), 4);
}

// The axes of the camera in the world, and its place in the last numbers
void Picture::SendCamera(GLuint program)
{
	float m[16];
	gl.GetFloatv(GL_MODELVIEW_MATRIX, m);

	const char *const names[] = { "right", "up", "back" };
	for (int i = 0; i < 3; i++)
	{
		const float row[] = { m[i], m[i + 4], m[i + 8], -(m[i * 4] * m[12] + m[i * 4 + 1] * m[13] + m[i * 4 + 2] * m[14]) };
		gl.Uniform4fv(gl.GetUniformLocation(program, names[i]), 1, row);
	}
}
