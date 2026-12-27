#include "fun_internal.hpp"

#include "utils/ent_utils.hpp"

#include <format>

using namespace Chaos;
using namespace U::Gfx;
using namespace Chaos::Fun;

//
// Events that change the place around Simon: water, fog, portals, a floor that hurts.
// Whatever lies on the walls and the floor is drawn by a screen effect that knows where
// every pixel is, the rest are the shapes of shapes.cpp. Nothing is put into the map.
//

extern bool HasRoom(const Vector &origin, edict_t *ignore, int ignore_monsters = dont_ignore_monsters);

static const Vector c_up(0.0f, 0.0f, 1.0f);

static float Ease(const Run_t &r, float seconds = 0.8f) { return Clamp01(min(r.t, r.Left()) / seconds); }
static float FlatDistance(const Vector &a, const Vector &b) { return Vector(a.x - b.x, a.y - b.y, 0.0f).Length(); }
static Color Times(const Color &c, float k) { return Color(min(static_cast<int>(c.r * k), 255), min(static_cast<int>(c.g * k), 255), min(static_cast<int>(c.b * k), 255)); }
static Vector Feet() { return Me()->v.origin - Vector(0.0f, 0.0f, (Me()->v.flags & FL_DUCKING) ? 18.0f : 36.0f); }
static Vector OnFloor(const Vector &at) { return Vector(at.x, at.y, FloorBelow(at) + 1.5f); }

static void Toss(edict_t *ent, const Vector &velocity)
{
	ent->v.flags &= ~FL_ONGROUND;
	ent->v.groundentity = nullptr;
	G::Server.pfnSetOrigin(ent, ent->v.origin + Vector(0.0f, 0.0f, 2.0f));
	ent->v.velocity = velocity;
}

// Never faster than this while on the ground
static void SlowDown(float limit)
{
	auto &&v = Me()->v.velocity;
	if (const float speed = v.Length2D(); speed > limit && OnGround())
	{
		v.x *= limit / speed;
		v.y *= limit / speed;
	}
}

// Flood

static void Flood(Run_t &r)
{
	// Up to the chest, and away again in time
	const float ground = FloorBelow(Eyes());
	if (r.first)
		r.f[0] = ground;

	// It comes along down the stairs and up to another floor. A few steps down were enough to have
	// it over the eyes, where nothing of it can be seen but some fog. A table still helps.
	if (OnGround() && (ground < r.f[0] - 6.0f || ground > r.f[0] + 58.0f))
		r.p[0].x = ground, r.i[0] = 1;
	if (r.i[0])
	{
		const float way = r.p[0].x - r.f[0], step = (way < 0.0f ? 140.0f : 60.0f) * r.dt;
		r.f[0] += fabsf(way) > 300.0f ? way : std::clamp(way, -step, step); // Teleported
		r.i[0] = fabsf(way) > step;
	}
	const float level = r.f[0] - 6.0f + 53.0f * Clamp01(min(r.t / 9.0f, r.Left() / 4.0f));
	UseShader("flood", static_cast<float>(r.v), level);

	const float deep = level - Feet().z;
	const bool is_under = Eyes().z < level;
	if (is_under)
		gFrame.mix.muffle = 0.8f;

	if (deep <= 4.0f)
	{
		r.f[1] = r.t;
		return;
	}

	SlowDown(230.0f - 110.0f * Clamp01(deep / 60.0f));
	if (Me()->v.velocity.Length2D() > 40.0f && r.t > r.f[2])
	{
		static const char *const c_slosh[] = { "player/pl_slosh1.wav", "player/pl_slosh2.wav", "player/pl_slosh3.wav", "player/pl_slosh4.wav" };
		r.f[2] = r.t + 0.55f;
		Sound(c_slosh[RandomInt(0, 3)], 0.5f);
	}

	// Simon can hold his breath for a while.
	if (!is_under)
		r.f[1] = r.t;
	if (r.t > r.f[3] && (r.t - r.f[1] > 6.0f || r.v == 2))
	{
		r.f[3] = r.t + 1.5f;
		Hurt(r.v == 2 ? 2.0f : 4.0f);
	}
}

// Portals

