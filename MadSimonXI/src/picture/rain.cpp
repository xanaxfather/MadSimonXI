#include "rain.hpp"
#include "picture_internal.hpp"
#include "sky_dome.hpp"
#include "wet_ground.hpp"

#include <algorithm>
#include <cmath>

#include "common/settings.hpp"
#include "utils/gfx.hpp"

using namespace Picture;

//
// The game draws each drop as a triangle that stands upright, 92 units high and 16 wide at
// the top. From below that is a flat wedge, a drop next to the eyes crosses the whole picture,
// and with something in both hands all of it was drawn twice. Here a drop is a thin line along
// the way it falls that turns to the eyes. So it gets short when it comes towards them, and
// looking up they all spread from the point above, like real rain.
//

namespace
{
	struct Drip_t
	{
		float born, lowest;
		Vector at;
		float alpha, wind[2];
		int lands;
	};
	struct Chunk_t
	{
		int next;
		Drip_t drip;
	};

	// The rain of the game, see wet_ground.cpp
	struct Weather_t
	{
		int drips;
		float distance, wind[2], random[2];
		int is_snow;
		float height;
	};

	cvar_t *gOn;
	Chunk_t *const *gDrips;
	const Weather_t *gWeather;
	void(__cdecl *orgDrawRain)();

	Vector gEye, gRight, gUp, gBack;
	float gPixel;
	BYTE gColor[3], gRim[3]; // Water is bright in the middle and dark at its rim

	void Point(const Vector &at, float alpha, bool is_dark = false)
	{
		const auto &draw = U::Gfx::gl;
		const BYTE *const color = is_dark ? gRim : gColor;
		draw.Color4ub(color[0], color[1], color[2], BYTE(std::clamp(alpha, 0.0f, 1.0f) * 255.0f));
		draw.Vertex3f(at.x, at.y, at.z);
	}

	float Hash(unsigned n)
	{
		n = (n << 13) ^ n;
		return static_cast<float>((n * (n * n * 15731u + 789221u) + 1376312589u) & 0x7FFFFFFFu) / 2147483648.0f;
	}

	void __cdecl hkDrawRain()
	{
		if (!Rain::IsOn() || gWeather->is_snow || !U::Gfx::IsReady() || !HasGl())
			return orgDrawRain();

		// The left hand is drawn alone over the finished picture
		const Chunk_t *const all = *gDrips;
		if (!all || !all[0].next || IsHandPass())
			return;

		const float light = Rain::Light(), range = max(gWeather->distance, 200.0f), top = gWeather->height;
		// Never darker than the sky behind it, or a flash of lightning is full of black lines
		const float flash = SkyDome::Flash() * 1.35f;
		Rain::Begin(max(light * 1.85f + 0.07f, flash), max(light * 1.92f + 0.08f, flash), max(light * 2.0f + 0.09f, flash));

		// Looking up the few hundred of the game are too thin, as each is only a dash there
		int count = 0;
		for (int i = all[0].next; i && count < 4000; i = all[i].next)
			count++;
		const int more = count < 500 ? 6 : count < 1000 ? 4 : count < 2000 ? 2 : 0;

		count = 0;
		for (int i = all[0].next; i && count < 4000; i = all[i].next, count++)
		{
			const Drip_t &drip = all[i].drip;
			const Vector speed(drip.wind[0], drip.wind[1], -900.0f);
			const auto fade = [&](const Vector &at)
			{
				// They begin in the sky and end at the edge of the rain, both without a border
				return std::clamp((top - at.z) / 160.0f, 0.0f, 1.0f) * std::clamp((range - (at - gEye).Length2D()) / (range * 0.35f), 0.0f, 1.0f) * drip.alpha * 5.5f;
			};
			Rain::Streak(drip.at, speed, 34.0f, fade(drip.at));

			// More drops beside it, where nothing is above them. The game knows only the height of its own
			for (int j = 0; j < more; j++)
			{
				const Vector at = drip.at + Vector(Hash(i * 18 + j * 3) - 0.5f, Hash(i * 18 + j * 3 + 1) - 0.5f, (Hash(i * 18 + j * 3 + 2) - 0.5f) * 0.8f) * 320.0f;
				if (Wet::IsOpen(at))
					Rain::Streak(at, speed, 34.0f, fade(at) * 0.8f);
			}
		}
		Rain::End();
	}
}

bool Rain::IsOn() { return gOn && gOn->value > 0.0f; }

void Rain::Register() { gOn = Settings::Register("smn_better_rain", "1"); }

bool Rain::Install(const Fixes::Module &client)
{
	// The start of DrawRain, with "mov eax, [g_dripsArray]" and "cmp [Rain.weatherMode], 0"
	const auto code = client.At<BYTE>(0x92850);
	if (memcmp(code, "\x55\x8B\xEC\x83\xE4\xF8\x83\xEC\x50\xA1", 10) || code[0x14] != 0xA1 || code[0x39] != 0x83 || code[0x3A] != 0x3D)
		return false;

	gDrips = *reinterpret_cast<Chunk_t *const *const *>(code + 0x15);
	gWeather = reinterpret_cast<const Weather_t *>(*reinterpret_cast<const BYTE *const *>(code + 0x3B) - offsetof(Weather_t, is_snow));
	return client.Hook(0x92850, hkDrawRain, &orgDrawRain);
}

