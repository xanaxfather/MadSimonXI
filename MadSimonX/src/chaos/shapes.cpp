#include "events.hpp"

#include <Windows.h>
#include <gl/GL.h>

#include "utils/gfx.hpp"

#include <algorithm>
#include <cmath>

using namespace Chaos;

//
// Simple shapes in the world: rings, discs, balls and strands. The engine has beams and
// sprites for that, but only so many of them, and many events can run at once.
//

struct Shape_t
{
	enum Kind_t { RING, DISC, BALL, STRAND, ROCK } kind;
	Vector at, normal;
	float radius, width;
	Color middle, edge;
	float alpha;
	bool is_glowing;
};

constexpr size_t Most = 220;

static std::vector<Shape_t> gShapes;

static void Add(const Shape_t &shape)
{
	if (gShapes.size() < Most && shape.alpha > 0.01f && shape.radius > 0.0f)
		gShapes.push_back(shape);
}

void Chaos::Ring(const Vector &at, const Vector &normal, float radius, float width, const Color &color, float alpha)
{
	Add({ Shape_t::RING, at, normal, radius, width, color, color, alpha, true });
}

void Chaos::Disc(const Vector &at, const Vector &normal, float radius, const Color &middle, const Color &edge, float alpha, bool is_glowing)
{
	Add({ Shape_t::DISC, at, normal, radius, 0.0f, middle, edge, alpha, is_glowing });
}

void Chaos::Ball(const Vector &at, float radius, const Color &color, float alpha, bool is_glowing)
{
	Add({ Shape_t::BALL, at, Vector(0.0f, 0.0f, 1.0f), radius, 0.0f, color, color, alpha, is_glowing });
}

void Chaos::Strand(const Vector &from, const Vector &to, float width, const Color &color, float alpha)
{
	Add({ Shape_t::STRAND, from, to, 1.0f, width, color, color, alpha, false });
}

void Chaos::Rock(const Vector &at, float radius, const Vector &turn, int seed)
{
	// As bright as the place it is in
	float light[3] = { 90.0f, 90.0f, 90.0f };
	if (G::Engine.pTriAPI && G::Engine.pTriAPI->LightAtPoint)
	{
		Vector place = at;
		G::Engine.pTriAPI->LightAtPoint(place, light);
	}
	auto shade = [](float v) { return static_cast<int>(std::clamp(v * 1.1f + 32.0f, 32.0f, 200.0f)); };
	Add({ Shape_t::ROCK, at, turn, radius, static_cast<float>(seed), Color(shade(light[0]), shade(light[1] * 0.96f), shade(light[2] * 0.90f)), Color(0, 0, 0), 1.0f, false });
}

// Twenty faces, and every corner a bit off. It is round enough to be drawn without
// the depth: what faces away is left out.
static void DrawRock(const Shape_t &s, const Vector &camera)
{
	static const float c_corners[12][3] = { { -0.526f, 0.0f, 0.851f }, { 0.526f, 0.0f, 0.851f }, { -0.526f, 0.0f, -0.851f }, { 0.526f, 0.0f, -0.851f }, { 0.0f, 0.851f, 0.526f }, { 0.0f, 0.851f, -0.526f },
		{ 0.0f, -0.851f, 0.526f }, { 0.0f, -0.851f, -0.526f }, { 0.851f, 0.526f, 0.0f }, { -0.851f, 0.526f, 0.0f }, { 0.851f, -0.526f, 0.0f }, { -0.851f, -0.526f, 0.0f } };
	static const unsigned char c_faces[20][3] = { { 0, 4, 1 }, { 0, 9, 4 }, { 9, 5, 4 }, { 4, 5, 8 }, { 4, 8, 1 }, { 8, 10, 1 }, { 8, 3, 10 }, { 5, 3, 8 }, { 5, 2, 3 }, { 2, 7, 3 },
		{ 7, 10, 3 }, { 7, 6, 10 }, { 7, 11, 6 }, { 11, 0, 6 }, { 0, 1, 6 }, { 6, 1, 10 }, { 9, 0, 11 }, { 9, 11, 2 }, { 9, 2, 5 }, { 7, 2, 11 } };

	auto &&gl = U::Gfx::gl;
	const float cx = cosf(s.normal.x), sx = sinf(s.normal.x), cz = cosf(s.normal.z), sz = sinf(s.normal.z);
	Vector corners[12];
	for (int i = 0; i < 12; i++)
	{
		const float off = s.radius * (0.82f + 0.09f * ((static_cast<int>(s.width) * 7 + i * 5) % 5));
		const float x = c_corners[i][0] * off * 1.2f, y = c_corners[i][1] * off, z = c_corners[i][2] * off * 0.85f;
		const float y2 = y * cx - z * sx, z2 = y * sx + z * cx;
		corners[i] = s.at + Vector(x * cz - y2 * sz, x * sz + y2 * cz, z2);
	}

	gl.Begin(GL_TRIANGLES);
	for (int i = 0; i < 20; i++)
	{
		const Vector &a = corners[c_faces[i][0]], &b = corners[c_faces[i][1]], &c = corners[c_faces[i][2]];
		const Vector middle = (a + b + c) / 3.0f;
		Vector normal = CrossProduct(b - a, c - a).Normalize();
		if (DotProduct(normal, middle - s.at) < 0.0f)
			normal = normal * -1.0f;
		if (DotProduct(normal, camera - middle) <= 0.0f)
			continue;

		const float bright = 0.55f + 0.35f * normal.z + 0.10f * normal.x + 0.05f * (i % 3);
		gl.Color4ub(static_cast<GLubyte>(s.middle.r * bright), static_cast<GLubyte>(s.middle.g * bright), static_cast<GLubyte>(s.middle.b * bright), 255);
		gl.Vertex3f(a.x, a.y, a.z);
		gl.Vertex3f(b.x, b.y, b.z);
		gl.Vertex3f(c.x, c.y, c.z);
	}
	gl.End();
}