static void Portals(Run_t &r)
{
	static const Color c_colors[] = { Color(70, 150, 255), Color(255, 140, 40) };

	// No room for two of them here? Maybe a few steps away.
	if (r.t >= r.next)
	{
		r.i[0] = FindSpot(r.p[0], Where::Front, 90.0f, 200.0f) && FindSpot(r.p[1], Where::Anywhere, 260.0f, 700.0f) && (r.p[0] - r.p[1]).Length() > 100.0f;
		if (r.i[0])
			SoundAt("debris/zap1.wav", r.p[0], 0.6f);
		r.f[0] = r.t + 0.8f;
		r.next = r.t + (!r.i[0] ? 1.0f : r.v ? 8.0f : 1000.0f);
	}
	if (!r.i[0])
		return;

	const float size = 34.0f * Ease(r, 0.5f);
	for (int i = 0; i < 2; i++)
	{
		const Vector at = r.p[i], to = Eyes() - at;
		const Vector face = Vector(to.x, to.y, 0.0f).Length() > 1.0f ? Vector(to.x, to.y, 0.0f).Normalize() : Vector(1.0f, 0.0f, 0.0f);
		Disc(at, face, size, Color(5, 5, 12), Color(c_colors[i].r / 3, c_colors[i].g / 3, c_colors[i].b / 3), 0.92f);
		for (int j = 0; j < 3; j++)
			Ring(at + face * 0.5f, face, size * (1.0f - fmodf(r.t * 0.7f + j / 3.0f, 1.0f)), 3.0f, c_colors[i], 0.45f);
		Ring(at + face, face, size, 6.0f, c_colors[i], 0.95f);
		Light(i, at, 190.0f, c_colors[i]);
	}

	if (r.t < r.f[0])
		return;

	for (int i = 0; i < 2; i++)
	{
		if ((Me()->v.origin - r.p[i]).Length() > 34.0f)
			continue;
		const Vector speed = Me()->v.velocity;
		if (Teleport(r.p[1 - i]))
		{
			Me()->v.velocity = speed;
			Sound("debris/zap1.wav", 0.8f);
			r.f[0] = r.t + 1.5f; // Not right back again
		}
		return;
	}

	if (r.t < r.f[1])
		return;
	r.f[1] = r.t + 0.1f;
	for (auto ent : Monsters(1200.0f))
	{
		for (int i = 0; i < 2; i++)
		{
			if (IsBoss(ent) || (ent->v.origin - r.p[i]).Length() > 44.0f || !HasRoom(r.p[1 - i], ent))
				continue;
			G::Server.pfnSetOrigin(ent, r.p[1 - i]);
			SoundAt("debris/zap1.wav", r.p[1 - i], 0.7f);
			r.f[1] = r.t + 2.0f;
			return;
		}
	}
}

// Jump pads

static void JumpPads(Run_t &r)
{
	constexpr int Count = 6;
	static Vector s_at[Count];
	static bool s_is_there[Count];
	const Color color = r.v ? Color(255, 170, 40) : Color(80, 255, 150);

	if (r.first)
	{
		for (int i = 0; i < Count; i++)
			if ((s_is_there[i] = FindSpot(s_at[i], i < 2 ? Where::Front : Where::Anywhere, 70.0f, 420.0f)) == true)
				s_at[i] = OnFloor(s_at[i]);
	}

	const float in = Ease(r, 0.5f);
	for (int i = 0; i < Count; i++)
	{
		if (!s_is_there[i])
			continue;
		Disc(s_at[i], c_up, 24.0f * in, color, Color(color.r / 4, color.g / 4, color.b / 4), 0.35f);
		Ring(s_at[i], c_up, 24.0f * in, 3.0f, color, 0.9f);
		const float up = fmodf(r.t * 1.2f + i * 0.37f, 1.0f);
		Ring(s_at[i] + c_up * (up * 34.0f), c_up, 20.0f * in, 2.5f, color, (1.0f - up) * 0.7f);
	}

	const auto launch = [&](edict_t *ent)
		{
			const Vector v = ent->v.velocity;
			const Vector flat = v.Length2D() > 20.0f ? Vector(v.x, v.y, 0.0f).Normalize() : ent == Me() ? FlatForward() : Vector(0.0f, 0.0f, 0.0f);
			return r.v ? flat * 620.0f + c_up * 260.0f : Vector(v.x, v.y, 500.0f);
		};
	// Nobody breaks a leg from it.
	Me()->v.flFallVelocity = min(Me()->v.flFallVelocity, 340.0f);

	for (int i = 0; i < Count; i++)
	{
		if (!s_is_there[i] || !OnGround() || r.t < r.f[0] || FlatDistance(s_at[i], Feet()) > 26.0f || fabsf(s_at[i].z - Feet().z) > 20.0f)
			continue;
		Toss(Me(), launch(Me()));
		Sound("weapons/shotgun/shoot.wav", 0.35f, 170);
		r.f[0] = r.t + 0.4f;
	}

	if (r.t < r.f[1])
		return;
	r.f[1] = r.t + 0.12f;
	for (auto ent : Monsters(900.0f))
	{
		for (int i = 0; i < Count; i++)
			if (s_is_there[i] && !IsBoss(ent) && (ent->v.flags & FL_ONGROUND) && FlatDistance(s_at[i], ent->v.origin) < 28.0f && fabsf(ent->v.absmin.z - s_at[i].z) < 20.0f)
				Toss(ent, launch(ent));
	}
}

