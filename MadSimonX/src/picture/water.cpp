#include "picture_internal.hpp"

#include "utils/gfx.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace Picture;

//
// Water. The game copied the whole picture three times and shifted it a little where
// water is. Here the surface itself is drawn, with small waves, and each point follows
// the line of sight on: into the water, and back up to what stands behind it.
//

cvar_t *Picture::gWater;

static const char *c_vertex = R"(
varying vec4 spot, shore;
varying vec3 eye, ground;
void main()
{
	shore = gl_MultiTexCoord0;
	gl_Position = ftransform();
	spot = gl_Position;
	eye = (gl_ModelViewMatrix * gl_Vertex).xyz;
	ground = gl_Vertex.xyz;
}
)";

static const char *c_fragment = R"(
varying vec4 spot, shore; // How far the four sides are
varying vec3 eye, ground;
uniform sampler2D waves;
uniform vec4 right, up, back; // The camera
uniform float time;

vec2 slope(vec2 p) { return texture2D(waves, p).rg * 2.0 - 1.0; }

void main()
{
	vec2 uv = spot.xy / spot.w * 0.5 + 0.5;
	float away = -eye.z;

	vec2 w = slope(ground.xy / 420.0 + vec2(0.013, 0.008) * time)
		+ slope(ground.yx / 230.0 - vec2(0.017, -0.011) * time) * 0.6
		+ slope(ground.xy / 96.0 + vec2(-0.03, 0.036) * time) * 0.16;
	w /= 1.0 + away / 1800.0;

	vec3 top = normalize(gl_NormalMatrix * vec3(0.0, 0.0, 1.0));
	vec3 normal = normalize(gl_NormalMatrix * vec3(w * 0.022, 1.0));
	vec3 look = normalize(eye);

	// Into the water. Shallow water bends less, and nothing in front of it bends at all.
	float deep = max(far_at(uv) - away, 0.0);
	vec2 bend = (gl_NormalMatrix * vec3(w, 0.0)).xy * vec2(lens.x / lens.y, 1.0) * 0.022 * clamp(deep / 24.0, 0.15, 1.0);
	vec2 below = clamp(uv + bend, frame.xy, 1.0 - frame.xy);
	if (far_at(below) < away) below = uv;
	vec3 color = texture2D(scene, below).rgb;

	// Many lakes have no ground, and the sky shone up from below. Deep water is dark.
	float through = raw(below) >= 0.99999 ? 5000.0 : max(far_at(below) - away, 0.0);
	color *= mix(vec3(0.10, 0.13, 0.14), vec3(1.0), exp(-max(through - 60.0, 0.0) / 240.0));

	float facing = -dot(look, top);
	if (facing > 0.0)
	{
		vec3 way = reflect(look, normal);
		way = normalize(way + top * max(0.03 - dot(way, top), 0.0));

		// The way of the light across the screen, in even steps there. Steps in the world left out
		// thin things or found them several times: an oar had a row of stripes below it.
		float long_ = way.z > 0.0 ? min(5000.0, (-4.0 - eye.z) / way.z) : 5000.0;
		vec3 goal = eye + way * max(long_, 0.0);
		vec2 across = goal.xy * lens.xy / -goal.z * 0.5 + 0.5 - uv;

		// At the left and right edge the waves lead a little out of the picture. What
		// stands at the edge goes on there, or the reflection would end before it.
		vec2 room = (step(vec2(0.0), across) * vec2(1.5, 1.0) - vec2(0.25, 0.0) - uv) / (across + (step(vec2(0.0), across) * 2.0 - 1.0) * 0.000001);
		float all = clamp(min(room.x, room.y), 0.0, 1.0);
		float from_part = 1.0 / away, to_part = 1.0 / -goal.z;

		float seen = 0.0, last = 0.0, last_far = away, beside = 0.0;
		float start = grid(gl_FragCoord.xy);
		vec2 found = uv;

		float mirror = 0.05 + 0.95 * pow(1.0 - clamp(-dot(look, normal), 0.0, 1.0), 4.0);

		// Right below the eyes water hardly mirrors, so a rough look is enough
		float steps = floor(mix(5.0, 18.0, smoothstep(0.05, 0.3, mirror)));

		for (int i = 0; i < 18; i++)
		{
			if (float(i) >= steps) break;

			// Close ones first, for what stands in the water
			float s = min((float(i) + 0.3 + 0.7 * start) / (steps - 1.0), 1.0), t = all * s * (0.35 + 0.65 * s);
			vec2 q = uv + across * t;
			float there = 1.0 / mix(from_part, to_part, t);
			beside = max(-q.x, q.x - 1.0);
			q = clamp(q, frame.xy, 1.0 - frame.xy);

			float d = raw(q);
			seen = 0.0;
			if (d >= 0.99999) { seen = 1.0; found = q; }
			else
			{
				float e = range(d);
				if (there > e && last_far < e + 10.0 + e * 0.02)
				{
					float low = last, high = t;
					for (int k = 0; k < 4; k++)
					{
						float middle = (low + high) * 0.5;
						q = clamp(uv + across * middle, frame.xy, 1.0 - frame.xy);
						if (1.0 / mix(from_part, to_part, middle) > far_at(q)) high = middle; else low = middle;
					}
					q = clamp(uv + across * high, frame.xy, 1.0 - frame.xy);
					e = far_at(q);

					// Not where the light only goes by behind it
					if (raw(q) < 0.99999 && 1.0 / mix(from_part, to_part, high) - e < 5.0 + e * 0.02)
					{
						seen = 1.0;
						found = q;
						break;
					}
				}
			}
			last = t;
			last_far = there;
		}

		// What leaves at the top comes from the memory. The last row of the picture made
		// a long line out of every branch in it.
		float edge = (1.0 - smoothstep(0.08, 0.25, beside)) * smoothstep(0.0, 0.1, 1.0 - found.y);

		// What is not on the screen comes from the surroundings, or it would come and go
		// with every move of the camera.
		vec4 beyond = look_around(vec3(dot(way, vec3(right.x, up.x, back.x)), dot(way, vec3(right.y, up.y, back.y)), dot(way, vec3(right.z, up.z, back.z))));
		float sure = seen * edge;
		color = mix(color, mix(beyond.rgb, texture2D(scene, found).rgb, sure), max(sure, beyond.a) * mirror);
	}

	// A puddle ends somewhere on the floor, but not in a straight line.
	float side = min(min(shore.x, shore.y), min(shore.z, shore.w));
	vec2 rough = slope(ground.xy / 170.0) + slope(ground.yx / 61.0) * 0.5;
	float land = smoothstep(0.0, 16.0, side - 7.0 - 9.0 * (rough.x + rough.y));

	gl_FragColor = vec4(color, clamp(deep / 2.5, 0.0, 1.0) * land);
}
)";

