#include "fun_internal.hpp"

#include <cstdio>

using namespace Chaos;
using namespace U::Gfx;
using namespace Chaos::Fun;

//
// Events with something to dodge, to use or to be good at. What flies and swings here is
// only drawn and has its own simple collisions, so nothing of it can stay in a saved game.
//

static const Vector c_up(0.0f, 0.0f, 1.0f);

static Vector Middle(const edict_t *ent) { return (ent->v.absmin + ent->v.absmax) * 0.5f; }
static bool CanSee(const Vector &from, const Vector &to) { return (Trace(from, to) - to).Length() < 4.0f; }
static float Turned(float a) { return a - 360.0f * floorf((a + 180.0f) / 360.0f); }

// How far a place is from the body of an entity
static float Outside(const Vector &at, const edict_t *ent)
{
	const Vector low = ent->v.absmin, high = ent->v.absmax;
	return (at - Vector(std::clamp(at.x, low.x, high.x), std::clamp(at.y, low.y, high.y), std::clamp(at.z, low.z, high.z))).Length();
}

static edict_t *Seen(const Vector &from, float range)
{
	for (auto ent : Monsters(range))
		if (CanSee(from, Middle(ent)))
			return ent;
	return nullptr;
}

// Sniper

static void Hide(Run_t &r)
{
	// As far away as this place allows, and above the heads if possible
	Vector best = Eyes() + FlatForward() * 100.0f;
	float longest = 0.0f;
	for (int i = 0; i < 24; i++)
	{
		const float a = (i + Random(0.0f, 1.0f)) * 0.2618f;
		const Vector way(cosf(a), sinf(a), Random(0.0f, 0.35f)), to = Trace(Eyes(), Eyes() + way * 1800.0f);
		const float length = (to - Eyes()).Length() * Random(0.75f, 1.0f);
		if (length > longest)
		{
			longest = length;
			best = to - way.Normalize() * 12.0f;
		}
	}
	r.p[0] = best;
	r.f[0] = 0.0f;
	r.p[1] = Eyes() + RandomDir() * 120.0f;
}

static void Sniper(Run_t &r)
{
	if (r.first)
		Hide(r);
	r.f[1] = max(r.f[1] - r.dt, 0.0f);
	if (r.f[1] > 0.0f || r.Left() < 0.4f)
		return; // On the way to another window

	auto target = r.v ? Seen(r.p[0], 2500.0f) : Me();
	const Vector aim = target ? (r.v ? Middle(target) : Eyes() - c_up * 14.0f) : r.p[1];
	const bool is_seen = target && CanSee(r.p[0], aim);

	// The dot follows a bit late. Out of sight it searches where he was
	if (is_seen)
	{
		r.p[1] = r.p[1] + (aim - r.p[1]) * min(r.dt * (2.0f + r.f[0] * 2.5f), 1.0f);
		if ((r.p[1] - aim).Length() < 26.0f)
			r.f[0] += r.dt;
	}
	else
	{
		r.f[0] = max(r.f[0] - r.dt * 1.5f, 0.0f);
		r.p[1] = r.p[1] + Vector(sinf(r.t * 1.3f), cosf(r.t * 1.7f), sinf(r.t * 2.3f) * 0.4f) * (70.0f * r.dt);
		if ((r.f[2] += r.dt) > 6.0f)
		{
			r.f[2] = 0.0f;
			Hide(r);
			return;
		}
	}

	const Vector way = (r.p[1] - r.p[0]).Normalize();
	TraceResult tr;
	G::Server.pfnTraceLine(r.p[0], r.p[0] + way * 4000.0f, dont_ignore_monsters, nullptr, &tr);
	const float ready = r.f[0] / 2.4f;
	Strand(r.p[0], tr.vecEndPos, 0.5f, Color(255, 30, 20), 0.25f + 0.45f * ready);
	Ball(tr.vecEndPos - way * 1.5f, 2.2f + ready, Color(255, 40, 30), 1.0f, true);
	Ball(r.p[0], 6.0f + 10.0f * ready * (0.7f + 0.3f * sinf(r.t * 30.0f)), Color(255, 235, 210), 0.3f + 0.7f * ready, true);
	if (is_seen && r.t > r.f[3])
	{
		// Beeps faster and faster
		r.f[3] = r.t + max(0.6f - 0.22f * r.f[0], 0.08f);
		Sound("ui/buttonclick.wav", 0.35f + 0.4f * ready, 100 + static_cast<int>(60.0f * min(ready, 1.0f)));
	}
	if (ready < 1.0f)
		return;

	SoundAt("weapons/rifle/rifle_fire.wav", (r.p[0] + Eyes()) * 0.5f, 1.0f);
	Strand(r.p[0], aim, 2.0f, Color(255, 240, 200), 1.0f);
	for (int i = 0; i < 10; i++)
		Spark(tr.vecEndPos, RandomDir() * 120.0f, Color(255, 200, 120), 0.5f, true);
	if (r.v && target)
		HurtMonster(target, 70.0f);
	else if (is_seen)
	{
		Hurt(22.0f);
		Punch(-8.0f, Random(-6.0f, 6.0f), 0.0f);
		Push(way * 200.0f);
	}
	Hide(r);
	r.f[1] = Random(1.2f, 2.4f);
}

