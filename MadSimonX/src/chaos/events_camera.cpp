#include "fun_internal.hpp"

using namespace Chaos;
using namespace Chaos::Fun;

//
// Cameras that are not where they belong. The aim always stays where Simon looks.
//

static float Ease(const Run_t &r, float seconds = 0.6f) { return Clamp01(min(r.t, r.Left()) / seconds); }

static float ViewPitch()
{
	Vector angles;
	G::Engine.GetViewAngles(angles);
	return angles.x;
}

// The camera is somewhere in the map and looks at this.
static void Watch(const Vector &from, const Vector &at)
{
	const Vector to = at - from;
	gFrame.thirdperson = gFrame.placed = true;
	gFrame.place = from;
	gFrame.look_yaw = atan2f(to.y, to.x) * 57.29578f;
	gFrame.look_pitch = -atan2f(to.z, max(to.Length2D(), 0.1f)) * 57.29578f;
	// Many places are black from a few steps away.
	Light(0, Me()->v.origin + Vector(0.0f, 0.0f, 40.0f), 300.0f, Color(92, 96, 108));
}

static bool CanSee(const Vector &from, const Vector &to) { return (Trace(from, to) - to).Length() < 2.0f; }

static void MonsterEyes(Run_t &r)
{
	// refs: who is looking, and the one that came only for this
	if (r.last)
	{
		if (auto guest = r.refs.size() > 1 ? r.refs[1].Get() : nullptr; guest && IsMonster(guest))
		{
			G::Engine.pEfxAPI->R_TeleportSplash(guest->v.origin);
			RemoveEntity(guest);
		}
		return;
	}

	auto now = r.refs.empty() ? nullptr : r.refs[0].Get();
	if (!now || !IsMonster(now) || now->v.health <= 0.0f || (r.v ? r.t > r.f[0] : r.t > r.f[0] && !CanSee(Eyes(), Vector(now->v.origin.x, now->v.origin.y, now->v.absmax.z - 7.0f))))
	{
		r.f[0] = r.t + (r.v ? 3.5f : 1.5f);
		// Only those that see Simon. From three rooms away there was a dark wall and nothing else.
		auto all = Monsters(1600.0f);
		std::erase_if(all, [](auto ent) { return !CanSee(Eyes(), Vector(ent->v.origin.x, ent->v.origin.y, ent->v.absmax.z - 7.0f)); });
		edict_t *guest = r.refs.size() > 1 ? r.refs[1].Get() : nullptr;
		if (all.empty() && r.first)
			guest = SpawnNear("monster_slower", Where::Front, 150.0f, 450.0f);
		if (all.empty() && guest && IsMonster(guest))
			all.push_back(guest);
		now = all.empty() ? nullptr : all[r.v ? r.i[0]++ % min(all.size(), size_t(6)) : 0];
		r.refs.clear();
		if (now || guest)
			r.refs.push_back(now);
		if (guest)
			r.refs.push_back(guest);
	}
	if (!now)
		return;

	const Vector eyes(now->v.origin.x, now->v.origin.y, now->v.absmax.z - 7.0f), me = Me()->v.origin;
	Vector to = me - eyes;
	const Vector ahead = to.Length2D() > 1.0f ? Vector(to.x, to.y, 0.0f).Normalize() : FlatForward();
	// In front of its face, not inside of it
	Watch(Trace(eyes, eyes + ahead * 18.0f) - ahead * 2.0f, me);
	gFrame.roll = sinf(r.t * 1.9f) * 2.5f;
	gFrame.fov = 105.0f;
	Tint(1.15f, 0.8f, 0.75f);
}