// Balloons

struct Balloon_t
{
	Vector at;
	float speed, size, turn;
	int kind; // 0 is gone, 1 is a nice one, 2 is not
	Color color;
};

static void Balloons(Run_t &r)
{
	static Balloon_t s_all[12];
	if (r.first)
		for (auto &&b : s_all)
			b.kind = 0;

	if (r.Left() > 3.0f && r.Every(0.6f))
	{
		auto it = std::find_if(std::begin(s_all), std::end(s_all), [](auto &&b) { return !b.kind; });
		Vector spot;
		if (it != std::end(s_all) && FindSpot(spot, r.i[0]++ % 2 ? Where::Anywhere : Where::Front, 60.0f, 330.0f))
			*it = { OnFloor(spot) + c_up * 8.0f, Random(16.0f, 34.0f), Random(7.0f, 10.0f), Random(0.0f, 6.0f), r.v && RandomInt(0, 2) == 0 ? 2 : 1, Hue(Random(0.0f, 1.0f)) };
	}

	const bool has_shot = Shots() > 0, is_hitting = (Me()->v.button & IN_ATTACK) != 0;
	const Vector eyes = Eyes(), ahead = Forward();

	for (auto &&b : s_all)
	{
		if (!b.kind)
			continue;

		b.at.z += b.speed * r.dt;
		const Vector at = b.at + Vector(sinf(r.t * 1.3f + b.turn) * 5.0f, cosf(r.t * 1.1f + b.turn) * 5.0f, 0.0f);
		// The bad ones shiver a little, for those who look closely.
		const Vector shown = b.kind == 2 ? at + RandomDir() * 0.5f : at;
		Strand(shown - c_up * (b.size + 1.0f), shown - Vector(sinf(r.t + b.turn) * 3.0f, 0.0f, b.size + 26.0f), 0.5f, Color(210, 210, 210), 0.8f);
		Ball(shown - c_up * (b.size + 0.5f), 1.4f, b.color);
		Ball(shown, b.size * Clamp01(r.Left()), b.color, 0.96f);

		const Vector to = at - eyes;
		const float along = DotProduct(to, ahead), off = (to - ahead * along).Length();
		const bool is_aimed = along > 0.0f && off < b.size + 2.0f;
		bool pops = (is_aimed && ((has_shot && along < 1500.0f) || (is_hitting && along < 80.0f))) || to.Length() < b.size + 16.0f;
		// Behind a wall it is safe.
		pops = pops && (Trace(eyes, at) - at).Length() < b.size + 4.0f;

		if (!pops)
		{
			// The ceiling is the end, too.
			if ((Trace(at, at + c_up * (b.size + 3.0f)) - at).Length() < b.size + 1.0f)
			{
				b.kind = 0;
				SoundAt("weapons/glock/glock_fire.wav", at, 0.15f);
			}
			continue;
		}

		for (int i = 0; i < 24; i++)
			Spark(at, RandomDir() * Random(50.0f, 130.0f), b.color, Random(0.3f, 0.8f), true);
		SoundAt("weapons/glock/glock_fire.wav", at, 0.35f);
		if (b.kind == 2)
		{
			Explosion(at, 0.6f);
			if (to.Length() < 130.0f)
				Hurt(8.0f);
			for (auto ent : Monsters(1500.0f))
				if ((ent->v.origin - at).Length() < 130.0f)
					HurtMonster(ent, 40.0f);
		}
		else
			Heal(2.0f);
		b.kind = 0;
	}
}

// Burning footsteps