// Bullets that are slow enough to walk through

static void BulletHell(Run_t &r)
{
	struct Shot_t { Vector at, way; float life; int kind; };
	static std::vector<Shot_t> s_shots;
	if (r.first)
	{
		s_shots.clear();
		const Vector eye = Eyes(), wall = Trace(eye, eye + FlatForward() * 330.0f);
		r.p[0] = eye + (wall - eye) * 0.75f - c_up * 14.0f;
	}
	r.f[1] = max(r.f[1] - r.dt, 0.0f);

	// It stays with him, but never comes close
	const Vector body = Me()->v.origin, to = body - r.p[0];
	if (to.Length() > 420.0f || !CanSee(r.p[0], body))
	{
		if ((r.f[2] += r.dt) > 2.0f)
		{
			const Vector eye = Eyes(), wall = Trace(eye, eye + FlatForward() * 330.0f);
			r.p[0] = eye + (wall - eye) * 0.75f - c_up * 14.0f;
			r.f[2] = 0.0f;
		}
	}
	else
		r.f[2] = 0.0f;

	const auto shoot = [&](float yaw, float speed, int kind)
	{
		// The walls do not move, so one look ahead is enough for its whole way
		if (s_shots.size() >= 90)
			return;
		const Vector way(cosf(yaw), sinf(yaw), 0.0f);
		const Vector from(r.p[0].x, r.p[0].y, std::clamp(r.p[0].z, body.z - 20.0f, body.z + 20.0f));
		s_shots.push_back({ from, way * speed, (Trace(from, from + way * 700.0f) - from).Length() / speed, kind });
	};
	const float at = atan2f(to.y, to.x);
	r.f[0] -= r.dt;
	if (r.f[0] <= 0.0f && r.t > 1.0f && r.Left() > 2.0f)
	{
		const int n = r.i[0]++;
		if (r.v == 0) // Rings, every second one turned by half a gap
		{
			for (int i = 0; i < 16; i++)
				shoot((i + (n % 2) * 0.5f) * 0.3927f, 105.0f, n % 2);
			r.f[0] = 1.15f;
		}
		else if (r.v == 1) // Two arms of a spiral
		{
			shoot(n * 0.23f, 95.0f, 0);
			shoot(n * 0.23f + 3.1416f, 95.0f, 1);
			r.f[0] = 0.09f;
		}
		else // Fans with a hole where he stands: running into them is what hurts
		{
			for (int i = -4; i <= 4; i++)
				if (n % 3 == 2 || i)
					shoot(at + i * 0.17f, n % 3 == 2 ? 170.0f : 125.0f, n % 3 == 2);
			r.f[0] = 0.8f;
		}
		SoundAt("buttons/button9.wav", r.p[0], 0.25f);
	}

	static const Color c_colors[] = { Color(255, 60, 130), Color(70, 170, 255) };
	for (size_t i = 0; i < s_shots.size();)
	{
		auto &shot = s_shots[i];
		shot.at = shot.at + shot.way * r.dt;
		shot.life -= r.dt;
		// The whole body does not count, that would not be fair
		const float flat = Vector(shot.at.x - body.x, shot.at.y - body.y, 0.0f).Length();
		const float top = body.z + ((Me()->v.flags & FL_DUCKING) ? 14.0f : 32.0f);
		const bool is_hit = flat < 15.0f && shot.at.z < top && shot.at.z > body.z - 40.0f && r.f[1] <= 0.0f;
		if (is_hit)
		{
			Hurt(6.0f);
			Punch(-3.0f, 0.0f, Random(-4.0f, 4.0f));
			Sound("debris/zap1.wav", 0.6f);
			r.f[1] = 0.7f;
		}
		if (is_hit || shot.life <= 0.0f)
		{
			shot = s_shots.back();
			s_shots.pop_back();
			continue;
		}
		const float a = Clamp01(shot.life * 4.0f) * Clamp01(r.Left());
		Ball(shot.at, 9.0f, c_colors[shot.kind], 0.75f * a, true);
		Ball(shot.at, 4.0f, Color(255, 255, 255), a, true);
		i++;
	}

	const float pulse = 1.0f + 0.1f * sinf(r.t * 9.0f), in = Clamp01(min(r.t, r.Left()));
	Ball(r.p[0], 26.0f * pulse * in, Color(150, 40, 255), 0.8f, true);
	Ball(r.p[0], 12.0f * in, Color(255, 230, 255), 1.0f, true);
	Ring(r.p[0], Vector(sinf(r.t), cosf(r.t), 0.6f).Normalize(), 32.0f * in, 2.0f, Color(255, 90, 200));
	Light(110, r.p[0], 170.0f * in, Color(80, 26, 110));
}