// Slopes of many waves that fit into a square without a border
static GLuint MakeWaves()
{
	constexpr int SIZE = 256, COUNT = 28;
	constexpr GLuint TEXTURE = 0x4D571000;

	struct { int x, y; float phase, height; } waves[COUNT];
	unsigned seed = 7919;
	const auto random = [&] { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; };

	for (auto &wave : waves)
	{
		do
		{
			wave.x = static_cast<int>(random() * 23.0f) - 11;
			wave.y = static_cast<int>(random() * 23.0f) - 11;
		} while (wave.x * wave.x + wave.y * wave.y < 3);
		wave.phase = random() * 6.2832f;
		wave.height = 1.0f / powf(static_cast<float>(wave.x * wave.x + wave.y * wave.y), 1.1f);
	}

	std::vector<float> slopes(SIZE * SIZE * 2);
	float most = 0.0f;
	for (int y = 0; y < SIZE; y++)
		for (int x = 0; x < SIZE; x++)
		{
			float *out = &slopes[(y * SIZE + x) * 2];
			for (const auto &wave : waves)
			{
				const float height = wave.height * cosf((wave.x * x + wave.y * y) * 6.2832f / SIZE + wave.phase);
				out[0] += wave.x * height;
				out[1] += wave.y * height;
			}
			most = max(most, max(fabsf(out[0]), fabsf(out[1])));
		}

	// Fine steps, or a calm mirror shows them.
	std::vector<unsigned short> pixels(SIZE * SIZE * 4);
	for (int i = 0; i < SIZE * SIZE; i++)
		for (int k = 0; k < 2; k++)
			pixels[i * 4 + k] = static_cast<unsigned short>((slopes[i * 2 + k] / most * 0.5f + 0.5f) * 65535.0f);

	const auto &draw = U::Gfx::gl;
	draw.BindTexture(GL_TEXTURE_2D, TEXTURE);
	draw.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_SHORT, pixels.data());
	draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
	draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	gl.TexParameterf(GL_TEXTURE_2D, 0x84FE, 4.0f);
	gl.GenerateMipmap(GL_TEXTURE_2D);
	return TEXTURE;
}

