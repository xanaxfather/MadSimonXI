#include "events.hpp"

#include "utils/gfx.hpp"

#include <algorithm>

using namespace Chaos;

// The engine has 26 steps of light, 'm' is the usual one.
static const char *Level(float part)
{
	static const char *c_levels[] = { "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m",
		"n", "o", "p", "q", "r", "s", "t", "u", "v", "w", "x", "y", "z" };

	return c_levels[std::clamp(static_cast<int>(part * 12.0f + 0.5f), 0, 25)];
}

static float Wave(float t) { return 0.5f + 0.5f * sinf(t); }

// From 0 to 1 at the start and back at the end.
static float Ease(const Run_t &r, float speed)
{
	return std::clamp(min(r.t, r.Left()) * speed, 0.0f, 1.0f);
}

static void Fog(float distance, float r, float g, float b)
{
	gFrame.fog = distance;
	gFrame.fog_color[0] = r;
	gFrame.fog_color[1] = g;
	gFrame.fog_color[2] = b;
}

static Color Mix(const Color &a, const Color &b, float k)
{
	auto mix = [k](uint8_t x, uint8_t y) { return static_cast<uint8_t>(x + (y - x) * k); };
	return Color(mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b));
}

// Towards a point around the player, but never through a wall.
static Vector Around(float angle, float dist, float up)
{
	const Vector eyes = Eyes();
	return Trace(eyes, eyes + Vector(cosf(angle) * dist, sinf(angle) * dist, up));
}