// Grappling hook

static void Hook(Run_t &r)
{
	if (r.first)
		r.i[1] = Me()->v.button;
	const int pressed = Pressed(r.i[1]);

	TraceResult tr;
	if (!r.i[0] && (Shots() || pressed & IN_ATTACK) && Aim(&tr) && tr.flFraction < 1.0f)
	{
		const bool is_monster = tr.pHit && IsMonster(tr.pHit) && !IsBoss(tr.pHit);
		if (r.v == 0 || is_monster)
		{
			r.i[0] = 1;
			r.p[0] = tr.vecEndPos;
			r.f[0] = 0.0f;
			r.refs.clear();
			if (r.v)
				r.refs.push_back(tr.pHit);
			Sound("weapons/sledgehammer/sledgehammer_swing.wav", 0.8f, 130);
			SoundAt("weapons/ric_metal-1.wav", tr.vecEndPos, 0.7f);
		}
	}

	// Nobody breaks his legs because of a rope
	Me()->v.flFallVelocity = 0.0f;
	if (!r.i[0])
		return;

	r.f[0] += r.dt;
	edict_t *caught = r.v && !r.refs.empty() ? r.refs[0].Get() : nullptr;
	if (caught)
		r.p[0] = Middle(caught);
	const Vector hand = Eyes() + Right() * 9.0f - c_up * 9.0f + Forward() * 14.0f, way = r.p[0] - Me()->v.origin;
	const float length = way.Length();
	if (length < 62.0f || r.f[0] > 2.2f || (r.v && !caught) || r.Left() < 0.05f || pressed & IN_JUMP)
	{
		r.i[0] = 0;
		if (r.v == 0 && r.p[0].z > Me()->v.origin.z)
			Push(Vector(0.0f, 0.0f, 120.0f)); // Over the edge
		return;
	}

	// The rope flies there first
	const float out = Clamp01(r.f[0] * 6.0f);
	const Vector end = hand + (r.p[0] - hand) * out, sag = c_up * (6.0f * sinf(r.f[0] * 30.0f) * Clamp01(1.0f - r.f[0] * 3.0f));
	const Vector half = (hand + end) * 0.5f + sag;
	Strand(hand, half, 1.1f, Color(120, 105, 80));
	Strand(half, end, 1.1f, Color(120, 105, 80));
	Ball(end, 3.0f, Color(150, 150, 155));
	if (out < 1.0f)
		return;

	const float speed = min(300.0f + r.f[0] * 500.0f, 640.0f);
	if (r.v == 0)
	{
		Vector v = way.Normalize() * speed;
		if (OnGround())
			v.z = max(v.z, 180.0f);
		Push(v - Me()->v.velocity);
	}
	else
	{
		const Vector v = way.Normalize() * -speed;
		caught->v.flags &= ~FL_ONGROUND;
		caught->v.velocity = Vector(v.x, v.y, max(v.z, 90.0f));
	}
}

// Sentry gun