// Whether the water goes on until a wall on this side. Deep water always does.
static float ShoreAt(const Vector &low, const Vector &high, int axis, bool is_high)
{
	constexpr float CLOSED = 10000.0f;
	constexpr int POINTS = 7;

	if (high.z - low.z > 20.0f)
		return CLOSED;

	int walls = 0;
	for (int i = 0; i < POINTS; i++)
	{
		const float part = (i + 0.5f) / POINTS;
		Vector at(low.x + (high.x - low.x) * part, low.y + (high.y - low.y) * part, high.z + 2.0f);
		at[axis] = is_high ? high[axis] + 4.0f : low[axis] - 4.0f;
		walls += G::Engine.PM_PointContents(at, nullptr) == CONTENTS_SOLID;
	}
	return walls * 2 > POINTS ? CLOSED : 0.0f;
}

// Copying the picture for it costs as much as a small effect, so only for water that the
// server sends now and that is in front of the camera.
static bool IsSeen(const cl_entity_t *entity)
{
	const auto *player = G::Engine.GetLocalPlayer();
	if (!entity || entity->curstate.skin != CONTENTS_WATER || !player || entity->curstate.messagenum != player->curstate.messagenum)
		return false;

	float turn[16], lens[16];
	gl.GetFloatv(GL_MODELVIEW_MATRIX, turn);
	gl.GetFloatv(GL_PROJECTION_MATRIX, lens);

	const auto &low = entity->curstate.mins, &high = entity->curstate.maxs;
	int out[5] = {};
	for (int i = 0; i < 4; i++)
	{
		const float at[] = { i & 1 ? high[0] : low[0], i & 2 ? high[1] : low[1], high[2], 1.0f };
		float eye[4] = {}, c[4] = {};
		for (int row = 0; row < 4; row++)
			for (int k = 0; k < 4; k++)
				eye[row] += turn[k * 4 + row] * at[k];
		for (int row = 0; row < 4; row++)
			for (int k = 0; k < 4; k++)
				c[row] += lens[k * 4 + row] * eye[k];
		out[0] += c[0] < -c[3];
		out[1] += c[0] > c[3];
		out[2] += c[1] < -c[3];
		out[3] += c[1] > c[3];
		out[4] += c[3] < 0.0f;
	}
	return std::ranges::find(out, 4) == std::end(out);
}

static const std::vector<const cl_entity_t *> &FindWater()
{
	static std::vector<const cl_entity_t *> seen;
	seen.clear();
	for (int i = 0; i < 1024; i++)
		if (const auto *entity = G::Engine.GetEntityByIndex(i); IsSeen(entity))
			seen.push_back(entity);
	return seen;
}