static void Trail(Run_t &r)
{
	struct Step_t { Vector at; float born; };
	constexpr int Count = 26;
	constexpr float Life = 7.0f;
	static Step_t s_steps[Count];

	if (r.first)
	{
		for (auto &&step : s_steps)
			step.born = -100.0f;
		r.p[0] = Feet();
	}

	if (OnGround() && FlatDistance(Feet(), r.p[0]) > 24.0f && r.Left() > 1.0f)
	{
		r.p[0] = Feet();
		s_steps[r.i[0]++ % Count] = { OnFloor(Me()->v.origin), r.t };
	}

	int lit = 0;
	const bool spits = r.Every(0.06f);
	bool is_in_it = false;
	for (int i = 0; i < Count; i++)
	{
		// The newest go first, only they get a lamp.
		auto &&step = s_steps[(r.i[0] - 1 - i + Count * 1000) % Count];
		const float age = r.t - step.born;
		if (age < 0.0f || age > Life)
			continue;

		const float big = Clamp01(age * 4.0f) * Clamp01((Life - age) * 0.7f) * Clamp01(r.Left());
		if (r.v == 0)
		{
			const float flicker = 0.8f + 0.2f * sinf(r.t * 17.0f + i * 2.4f);
			Disc(step.at, c_up, 15.0f * big, Color(255, 120, 20), Color(120, 20, 0), 0.6f, true);
			for (int j = 0; j < 3; j++)
				Ball(step.at + Vector(sinf(r.t * 5.0f + i + j) * 3.0f, cosf(r.t * 4.0f + i * 2.0f + j) * 3.0f, (4.0f + j * 7.0f) * big), (10.0f - j * 2.5f) * big * flicker, j == 2 ? Color(255, 190, 70) : Color(255, 95, 15), 0.5f, true);
			if (spits && i < 8)
				Spark(step.at + c_up * 10.0f, Vector(Random(-12.0f, 12.0f), Random(-12.0f, 12.0f), Random(30.0f, 70.0f)), Color(255, 160, 50), 0.5f);
			if (lit < 5 && !(i % 2))
				Light(lit++, step.at + c_up * 14.0f, 130.0f * big * flicker, Color(255, 130, 40));
			is_in_it |= age > 1.2f && FlatDistance(step.at, Feet()) < 15.0f && fabsf(step.at.z - Feet().z) < 24.0f;
		}
		else
		{
			// A flower: five petals around the middle
			const Color petal = Hue(Hash(static_cast<int>(step.born * 100.0f)) % 100 / 100.0f);
			const Vector head = step.at + c_up * (12.0f * big);
			Strand(step.at, head, 0.7f, Color(40, 120, 30));
			for (int j = 0; j < 5; j++)
				Ball(head + Vector(cosf(j * 1.2566f) * 3.2f, sinf(j * 1.2566f) * 3.2f, 0.4f * j) * big, 2.4f * big, petal);
			Ball(head + c_up * 1.2f, 1.7f * big, Color(255, 210, 40));
		}
	}

	if (r.t < r.f[0])
		return;
	r.f[0] = r.t + 0.5f;

	if (r.v)
	{
		if (Me()->v.velocity.Length2D() > 60.0f && r.i[1]++ % 3 == 0)
			Heal(1.0f);
		return;
	}
	if (is_in_it)
		Hurt(3.0f);
	for (auto ent : Monsters(900.0f))
	{
		for (auto &&step : s_steps)
		{
			if (r.t - step.born > Life || FlatDistance(step.at, ent->v.origin) > 24.0f || fabsf(ent->v.absmin.z - step.at.z) > 30.0f)
				continue;
			HurtMonster(ent, 9.0f);
			break;
		}
	}
}

// Shrinking zone

static void DrawZone(const Run_t &r)
{
	if (r.i[0])
		Centered("RETURN TO THE ZONE", 170.0f, 24, Red, true);
	Centered(std::format("The zone is {:.0f} m wide", r.f[0] / 20.0f).c_str(), 146.0f, 15, Normal);
}

static void Zone(Run_t &r)
{
	if (r.first)
	{
		r.p[0] = r.p[1] = Me()->v.origin;
		if (FindSpot(r.p[1], Where::Anywhere, 60.0f, 240.0f) && !r.v)
			r.p[0] = r.p[1];
	}

	// In steps, with a break after each
	const float part = Clamp01(r.t / max(r.duration - 5.0f, 1.0f)) * 4.0f, step = floorf(part);
	const float shrunk = (step + Clamp01((part - step) * 2.0f)) / 4.0f;
	r.f[0] = 620.0f - 480.0f * min(shrunk, 1.0f);

	if (r.v)
	{
		r.f[0] = max(r.f[0] * 0.6f, 150.0f);
		const Vector to = r.p[1] - r.p[0];
		if (to.Length2D() < 12.0f)
		{
			if (Vector spot; r.Every(1.0f) && FindSpot(spot, Where::Anywhere, 120.0f, 380.0f))
				r.p[1] = spot;
		}
		else
			r.p[0] = r.p[0] + to.Normalize() * (45.0f * r.dt);
	}

	UseShader("zone", r.p[0].x, r.p[0].y, r.f[0]);
	Draw2D(DrawZone, r);

	r.i[0] = FlatDistance(Me()->v.origin, r.p[0]) > r.f[0];
	if (r.t < r.f[1] || r.t < 3.0f)
		return;
	r.f[1] = r.t + 1.0f;
	if (r.i[0])
	{
		Hurt(3.0f);
		Sound("debris/zap1.wav", 0.4f, 130);
	}
	for (auto ent : Monsters(1800.0f))
		if (!IsBoss(ent) && FlatDistance(ent->v.origin, r.p[0]) > r.f[0])
			HurtMonster(ent, 6.0f);
}