static void Sentry(Run_t &r)
{
	if (r.first)
	{
		Vector spot;
		if (!FindSpot(spot, Where::Front, 70.0f, 170.0f))
			spot = Me()->v.origin;
		r.p[0] = Vector(spot.x, spot.y, FloorBelow(spot));
		r.f[0] = Yaw();
		SoundAt("buttons/drop_package.wav", r.p[0], 1.0f);
	}

	const float up = Clamp01(min(r.t, r.Left()) * 2.0f);
	const Vector head = r.p[0] + c_up * (34.0f * up);
	r.f[1] -= r.dt;
	r.f[2] = max(r.f[2] - r.dt, 0.0f);

	edict_t *target = Seen(head, 1100.0f);
	// This one takes whoever is closer
	const bool is_me = r.v == 1 && CanSee(head, Me()->v.origin) && (!target || (target->v.origin - head).Length() > (Me()->v.origin - head).Length());
	const Vector at = is_me ? Me()->v.origin : target ? Middle(target) : head + Vector(cosf((r.f[0] + 20.0f) * 0.01745f), sinf((r.f[0] + 20.0f) * 0.01745f), 0.0f) * 100.0f;
	const bool has_target = is_me || target;

	const Vector to = at - head;
	const float turn = Turned(atan2f(to.y, to.x) * 57.2958f - r.f[0]), fast = (has_target ? r.v ? 80.0f : 220.0f : 40.0f) * r.dt;
	r.f[0] += std::clamp(turn, -fast, fast);
	r.f[3] += (atan2f(to.z, Vector(to.x, to.y, 0.0f).Length()) - r.f[3]) * min(r.dt * 8.0f, 1.0f);
	const float yaw = r.f[0] * 0.01745f;
	const Vector way(cosf(yaw) * cosf(r.f[3]), sinf(yaw) * cosf(r.f[3]), sinf(r.f[3])), side(-sinf(yaw), cosf(yaw), 0.0f);
	const Vector mouth = head + way * 20.0f;

	const Color steel(62, 64, 68), dark(34, 35, 38);
	for (int i = 0; i < 3; i++)
	{
		const float a = i * 2.094f + 0.5f;
		Strand(head - c_up * 6.0f, r.p[0] + Vector(cosf(a) * 16.0f, sinf(a) * 16.0f, 0.0f), 2.2f, dark);
	}
	Strand(head - way * 9.0f, head + way * 7.0f, 11.0f, steel);
	Strand(head + side * 2.5f, mouth + side * 2.5f, 2.4f, dark);
	Strand(head - side * 2.5f, mouth - side * 2.5f, 2.4f, dark);
	Ball(head + c_up * 7.0f, 1.8f, has_target ? Color(255, 50, 30) : Color(60, 230, 90), 1.0f, true);
	if (is_me)
		Strand(mouth, Trace(mouth, mouth + way * 1200.0f), 0.4f, Color(255, 40, 30), 0.5f);

	if (has_target && fabsf(turn) < (r.v ? 5.0f : 9.0f) && r.f[1] <= 0.0f && r.t > 1.2f && r.Left() > 0.6f)
	{
		r.f[1] = r.v ? 0.24f : 0.13f;
		r.f[2] = 0.05f;
		SoundAt("weapons/glock/glock_fire.wav", head, 0.35f);
		const Vector end = is_me ? Me()->v.origin + RandomDir() * 6.0f : at + RandomDir() * 6.0f;
		Beam(mouth, end, Color(255, 220, 150), 4.0f, 0.0f, 0.05f);
		if (is_me)
			Hurt(3.0f);
		else
			HurtMonster(target, 5.0f);
	}
	if (r.f[2] > 0.0f)
	{
		Ball(mouth + way * 4.0f, Random(5.0f, 9.0f), Color(255, 200, 90), 1.0f, true);
		Light(111, mouth, 180.0f, Color(255, 200, 110));
	}
}

// Motion tracker