static bool Draw()
{
	static GLuint program, waves;
	static bool has_failed;

	if (!gWater || gWater->value <= 0.0f || has_failed || !U::Gfx::IsReady() || !HasGl())
		return false;

	const auto &seen = FindWater();
	if (seen.empty())
		return true;

	const auto &draw = U::Gfx::gl;
	draw.PushAttrib(GL_ALL_ATTRIB_BITS);

	if (!program)
	{
		program = MakeProgram("water", c_vertex, (std::string(c_look_around) + c_fragment).c_str());
		if (!program)
		{
			has_failed = true;
			draw.PopAttrib();
			return false;
		}
		waves = MakeWaves();
	}

	const auto view = GetView();
	Prepare(COPY_COLOR, view);
	Prepare(COPY_DEPTH, view);
	PaintAround(view);

	Bind(1, COPY_DEPTH);
	draw.ActiveTexture(0x84C2);
	draw.BindTexture(GL_TEXTURE_2D, waves);
	Bind(0, COPY_COLOR);

	draw.Enable(GL_DEPTH_TEST);
	draw.DepthFunc(GL_LEQUAL);
	draw.DepthMask(GL_FALSE);
	draw.Disable(GL_CULL_FACE);
	draw.Disable(GL_ALPHA_TEST);
	draw.Enable(GL_BLEND);
	draw.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	gl.UseProgram(program);
	SetView(program, view);
	SendCamera(program);
	BindAround(program);
	gl.Uniform1i(gl.GetUniformLocation(program, "waves"), 2);
	gl.Uniform1f(gl.GetUniformLocation(program, "time"), fmodf(G::Engine.GetClientTime(), 3000.0f));

	static const auto pfnTexCoord4f = reinterpret_cast<decltype(&::glTexCoord4f)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glTexCoord4f"));

	draw.Begin(GL_QUADS);
	for (const auto *entity : seen)
	{
		const auto &low = entity->curstate.mins, &high = entity->curstate.maxs;
		const float west = ShoreAt(low, high, 0, false), east = ShoreAt(low, high, 0, true);
		const float south = ShoreAt(low, high, 1, false), north = ShoreAt(low, high, 1, true);
		const float wide = high[0] - low[0], tall = high[1] - low[1];

		const auto corner = [&](bool is_east, bool is_north)
			{
				pfnTexCoord4f(west + (is_east ? wide : 0.0f), east + (is_east ? 0.0f : wide), south + (is_north ? tall : 0.0f), north + (is_north ? 0.0f : tall));
				draw.Vertex3f(is_east ? high[0] : low[0], is_north ? high[1] : low[1], high[2]);
			};
		corner(false, false);
		corner(false, true);
		corner(true, true);
		corner(true, false);
	}
	draw.End();

	gl.UseProgram(0);
	draw.PopAttrib();
	return true;
}

//
// The game draws its water last, over messages, rain, smoke and the phone in Simon's hand.
// This one comes first, as long as the game wants water. Never later: the weapon has put
// its own depth into the picture by then.
//

static DWORD gWanted;
static bool gCanDraw = true;

// The depth had the ground of a lake, or the sky if there was none. So the mist was as thick
// over the water as over the whole sky, with a bright line around everything in front of it.
void Picture::AddWaterDepth()
{
	if (!gWanted || GetTickCount() - gWanted > 300 || !U::Gfx::IsReady() || !HasGl() || !NeedsDepth())
		return;

	const auto &seen = FindWater();
	if (seen.empty())
		return;

	static const auto pfnColorMask = reinterpret_cast<decltype(&::glColorMask)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glColorMask"));
	const auto &draw = U::Gfx::gl;
	draw.PushAttrib(GL_ALL_ATTRIB_BITS);
	draw.ActiveTexture(0x84C0);
	draw.Disable(GL_TEXTURE_2D);
	draw.Disable(GL_BLEND);
	draw.Disable(GL_ALPHA_TEST);
	draw.Disable(GL_CULL_FACE);
	draw.Enable(GL_DEPTH_TEST);
	draw.DepthFunc(GL_LEQUAL);
	draw.DepthMask(GL_TRUE);
	pfnColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);

	draw.Begin(GL_QUADS);
	for (const auto *entity : seen)
	{
		const auto &low = entity->curstate.mins, &high = entity->curstate.maxs;
		draw.Vertex3f(low[0], low[1], high[2]);
		draw.Vertex3f(low[0], high[1], high[2]);
		draw.Vertex3f(high[0], high[1], high[2]);
		draw.Vertex3f(high[0], low[1], high[2]);
	}
	draw.End();
	draw.PopAttrib();
	KeepDepth(true); // A new copy
}

void Picture::DrawWaterFirst()
{
	if (gWanted && GetTickCount() - gWanted < 300)
		gCanDraw = Draw();
}

bool Picture::DrawWater()
{
	if (!gWater || gWater->value <= 0.0f || !gCanDraw)
	{
		// Once more later, a mod or a map may have been the reason.
		gCanDraw = true;
		gWanted = 0;
		return false;
	}

	gWanted = GetTickCount();
	return true;
}