void Chaos::AddLightEvents()
{
	auto add = [](Event_t e) { Events().push_back(std::move(e)); };

	add({ "blackout", "Blackout", CAT_LIGHT, 20, USES_LIGHT | IS_NASTY, { "Pitch black", "Very dim", "Comes and goes" },
		[](Run_t &r)
		{
			if (r.first)
				Sound("ambience/asy_door_slam.wav", 0.5f, 60);
			HoldLight(Level(r.v == 0 ? 0.0f : r.v == 1 ? 0.2f : powf(Wave(r.t * 0.9f), 2.0f) * 0.9f));
			if (r.v == 0)
				Tint(0.55f, 0.55f, 0.6f);
		} });

	add({ "flicker", "Faulty Wiring", CAT_LIGHT, 25, USES_LIGHT | IS_FLASHING, { "Loose bulb", "Dying lamp", "Morse code" },
		[](Run_t &r)
		{
			if (r.Every(8.0f))
				Sound("ambience/flickering_light.wav", 0.8f);

			if (r.v == 2)
			{
				// SOS and a pause
				static const char c_code[] = "x.x.x...xxx.xxx.xxx...x.x.x.......";
				HoldLight(c_code[static_cast<int>(r.t * 6.0f) % (sizeof(c_code) - 1)] == 'x' ? "o" : "b");
				return;
			}

			if (r.t >= r.f[0])
			{
				r.f[0] = r.t + Random(0.05f, r.v ? 0.5f : 0.25f);
				r.f[1] = Random(0.0f, 1.0f) < (r.v ? 0.65f : 0.4f) ? Random(0.0f, 0.35f) : Random(0.8f, 1.1f);
			}
			HoldLight(Level(r.f[1]));
		} });

	add({ "strobe", "Strobe", CAT_LIGHT, 12, USES_LIGHT | USES_TINT | IS_FLASHING, { "Slow", "Fast", "Random" },
		[](Run_t &r)
		{
			bool on = fmodf(r.t * (r.v == 0 ? 2.5f : 6.0f), 1.0f) < 0.4f;
			if (r.v == 2)
			{
				if (r.t >= r.f[0])
				{
					r.f[0] = r.t + Random(0.08f, 0.5f);
					r.i[0] = !r.i[0];
				}
				on = r.i[0] != 0;
			}
			HoldLight(on ? "v" : "a");
			Tint(on ? 1.2f : 0.3f, on ? 1.2f : 0.3f, on ? 1.2f : 0.35f);
		} });

	add({ "disco", "Disco", CAT_LIGHT, 30, USES_LIGHT | USES_TINT, { "Dance floor", "Mirror ball", "Spinning colors" },
		[](Run_t &r)
		{
			HoldLight(Level(0.5f));
			const float beat = floorf(r.t * 2.0f);

			if (r.v == 0)
			{
				const Color c = Hue(beat * 0.37f);
				Tint(0.7f + c.r / 400.0f, 0.7f + c.g / 400.0f, 0.7f + c.b / 400.0f);
				for (int i = 0; i < 4; i++)
					Light(i, Around(beat * 1.1f + i * 1.571f, 130.0f, -40.0f), 220.0f, Hue(beat * 0.37f + i * 0.25f));
			}
			else if (r.v == 1)
			{
				for (int i = 0; i < 10; i++)
				{
					const float up = sinf(i * 2.4f + r.t * 0.3f) * 500.0f;
					Light(i, Around(r.t * 0.7f + i * 0.628f, 900.0f, up), 70.0f, i % 2 ? Color(255, 255, 255) : Hue(i * 0.17f));
				}
			}
			else
			{
				static const Color c_colors[] = { Color(255, 0, 40), Color(0, 255, 60), Color(40, 60, 255) };
				for (int i = 0; i < 3; i++)
					Light(i, Around(r.t * 3.5f + i * 2.094f, 170.0f, 20.0f), 320.0f, c_colors[i]);
			}

			if (r.Every(0.5f))
				Sound("taller/taller_step.wav", 0.35f, 130);
		} });

	add({ "police", "Police", CAT_LIGHT, 20, USES_LIGHT | USES_TINT | IS_FLASHING, { "Right behind you", "Surrounded" },
		[](Run_t &r)
		{
			if (r.first)
				Sound("ambience/police_radio_city.wav", 0.5f);

			HoldLight(Level(0.35f));
			const bool red = fmodf(r.t, 0.8f) < 0.4f;

			if (fmodf(r.t, 0.2f) < 0.13f)
			{
				for (int i = 0; i < (r.v ? 4 : 1); i++)
					Light(i, Around((Yaw() + 180.0f) * 0.01745f + i * 1.571f, 180.0f, 15.0f), 300.0f, red ? Color(255, 0, 0) : Color(0, 40, 255));
				Tint(red ? 1.25f : 0.8f, 0.8f, red ? 0.8f : 1.3f);
			}
		} });

	add({ "redalert", "Red Alert", CAT_LIGHT, 22, USES_LIGHT | USES_TINT, { "Slow pulse", "Evacuate", "Rotating lamp" },
		[](Run_t &r)
		{
			HoldLight(Level(0.75f));
			const float pulse = r.v == 1 ? Wave(r.t * 6.0f) : Wave(r.t * 2.5f);

			if (r.v == 2)
			{
				for (int i = 0; i < 2; i++)
					Light(i, Around(r.t * 4.0f + i * 3.1416f, 400.0f, 0.0f), 330.0f, Color(255, 20, 0));
				Tint(1.1f, 0.6f, 0.55f);
			}
			else
				Tint(1.0f + pulse * 1.1f, 0.7f - pulse * 0.45f, 0.7f - pulse * 0.5f);

			if (r.v == 1 && r.Every(2.1f))
				Sound("ambience/trainhorn2.wav", 0.25f, 70);
		} });

	add({ "thunder", "Thunderstorm", CAT_LIGHT, 30, USES_LIGHT | USES_TINT | IS_FLASHING, { "Distant", "Right above you", "Blue lightning" },
		[](Run_t &r)
		{
			static const char *c_sounds[] = { "ambience/thunder1.wav", "ambience/thunder2.wav", "ambience/thunder3.wav", "ambience/thunder4.wav", "ambience/loud_thunder.wav" };

			HoldLight(Level(0.6f));
			Tint(0.75f, 0.8f, 1.0f);

			if (r.Every(Random(r.v == 1 ? 2.0f : 4.0f, r.v == 1 ? 5.0f : 8.0f)))
			{
				r.f[0] = r.t;
				r.i[0] = r.i[1] = 0;
			}

			const float since = r.t - r.f[0];

			// Two flashes in a row
			if (since < 0.08f || (since > 0.15f && since < 0.4f))
			{
				HoldLight("z");
				const float k = since < 0.08f ? 1.5f : 1.0f + (0.4f - since) * 3.0f;
				Tint(1.2f * k, 1.25f * k, (r.v == 2 ? 2.0f : 1.35f) * k);

				if (r.v == 2 && !r.i[0])
				{
					r.i[0] = 1;
					const Vector to = Eyes() + FlatForward() * Random(150.0f, 450.0f) + Right() * Random(-250.0f, 250.0f);
					const Vector ground(to.x, to.y, FloorBelow(to));
					Beam(to + Vector(0.0f, 0.0f, 900.0f), ground, Color(140, 170, 255), 8.0f, 0.35f, 0.4f, "sprites/lgtning.spr");
				}
			}

			if (since >= (r.v == 1 ? 0.1f : 1.4f) && !r.i[1])
			{
				r.i[1] = 1;
				Sound(c_sounds[RandomInt(0, 4)], r.v == 0 ? 0.6f : 1.0f);
				if (r.v == 1)
					Shake(5.0f, 1.0f);
			}
		} });

	add({ "moon", "Strange Moon", CAT_LIGHT, 35, USES_TINT, { "Blood moon", "Toxic moon", "Frozen moon", "Violet moon", "Golden hour" },
		[](Run_t &r)
		{
			static const float c_mul[][3] = { { 1.7f, 0.4f, 0.35f }, { 0.6f, 1.5f, 0.35f }, { 0.55f, 0.95f, 1.7f }, { 1.25f, 0.5f, 1.6f }, { 1.6f, 1.1f, 0.5f } };
			const float in = Ease(r, 0.7f);
			auto k = [&](int i) { return 1.0f + (c_mul[r.v][i] - 1.0f) * in; };
			Tint(k(0), k(1), k(2));
			gFrame.gamma = 1.0f - 0.12f * in;
		} });

	add({ "bright", "Too Bright", CAT_LIGHT, 25, USES_LIGHT | USES_TINT, { "Every lamp on", "Overexposed", "Heavenly" },
		[](Run_t &r)
		{
			HoldLight("z");
			if (r.v == 0)
				return;

			gFrame.gamma = 0.6f;
			gFrame.saturation = 0.7f;
			Tint(1.5f, r.v == 2 ? 1.45f : 1.5f, r.v == 2 ? 1.15f : 1.5f);
			if (r.v == 2)
			{
				gFrame.add[0] = 0.22f;
				gFrame.add[1] = 0.20f;
				gFrame.add[2] = 0.12f;
				Fog(1500.0f, 1.0f, 0.97f, 0.85f);
			}
		} });

	add({ "glowing", "Glowing Monsters", CAT_LIGHT, 35, USES_MODELS | NEEDS_MONSTER | IS_NICE, { "Red", "Green", "Every color" },
		[](Run_t &r)
		{
			const Color c = r.v == 0 ? Color(255, 20, 10) : r.v == 1 ? Color(20, 255, 60) : Hue(r.t * 0.3f);

			gFrame.has_models = true;
			gFrame.models.renderfx = kRenderFxGlowShell;
			gFrame.models.renderamt = 12;
			gFrame.models.color = c;

			int slot = 0;
			for (auto ent : Monsters())
			{
				if (slot == 12)
					break;
				Light(slot, ent->v.origin + Vector(0.0f, 0.0f, 40.0f), 170.0f, r.v == 2 ? Hue(r.t * 0.3f + slot * 0.2f) : c);
				slot++;
			}
		} });

	add({ "aura", "Aura", CAT_LIGHT, 30, 0, { "Rainbow", "Angel", "Devil", "Darkness follows" },
		[](Run_t &r)
		{
			const Vector at = Me()->v.origin;
			if (r.v == 3)
			{
				for (int i = 0; i < 3; i++)
					Light(20 + i, at + Vector(0.0f, 0.0f, 10.0f * i), 380.0f, Color(255, 255, 255), 0.05f, true);
				return;
			}
			const Color c = r.v == 0 ? Hue(r.t * 0.25f) : r.v == 1 ? Color(255, 245, 210) : Color(255, 25, 0);
			Light(20, at, 330.0f + sinf(r.t * 3.0f) * 40.0f, c);
		} });

	add({ "fireflies", "Fireflies", CAT_LIGHT, 35, IS_NICE, { "Golden", "Fairy lights", "Will-o'-the-wisp" },
		[](Run_t &r)
		{
			const Vector eyes = Eyes();
			for (int i = 0; i < (r.v == 2 ? 1 : 9); i++)
			{
				const float a = r.t * (0.25f + i * 0.04f) + i * 2.4f, d = 90.0f + 45.0f * (i % 4);
				Vector to = eyes + Vector(cosf(a) * d, sinf(a * 1.3f) * d, sinf(r.t * 0.8f + i * 1.7f) * 35.0f);
				if (r.v == 2)
					to = eyes + FlatForward() * (170.0f + sinf(r.t * 0.7f) * 60.0f) + Right() * (sinf(r.t * 0.9f) * 90.0f) + Vector(0.0f, 0.0f, sinf(r.t * 1.7f) * 22.0f);

				const Vector at = Trace(eyes, to);
				const Color c = r.v == 0 ? Color(255, 190, 50) : r.v == 1 ? Hue(i * 0.11f) : Color(80, 200, 255);
				Light(i, at, r.v == 2 ? 200.0f : 60.0f + 25.0f * Wave(r.t * 3.0f + i * 2.0f), c);
				Spark(at, G::ZeroVec, c, 0.05f);
			}
		} });

	add({ "lighthouse", "Lighthouse", CAT_LIGHT, 28, USES_LIGHT | USES_TINT, { "Keeps turning", "Looks for you" },
		[](Run_t &r)
		{
			HoldLight(Level(0.12f));
			Tint(0.85f, 0.9f, 1.0f);
			const float a = r.v == 0 ? r.t * 1.4f : Yaw() * 0.01745f + sinf(r.t * 0.8f) * 0.9f;
			for (int i = 0; i < 4; i++)
				Light(i, Around(a, 130.0f + i * 230.0f, 15.0f), 260.0f + i * 110.0f, Color(255, 250, 225));
		} });

	add({ "fog", "Fog", CAT_LIGHT, 35, USES_TINT, { "Silent town", "Blood mist", "Swamp", "The void", "Rolling in" },
		[](Run_t &r)
		{
			static const float c_fog[][4] = { { 620, 0.50f, 0.52f, 0.55f }, { 560, 0.34f, 0.02f, 0.02f }, { 560, 0.14f, 0.26f, 0.08f }, { 330, 0, 0, 0 }, { 0, 0.42f, 0.44f, 0.48f } };
			float distance = r.v == 4 ? 2200.0f - 2000.0f * powf(Wave(r.t * 0.35f - 1.57f), 0.5f) : c_fog[r.v][0];
			distance *= 1.0f + 3.0f * (1.0f - Ease(r, 0.5f));
			Fog(distance, c_fog[r.v][1], c_fog[r.v][2], c_fog[r.v][3]);
		} });

	add({ "sonar", "Sonar", CAT_LIGHT, 28, USES_LIGHT | USES_TINT, { "Cyan", "Orange" },
		[](Run_t &r)
		{
			static const float c_colors[2][3] = { { 0.15f, 0.9f, 1.0f }, { 1.0f, 0.5f, 0.1f } };

			HoldLight(Level(0.25f));
			Tint(0.22f, 0.24f, 0.28f);
			const float k = fmodf(r.t, 2.2f);
			gFrame.ring = 20.0f + k * k * 520.0f;
			gFrame.ring_width = 130.0f;
			for (int i = 0; i < 3; i++)
				gFrame.ring_color[i] = c_colors[r.v][i] * (1.0f - k / 2.6f);
			if (r.Every(2.2f))
				Sound("phone/tone_eight.wav", 0.35f, 60);
		} });

	add({ "candle", "Candlelight", CAT_LIGHT, 28, USES_TINT, { "Steady", "Burning down" },
		[](Run_t &r)
		{
			const float burn = r.v ? 1.0f - 0.65f * r.t / r.duration : 1.0f;
			const float f = 1.0f + 0.05f * sinf(r.t * 11.0f) + 0.04f * sinf(r.t * 17.3f);
			Tint(1.45f, 1.0f, 0.55f);
			Spot(0.5f, 0.47f, 0.62f * burn * f, 0.97f);
			Light(21, Eyes() + FlatForward() * 20.0f, 190.0f * burn * f, Color(255, 150, 50));
		} });

	add({ "spotlight", "Spotlight", CAT_LIGHT, 25, USES_TINT, { "You are the star", "It moves", "Two of them" },
		[](Run_t &r)
		{
			float x = 0.5f, y = 0.5f;
			if (r.v == 1)
			{
				x += sinf(r.t * 1.1f) * 0.3f;
				y += sinf(r.t * 1.7f) * 0.2f;
			}
			else if (r.v == 2)
				x += fmodf(r.t, 1.6f) < 0.8f ? -0.2f : 0.2f;
			Spot(x, y, 0.36f, 0.95f);
			Tint(1.25f, 1.22f, 1.1f);
		} });

	add({ "powercut", "Power Saving", CAT_LIGHT, 30, USES_LIGHT, { "Fading out", "Every other second" },
		[](Run_t &r) { HoldLight(Level(r.v == 0 ? 1.1f * fabsf(1.0f - 2.0f * r.t / r.duration) : fmodf(r.t, 4.0f) < 2.0f ? 1.0f : 0.08f)); } });

	add({ "wireframe", "Wireframe", CAT_LIGHT, 18, USES_LIGHT | USES_TINT, { "White", "Green", "Pink" },
		[](Run_t &r)
		{
			gFrame.wireframe = true;
			HoldLight("z");
			Tint(r.v == 1 ? 0.3f : 1.6f, r.v == 2 ? 0.35f : 1.6f, r.v == 1 ? 0.45f : 1.6f);
			gFrame.gamma = 0.6f;
		} });

	add({ "hotcold", "Hot and Cold", CAT_LIGHT, 35, USES_TINT | NEEDS_MONSTER | IS_NICE, { "Red means close" },
		[](Run_t &r)
		{
			auto found = Monsters(3000.0f);
			const float dist = found.empty() ? 3000.0f : (found[0]->v.origin - Me()->v.origin).Length();
			const float hot = std::clamp(1.0f - (dist - 80.0f) / 900.0f, 0.0f, 1.0f);
			r.f[0] += (hot - r.f[0]) * min(r.dt * 3.0f, 1.0f);
			Tint(0.6f + r.f[0] * 1.1f, 0.85f - r.f[0] * 0.35f, 1.5f - r.f[0] * 1.1f);
		} });

	add({ "tesla", "Tesla Coil", CAT_LIGHT, 20, USES_TINT, { "Blue arcs", "Red arcs", "Between the walls" },
		[](Run_t &r)
		{
			Tint(0.85f, 0.88f, 1.0f);
			if (!r.Every(0.16f))
				return;

			const Color c = r.v == 1 ? Color(255, 60, 40) : Color(120, 170, 255);
			// Mostly where it can be seen
			Vector to = OnWall(700.0f);
			if (DotProduct(to - Eyes(), FlatForward()) < 0.0f && RandomInt(0, 3))
				to = Trace(Eyes(), Eyes() + FlatForward() * 700.0f + RandomDir() * 420.0f);

			const Vector from = r.v == 2 ? OnWall(700.0f) : Me()->v.origin + FlatForward() * 90.0f + Right() * Random(-50.0f, 50.0f) + Vector(0.0f, 0.0f, -30.0f);
			Beam(from, to, c, 2.5f, 0.5f, 0.25f, "sprites/lgtning.spr");
			Light(30 + RandomInt(0, 3), to, 190.0f, c, 0.2f);
			if (RandomInt(0, 3) == 0)
				SoundAt(RandomInt(0, 1) ? "ambience/elec1.wav" : "ambience/elec2.wav", to, 0.5f);
		} });

	add({ "fireworks", "Fireworks", CAT_LIGHT, 20, IS_NICE, { "A few", "Finale", "One color" },
		[](Run_t &r)
		{
			if (!r.Every(r.v == 1 ? 0.35f : 1.1f))
				return;

			const Vector eyes = Eyes();
			const Vector dir = FlatForward() + Right() * Random(-0.7f, 0.7f) + Vector(0.0f, 0.0f, Random(0.0f, 0.55f));
			const Vector at = Trace(eyes, eyes + dir * Random(170.0f, 420.0f)) - dir.Normalize() * 25.0f;
			const Color c = r.v == 2 ? Hue((r.seed % 100) * 0.01f) : Hue(Random(0.0f, 1.0f));

			Light(40 + RandomInt(0, 5), at, 420.0f, c, 0.35f);
			SoundAt("weapons/explode5.wav", at, 0.5f);

			for (int i = 0; i < 130; i++)
				Spark(at, RandomDir() * Random(60.0f, 190.0f), c, Random(0.6f, 1.5f), true);
		} });

	add({ "timelapse", "Time-lapse", CAT_LIGHT, 30, USES_TINT | USES_LIGHT, { "Day and night", "All seasons" },
		[](Run_t &r)
		{
			const float k = Wave(r.t * 1.1f);
			if (r.v == 0)
			{
				HoldLight(Level(0.25f + k));
				Tint(0.55f + k * 0.8f, 0.65f + k * 0.55f, 1.35f - k * 0.5f);
				return;
			}

			static const Color c_seasons[] = { Color(150, 190, 255), Color(170, 255, 150), Color(255, 235, 150), Color(255, 150, 90) };
			const float s = r.t * 0.35f;
			const Color c = Mix(c_seasons[static_cast<int>(s) % 4], c_seasons[(static_cast<int>(s) + 1) % 4], s - floorf(s));
			Tint(c.r / 170.0f, c.g / 170.0f, c.b / 170.0f);
		} });

	add({ "shadows", "Living Shadows", CAT_LIGHT, 28, IS_NASTY, { "Crawling", "Swallowing" },
		[](Run_t &r)
		{
			for (int i = 0; i < (r.v ? 4 : 7); i++)
			{
				const float a = r.t * (0.5f + i * 0.07f) + i * 1.9f;
				const float d = r.v ? 420.0f * (1.0f - 0.75f * r.t / r.duration) : 130.0f + 60.0f * (i % 3);
				Light(50 + i, Around(a, d, sinf(a * 0.7f) * 40.0f - 20.0f), r.v ? 380.0f : 210.0f, Color(255, 255, 255), 0.05f, true);
			}
		} });

	add({ "lasers", "Laser Show", CAT_LIGHT, 24, USES_LIGHT, { "Sweeping", "Fan", "Laser grid" },
		[](Run_t &r)
		{
			HoldLight(Level(0.4f));
			if (!r.Every(0.05f))
				return;

			const Vector me = Me()->v.origin, forward = FlatForward(), right = Right();
			for (int i = 0; i < (r.v == 2 ? 6 : 5); i++)
			{
				const Color c = r.v == 2 ? Color(255, 20, 20) : Hue(i * 0.2f + r.t * 0.1f);
				Vector from, dir;

				if (r.v == 0)
				{
					from = me + forward * 260.0f + right * ((i - 2) * 70.0f) + Vector(0.0f, 0.0f, 70.0f);
					dir = forward * sinf(r.t * 1.3f + i) + right * cosf(r.t * 1.7f + i * 1.4f) - Vector(0.0f, 0.0f, 0.55f);
				}
				else if (r.v == 1)
				{
					from = me + forward * 330.0f - Vector(0.0f, 0.0f, 30.0f);
					dir = right * sinf(r.t * 1.5f + (i - 2) * 0.3f) + Vector(0.0f, 0.0f, 0.75f) - forward * 0.35f;
				}
				else
				{
					from = me + forward * 170.0f - right * 500.0f + Vector(0.0f, 0.0f, -30.0f + i * 15.0f + sinf(r.t) * 12.0f);
					dir = right;
				}

				from = Trace(me, from);
				const Vector to = Trace(from, from + dir * 1200.0f);
				Beam(from, to, c, 1.6f, 0.0f, 0.06f);
				Light(60 + i, to, 70.0f, c, 0.07f);
			}
		} });

	add({ "xray", "X-Ray Vision", CAT_LIGHT, 35, USES_MODELS | NEEDS_MONSTER | IS_NICE, { "Red shapes", "Ghostly shapes" },
		[](Run_t &r)
		{
			gFrame.has_models = true;
			gFrame.models.through_walls = true;
			gFrame.models.renderfx = kRenderFxGlowShell;
			gFrame.models.renderamt = 20;
			gFrame.models.color = r.v ? Color(120, 190, 255) : Color(255, 30, 20);
		} });
}