// Red tiles

static void Tiles(Run_t &r)
{
	const bool changes = r.v > 0;
	const int phase = r.seed % 7 + (changes ? static_cast<int>(r.t / 3.5f) * 3 : 0);
	UseShader("tiles", static_cast<float>(r.v), static_cast<float>(phase % 7));
	if (changes && r.Every(3.5f))
		Sound("ui/buttonclick.wav", 0.6f, 80);

	if (!OnGround() || r.t < 2.0f || r.t < r.f[0])
		return;

	// The same sum as in the effect, so what is seen is what counts.
	const Vector feet = Feet();
	const int sum = static_cast<int>(floorf(feet.x / 48.0f)) * 3 + static_cast<int>(floorf(feet.y / 48.0f)) * 5 + phase;
	const int kind = (sum % 7 + 7) % 7;
	if (kind < 2)
	{
		Hurt(4.0f);
		Punch(-2.0f, 0.0f, Random(-3.0f, 3.0f));
		Sound("debris/zap1.wav", 0.5f, 110);
		r.f[0] = r.t + 0.8f;
	}
	else if (kind == 6 && r.v == 2)
	{
		Heal(1.0f);
		r.f[0] = r.t + 0.5f;
	}
}

// Fog on the floor

static void GroundFog(Run_t &r)
{
	const float floor = FloorBelow(Me()->v.origin);
	r.f[0] = r.first ? floor : r.f[0] + (floor - r.f[0]) * Clamp01(r.dt * 1.5f);
	const float level = r.f[0] + (r.v == 1 ? 40.0f : 30.0f) * Ease(r, 3.0f);
	UseShader("groundfog", static_cast<float>(r.v), level, Ease(r, 2.0f));

	if (!r.v)
		return;

	// Something swims through it, and never quite shows itself.
	const float turn = r.t * 0.5f + r.seed, dist = 150.0f + 70.0f * sinf(r.t * 0.31f);
	const Vector eyes = Eyes(), dir(cosf(turn), sinf(turn), 0.0f);
	const Vector at = Trace(eyes, eyes + dir * dist) - dir * 14.0f, side(-dir.y, dir.x, 0.0f);
	const float up = level - 6.0f + 5.0f * sinf(r.t * 0.9f);
	if (fmodf(r.t, 9.0f) > 3.0f && fmodf(r.t, 1.9f) > 0.12f)
	{
		for (float s : { -3.0f, 3.0f })
			Ball(Vector(at.x, at.y, up) + side * s, 1.5f, Color(255, 60, 30), 0.9f, true);
	}
	if (r.Every(4.5f))
	{
		static const char *const c_crawl[] = { "slower/k_crawl1.wav", "slower/k_crawl2.wav", "slower/k_crawl3.wav", "slower/k_crawl4.wav" };
		SoundAt(c_crawl[RandomInt(0, 3)], at, 0.7f);
	}
}

// Tilted world

static void Tilted(Run_t &r)
{
	if (r.first)
	{
		const float yaw = Random(0.0f, 6.28f);
		r.p[0] = Vector(cosf(yaw), sinf(yaw), 0.0f);
	}
	const float much = r.v ? sinf(r.t * 0.75f) * Ease(r, 1.5f) : Ease(r, 1.5f);
	const Vector down = r.p[0] * much;

	gFrame.roll = DotProduct(down, Right()) * 14.0f;
	gFrame.pitch = DotProduct(down, FlatForward()) * 9.0f;
	if (OnGround())
		Push(down * (620.0f * r.dt));
	if (r.v && r.Every(4.2f))
		Sound("ambience/asy_door_creak.wav", 0.5f, 70);

	if (r.t < r.f[0])
		return;
	r.f[0] = r.t + 0.05f;
	for (auto ent : Monsters(1200.0f))
		if ((ent->v.flags & FL_ONGROUND) && !IsBoss(ent))
			ent->v.velocity = ent->v.velocity + down * 34.0f;
}