// A corner of the room with a good view
static Vector FindCorner(bool is_low)
{
	const Vector eyes = Eyes();
	Vector best = eyes;
	float most = 0.0f;
	for (int i = 0; i < 16; i++)
	{
		const float yaw = (i * 22.5f + Random(-8.0f, 8.0f)) / 57.29578f;
		Vector dir(cosf(yaw), sinf(yaw), is_low ? -0.12f : 0.45f);
		dir = dir.Normalize();
		const Vector end = Trace(eyes, eyes + dir * 380.0f), at = end - dir * 9.0f;
		if (const float dist = (at - eyes).Length() * Random(0.85f, 1.0f); dist > most)
		{
			most = dist;
			best = at;
		}
	}
	return best;
}

static void FixedCamera(Run_t &r)
{
	const Vector eyes = Eyes();
	const bool is_lost = !CanSee(r.p[0], eyes) || (r.p[0] - eyes).Length() > 520.0f;
	if (!is_lost)
		r.f[0] = r.t;
	// Behind a corner for a moment is part of the charm.
	if (r.first || r.t - r.f[0] > 0.35f)
	{
		r.p[0] = FindCorner(r.v == 1);
		r.f[0] = r.t;
	}
	Watch(r.p[0], Me()->v.origin);
	gFrame.fov = 80.0f;
	if (r.v == 1)
		gFrame.roll = 6.0f;
}

static void LeftBehind(Run_t &r)
{
	const Vector eyes = Eyes();
	if (r.first)
		r.p[0] = eyes - FlatForward() * 4.0f;

	if (r.v == 2)
	{
		// Pulled along as soon as the band is stretched
		const Vector to = eyes - r.p[0];
		const float dist = to.Length();
		if (dist > 70.0f)
			r.p[1] = r.p[1] + to.Normalize() * ((dist - 70.0f) * 9.0f * r.dt);
		r.p[1] = r.p[1] * max(1.0f - 1.6f * r.dt, 0.0f);
		r.p[0] = r.p[0] + r.p[1] * r.dt;
		// It never gets stuck behind a wall.
		const Vector free = Trace(eyes, r.p[0]);
		if ((free - r.p[0]).Length() > 1.0f)
		{
			r.p[0] = free + to.Normalize() * 6.0f;
			r.p[1] = r.p[1] * 0.5f;
		}
	}
	else if ((r.v == 1 && r.t > r.f[0] + 4.0f) || (r.t > r.f[0] + 0.5f && (!CanSee(r.p[0], eyes) || (eyes - r.p[0]).Length() > 900.0f)))
	{
		r.f[0] = r.t;
		r.p[0] = eyes - FlatForward() * 4.0f;
	}

	const Vector me = Me()->v.origin + Vector(0.0f, 0.0f, 10.0f);
	// Right after a jump they are in the same place.
	if ((r.p[0] - me).Length2D() < 26.0f)
		return;
	Watch(r.p[0], me);
}

static void LateCamera(Run_t &r)
{
	const float yaw = Yaw(), pitch = ViewPitch();
	if (r.first)
	{
		r.p[0] = Vector(yaw, pitch, 0.0f); // The view of the last frame
		r.p[1] = Vector(0.0f, 0.0f, 0.0f); // How far the camera is behind
	}
	r.p[1].x -= remainderf(yaw - r.p[0].x, 360.0f);
	r.p[1].y -= pitch - r.p[0].y;
	r.p[0] = Vector(yaw, pitch, 0.0f);

	// A spring, in steps that are small enough for slow frames
	const float strength = r.v ? 30.0f : 14.0f, damping = r.v ? 1.6f : 7.0f;
	for (int i = 0; i < 4; i++)
	{
		const float dt = min(r.dt, 0.1f) * 0.25f;
		r.f[0] += (-r.p[1].x * strength - r.f[0] * damping) * dt;
		r.f[1] += (-r.p[1].y * strength - r.f[1] * damping) * dt;
		r.p[1].x = std::clamp(r.p[1].x + r.f[0] * dt, -100.0f, 100.0f);
		r.p[1].y = std::clamp(r.p[1].y + r.f[1] * dt, -60.0f, 60.0f);
	}
	const float out = Clamp01(r.Left() * 2.0f);
	gFrame.yaw = r.p[1].x * out;
	gFrame.pitch = r.p[1].y * out;
	gFrame.roll = r.v ? std::clamp(r.f[0] * 0.03f, -12.0f, 12.0f) * out : 0.0f;
}