static void DrawTracker(const Run_t &r)
{
	// The walls around him, a few rays of them in each frame
	constexpr int Rays = 96;
	constexpr float Range = 720.0f, Size = 92.0f;
	static float s_walls[Rays];
	static int s_next;
	if (r.t < 0.05f)
		std::fill(std::begin(s_walls), std::end(s_walls), 0.0f);
	const Vector eye = Eyes();
	for (int i = 0; i < 8; i++, s_next = (s_next + 1) % Rays)
	{
		const float a = s_next * 6.2832f / Rays;
		s_walls[s_next] = (Trace(eye, eye + Vector(cosf(a), sinf(a), 0.0f) * Range) - eye).Length();
	}

	const float cx = Width() - Size - 34.0f, cy = 34.0f + Size, yaw = Yaw() * 0.01745f, in = Clamp01(min(r.t, r.Left()) * 2.0f);
	const Color green(90, 255, 140);
	SetOpacity(in);
	Rect(cx - Size - 8.0f, cy - Size - 8.0f, Size * 2.0f + 16.0f, Size * 2.0f + 16.0f, Color(4, 16, 9), 0.82f);
	Outline(cx - Size - 8.0f, cy - Size - 8.0f, Size * 2.0f + 16.0f, Size * 2.0f + 16.0f, Color(60, 130, 80), 0.9f);

	// Ahead is up
	const auto dot = [&](float angle, float dist, float size, const Color &color, float a)
	{
		const float d = dist / Range * Size, turn = angle - yaw;
		Rect(cx - sinf(turn) * d - size * 0.5f, cy - cosf(turn) * d - size * 0.5f, size, size, color, a);
	};
	for (int ring = 1; ring <= 3; ring++)
		for (int i = 0; i < 48; i++)
			dot(i * 0.1309f + yaw, Range * ring / 3.0f, 1.0f, green, 0.25f);
	for (int i = 0; i < Rays; i++)
		if (s_walls[i] > 0.0f && s_walls[i] < Range - 1.0f)
			dot(i * 6.2832f / Rays, s_walls[i], 2.5f, green, 0.55f);

	// The wave goes out every 1.4 seconds, what it has passed glows for a while
	const float wave = fmodf(r.t, 1.4f) / 1.0f * Range;
	for (int i = 0; i < 72; i++)
		dot(i * 0.0873f, min(wave, Range), 1.5f, green, 0.5f * Clamp01(1.4f - wave / Range));
	const auto blip = [&](const Vector &at)
	{
		const Vector to = at - eye;
		const float dist = Vector(to.x, to.y, 0.0f).Length();
		if (dist > Range)
			return;
		const float since = wave - dist;
		dot(atan2f(to.y, to.x), dist, 7.0f, Color(200, 255, 210), since > 0.0f ? Clamp01(1.0f - since / Range * 0.75f) : 0.15f);
	};

	const int turn = static_cast<int>(r.t / 1.4f);
	int shown = 0;
	float closest = Range;
	for (auto ent : Monsters(Range))
	{
		if (r.v == 1 && Hash(static_cast<int>(ent->v.origin.x), turn / 3) % 3 == 0)
			continue; // It forgets one
		blip(ent->v.origin);
		closest = min(closest, (ent->v.origin - eye).Length());
		shown++;
	}
	if (r.v == 1)
		for (int i = 0; i < 1 + turn / 4 % 3; i++)
		{
			// And invents some that come closer
			const float a = (Hash(turn / 4, i + r.seed) % 628) / 100.0f, dist = 640.0f - 560.0f * fmodf(r.t, 5.6f) / 5.6f;
			blip(eye + Vector(cosf(a), sinf(a), 0.0f) * dist);
			closest = min(closest, dist);
			shown++;
		}
	Rect(cx - 2.0f, cy - 2.0f, 4.0f, 4.0f, White, 1.0f);

	char text[32];
	snprintf(text, sizeof(text), shown ? "%d  /  %.1f m" : "clear", shown, closest * 0.0254f);
	Text(cx - TextWidth(text, 14) / 2.0f, cy + Size - 12.0f, text, 14, green);
	SetOpacity(1.0f);
}

// Bullets that come back

