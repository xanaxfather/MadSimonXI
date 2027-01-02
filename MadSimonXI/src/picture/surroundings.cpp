#include "picture_internal.hpp"

#include "core/quality.hpp"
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
	float r = length(p) / 0.99;
	if (r > 1.0) discard;
	vec3 world = vec3(p / max(length(p), 0.0001) * sqrt(r * (2.0 - r)), 1.0 - r);
	vec3 way = vec3(dot(world, right.xyz), dot(world, up.xyz), dot(world, back.xyz));
	if (way.z > -0.05) discard;

	vec2 q = way.xy * lens.xy / -way.z * 0.5 + 0.5;
	// Waves can tip a little beyond the sides. Reflect a narrow strip back into
	// the view there so even the very first frame has detail right up to the edge.
	if (q.x < -0.035 || q.x > 1.035 || q.y < 0.0 || q.y > 1.0) discard;
	q.x = 1.0 - abs(1.0 - abs(q.x));

	vec3 color = vec3(0.0);
	for (int i = 0; i < 4; i++)
	{
		vec2 side = q + (i == 0 ? vec2(2.0, 1.0) : i == 1 ? vec2(-1.0, 2.0) : i == 2 ? vec2(-2.0, -1.0) : vec2(1.0, -2.0)) * frame.xy;
		float d = raw(side);
		if (d < 0.99999 && range(d) < 850.0) discard;
		color += texture2D(scene, side).rgb;
	}
	gl_FragColor = vec4(color * 0.25, 1.0);
}
)";

// What nobody has looked at yet takes what was seen at the same height in other directions:
// sky next to sky, and trees next to trees. The mean of all around was much darker than the
// sky, and showed as patches with hard borders at the sides of a lake.
static const char *c_guess = R"(
varying vec2 uv;
uniform sampler2D around;

void main()
{
	vec4 seen = texture2D(around, uv);
	if (seen.a < 0.98)
	{
		vec2 p = uv - 0.5;
		float r = length(p);
		vec2 way = p / max(r, 0.0001);
		vec4 sum = vec4(0.0);
		for (int i = 0; i < 12; i++)
		{
			float turn = (float(i) - 5.5) * 0.5236;
			vec2 there = vec2(way.x * cos(turn) - way.y * sin(turn), way.x * sin(turn) + way.y * cos(turn));
			for (int k = 0; k < 7; k++)
			{
				float far_ = 0.04 + 0.072 * float(k), step_ = (far_ - r) / 0.07;

				// The closest ones count most, so that there is no border to what was seen
				vec2 gap = there * far_ - p;
				sum += texture2D(around, 0.5 + there * far_, 2.5) * (exp(-step_ * step_ - turn * turn * 0.3) + 0.000001) / (0.05 + dot(gap, gap) * 50.0);
			}
		}
		seen += (1.0 - seen.a) * vec4(sum.rgb / max(sum.a, 0.0000001), smoothstep(0.0, 0.00002, sum.a));
	}
	gl_FragColor = seen;
}
)";

const char *Picture::c_look_around = R"(
uniform sampler2D around, guessed;

// Keep the detail of what we saw. Only the fill for missing directions is coarse.
vec4 look_around(vec3 world)
{
	vec2 p = world.xy / max(length(world.xy), 0.0001) * (1.0 - clamp(world.z, 0.0, 1.0)) * 0.495 + 0.5;
	vec4 seen = texture2D(around, p);
	return seen + (1.0 - seen.a) * texture2D(guessed, p);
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
bool Picture::PaintAround(const View_t &view, Copy_t world)
{
	constexpr int SIZE = 512, FILL = 96;
	constexpr GLuint TEXTURE = 0x4D575000;
	constexpr GLenum FRAMEBUFFER = 0x8D40;
	static GLuint program, guess, target, guessed;
	static bool has_failed;

	if (has_failed || gIsPainted)
		return !has_failed;

	// It is the mean of a long time anyway
	static int last_frame;
	if (gTurns > 1 && gFrame - last_frame == 1 && !gIsEmpty)
		return true;
	last_frame = gFrame;

	const auto &draw = U::Gfx::gl;
	static const auto pfnClear = reinterpret_cast<decltype(&::glClear)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glClear"));
	static const auto pfnClearColor = reinterpret_cast<decltype(&::glClearColor)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glClearColor"));

	draw.PushAttrib(GL_ALL_ATTRIB_BITS);
	draw.ActiveTexture(0x84C0);

	if (!program)
	{
		program = MakeProgram("around", c_whole, c_around);
		guess = MakeProgram("around, guessed", c_whole, c_guess);
		has_failed = !program || !guess;
		for (GLuint i = 0; i < 2; i++)
		{
			draw.BindTexture(GL_TEXTURE_2D, TEXTURE + i);
			const int size = i ? FILL : SIZE;
			draw.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
			draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
			draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
			draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, i ? GL_LINEAR : GL_LINEAR_MIPMAP_LINEAR);
			GLuint &buffer = i ? guessed : target;
			gl.GenFramebuffers(1, &buffer);
			gl.BindFramebuffer(FRAMEBUFFER, buffer);
			gl.FramebufferTexture2D(FRAMEBUFFER, 0x8CE0, GL_TEXTURE_2D, TEXTURE + i, 0);
			has_failed |= gl.CheckFramebufferStatus(FRAMEBUFFER) != 0x8CD5;
		}
	}

	if (!has_failed)
	{
		DrawFlat();

		Bind(1, COPY_DEPTH);
		Bind(0, world);
		gl.BindFramebuffer(FRAMEBUFFER, target);
		Quality::TextureViewport(SIZE, SIZE);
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

		// The guesses go into a picture of their own, or they would count as seen
		draw.BindTexture(GL_TEXTURE_2D, TEXTURE);
		gl.GenerateMipmap(GL_TEXTURE_2D);
		gl.BindFramebuffer(FRAMEBUFFER, guessed);
		Quality::TextureViewport(FILL, FILL);
		gl.UseProgram(guess);
		gl.Uniform1i(gl.GetUniformLocation(guess, "around"), 0);
		SetView(guess, view);
		draw.BindTexture(GL_TEXTURE_2D, TEXTURE);
		DrawQuad();
		gl.UseProgram(0);
	}
	DrawBack(view);

	draw.PopAttrib();
	gIsPainted = true;
	return !has_failed;
}

void Picture::BindAround(GLuint program)
{
	U::Gfx::gl.ActiveTexture(0x84C4);
	U::Gfx::gl.BindTexture(GL_TEXTURE_2D, 0x4D575000);
	U::Gfx::gl.ActiveTexture(0x84C6);
	U::Gfx::gl.BindTexture(GL_TEXTURE_2D, 0x4D575001);
	U::Gfx::gl.ActiveTexture(0x84C0);
	gl.Uniform1i(gl.GetUniformLocation(program, "around"), 4);
	gl.Uniform1i(gl.GetUniformLocation(program, "guessed"), 6);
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