static void Genre(Run_t &r)
{
	const Vector me = Me()->v.origin + Vector(0.0f, 0.0f, 12.0f);

	if (r.v == 0)
	{
		// The side with the most room. It stays there as long as it can.
		const float room = r.first ? 0.0f : (Trace(me, me + r.p[0] * 230.0f) - me).Length();
		if (room >= 90.0f)
			r.f[1] = r.t;
		if (r.first || r.t - r.f[1] > 1.0f)
		{
			float most = -1.0f;
			for (int i = 0; i < 8; i++)
			{
				const Vector dir(cosf(i * 0.7854f), sinf(i * 0.7854f), 0.0f);
				if (const float dist = (Trace(me, me + dir * 230.0f) - me).Length(); dist > most + 5.0f)
				{
					most = dist;
					r.p[0] = dir;
				}
			}
			r.f[1] = r.t;
		}
		const float wanted = max((Trace(me, me + r.p[0] * 230.0f) - me).Length() - 8.0f, 30.0f);
		r.f[0] = r.f[0] <= 0.0f ? wanted : wanted < r.f[0] ? wanted : min(r.f[0] + 200.0f * r.dt, wanted);
		Watch(me + r.p[0] * r.f[0], me);
		return;
	}

	if (r.v == 1)
	{
		// Seen from the south, like in all of them. Lower where the ceiling is.
		static const Vector c_views[] = { Vector(-0.42f, 0.0f, 0.9f), Vector(-0.70f, 0.0f, 0.71f), Vector(-0.90f, 0.0f, 0.43f), Vector(0.70f, 0.0f, 0.71f), Vector(0.0f, 0.90f, 0.43f), Vector(0.0f, -0.90f, 0.43f), Vector(0.90f, 0.0f, 0.43f) };
		if (r.first || r.Every(1.5f))
		{
			float most = -1.0f;
			for (auto &&view : c_views)
			{
				const float dist = min((Trace(me, me + view * 340.0f) - me).Length(), 200.0f);
				// Not for a few units: every change turns the picture.
				if (dist > most + 25.0f)
				{
					most = dist;
					r.p[0] = view;
				}
			}
		}
		const float wanted = (Trace(me, me + r.p[0] * 340.0f) - me).Length() - 8.0f;
		r.f[0] = r.f[0] <= 0.0f || wanted < r.f[0] ? wanted : min(r.f[0] + 200.0f * r.dt, wanted);
		Watch(me + r.p[0] * max(r.f[0], 20.0f), me);
		gFrame.fov = 75.0f;
		return;
	}

	// Ninety degrees at a time, and always straight ahead
	const float yaw = Yaw();
	if (r.first)
		r.f[0] = yaw;
	r.f[0] += remainderf(roundf(yaw / 90.0f) * 90.0f - r.f[0], 360.0f) * Clamp01(r.dt * 9.0f);
	gFrame.yaw = remainderf(r.f[0] - yaw, 360.0f) * Ease(r, 0.3f);
	gFrame.pitch = -ViewPitch() * Ease(r, 0.3f);
	gFrame.fov = 100.0f;
}