static void Boomerang(Run_t &r)
{
	struct Shot_t { Vector from, at, back; float t; bool is_back; };
	static std::vector<Shot_t> s_shots;
	if (r.first)
		s_shots.clear();

	TraceResult tr;
	if (Shots() && Aim(&tr) && s_shots.size() < 12)
	{
		const Vector from = Eyes() - c_up * 6.0f;
		s_shots.push_back({ from, from, tr.vecEndPos, 0.0f, false });
	}

	for (size_t i = 0; i < s_shots.size();)
	{
		auto &shot = s_shots[i];
		shot.t += r.dt;
		// Out like a bullet, slowly back to where the shot was fired, and a bit further
		const Vector way = shot.back - shot.from;
		const float length = max(way.Length(), 1.0f), dist = shot.is_back ? length - shot.t * 420.0f : min(shot.t * 2200.0f, length);
		shot.at = shot.from + way * (dist / length);
		if (!shot.is_back && dist >= length)
		{
			shot.is_back = true;
			shot.t = -0.25f;
			SoundAt("weapons/ric1.wav", shot.back, 0.8f);
		}

		const float spin = r.t * 22.0f + i;
		const Vector arm = Vector(cosf(spin), sinf(spin), 0.0f) * 8.0f, other(-arm.y, arm.x, 0.0f);
		Strand(shot.at, shot.at + arm, 2.6f, Color(230, 170, 60));
		Strand(shot.at, shot.at + other, 2.6f, Color(230, 170, 60));
		Ball(shot.at, 9.0f, Color(255, 150, 40), 0.35f, true);

		bool is_over = shot.is_back && (dist < -160.0f || (dist < 0.0f && !CanSee(shot.from, shot.at)));
		if (shot.is_back && shot.t > 0.0f)
		{
			const Vector eye = Eyes();
			const bool is_close = Vector(shot.at.x - eye.x, shot.at.y - eye.y, 0.0f).Length() < 20.0f && shot.at.z < eye.z + 9.0f && shot.at.z > Me()->v.origin.z - 36.0f;
			for (auto ent : Monsters(1500.0f))
				if (Outside(shot.at, ent) < 8.0f)
				{
					HurtMonster(ent, 20.0f);
					is_over = true;
					break;
				}
			if (is_close && r.v == 0)
			{
				Hurt(9.0f);
				Punch(-6.0f, 0.0f, 5.0f);
				Sound("weapons/melee_hit.wav");
				is_over = true;
			}
			else if (is_close)
			{
				// Whoever catches it has the bullet again
				if (const auto clips = Clips(); !clips.empty())
				{
					++*clips[0];
					ClipsChanged();
				}
				Sound("weapons/item_get.wav", 0.8f, 120);
				is_over = true;
			}
		}
		if (is_over || r.Left() < 0.05f)
		{
			shot = s_shots.back();
			s_shots.pop_back();
		}
		else
			i++;
	}
}

// Wrecking ball

static void Wreck(Run_t &r)
{
	struct Ball_t { Vector top, way, at, was; float length, most, phase; };
	static Ball_t s_balls[2];
	static float s_hit[2];
	constexpr float Radius = 24.0f, Stay = 9.0f;

	const float part = fmodf(r.t, Stay);
	const int turn = static_cast<int>(r.t / Stay);
	for (int i = 0; i <= r.v; i++)
	{
		auto &ball = s_balls[i];
		if (r.first || r.i[i] != turn + 1)
		{
			// Hung up above him, as wide as the walls allow
			r.i[i] = turn + 1;
			const Vector body = Me()->v.origin;
			const float a = i ? atan2f(ball.way.y, ball.way.x) + 1.5708f : Random(0.0f, 3.1416f);
			if (i)
				ball.way = Vector(-s_balls[0].way.y, s_balls[0].way.x, 0.0f);
			else
				ball.way = Vector(cosf(a), sinf(a), 0.0f);
			const float floor = FloorBelow(body), low = floor + Radius + 9.0f;
			ball.top = Trace(body, body + c_up * 420.0f);
			ball.length = max(ball.top.z - low, 60.0f);
			const Vector from(body.x, body.y, low);
			const float left = (Trace(from, from - ball.way * 400.0f) - from).Length(), right = (Trace(from, from + ball.way * 400.0f) - from).Length();
			ball.most = std::clamp(asinf(std::clamp((min(left, right) - Radius) / ball.length, 0.15f, 0.93f)), 0.15f, 1.15f);
			ball.phase = i ? 0.0f : 1.5708f;
			ball.at = ball.was = ball.top;
			s_hit[i] = 0.0f;
			SoundAt("buttons/lever1.wav", ball.top, 1.0f);
		}

		const float pace = sqrtf(520.0f / ball.length);
		const float in = Clamp01(min(part * 0.8f, min(Stay - part, r.Left()) * 1.5f)), swing = ball.most * Clamp01(part * 0.5f) * sinf(part * pace + ball.phase);
		ball.was = ball.at;
		ball.at = ball.top + (ball.way * sinf(swing) - c_up * cosf(swing)) * (ball.length * in);
		const Vector speed = r.dt > 0.0f && part > 0.1f ? (ball.at - ball.was) * (1.0f / r.dt) : Vector(0.0f, 0.0f, 0.0f);

		for (int j = 0; j < 10; j++)
		{
			// Links of a chain, every second one turned
			const Vector a = ball.top + (ball.at - ball.top) * (j / 10.0f), b = ball.top + (ball.at - ball.top) * ((j + 0.8f) / 10.0f);
			// Right in front of the eyes it would be a wall
			Strand(a, b, j % 2 ? 1.6f : 3.0f, Color(70, 68, 66), Clamp01((min((a - Eyes()).Length(), (b - Eyes()).Length()) - 30.0f) / 40.0f));
		}
		Rock(ball.at, Radius, Vector(swing, 0.0f, 0.4f), 7 + i);

		s_hit[i] = max(s_hit[i] - r.dt, 0.0f);
		if (s_hit[i] > 0.0f || speed.Length() < 60.0f || in < 1.0f)
			continue;
		if (Outside(ball.at, Me()) < Radius)
		{
			Push(speed * 1.6f + c_up * 170.0f);
			Hurt(11.0f);
			Shake(8.0f, 0.5f);
			Sound("weapons/sledgehammer/sledgehammer_hitbody.wav");
			s_hit[i] = 1.0f;
		}
		for (auto ent : Monsters(700.0f))
			if (Outside(ball.at, ent) < Radius)
			{
				HurtMonster(ent, 45.0f);
				SoundAt("weapons/sledgehammer/sledgehammer_hitbody.wav", ball.at, 1.0f);
				s_hit[i] = 0.6f;
				break;
			}
	}
}

