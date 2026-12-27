#include "events.hpp"

#include <Windows.h>
#include <gl/GL.h>

#include "common/simon.h"

#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

#include <algorithm>

using namespace Chaos;

static Vector Middle(const edict_t *ent)
{
	return (ent->v.absmin + ent->v.absmax) * 0.5f;
}

static void Toss(edict_t *ent, const Vector &velocity)
{
	ent->v.flags &= ~FL_ONGROUND;
	ent->v.groundentity = nullptr;
	G::Server.pfnSetOrigin(ent, ent->v.origin + Vector(0.0f, 0.0f, 2.0f));
	ent->v.velocity = velocity;
}

static void Blast(const Vector &at, float radius, float damage, float scale)
{
	Explosion(at, scale);

	for (auto ent : Monsters(4000.0f))
	{
		const float dist = (Middle(ent) - at).Length();
		if (dist < radius)
			HurtMonster(ent, damage * (1.0f - 0.6f * dist / radius));
	}

	const Vector to = Me()->v.origin - at;
	const float dist = to.Length();
	if (dist < radius)
	{
		Hurt(damage * 0.35f * (1.0f - dist / radius));
		Push(to.Normalize() * 260.0f * (1.0f - dist / radius) + Vector(0.0f, 0.0f, 120.0f));
	}
	Shake(std::clamp(1400.0f / max(dist, 100.0f), 0.5f, 9.0f), 0.8f);
}

// Weather