void Chaos::ForgetShapes()
{
	gShapes.clear();
}

void Chaos::DrawShapes()
{
	if (gShapes.empty() || !U::Gfx::IsReady())
		return;

	constexpr int Corners = 32;
	static float s_circle[Corners + 1][2];
	if (s_circle[0][0] == 0.0f)
	{
		for (int i = 0; i <= Corners; i++)
		{
			s_circle[i][0] = cosf(i * 6.2831853f / Corners);
			s_circle[i][1] = sinf(i * 6.2831853f / Corners);
		}
	}

	// The camera can be somewhere else than Simon.
	static const auto s_get = reinterpret_cast<decltype(&::glGetFloatv)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glGetFloatv"));
	if (!s_get)
		return;
	float m[16];
	s_get(GL_MODELVIEW_MATRIX, m);
	const Vector right(m[0], m[4], m[8]), up(m[1], m[5], m[9]), back(m[2], m[6], m[10]);

	const Vector camera = right * -m[12] - up * m[13] - back * m[14];

	auto &&gl = U::Gfx::gl;
	auto color = [&](const Color &c, float a) { gl.Color4ub(c.r, c.g, c.b, static_cast<GLubyte>(std::clamp(a, 0.0f, 1.0f) * 255.0f)); };
	auto vertex = [&](const Vector &v) { gl.Vertex3f(v.x, v.y, v.z); };

	gl.PushAttrib(GL_ALL_ATTRIB_BITS);
	gl.Disable(GL_TEXTURE_2D);
	gl.Disable(GL_ALPHA_TEST);
	gl.Disable(GL_CULL_FACE);
	gl.Disable(GL_FOG);
	gl.Enable(GL_BLEND);
	gl.Enable(GL_DEPTH_TEST);
	gl.ShadeModel(GL_SMOOTH);
	gl.DepthMask(GL_FALSE);

	for (auto &&s : gShapes)
	{
		gl.BlendFunc(GL_SRC_ALPHA, s.is_glowing ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);

		if (s.kind == Shape_t::ROCK)
		{
			DrawRock(s, camera);
			continue;
		}

		if (s.kind == Shape_t::STRAND)
		{
			const Vector side = CrossProduct(s.normal - s.at, back).Normalize() * (s.width * 0.5f);
			gl.Begin(GL_QUADS);
			color(s.middle, s.alpha);
			vertex(s.at - side);
			vertex(s.at + side);
			vertex(s.normal + side);
			vertex(s.normal - side);
			gl.End();
			continue;
		}

		Vector x = right, y = up;
		if (s.kind != Shape_t::BALL)
		{
			x = CrossProduct(s.normal, fabsf(s.normal.z) > 0.9f ? Vector(1.0f, 0.0f, 0.0f) : Vector(0.0f, 0.0f, 1.0f)).Normalize();
			y = CrossProduct(s.normal, x);
		}
		auto point = [&](int i, float radius) { return s.at + x * (s_circle[i][0] * radius) + y * (s_circle[i][1] * radius); };

		if (s.kind == Shape_t::RING)
		{
			// Bright in the middle of the band, soft on both sides
			for (float side : { -1.0f, 1.0f })
			{
				gl.Begin(GL_TRIANGLE_STRIP);
				for (int i = 0; i <= Corners; i++)
				{
					color(s.middle, s.alpha);
					vertex(point(i, s.radius));
					color(s.middle, 0.0f);
					vertex(point(i, max(s.radius + side * s.width, 0.0f)));
				}
				gl.End();
			}
			continue;
		}

		const bool is_ball = s.kind == Shape_t::BALL;
		const bool is_solid = is_ball && !s.is_glowing;

		gl.Begin(GL_TRIANGLE_FAN);
		if (is_solid)
		{
			// A light from above makes it round.
			auto lighter = [](unsigned char c) { return static_cast<unsigned char>(c + (255 - c) * 0.55f); };
			color(Color(lighter(s.middle.r), lighter(s.middle.g), lighter(s.middle.b)), s.alpha);
			vertex(s.at + x * (s.radius * -0.3f) + y * (s.radius * 0.35f));
			color(Color(static_cast<int>(s.edge.r * 0.6f), static_cast<int>(s.edge.g * 0.6f), static_cast<int>(s.edge.b * 0.6f)), s.alpha);
		}
		else
		{
			color(s.middle, s.alpha);
			vertex(s.at);
			color(s.edge, s.is_glowing ? 0.0f : s.alpha);
		}
		for (int i = 0; i <= Corners; i++)
			vertex(point(i, s.radius));
		gl.End();
	}

	gl.PopAttrib();
}