// Blades that circle around him

static void Blades(Run_t &r)
{
	if (r.first)
		r.i[0] = r.v ? 1 : 4;
	const int count = min(r.i[0], 8);
	const float in = Clamp01(min(r.t, r.Left())), far_out = (62.0f + 10.0f * sinf(r.t * 1.4f)) * in;
	r.f[0] -= r.dt;
	const bool cuts = r.f[0] <= 0.0f;
	if (cuts)
		r.f[0] = 0.12f;

	const auto monsters = Monsters(260.0f);
	for (int i = 0; i < count; i++)
	{
		const float a = r.t * 3.4f + i * 6.2832f / count;
		const Vector at = Me()->v.origin + Vector(cosf(a) * far_out, sinf(a) * far_out, 6.0f + 6.0f * sinf(r.t * 2.0f + i));
		const float spin = r.t * 25.0f + i;
		for (int j = 0; j < 2; j++)
		{
			const Vector arm = Vector(cosf(spin + j * 1.5708f), sinf(spin + j * 1.5708f), 0.0f) * 11.0f;
			Strand(at - arm, at + arm, 2.8f, Color(200, 215, 230));
		}
		Ring(at, c_up, 12.0f, 1.5f, Color(120, 190, 255), 0.7f);
		if (!cuts)
			continue;
		for (auto ent : monsters)
		{
			if (Outside(at, ent) > 12.0f)
				continue;
			const bool was_alive = ent->v.health > 0.0f && ent->v.deadflag == DEAD_NO;
			HurtMonster(ent, 9.0f);
			SoundAt("weapons/switchblade/switchblade_hitbody1.wav", at, 0.6f);
			for (int k = 0; k < 4; k++)
				Spark(at, RandomDir() * 90.0f, Color(180, 20, 20), 0.5f, true);
			if (r.v && was_alive && (ent->v.health <= 0.0f || ent->v.deadflag != DEAD_NO))
			{
				r.i[0]++;
				Sound("common/survival_timeplus.wav", 0.6f, 120);
			}
		}
	}
}

// Style

static constexpr const char *c_ranks[] = { "D", "C", "B", "A", "S", "SS" };
static constexpr const char *c_words[] = { "Dull", "Careful", "Brave", "Awesome", "Savage", "Simply Simon" };

static void DrawStyle(const Run_t &r)
{
	const int rank = min(static_cast<int>(r.f[0] / 100.0f), 5);
	static const Color c_colors[] = { Color(150, 150, 150), Color(90, 170, 255), Color(100, 230, 120), Color(255, 210, 60), Color(255, 120, 40), Color(255, 50, 60) };
	const float x = Width() - 200.0f, y = 250.0f, pop = Clamp01(1.0f - (r.t - r.f[2]) * 4.0f);
	SetOpacity(Clamp01(min(r.t, r.Left()) * 2.0f));
	Text(x, y - pop * 8.0f, c_ranks[rank], 64 + static_cast<int>(pop * 2.0f) * 8, c_colors[rank]);
	Text(x, y + 74.0f, c_words[rank], 20, White);
	Rect(x, y + 104.0f, 150.0f, 6.0f, Color(0, 0, 0), 0.6f);
	Rect(x, y + 104.0f, 150.0f * (rank == 5 ? Clamp01((r.f[0] - 500.0f) / 100.0f) : fmodf(r.f[0], 100.0f) / 100.0f), 6.0f, c_colors[rank], 1.0f);
	static const char *const c_why[] = { "", "+ hit", "+ kill", "+ in the air", "+ close one", "+ something else" };
	if (r.t - r.f[3] < 1.2f)
		Text(x, y + 118.0f, c_why[r.i[1]], 16, c_colors[rank]);
	SetOpacity(1.0f);
}