// Safe bubble

static void Bubble(Run_t &r)
{
	constexpr float Size = 105.0f;
	const Color color(120, 210, 255);

	if (r.first)
	{
		r.p[0] = Me()->v.origin + FlatForward() * 40.0f;
		r.p[1] = r.p[0];
	}
	if (r.v && r.t > 3.0f)
	{
		const Vector to = r.p[1] - r.p[0];
		if (to.Length() < 10.0f)
		{
			if (Vector spot; r.Every(1.0f) && FindSpot(spot, Where::Anywhere, 100.0f, 320.0f))
				r.p[1] = spot;
		}
		else
			r.p[0] = r.p[0] + to.Normalize() * (50.0f * r.dt);
	}

	const float size = Size * Ease(r, 0.6f), breath = size * (1.0f + 0.015f * sinf(r.t * 2.0f));
	for (int i = 0; i < 4; i++)
	{
		const float turn = r.t * 0.35f + i * 0.785f;
		Ring(r.p[0], Vector(cosf(turn), sinf(turn), 0.25f * sinf(r.t * 0.6f + i)).Normalize(), breath, 5.0f, color, 0.30f);
	}
	Ring(Vector(r.p[0].x, r.p[0].y, FloorBelow(r.p[0]) + 1.5f), c_up, breath * 0.94f, 5.0f, color, 0.85f);
	Light(0, r.p[0], 260.0f, color);

	const bool is_inside = (Me()->v.origin - r.p[0]).Length() < Size;
	if (is_inside && r.t > r.f[0])
	{
		r.f[0] = r.t + 1.0f;
		Heal(1.0f);
	}
	if (r.t < r.f[1])
		return;
	r.f[1] = r.t + 0.05f;
	for (auto ent : Monsters(900.0f))
	{
		const Vector to = ent->v.origin - r.p[0];
		if (IsBoss(ent) || to.Length() > Size + 18.0f)
			continue;
		const Vector out = to.Length2D() > 1.0f ? Vector(to.x, to.y, 0.0f).Normalize() : FlatForward();
		Toss(ent, out * 260.0f + c_up * 60.0f);
		Ring(r.p[0] + to.Normalize() * Size, to.Normalize(), 22.0f, 9.0f, Color(255, 255, 255), 0.9f);
	}
}

// Quicksand

static void Quicksand(Run_t &r)
{
	// Standing still is what kills.
	const float fast = Me()->v.velocity.Length2D(), deepest = r.v ? 48.0f : 38.0f;
	const bool is_sinking = OnGround() && fast < 90.0f && r.Left() > 2.0f;
	r.f[0] = std::clamp(r.f[0] + (is_sinking ? (r.v ? 13.0f : 9.0f) : OnGround() ? -13.0f : -34.0f) * r.dt, 0.0f, deepest);
	if (r.Left() < 2.0f)
		r.f[0] = min(r.f[0], r.Left() * deepest * 0.5f);

	gFrame.height = -r.f[0];
	SlowDown(230.0f * (1.0f - 0.7f * r.f[0] / deepest));

	const Vector at = Feet() + c_up * 1.5f;
	// As bright as the place, but never too dark to be seen
	float light[3] = {};
	Vector here = at + c_up * 20.0f;
	G::Engine.pTriAPI->LightAtPoint(here, light);
	const float bright = std::clamp(max(light[0], max(light[1], light[2])) / 90.0f, 0.36f, 1.0f);
	const Color sand = Times(r.v ? Color(38, 46, 18) : Color(104, 80, 48), bright), dark = Times(r.v ? Color(12, 15, 5) : Color(44, 33, 18), bright);
	if (OnGround())
	{
		const float wide = 46.0f + r.f[0] * 1.6f;
		Disc(at, c_up, wide, dark, sand, 0.94f);
		for (int i = 0; i < 3; i++)
			Ring(at + c_up * 0.3f, c_up, wide * fmodf(1.0f - r.t * 0.25f + i / 3.0f + 8.0f, 1.0f), 4.0f, Times(sand, 1.7f), 0.55f);
	}
	if (r.f[0] > 4.0f && r.t > r.f[1])
	{
		r.f[1] = r.t + 1.3f;
		Sound(RandomInt(0, 1) ? "player/pl_slosh1.wav" : "player/pl_slosh3.wav", 0.4f, r.v ? 60 : 75);
	}
	if (r.f[0] > deepest - 2.0f && r.t > r.f[2])
	{
		r.f[2] = r.t + 1.0f;
		Hurt(3.0f);
	}
	if (r.first)
		Caption("Do not stand still.", 3.0f);
}