// Stateless: the place of every drop comes from its number and the time.
void Chaos::DrawWeather()
{
	const int kind = gFrame.weather;
	if (kind == WEATHER_NONE || !U::Gfx::IsReady())
		return;

	struct Look_t { float r, g, b, a, speed, length, sway, size; };
	static const Look_t c_looks[] =
	{
		{},
		{ 0.65f, 0.72f, 0.82f, 0.50f, 620.0f, 30.0f, 0.0f, 0.0f },  // Rain
		{ 0.95f, 0.97f, 1.00f, 1.00f, 62.0f, 0.0f, 16.0f, 1.7f },   // Snow
		{ 0.62f, 0.02f, 0.02f, 0.90f, 520.0f, 24.0f, 0.0f, 0.0f },  // Blood
		{ 1.00f, 0.48f, 0.08f, 1.00f, -70.0f, 0.0f, 22.0f, 1.1f },  // Embers
		{ 0.62f, 0.60f, 0.58f, 0.95f, 38.0f, 0.0f, 24.0f, 1.5f },   // Ash
	};
	const Look_t &look = c_looks[kind];

	constexpr float Box = 620.0f, High = 320.0f;
	const int count = static_cast<int>((look.size > 0.0f ? 4200 : 3400) * std::clamp(gFrame.weather_strength, 0.0f, 1.5f));
	const float time = G::Engine.GetClientTime();
	const Vector eyes = Eyes(), right = Right(), ahead = FlatForward();

	auto &&gl = U::Gfx::gl;
	gl.PushAttrib(GL_ALL_ATTRIB_BITS);
	gl.Disable(GL_TEXTURE_2D);
	gl.Disable(GL_ALPHA_TEST);
	gl.Disable(GL_CULL_FACE);
	gl.Enable(GL_BLEND);
	gl.BlendFunc(GL_SRC_ALPHA, kind == WEATHER_EMBERS ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
	gl.DepthMask(GL_FALSE);
	gl.Begin(GL_QUADS);

	// A number from 0 to 1 out of the drop's own number
	auto hash = [](unsigned n)
		{
			n = (n << 13) ^ n;
			return static_cast<float>((n * (n * n * 15731u + 789221u) + 1376312589u) & 0x7FFFFFFFu) / 2147483648.0f;
		};
	// Keeps it in the box around the player
	auto wrap = [](float x, float center, float size) { return center + (x - center) - size * floorf((x - center) / size + 0.5f); };

	for (int i = 0; i < count; i++)
	{
		const float h1 = hash(i * 4 + 1), h2 = hash(i * 4 + 2), h3 = hash(i * 4 + 3), h4 = hash(i * 4 + 4);

		float x = wrap(h1 * Box, eyes.x, Box), y = wrap(h2 * Box, eyes.y, Box);
		const float z = wrap(h3 * High - time * look.speed * (0.75f + h4 * 0.5f), eyes.z + 40.0f, High);
		x += sinf(time * (0.6f + h4) + h1 * 20.0f) * look.sway;
		y += cosf(time * (0.5f + h3) + h2 * 20.0f) * look.sway;

		const float dx = x - eyes.x, dy = y - eyes.y, dist = sqrtf(dx * dx + dy * dy);
		if (!gFrame.thirdperson && dx * ahead.x + dy * ahead.y < -40.0f)
			continue;

		const float a = look.a * std::clamp(1.0f - dist / (Box * 0.5f), 0.0f, 1.0f) * std::clamp((dist - (look.size > 0.0f ? 30.0f : 12.0f)) / 30.0f, 0.0f, 1.0f);
		if (a <= 0.02f)
			continue;

		const float blink = kind == WEATHER_EMBERS ? 0.6f + 0.4f * sinf(time * 9.0f + h1 * 60.0f) : 1.0f;
		gl.Color4ub(static_cast<GLubyte>(look.r * 255.0f), static_cast<GLubyte>(look.g * 255.0f), static_cast<GLubyte>(look.b * 255.0f), static_cast<GLubyte>(a * blink * 255.0f));

		if (look.size <= 0.0f)
		{
			constexpr float Thick = 0.12f;
			gl.Vertex3f(x - right.x * Thick, y - right.y * Thick, z);
			gl.Vertex3f(x + right.x * Thick, y + right.y * Thick, z);
			gl.Vertex3f(x + right.x * Thick + 1.2f, y + right.y * Thick, z - look.length);
			gl.Vertex3f(x - right.x * Thick + 1.2f, y - right.y * Thick, z - look.length);
			continue;
		}

		// Round, and soft at the edge: eight points around the middle, as four quads
		static const float c_round[8][2] = { { 1, 0 }, { 0.707f, 0.707f }, { 0, 1 }, { -0.707f, 0.707f }, { -1, 0 }, { -0.707f, -0.707f }, { 0, -1 }, { 0.707f, -0.707f } };
		const float s = look.size * (0.6f + h4 * 0.9f) * 1.5f;
		const GLubyte red = static_cast<GLubyte>(look.r * 255.0f), green = static_cast<GLubyte>(look.g * 255.0f), blue = static_cast<GLubyte>(look.b * 255.0f);
		for (int j = 0; j < 8; j += 2)
		{
			gl.Color4ub(red, green, blue, static_cast<GLubyte>(a * blink * 255.0f));
			gl.Vertex3f(x, y, z);
			gl.Color4ub(red, green, blue, 0);
			for (int k = j; k <= j + 2; k++)
				gl.Vertex3f(x + right.x * s * c_round[k & 7][0], y + right.y * s * c_round[k & 7][0], z + s * c_round[k & 7][1]);
		}
	}

	gl.End();
	gl.PopAttrib();
}

// HUD

static void DrawChambers(const Run_t &r)
{
	using namespace U::Gfx;

	const float x = Width() / 2.0f, left = r.Left();
	SmearText(x - TextWidth("RUSSIAN ROULETTE", 26) / 2.0f, 470.0f, "RUSSIAN ROULETTE", 26, White);
	for (int i = 0; i < 6; i++)
	{
		const bool now = i == static_cast<int>(r.t * 5.0f) % 6;
		Rect(x - 93.0f + i * 32.0f, 512.0f, 26.0f, 26.0f, now ? (left < 1.0f ? Red : White) : Color(60, 58, 54), now ? 0.95f : 0.8f);
	}
}

void Chaos::AddWorldEvents()
{
	auto add = [](Event_t e) { Events().push_back(std::move(e)); };

	// Health

	add({ "heal", "First Aid", CAT_HEALTH, 0, IS_NICE, { "A bandage", "Good as new" },
		[](Run_t &r)
		{
			Heal(r.v ? 100.0f : 30.0f);
			Sound("items/smallmedkit1.wav");
		} });

	add({ "neardeath", "Near Death", CAT_HEALTH, 25, USES_HEALTH | IS_ALONE | IS_NASTY, { "You get it back later", "For good", "Half of it" },
		[](Run_t &r)
		{
			auto &&v = Me()->v;
			if (r.first)
			{
				r.f[0] = v.health;
				v.health = r.v == 2 ? max(ceilf(v.health * 0.5f), 1.0f) : min(v.health, 2.0f);
				Sound("player/heartbeat_death.wav", 0.9f);
			}
			if (r.v == 0 && r.last && v.health > 0.0f)
			{
				v.health = max(v.health, r.f[0]);
				Sound("player/go_to_heal.wav", 0.8f);
			}
		} });

	add({ "regen", "Regeneration", CAT_HEALTH, 30, USES_HEALTH | IS_NICE, { "Slow", "Fast", "Only if you stand still" },
		[](Run_t &r)
		{
			if (r.Every(r.v == 0 ? 1.0f : 0.35f) && (r.v != 2 || Me()->v.velocity.Length() < 20.0f))
				Heal(1.0f);
		} });

	add({ "bleeding", "Bleeding", CAT_HEALTH, 22, USES_HEALTH | IS_NASTY, { "Slowly", "When you move", "When you stand still" },
		[](Run_t &r)
		{
			const bool moves = Me()->v.velocity.Length2D() > 40.0f;
			if (!r.Every(1.3f) || r.first || (r.v == 1 && !moves) || (r.v == 2 && moves))
				return;

			Hurt(2.0f);
			Vector at = Me()->v.origin, dir(0.0f, 0.0f, -1.0f);
			G::Engine.pEfxAPI->R_BloodStream(at, dir, 70, 60);
		} });

	add({ "untouchable", "Untouchable", CAT_HEALTH, 20, USES_HEALTH | IS_ALONE | IS_NICE, { "Golden", "Rainbow" },
		[](Run_t &r)
		{
			auto &&v = Me()->v;
			if (r.first)
				r.i[0] = v.flags & FL_GODMODE;

			if (!r.last)
				v.flags |= FL_GODMODE;
			else if (!r.i[0])
				v.flags &= ~FL_GODMODE;

			const Color c = r.v ? Hue(r.t * 0.6f) : Color(255, 205, 80);
			Light(21, v.origin, 260.0f, c);
		} });

	add({ "tireless", "Endless Breath", CAT_HEALTH, 35, USES_STAMINA | IS_NICE, { "Run as long as you want" },
		[](Run_t &) { HoldVar("smn_infinite_stamina", 1.0f); } });

	add({ "exhausted", "Out of Breath", CAT_HEALTH, 22, USES_STAMINA | IS_NASTY, { "Exhausted", "Asthma" },
		[](Run_t &r)
		{
			if (r.v == 0)
				HoldFloat(&Player()->m_fStamina, 0.0f);
			else if (Player()->m_fStamina > 25.0f)
				Player()->m_fStamina = 25.0f;
			if (r.Every(4.5f))
				Sound("player/player_out_of_breath.wav", 0.7f);
		} });

	add({ "roulette", "Russian Roulette", CAT_HEALTH, 4.5f, IS_NASTY, { "One bullet", "Three bullets" },
		[](Run_t &r)
		{
			if (r.Every(0.35f) && !r.last)
				Sound("weapons/weapon_fire_empty.wav", 0.6f);
			Draw2D(DrawChambers, r);
			if (!r.last)
				return;

			if (RandomInt(1, 6) <= (r.v ? 3 : 1))
			{
				Sound("weapons/explode3.wav", 0.9f, 140);
				Hurt(45.0f);
				Punch(-30.0f, 10.0f, 15.0f);
				Caption("Bang", 2.0f, 40);
			}
			else
			{
				Sound("weapons/weapon_fire_empty.wav");
				Heal(15.0f);
				Caption("Click", 2.0f, 40);
			}
		} });

	add({ "glasscannon", "Glass Cannon", CAT_HEALTH, 25, USES_HEALTH | IS_ALONE | USES_WEAPON | NEEDS_GUN, { "10 health, deadly bullets", "Half health, strong bullets" },
		[](Run_t &r)
		{
			auto &&v = Me()->v;
			const float limit = r.v ? 50.0f : 10.0f;
			if (r.first)
				r.f[0] = v.health;
			if (r.last)
			{
				if (v.health > 0.0f)
					v.health = max(v.health, r.f[0]);
				return;
			}
			v.health = min(v.health, limit);

			TraceResult tr;
			if (Shots() && Aim(&tr) && tr.pHit && IsMonster(tr.pHit) && !IsBoss(tr.pHit))
				HurtMonster(tr.pHit, r.v ? 80.0f : 1000.0f);
		} });

	add({ "voodoo", "Voodoo", CAT_HEALTH, 25, USES_HEALTH | IS_ALONE | NEEDS_MONSTER, { "Your pain is their pain", "Their pain is your pain" },
		[](Run_t &r)
		{
			auto &&v = Me()->v;
			if (r.v == 0)
			{
				const float lost = r.first ? 0.0f : r.f[0] - v.health;
				if (lost > 0.0f)
				{
					for (auto ent : Monsters(1500.0f))
					{
						HurtMonster(ent, lost * 4.0f);
						Beam(v.origin, Middle(ent), Color(180, 20, 220), 3.0f, 0.2f, 0.4f);
					}
				}
				r.f[0] = v.health;
				return;
			}

			float total = 0.0f;
			for (auto ent : Monsters())
				total += ent->v.health;
			const float lost = r.f[0] - total;
			if (!r.first && lost > 0.0f && lost < 400.0f && r.t > r.f[1])
			{
				Hurt(min(lost * 0.08f, 8.0f));
				r.f[1] = r.t + 0.1f;
			}
			r.f[0] = total;
		} });

	add({ "supply", "Supply Drop", CAT_HEALTH, 0, IS_NICE, { "A syringe", "Two syringes", "Syringe and ammo" },
		[](Run_t &r)
		{
			static const char *c_ammo[] = { "ammo_glock", "ammo_shells", "ammo_tmp", "ammo_p345" };
			for (int i = 0; i < (r.v ? 2 : 1); i++)
			{
				const Vector eyes = Eyes(), dir = FlatForward() + Right() * (i ? 0.4f : -0.2f);
				const Vector at = Trace(eyes, eyes + dir * 70.0f) - dir * 18.0f;
				if (auto ent = SpawnAt(r.v == 2 && i ? c_ammo[RandomInt(0, 3)] : "weapon_syringe", at))
					KeepSpawned(ent);
				Light(22 + i, at, 150.0f, Color(120, 255, 140), 2.0f);
			}
			Sound("weapons/item_get.wav");
		} });

	// World

	add({ "earthquake", "Earthquake", CAT_WORLD, 16, USES_VIEW | IS_NASTY, { "A tremor", "The big one", "Aftershocks" },
		[](Run_t &r)
		{
			const bool shakes = r.v != 2 || fmodf(r.t, 4.0f) < 1.2f;
			if (r.Every(0.4f) && shakes)
				Shake(r.v == 0 ? 3.5f : 9.0f, 0.6f);
			if (fmodf(r.t, 4.0f) < r.dt || r.first)
				Sound("ambience/loud_thunder.wav", 0.6f, 55);
			if (!shakes || r.v == 0)
				return;

			gFrame.roll = sinf(r.t * 17.0f) * 1.8f;
			if (OnGround())
				Push(Vector(Random(-900.0f, 900.0f), Random(-900.0f, 900.0f), 0.0f) * r.dt * 4.0f);
		} });

	add({ "airstrike", "Air Strike", CAT_WORLD, 14, IS_NASTY, { "All around you", "Right on you", "Carpet bombing" },
		[](Run_t &r)
		{
			if (r.first)
			{
				r.p[0] = Me()->v.origin;
				r.p[1] = FlatForward();
				Sound("ambience/trainhorn1.wav", 0.4f, 140);
			}

			// Says where it will land before it does.
			if (r.f[0] > 0.0f && r.t >= r.f[0])
			{
				r.f[0] = 0.0f;
				Blast(r.p[0], 210.0f, 70.0f, 3.0f);
			}
			else if (r.f[0] > 0.0f)
				Light(85, r.p[0], 160.0f, fmodf(r.t, 0.16f) < 0.08f ? Color(255, 20, 10) : Color(60, 0, 0));

			if (r.f[0] > 0.0f || r.Left() < 1.3f)
				return;

			const Vector me = Me()->v.origin;
			const float a = Random(0.0f, 6.283f);
			Vector at = me + Vector(cosf(a), sinf(a), 0.0f) * Random(150.0f, 420.0f);
			if (r.v == 1)
				at = me + Me()->v.velocity * 0.3f;
			else if (r.v == 2)
				at = me + r.p[1] * (80.0f + fmodf(r.t * 90.0f, 620.0f)) + Right() * Random(-90.0f, 90.0f);

			at = Trace(me, at);
			r.p[0] = Vector(at.x, at.y, FloorBelow(at) + 8.0f);
			r.f[0] = r.t + (r.v == 1 ? 1.2f : 0.8f);
		} });

	add({ "meteors", "Meteor Shower", CAT_WORLD, 18, IS_NASTY, { "A few", "The end of the world" },
		[](Run_t &r)
		{
			if (r.Every(r.v ? 0.5f : 1.6f) && r.Left() > 1.0f)
			{
				const float a = Random(0.0f, 6.283f);
				const Vector me = Me()->v.origin, side = Trace(me, me + Vector(cosf(a), sinf(a), 0.0f) * Random(120.0f, 600.0f));
				const Vector top = Trace(side, side + Vector(Random(-80.0f, 80.0f), Random(-80.0f, 80.0f), 900.0f));
				r.p[0] = Vector(side.x, side.y, FloorBelow(side));

				Beam(top, r.p[0], Color(255, 130, 30), 14.0f, 0.02f, 0.35f);
				for (int i = 0; i < 40; i++)
					Spark(top + (r.p[0] - top) * Random(0.0f, 1.0f), RandomDir() * 45.0f, Color(255, 140 + RandomInt(0, 80), 40), Random(0.4f, 1.2f), true);
				Light(86 + RandomInt(0, 2), r.p[0] + Vector(0.0f, 0.0f, 20.0f), 380.0f, Color(255, 120, 30), 0.7f);
				Blast(r.p[0] + Vector(0.0f, 0.0f, 10.0f), 150.0f, 45.0f, 1.8f);
			}
			Tint(1.15f, 0.9f, 0.75f);
		} });

	add({ "weather", "Indoor Weather", CAT_WORLD, 40, 0, { "Rain", "Snow", "Blood rain", "Embers", "Ash" },
		[](Run_t &r)
		{
			gFrame.weather = r.v + 1;
			gFrame.weather_strength = std::clamp(min(r.t, r.Left()) * 0.5f, 0.0f, 1.0f);
			if (r.v == 1)
				Tint(0.92f, 0.97f, 1.1f);
			if (r.v == 3)
				Tint(1.12f, 0.95f, 0.85f);
			if ((r.v == 0 || r.v == 2) && r.Every(9.0f))
				Sound("ambience/rain_in_streets.wav", 0.35f, r.v ? 75 : 100);
		} });

	add({ "junkrain", "Raining Stuff", CAT_ENTITY, 18, 0, { "Guns", "Shells", "Children", "Phones", "Cats", "Bowling balls", "Shoes", "Boxes" },
		[](Run_t &r)
		{
			static const char *c_guns[] = { "models/weapons/glock/w_glock.mdl", "models/weapons/shotgun/w_shotgun.mdl", "models/weapons/m16/w_m16.mdl", "models/weapons/axe/w_axe.mdl", "models/weapons/mp5/w_mp5.mdl" };
			if (!r.Every(r.v == 1 ? 0.04f : 0.12f))
				return;

			static const char *const c_things[] = { "", "models/shotgunshell.mdl", "models/children.mdl", "models/weapons/mobile/w_mobile.mdl", "models/props/blandat/dead_cat.mdl",
				"models/props/blandat/bowling_ball.mdl", "models/props/inomhusd/shoes.mdl", "models/props/inomhusd/kartong2.mdl" };
			const char *name = r.v == 0 ? c_guns[RandomInt(0, 4)] : c_things[r.v];
			const int model = ClientModel(name);
			if (!model)
				return;

			const Vector eyes = Eyes();
			const float a = Random(0.0f, 6.283f);
			const Vector side = Trace(eyes, eyes + Vector(cosf(a), sinf(a), 0.0f) * Random(40.0f, 330.0f)) - Vector(cosf(a), sinf(a), 0.0f) * 10.0f;
			Vector at = Trace(side, side + Vector(0.0f, 0.0f, 320.0f)) - Vector(0.0f, 0.0f, 12.0f);
			Vector dir(Random(-50.0f, 50.0f), Random(-50.0f, 50.0f), -60.0f), angles(Random(0.0f, 360.0f), Random(0.0f, 360.0f), 0.0f);
			G::Engine.pEfxAPI->R_TempModel(at, dir, angles, 3.5f, model, r.v == 1 ? 2 : 0);
		} });

	add({ "geysers", "Geysers", CAT_WORLD, 24, IS_NASTY, { "Fire", "Blood", "Toxic" },
		[](Run_t &r)
		{
			static const Color c_colors[] = { Color(255, 130, 30), Color(150, 5, 5), Color(90, 230, 40) };

			if (r.Every(2.4f))
			{
				Vector spot;
				if (FindSpot(spot, Where::Anywhere, 60.0f, 330.0f))
				{
					r.p[0] = Vector(spot.x, spot.y, FloorBelow(spot) + 2.0f);
					r.f[0] = r.t + 0.6f;
					SoundAt("ambience/flameup.wav", r.p[0]);
				}
			}

			if (r.f[0] <= 0.0f || r.t > r.f[0] + 1.4f)
				return;

			const Color c = c_colors[r.v];
			const bool burns = r.t > r.f[0];
			Light(88, r.p[0] + Vector(0.0f, 0.0f, 30.0f), burns ? 260.0f : 90.0f, c);
			for (int i = 0; i < (burns ? 7 : 2); i++)
				Spark(r.p[0] + Vector(Random(-9.0f, 9.0f), Random(-9.0f, 9.0f), 0.0f), Vector(Random(-30.0f, 30.0f), Random(-30.0f, 30.0f), burns ? Random(220.0f, 420.0f) : 50.0f), c, Random(0.4f, 1.0f), true);

			const Vector to = Me()->v.origin - r.p[0];
			if (burns && to.Length2D() < 50.0f && fabsf(to.z) < 120.0f && r.t > r.f[1])
			{
				r.f[1] = r.t + 0.4f;
				Hurt(5.0f);
				Push(Vector(0.0f, 0.0f, 160.0f));
			}
		} });

	add({ "shockwave", "Shockwaves", CAT_WORLD, 20, IS_NICE, { "From you", "From far away" },
		[](Run_t &r)
		{
			if (!r.Every(r.v ? 3.0f : 2.2f))
				return;

			Vector from = Me()->v.origin;
			if (r.v && !FindSpot(from, Where::Anywhere, 200.0f, 450.0f))
				return;

			Vector at(from.x, from.y, FloorBelow(from) + 6.0f), end = at + Vector(0.0f, 0.0f, 460.0f);
			const int sprite = ClientModel("sprites/laserbeam.spr");
			for (int i = 0; i < 3 && sprite; i++)
			{
				const Color c = r.v ? Color(255, 120, 60) : Color(120, 190, 255);
				end.z = at.z + 460.0f - i * 130.0f;
				G::Engine.pEfxAPI->R_BeamCirclePoints(TE_BEAMCYLINDER, at, end, sprite, 0.6f, 9.0f, 0.0f, 0.8f, 0.0f, 0, 10.0f, c.r / 255.0f, c.g / 255.0f, c.b / 255.0f);
			}

			Light(89, at, 420.0f, r.v ? Color(255, 120, 60) : Color(120, 190, 255), 0.4f);
			SoundAt("weapons/explode5.wav", at, 0.7f);
			Shake(4.0f, 0.5f);

			for (auto ent : Monsters(3000.0f))
			{
				const Vector to = ent->v.origin - from;
				if (!IsBoss(ent) && to.Length() < 520.0f)
					Toss(ent, Vector(to.x, to.y, 0.0f).Normalize() * 430.0f + Vector(0.0f, 0.0f, 230.0f));
			}
			if (r.v)
			{
				const Vector to = Me()->v.origin - from;
				Push(Vector(to.x, to.y, 0.0f).Normalize() * 430.0f + Vector(0.0f, 0.0f, 190.0f));
			}
		} });

	add({ "blackhole", "Black Hole", CAT_WORLD, 16, USES_AI | USES_SPEED | IS_NASTY, { "Small", "Hungry", "White hole" },
		[](Run_t &r)
		{
			if (r.first)
			{
				Vector spot = Eyes() + FlatForward() * 260.0f;
				r.p[0] = Trace(Eyes(), spot) - FlatForward() * 30.0f;
				Sound("ambience/ctwist3.wav", 0.8f, 55);
			}

			const float force = (r.v == 1 ? 1500.0f : 800.0f) * (r.v == 2 ? -1.0f : 1.0f);
			const Vector at = r.p[0];
			Light(23, at, 330.0f, Color(255, 255, 255), 0.05f, r.v != 2);
			Light(24, at, 150.0f, r.v == 2 ? Color(255, 255, 255) : Color(150, 60, 255));

			// The light alone was a purple wall and no hole.
			const Vector face = (Eyes() - at).Normalize();
			const float in = std::clamp(min(r.t, r.Left()) * 1.5f, 0.0f, 1.0f), size = (r.v == 1 ? 30.0f : 20.0f) * in;
			const Color edge = r.v == 2 ? Color(200, 225, 255) : Color(170, 90, 255), core = r.v == 2 ? Color(255, 255, 255) : Color(0, 0, 0);
			for (int i = 0; i < 3; i++)
			{
				const float way = fmodf(r.t * 0.8f + i / 3.0f, 1.0f), k = r.v == 2 ? way : 1.0f - way;
				Ring(at, face, size * (1.0f + 1.8f * k), 3.0f, edge, 0.7f * (1.0f - k));
			}
			Disc(at + face, face, size, core, core, 1.0f);
			Ring(at + face * 1.5f, face, size * 1.03f, 4.0f, edge, 0.95f);

			for (int i = 0; i < 5; i++)
			{
				const Vector dir = RandomDir();
				Spark(at + dir * (r.v == 2 ? 8.0f : 130.0f), dir * (r.v == 2 ? 210.0f : -210.0f), r.v == 2 ? Color(255, 255, 255) : Color(170, 90, 255), 0.6f);
			}

			auto pull = [&](const Vector &from) { const Vector to = at - from; return to.Normalize() * force * std::clamp(1.0f - to.Length() / 900.0f, 0.0f, 1.0f); };

			// It stops in front of it. In the very middle nothing could be seen of the hole.
			const float close = (at - Me()->v.origin).Length();
			Push(pull(Me()->v.origin) * r.dt * (OnGround() ? 1.6f : 1.0f) * (r.v == 2 ? 1.0f : std::clamp((close - 55.0f) / 45.0f, -1.0f, 1.0f)));
			for (auto ent : Monsters(2000.0f))
			{
				if (IsBoss(ent) || (at - Middle(ent)).Length() > 800.0f)
					continue;
				const Vector v = pull(Middle(ent)) * 0.5f;
				if (ent->v.flags & FL_ONGROUND)
					Toss(ent, v + Vector(0.0f, 0.0f, 60.0f));
				else
					ent->v.velocity = ent->v.velocity + pull(Middle(ent)) * r.dt;
			}
			if (r.v != 2 && close < 75.0f && r.Every(0.5f))
				Hurt(3.0f);
		} });

	add({ "redecorate", "Redecorating", CAT_WORLD, 20, 0, { "Blood", "Graffiti", "Hands", "Autumn" },
		[](Run_t &r)
		{
			// gfx/decals/decalinfo.txt
			static const std::vector<const char *> c_decals[] =
			{
				{ "bloodbigsplat1", "bloodbigsplat2", "bloodstains", "bloodofdead1", "bloodofdead4", "redblood" },
				{ "klotter1", "klotter2", "klotter3", "klotter4", "klotter5", "klotter6", "klotter7", "klotter8", "klotter9", "klister1", "klister2" },
				{ "bloodhands", "hands" },
				{ "leaves1", "leaves2", "leaves3" },
			};

			if (!r.Every(r.v == 1 ? 0.3f : 0.15f))
				return;

			TraceResult tr;
			const Vector eyes = Eyes();
			G::Server.pfnTraceLine(eyes, eyes + (Forward() + RandomDir() * 1.1f) * 1200.0f, ignore_monsters, Me(), &tr);
			if (tr.flFraction >= 1.0f || (tr.pHit && U::Ent::IndexOf(tr.pHit) != 0))
				return;

			// Nobody writes on the ceiling, and leaves do not stick to walls.
			const float up = tr.vecPlaneNormal.z;
			if (r.v == 3 ? up < 0.7f : r.v && fabsf(up) > 0.5f)
				return;

			auto &&names = c_decals[r.v];
			Decal(tr, names[RandomInt(0, static_cast<int>(names.size()) - 1)]);
		} });

	add({ "colorrooms", "Colored Rooms", CAT_WORLD, 35, 0, { "Painted corners", "Moving colors", "Two colors" },
		[](Run_t &r)
		{
			// Lamps on the walls around the player. They stay behind as the player moves on.
			if (r.Every(0.5f))
			{
				const int i = r.i[0]++ % 14;
				const Color c = r.v == 2 ? (i % 2 ? Color(255, 30, 140) : Color(20, 190, 255)) : Hue(i / 14.0f + r.seed * 0.1f);
				Light(120 + i, OnWall(650.0f), 260.0f, c, 7.0f);
			}
			if (r.v == 1)
			{
				const Vector me = Me()->v.origin;
				for (int i = 0; i < 3; i++)
				{
					const float a = r.t * 0.9f + i * 2.094f;
					Light(140 + i, Trace(me, me + Vector(cosf(a), sinf(a), 0.2f) * 260.0f), 230.0f, Hue(r.t * 0.15f + i * 0.33f));
				}
			}
		} });
}