static void Style(Run_t &r)
{
	static std::vector<std::pair<Ref_t, float>> s_known;
	static const void *s_gun;
	if (r.first)
	{
		s_known.clear();
		s_gun = nullptr;
		r.f[3] = -10.0f;
	}
	const int before = min(static_cast<int>(r.f[0] / 100.0f), 5);
	const auto earn = [&](float points, int why)
	{
		r.f[0] = min(r.f[0] + points, 599.0f);
		r.f[3] = r.t;
		r.i[1] = why;
	};

	std::vector<std::pair<Ref_t, float>> now;
	for (auto ent : Monsters(1500.0f))
		now.push_back({ Ref_t(ent), ent->v.health });
	for (const auto &[ref, health] : s_known)
	{
		const auto ent = ref.Get();
		const auto same = std::find_if(now.begin(), now.end(), [&](const auto &one) { return one.first.index == ref.index && one.first.serial == ref.serial; });
		if (same != now.end() && same->second < health - 0.5f)
		{
			earn(min((health - same->second) * 0.8f, 45.0f), OnGround() ? 1 : 3);
			if (!OnGround())
				r.f[0] = min(r.f[0] + 20.0f, 599.0f);
			// The same gun again and again is boring
			if (s_gun != Gun())
			{
				s_gun = Gun();
				earn(30.0f, 5);
			}
		}
		else if (same == now.end() && ent && ent->v.deadflag != DEAD_NO)
			earn((ent->v.origin - Me()->v.origin).Length() < 90.0f ? 110.0f : 80.0f, (ent->v.origin - Me()->v.origin).Length() < 90.0f ? 4 : 2);
	}
	s_known = std::move(now);

	r.f[0] = max(r.f[0] - r.dt * (5.0f + before * 4.0f), 0.0f);
	const int rank = min(static_cast<int>(r.f[0] / 100.0f), 5);
	r.i[0] = max(r.i[0], rank);
	if (rank > before)
	{
		r.f[2] = r.t;
		Sound("common/survival_timeplus.wav", 0.5f, 95 + rank * 8);
	}
	Draw2D(DrawStyle, r);

	if (r.last)
	{
		char text[96];
		snprintf(text, sizeof(text), "Your best rank: %s. %s", c_ranks[r.i[0]], r.i[0] ? "Here is a bit of health for it." : "Nobody was impressed.");
		Caption(text, 3.5f);
		Heal(r.i[0] * 10.0f);
	}
}

void Chaos::AddArenaEvents()
{
	auto add = [](Event_t &&e) { Events().push_back(std::move(e)); };

	add({ "sniper", "Sniper", CAT_WORLD, 30, 0, { "Aims at you", "Aims at them" }, Sniper });
	add({ "bullethell", "Bullet Hell", CAT_WORLD, 26, 0, { "Rings", "Spiral", "Fans" }, BulletHell });
	add({ "hook", "Grappling Hook", CAT_WEAPON, 32, USES_WEAPON, { "You fly there", "They fly here" }, Hook });
	add({ "sentry", "Sentry Gun", CAT_ENTITY, 35, NEEDS_MONSTER, { "On your side", "It takes whoever is closer" }, Sentry });
	add({ "tracker", "Motion Tracker", CAT_MONSTER, 40, USES_HUD, { "It is honest", "It lies" }, [](Run_t &r) { Draw2D(DrawTracker, r); } });
	add({ "boomerang", "Boomerang Bullets", CAT_WEAPON, 32, USES_WEAPON | NEEDS_GUN, { "Duck", "Catch them" }, Boomerang });
	add({ "wreckingball", "Wrecking Ball", CAT_WORLD, 27, 0, { "One", "Two" }, Wreck });
	add({ "blades", "Orbiting Blades", CAT_ENTITY, 28, IS_NICE | NEEDS_MONSTER, { "Four of them", "One more for every kill" }, Blades });
	add({ "style", "Style Meter", CAT_WEAPON, 45, USES_HUD | NEEDS_MONSTER, { "With a reward" }, Style });
}