// Time trial

static void DrawTrial(const Run_t &r)
{
	Centered(std::format("Ring {} of 5", min(r.i[0] + 1, 5)).c_str(), 146.0f, 18, White);
	const float left = Clamp01((r.f[0] - r.t) / 10.0f);
	Rect(Width() / 2.0f - 90.0f, 174.0f, 180.0f, 4.0f, Color(60, 60, 60), 0.7f);
	Rect(Width() / 2.0f - 90.0f, 174.0f, 180.0f * left, 4.0f, left < 0.3f ? Red : Color(255, 200, 60), 0.95f);
}

static void Trial(Run_t &r)
{
	auto next = [&]
		{
			r.f[0] = r.t + 10.0f;
			r.i[1] = FindSpot(r.p[0], r.i[0] % 2 ? Where::Anywhere : Where::Front, 150.0f, 460.0f);
		};
	if (r.first || (!r.i[1] && r.Every(1.0f)))
		next();
	if (!r.i[1])
		return;

	const Vector to = Eyes() - r.p[0], face = to.Length2D() > 1.0f ? Vector(to.x, to.y, 0.0f).Normalize() : FlatForward();
	const Color gold(255, 200, 60);
	Ring(r.p[0], face, 34.0f + 1.5f * sinf(r.t * 5.0f), 6.0f, gold, 0.95f);
	Ring(r.p[0], face, 26.0f, 2.0f, gold, 0.5f);
	// Can be seen from behind a corner, too.
	Strand(Vector(r.p[0].x, r.p[0].y, r.p[0].z + 34.0f), Trace(r.p[0], r.p[0] + c_up * 600.0f), 3.0f, gold, 0.35f);
	Light(0, r.p[0], 220.0f, gold);
	Draw2D(DrawTrial, r);

	if ((Me()->v.origin - r.p[0]).Length() < 40.0f)
	{
		Sound("weapons/item_get.wav", 0.7f, 90 + r.i[0] * 12);
		if (++r.i[0] < 5)
		{
			next();
			return;
		}
		Caption("Five of five!", 3.0f, 26);
		Heal(40.0f);
		Sound("common/survival_timeplus.wav", 0.9f);
		r.duration = r.t; // Done
	}
	else if (r.t > r.f[0])
	{
		Caption(r.v ? "Too slow. That has a price." : "Too slow.", 3.0f);
		Sound("buttons/computer_deny.wav", 0.7f);
		if (r.v)
			Hurt(15.0f);
		r.duration = r.t;
	}
}

// Falling rocks

static void Rockfall(Run_t &r)
{
	struct Rock_t { Vector from; float floor, start; int kind; };
	static Rock_t s_rocks[7];

	if (r.first)
		for (auto &&rock : s_rocks)
			rock.start = -100.0f;

	if (r.Left() > 2.5f && r.Every(r.v ? 0.45f : 1.1f))
	{
		auto it = std::find_if(std::begin(s_rocks), std::end(s_rocks), [&](auto &&rock) { return rock.start < 0.0f; });
		Vector spot;
		if (it != std::end(s_rocks) && FindSpot(spot, Where::Anywhere, 20.0f, 260.0f))
		{
			const Vector top = Trace(spot, spot + c_up * 420.0f);
			if (top.z - spot.z > 50.0f)
			{
				*it = { top - c_up * 10.0f, FloorBelow(spot), r.t, RandomInt(0, 2) };
				SoundAt("debris/concrete2.wav", top, 0.5f);
			}
		}
	}

	const bool crumbles = r.Every(0.05f);
	for (int i = 0; i < static_cast<int>(std::size(s_rocks)); i++)
	{
		auto &&rock = s_rocks[i];
		if (rock.start < 0.0f)
			continue;

		constexpr float Warning = 0.9f;
		const float age = r.t - rock.start, fall = max(age - Warning, 0.0f);
		const float z = rock.from.z - 400.0f * fall * fall;
		const Vector shadow(rock.from.x, rock.from.y, rock.floor + 1.5f);

		const float near_by = Clamp01(age / Warning);
		Disc(shadow, c_up, 26.0f, Color(0, 0, 0), Color(0, 0, 0), 0.45f * near_by);
		Ring(shadow, c_up, 60.0f - 34.0f * near_by, 3.0f, Color(255, 70, 40), 0.8f);
		if (age < Warning)
		{
			if (crumbles)
				Spark(rock.from + Vector(Random(-14.0f, 14.0f), Random(-14.0f, 14.0f), 0.0f), Vector(0.0f, 0.0f, -40.0f), Color(150, 140, 125), 0.9f, true);
			continue;
		}

		constexpr float Size = 19.0f;
		Rock(Vector(rock.from.x, rock.from.y, max(z, rock.floor + Size * 0.6f)), Size, Vector(fall * 3.5f + i, 0.0f, fall * 2.3f), rock.kind);
		if (z > rock.floor)
			continue;

		rock.start = -100.0f;
		SoundAt("debris/bustconcrete1.wav", shadow, 0.9f);
		for (int j = 0; j < 22; j++)
			Spark(shadow + c_up * 6.0f, Vector(Random(-110.0f, 110.0f), Random(-110.0f, 110.0f), Random(40.0f, 170.0f)), Color(160, 150, 135), Random(0.4f, 1.0f), true);
		if (FlatDistance(Feet(), shadow) < 240.0f)
			Shake(3.0f, 0.4f);
		if (FlatDistance(Feet(), shadow) < 34.0f && fabsf(Feet().z - rock.floor) < 90.0f)
			Hurt(14.0f);
		for (auto ent : Monsters(900.0f))
			if (FlatDistance(ent->v.origin, shadow) < 40.0f && fabsf(ent->v.absmin.z - rock.floor) < 90.0f)
				HurtMonster(ent, 45.0f);
	}
}