float Rain::Light()
{
	static float s_light = 0.4f, s_time;
	const float now = G::Engine.GetClientTime();
	if (now == s_time)
		return s_light;

	Vector here = gEye;
	if (const auto me = G::Engine.GetLocalPlayer())
		here = me->origin;
	float color[3] = {};
	G::Engine.pTriAPI->LightAtPoint(here, color);
	const float wanted = 0.13f + 0.62f * powf(std::clamp((color[0] + color[1] + color[2]) / 765.0f, 0.0f, 1.0f), 0.6f);
	const float passed = now - s_time;
	s_light = passed < 0.0f || passed > 1.0f ? wanted : s_light + (wanted - s_light) * min(passed * 2.0f, 1.0f);
	s_time = now;
	return s_light;
}

void Rain::Begin(float red, float green, float blue, bool is_glowing)
{
	// Where the camera really is, also if it is not in Simon's head
	float m[16];
	gl.GetFloatv(GL_MODELVIEW_MATRIX, m);
	gRight = Vector(m[0], m[4], m[8]);
	gUp = Vector(m[1], m[5], m[9]);
	gBack = Vector(m[2], m[6], m[10]);
	gEye = (gRight * m[12] + gUp * m[13] + gBack * m[14]) * -1.0f;
	const auto view = GetView();
	gPixel = 2.0f / max(view.projection[1] * view.box[3], 1.0f);

	const float color[] = { red, green, blue };
	for (int i = 0; i < 3; i++)
	{
		gColor[i] = BYTE(std::clamp(color[i], 0.0f, 1.0f) * 255.0f);
		gRim[i] = SkyDome::Flash() > 0.02f ? gColor[i] : gColor[i] * 2 / 5;
	}

	const auto &draw = U::Gfx::gl;
	draw.PushAttrib(GL_ALL_ATTRIB_BITS);
	draw.Disable(GL_TEXTURE_2D);
	draw.Disable(GL_ALPHA_TEST);
	draw.Disable(GL_CULL_FACE);
	draw.Enable(GL_BLEND);
	draw.BlendFunc(GL_SRC_ALPHA, is_glowing ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
	draw.DepthMask(GL_FALSE);
	draw.ShadeModel(GL_SMOOTH);
	draw.Begin(GL_QUADS);
}

void Rain::End()
{
	U::Gfx::gl.End();
	U::Gfx::gl.PopAttrib();
}

bool Rain::IsBehind(const Vector &at, float by) { return DotProduct(at - gEye, gBack) > by; }

void Rain::Streak(const Vector &head, const Vector &velocity, float length, float strength)
{
	if (strength <= 0.02f || IsBehind(head, length))
		return;

	const Vector way = velocity * (1.0f / max(velocity.Length(), 1.0f)), tail = head - way * length;
	const Vector a = head - gEye, b = tail - gEye;

	// The part that is closest to the eyes says how much of it can be seen: water on the
	// lashes is no line
	const float closest = (a - way * std::clamp(DotProduct(a, way), 0.0f, length)).Length();
	const float close = std::clamp((closest - 14.0f) / 50.0f, 0.0f, 1.0f);
	if (close <= 0.0f)
		return;

	Vector side = CrossProduct(way, a);
	const float across = side.Length();
	side = across > 0.01f ? side * (1.0f / across) : gRight;

	// Never thinner than a pixel, that would flicker. It gets fainter instead.
	constexpr float Thick = 0.15f;
	const float head_wide = max(Thick, a.Length() * gPixel * 1.1f), tail_wide = max(Thick * 0.5f, b.Length() * gPixel * 1.0f);
	const float alpha = strength * close * std::clamp(Thick / head_wide, 0.45f, 1.0f);

	// Thins out to the top. The dark rim lets it be seen in front of a bright sky
	for (const float way_out : { -1.0f, 1.0f })
	{
		const Vector head_side = side * (head_wide * way_out), tail_side = side * (tail_wide * way_out);
		Point(head, alpha);
		Point(head + head_side, alpha * 0.32f, true);
		Point(tail + tail_side, 0.0f, true);
		Point(tail, alpha * 0.12f);

		Point(head + head_side, alpha * 0.32f, true);
		Point(head + head_side * 1.9f, 0.0f, true);
		Point(tail + tail_side * 1.9f, 0.0f, true);
		Point(tail + tail_side, 0.0f, true);
	}
}

void Rain::Flake(const Vector &at, float size, float strength)
{
	// Round, and soft at the edge: eight points around the middle, as four quads
	static const float c_round[8][2] = { { 1, 0 }, { 0.707f, 0.707f }, { 0, 1 }, { -0.707f, 0.707f }, { -1, 0 }, { -0.707f, -0.707f }, { 0, -1 }, { 0.707f, -0.707f } };
	for (int j = 0; j < 8; j += 2)
	{
		Point(at, strength);
		for (int k = j; k <= j + 2; k++)
			Point(at + gRight * (size * c_round[k & 7][0]) + gUp * (size * c_round[k & 7][1]), 0.0f);
	}
}