void Chaos::AddCameraEvents()
{
	auto add = [](const Event_t &event) { Events().push_back(event); };

	add({ "monstereyes", "Through Their Eyes", CAT_CAMERA, 22, USES_VIEW | USES_FOV | USES_TINT | NEEDS_MONSTER, { "The nearest one", "All of them in turn" }, MonsterEyes });
	add({ "fixedcam", "Survival Horror, 1996", CAT_CAMERA, 28, USES_VIEW | USES_FOV, { "From the corners", "From the floor" }, FixedCamera });
	add({ "leftbehind", "Left the Camera Behind", CAT_CAMERA, 24, USES_VIEW, { "It watches you leave", "It catches up in jumps", "On a rubber band" }, LeftBehind });
	add({ "latecamera", "Late Camera", CAT_CAMERA, 22, USES_VIEW | IS_NASTY, { "Always a bit behind", "Swings past" }, LateCamera });
	add({ "genre", "Wrong Genre", CAT_CAMERA, 26, USES_VIEW | USES_FOV, { "Side-scroller", "Strategy game", "Dungeon crawler" }, Genre });

	add({ "dollyzoom", "Dolly Zoom", CAT_CAMERA, 22, USES_VIEW | USES_FOV, { "In and out", "When something is close" },
		[](Run_t &r)
		{
			float wanted = 0.5f - 0.5f * cosf(r.t * 0.9f);
			if (r.v)
			{
				if (r.Every(0.2f))
				{
					const auto all = Monsters(900.0f);
					r.f[1] = all.empty() ? 0.0f : Clamp01(1.2f - (all[0]->v.origin - Eyes()).Length() / 700.0f);
				}
				wanted = r.f[1];
			}
			r.f[0] += (wanted - r.f[0]) * Clamp01(r.dt * 5.0f);
			const float back = 85.0f * r.f[0] * Ease(r);
			// What is this far away keeps its size.
			constexpr float Subject = 110.0f;
			gFrame.shift = Forward() * -back;
			gFrame.fov = 2.0f * atanf(Subject / (Subject + back)) * 57.29578f;
		} });

	add({ "dutchangle", "Dutch Angle", CAT_CAMERA, 24, USES_VIEW | USES_FOV, { "Film student", "Leans into every step", "Slowly falls over" },
		[](Run_t &r)
		{
			if (r.v == 0)
			{
				// Hard cuts, like in the film
				const unsigned shot = Hash(r.seed, static_cast<int>(r.t / 3.2f));
				gFrame.roll = (shot & 1 ? 1.0f : -1.0f) * (10.0f + (shot >> 4) % 20);
				gFrame.fov = 62.0f + (shot >> 9) % 48;
				gFrame.height = static_cast<float>((shot >> 15) % 40) - 28.0f;
			}
			else if (r.v == 1)
			{
				const float side = DotProduct(Me()->v.velocity, Right()), ahead = DotProduct(Me()->v.velocity, FlatForward());
				r.f[0] += (side - r.f[0]) * Clamp01(r.dt * 5.0f);
				r.f[1] += (ahead - r.f[1]) * Clamp01(r.dt * 5.0f);
				gFrame.roll = std::clamp(r.f[0] * 0.14f, -38.0f, 38.0f);
				gFrame.pitch = std::clamp(r.f[1] * 0.06f, -16.0f, 16.0f);
			}
			else
			{
				const float k = fmodf(r.t, 8.0f) / 8.0f;
				gFrame.roll = k < 0.92f ? 70.0f * k * k : 60.0f * (1.0f - (k - 0.92f) / 0.08f);
				gFrame.roll *= Ease(r, 0.3f);
			}
		} });

	add({ "headbang", "Head Banging", CAT_CAMERA, 20, USES_VIEW, { "Yes, yes, yes", "No, no, no", "Metal" },
		[](Run_t &r)
		{
			const float beat = sinf(r.t * 6.2831853f * (r.v == 2 ? 2.4f : 1.5f)), in = Ease(r);
			if (r.v == 1)
				gFrame.yaw = beat * 13.0f * in;
			else
			{
				gFrame.pitch = (fabsf(beat) * 2.0f - 0.7f) * (r.v ? 17.0f : 7.0f) * in;
				gFrame.shift = Vector(0.0f, 0.0f, -fabsf(beat) * (r.v ? 9.0f : 3.0f) * in);
				gFrame.roll = r.v ? sinf(r.t * 5.0f) * 7.0f * in : 0.0f;
			}
		} });

	add({ "wrongmount", "Camera in the Wrong Place", CAT_CAMERA, 24, USES_VIEW, { "On the shoe", "On the gun", "On a very tall hat" },
		[](Run_t &r)
		{
			const float speed = Me()->v.velocity.Length2D(), in = Ease(r);
			r.f[0] = fmodf(r.f[0] + (OnGround() ? speed * 0.045f * r.dt : 0.0f), 6.2831853f); // The step
			const float going = Clamp01(speed / 120.0f);
			gFrame.hands_stay = true;

			if (r.v == 0)
			{
				gFrame.height = (-50.0f + max(sinf(r.f[0]), 0.0f) * 11.0f * going) * in;
				gFrame.pitch = cosf(r.f[0]) * 21.0f * going * in;
				gFrame.shift = (Right() * 5.0f + FlatForward() * (sinf(r.f[0] - 1.57f) * 9.0f * going)) * in;
				gFrame.roll = 6.0f * in;
			}
			else if (r.v == 1)
			{
				if (Shots() > 0)
					r.f[1] = 1.0f;
				r.f[1] = max(r.f[1] - r.dt * 3.0f, 0.0f);
				gFrame.shift = (Right() * 9.0f + Forward() * (14.0f - 10.0f * r.f[1])) * in;
				gFrame.height = -8.0f * in;
				gFrame.pitch = -26.0f * r.f[1] * r.f[1];
				gFrame.roll = (sinf(r.f[0]) * 5.0f * going + 4.0f + 14.0f * r.f[1]) * in;
				gFrame.gun_down = 40.0f; // It would be in the way.
			}
			else
			{
				// It wobbles behind the head.
				const Vector v = Me()->v.velocity;
				r.p[1] = r.p[1] + (v * 0.10f - r.p[0]) * (40.0f * r.dt) - r.p[1] * (2.5f * r.dt);
				r.p[0] = r.p[0] + r.p[1] * r.dt;
				if (r.p[0].Length() > 40.0f)
					r.p[0] = r.p[0].Normalize() * 40.0f;
				gFrame.height = 62.0f * in;
				gFrame.shift = Vector(-r.p[0].x, -r.p[0].y, 0.0f) * in;
				gFrame.roll = DotProduct(r.p[0], Right()) * -0.8f;
				gFrame.pitch = (14.0f + DotProduct(r.p[0], FlatForward()) * -0.6f) * in;
			}
		} });

	add({ "glance", "Paranoia", CAT_CAMERA, 24, USES_VIEW | IS_NASTY, { "Over the shoulder", "At the ceiling", "Everywhere" },
		[](Run_t &r)
		{
			const float each = r.v == 2 ? 2.0f : 4.5f, k = fmodf(r.t, each);
			const int turn = static_cast<int>(r.t / each);
			if (turn != r.i[0])
			{
				r.i[0] = turn;
				if (r.v != 2)
					Sound("player/breathe1.wav", 0.5f);
			}
			if (!turn)
				return;

			// There, a look, and back
			auto smooth = [](float x) { x = Clamp01(x); return x * x * (3.0f - 2.0f * x); };
			const float out = smooth(k / 0.28f) * (1.0f - smooth((k - 0.95f) / 0.35f)) * Clamp01(r.Left() * 3.0f);
			const unsigned h = Hash(r.seed, turn);
			if (r.v == 0)
				gFrame.yaw = (h & 16 ? 158.0f : -158.0f) * out;
			else if (r.v == 1)
				gFrame.pitch = (-78.0f - ViewPitch()) * out;
			else
			{
				gFrame.yaw = (static_cast<float>(h % 240) - 120.0f) * out;
				gFrame.pitch = (static_cast<float>((h >> 9) % 60) - 30.0f) * out;
			}
		} });
}