void Chaos::AddPlaceEvents()
{
	auto add = [](const Event_t &event) { Events().push_back(event); };

	add({ "flood", "Flood", CAT_WORLD, 34, USES_SCREEN | USES_SPEED, { "Water", "Blood", "Something green" }, Flood });
	add({ "portals", "Two Portals", CAT_WORLD, 36, 0, { "They stay", "They move on" }, Portals });
	add({ "jumppads", "Jump Pads", CAT_WORLD, 30, IS_NICE, { "Straight up", "Far ahead" }, JumpPads });
	add({ "balloons", "Balloons", CAT_WORLD, 30, IS_NICE, { "Pop them", "Some of them bite" }, Balloons });
	add({ "firetrail", "Hot on Your Heels", CAT_WORLD, 26, 0, { "Fire", "Flowers" }, Trail });
	add({ "zone", "The Zone Is Shrinking", CAT_WORLD, 36, USES_SCREEN | IS_NASTY, { "Around one place", "It wanders" }, Zone });
	add({ "tiles", "Do Not Step on Red", CAT_WORLD, 28, USES_SCREEN | IS_NASTY, { "They stay", "They change", "Green ones heal" }, Tiles });

	add({ "overgrown", "Overgrown", CAT_WORLD, 32, USES_SCREEN, { "Moss", "Snow", "Rust", "Gold" },
		[](Run_t &r) { UseShader("overgrown", static_cast<float>(r.v), Clamp01(min(r.t / 9.0f, r.Left() / 3.0f))); } });

	add({ "groundfog", "Something in the Fog", CAT_WORLD, 32, USES_SCREEN, { "Only fog", "It has eyes" }, GroundFog });
	add({ "tilted", "The House Leans", CAT_WORLD, 24, USES_VIEW | USES_SPEED, { "To one side", "To and fro" }, Tilted });
	add({ "bubble", "Safe Bubble", CAT_WORLD, 30, IS_NICE, { "It stays", "It wanders" }, Bubble });
	add({ "quicksand", "Quicksand", CAT_WORLD, 26, USES_VIEW | USES_SPEED | IS_NASTY, { "Sand", "Swamp" }, Quicksand });

	add({ "blueprint", "Under Construction", CAT_WORLD, 26, USES_SCREEN, { "Only built around you", "Only built far away", "Work in progress" },
		[](Run_t &r)
		{
			// Everything is there at both ends, so it does not pop.
			const float in = Ease(r, 2.0f);
			const float size = r.v == 0 ? 170.0f + 1800.0f * (1.0f - in) : r.v == 1 ? 230.0f * in : 330.0f + 230.0f * sinf(r.t * 0.8f) + 1800.0f * (1.0f - in);
			UseShader("blueprint", static_cast<float>(r.v), size);
			if (r.Every(3.7f))
				SoundAt("slower/hammer_strike1.wav", OnWall(400.0f), 0.5f);
		} });

	add({ "checkpoints", "Time Trial", CAT_WORLD, 52, 0, { "Five rings", "Five rings and a penalty" }, Trial });
	add({ "rockfall", "Loose Ceiling", CAT_WORLD, 24, IS_NASTY, { "A rock now and then", "All of it" }, Rockfall });
}
