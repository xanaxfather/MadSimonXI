#include "events.hpp"

#include "utils/gfx.hpp"

#include <algorithm>
#include <deque>

using namespace Chaos;

static float Speed() { return Me()->v.velocity.Length2D(); }

// Where the player has been lately, for the events that go back in time.
static std::deque<std::pair<float, Vector>> gTrack;

namespace Chaos
{
	// Called on every frame, even if chaos mode is off.
	void RememberPosition()
	{
		const float now = Now();

		// Another map or another save.
		if (!gTrack.empty() && (now < gTrack.back().first || now > gTrack.back().first + 5.0f))
			gTrack.clear();

		if (gTrack.empty() || now - gTrack.back().first > 0.1f)
			gTrack.push_back({ now, Me()->v.origin });

		while (gTrack.size() > 160)
			gTrack.pop_front();
	}
}

static bool PositionAgo(float seconds, Vector &out)
{
	if (gTrack.empty())
		return false;

	const float when = Now() - seconds;
	out = gTrack.front().second;

	for (auto &&[time, origin] : gTrack)
	{
		if (time > when)
			break;
		out = origin;
	}

	return true;
}

static void Arrive()
{
	G::Engine.pEfxAPI->R_TeleportSplash(Me()->v.origin);
	Sound("ambience/white_noise_flash.wav", 0.6f, 130);
}

static void DrawLight(const Run_t &r)
{
	using namespace U::Gfx;

	// The lamp of "Red light, green light"
	const float x = Width() / 2.0f;
	Rect(x - 70.0f, 560.0f, 140.0f, 44.0f, Color(0, 0, 0), 0.7f);
	Outline(x - 70.0f, 560.0f, 140.0f, 44.0f, Color(150, 146, 138), 0.6f);

	const bool stop = r.i[0] != 0;
	const char *text = stop ? "STOP" : r.f[0] - r.t < 1.0f ? "WAIT" : "GO";
	SmearText(x - TextWidth(text, 26) / 2.0f, 566.0f, text, 26, stop ? Color(236, 34, 26) : r.f[0] - r.t < 1.0f ? Color(230, 180, 40) : Color(70, 200, 80));
}

static void DrawFuel(const Run_t &r)
{
	using namespace U::Gfx;

	const float x = Width() / 2.0f - 90.0f;
	Text(x, 612.0f, "Hold jump to fly", 14, White);
	Rect(x, 634.0f, 180.0f, 5.0f, Color(0, 0, 0), 0.6f);
	Rect(x, 634.0f, 180.0f * std::clamp(r.f[0], 0.0f, 1.0f), 5.0f, Color(230, 150, 40), 1.0f);
}

void Chaos::AddMoveEvents()
{
	auto add = [](Event_t e) { Events().push_back(std::move(e)); };

	add({ "backwards", "Wrong Keys", CAT_MOVE, 25, USES_KEYS | IS_NASTY, { "Everything backwards", "Left is right", "Forward is sideways" },
		[](Run_t &r)
		{
			if (r.v == 0)
				gFrame.forward_scale = gFrame.side_scale = -1.0f;
			else if (r.v == 1)
				gFrame.side_scale = -1.0f;
			else
				gFrame.swap_move = true;
		} });

	add({ "mouse", "Wrong Mouse", CAT_MOVE, 22, USES_AIM | IS_NASTY, { "Up is down", "Left is right", "Everything backwards" },
		[](Run_t &r)
		{
			if (r.v != 1)
				gFrame.pitch_scale = -1.0f;
			if (r.v != 0)
				gFrame.yaw_scale = -1.0f;
		} });

	add({ "lowgravity", "Low Gravity", CAT_MOVE, 30, USES_GRAVITY | IS_NICE, { "The moon", "An asteroid", "Outer space" },
		[](Run_t &r)
		{
			static const float c_gravity[] = { 260, 110, 30 };
			HoldVar("sv_gravity", c_gravity[r.v]);
		} });

	add({ "highgravity", "Heavy", CAT_MOVE, 25, USES_GRAVITY | IS_NASTY, { "Jupiter", "Full backpack" },
		[](Run_t &r)
		{
			HoldVar("sv_gravity", r.v ? 1400.0f : 2600.0f);
			if (r.v)
				gFrame.forward_scale = gFrame.side_scale = 0.75f;
		} });

	add({ "gravitywaves", "Gravity Waves", CAT_MOVE, 28, USES_GRAVITY, { "Smooth", "On and off" },
		[](Run_t &r)
		{
			const float k = 0.5f + 0.5f * sinf(r.t * 1.4f);
			HoldVar("sv_gravity", r.v ? (k > 0.6f ? 60.0f : 900.0f) : 80.0f + k * 1300.0f);
			if (r.v && k > 0.6f && OnGround())
				Push(Vector(0.0f, 0.0f, 200.0f));
		} });

	add({ "ice", "Ice Floor", CAT_MOVE, 28, USES_SPEED, { "Slippery", "Ice rink", "Buttered floor" },
		[](Run_t &r)
		{
			static const float c_friction[] = { 1.0f, 0.2f, 0.0f }, c_accelerate[] = { 4.0f, 2.0f, 1.2f };
			HoldVar("sv_friction", c_friction[r.v]);
			HoldVar("sv_accelerate", c_accelerate[r.v]);
		} });

	add({ "fast", "Super Speed", CAT_MOVE, 22, USES_SPEED | IS_NICE, { "Jogger", "Sprinter", "Rocket shoes" },
		[](Run_t &r)
		{
			static const float c_speed[] = { 330, 520, 850 };

			HoldVar("sv_maxspeed", 2000.0f);
			auto held = [](int key) { return Me()->v.button & key ? 1.0f : 0.0f; };
			const Vector wish = FlatForward() * (held(IN_FORWARD) - held(IN_BACK)) + Right() * (held(IN_MOVERIGHT) - held(IN_MOVELEFT));
			auto &&v = Me()->v.velocity;

			if (OnGround() && wish.Length() > 0.5f)
			{
				const Vector dir = wish.Normalize();
				const float now = v.x * dir.x + v.y * dir.y;
				const float add = std::clamp(c_speed[r.v] - now, 0.0f, 4000.0f * r.dt);
				v = v + dir * add;
			}
		} });

	add({ "slow", "Slow Walk", CAT_MOVE, 20, USES_SPEED | IS_NASTY, { "Mud", "Snail", "Every step hurts" },
		[](Run_t &r)
		{
			static const float c_scale[] = { 0.45f, 0.22f, 0.6f };
			auto &&v = Me()->v.velocity;
			const float speed = Speed(), limit = 230.0f * c_scale[r.v];

			if (OnGround() && speed > limit)
			{
				v.x *= limit / speed;
				v.y *= limit / speed;
			}
			if (r.v == 2 && speed > 30.0f && r.Every(1.1f))
			{
				Hurt(2.0f);
				Sound("player/pl_fallpain.wav", 0.6f);
			}
		} });

	add({ "cantstop", "Can Not Stop", CAT_MOVE, 18, USES_KEYS | IS_NASTY, { "Forward", "Backward", "Sideways", "Any way it wants" },
		[](Run_t &r)
		{
			if (r.v == 3 && r.Every(2.0f))
				r.i[0] = RandomInt(0, 3);

			const int way = r.v == 3 ? r.i[0] : r.v;
			if (way == 0)
				gFrame.add_forward = 400.0f;
			else if (way == 1)
				gFrame.add_forward = -400.0f;
			else
				gFrame.add_side = way == 2 && (r.seed & 1) ? -400.0f : 400.0f;
		} });

	add({ "bouncy", "Bouncy", CAT_MOVE, 25, USES_GRAVITY, { "Rubber shoes", "Trampoline", "Can not stop hopping" },
		[](Run_t &r)
		{
			auto &&v = Me()->v;
			const float falling = v.flFallVelocity;

			if (OnGround() && r.t > 0.1f)
			{
				if (r.v == 2)
					Push(Vector(0.0f, 0.0f, 210.0f));
				else if (r.f[0] < -90.0f)
					Push(Vector(0.0f, 0.0f, min(-r.f[0] * (r.v ? 1.05f : 0.75f), 620.0f)));

				if (r.f[0] < -90.0f)
					Sound("items/padl_turn.wav", 0.5f, 140);
			}

			// No damage from falls that were not asked for.
			if (falling > 350.0f)
				v.flFallVelocity = 350.0f;
			r.f[0] = OnGround() ? 0.0f : v.velocity.z;
		} });

	add({ "teleport", "Teleport", CAT_MOVE, 0, 0, { "Somewhere near", "Somewhere far", "Forward", "Turned around" },
		[](Run_t &r)
		{
			Vector spot;
			bool ok = false;

			if (r.v == 2)
			{
				const Vector me = Me()->v.origin;
				TraceResult tr;
				G::Server.pfnTraceHull(me, me + FlatForward() * 420.0f, ignore_monsters, human_hull, Me(), &tr);
				ok = Teleport(tr.vecEndPos - FlatForward() * 4.0f);
			}
			else if (r.v == 3)
			{
				Vector angles;
				G::Engine.GetViewAngles(angles);
				angles.y += 180.0f;
				G::Engine.SetViewAngles(angles);
				ok = true;
			}
			else if (FindSpot(spot, Where::Anywhere, r.v ? 600.0f : 200.0f, r.v ? 1800.0f : 600.0f))
				ok = Teleport(spot);

			if (ok)
				Arrive();
		} });

	add({ "blinking_around", "Can Not Stay Put", CAT_MOVE, 20, IS_NASTY, { "Every few seconds", "When you blink" },
		[](Run_t &r)
		{
			Vector spot;
			if (r.Every(r.v ? Random(2.0f, 6.0f) : 4.0f) && !r.first && FindSpot(spot, Where::Anywhere, 100.0f, 400.0f) && Teleport(spot))
				Arrive();
		} });

	add({ "slowmotion", "Slow Motion", CAT_MOVE, 14, USES_TIME | IS_NICE, { "A bit", "Action movie", "Almost stopped" },
		[](Run_t &r)
		{
			static const float c_scale[] = { 0.6f, 0.35f, 0.15f };
			if (r.first)
				Sound("ambience/ctwist3.wav", 0.5f, 60);
			const float k = std::clamp(min(r.t, r.Left()) * 2.0f, 0.0f, 1.0f);
			gFrame.timescale = 1.0f + (c_scale[r.v] - 1.0f) * k;
		} });

	add({ "fastforward", "Fast Forward", CAT_MOVE, 20, USES_TIME | IS_NASTY, { "x1.4", "x2" },
		[](Run_t &r) { gFrame.timescale = r.v ? 2.0f : 1.4f; } });

	add({ "unstabletime", "Unstable Time", CAT_MOVE, 24, USES_TIME, { "Waves", "Jumps" },
		[](Run_t &r)
		{
			if (r.v == 0)
				gFrame.timescale = 1.0f + sinf(r.t * 1.3f) * 0.65f;
			else
			{
				if (r.Every(Random(0.8f, 2.5f)))
					r.f[0] = RandomInt(0, 1) ? Random(0.25f, 0.6f) : Random(1.3f, 2.2f);
				gFrame.timescale = r.f[0];
			}
		} });

	add({ "superhot", "Time Moves When You Move", CAT_MOVE, 28, USES_TIME | IS_NICE, { "Walk or look around" },
		[](Run_t &r)
		{
			Vector angles;
			G::Engine.GetViewAngles(angles);
			const float turned = r.first ? 0.0f : (angles - r.p[0]).Length() / max(r.dt, 0.001f);
			r.p[0] = angles;

			const bool moves = (Me()->v.button & (IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT | IN_JUMP | IN_ATTACK | IN_RELOAD)) != 0;
			const float target = moves ? 1.0f : std::clamp(turned / 160.0f, 0.06f, 1.0f);
			r.f[0] = r.first ? 1.0f : r.f[0] + (target - r.f[0]) * min(r.dt * 9.0f, 1.0f);
			gFrame.timescale = std::clamp(r.f[0], 0.06f, 1.0f);
		} });

	add({ "wind", "Strong Wind", CAT_MOVE, 25, USES_SPEED, { "One direction", "Gusts", "Keeps turning" },
		[](Run_t &r)
		{
			if (r.Every(9.0f))
				Sound("ambience/wind_medium.wav", 0.8f);

			const float a = r.seed * 0.01f + (r.v == 2 ? r.t * 0.8f : 0.0f);
			float force = OnGround() ? 1500.0f : 420.0f;
			if (r.v == 1)
				force *= powf(0.5f + 0.5f * sinf(r.t * 1.8f), 3.0f) * 2.1f;

			Push(Vector(cosf(a), sinf(a), 0.0f) * force * r.dt);
			gFrame.roll = sinf(r.t * 5.0f) * 0.8f;
		} });

	add({ "tornado", "Tornado", CAT_MOVE, 14, USES_GRAVITY | USES_SPEED | IS_NASTY, { "Spinning", "Lifting" },
		[](Run_t &r)
		{
			if (r.first)
			{
				// The middle of it is a bit away, or nothing would turn.
				const float a = Random(0.0f, 6.283f);
				r.p[0] = Me()->v.origin + Vector(cosf(a), sinf(a), 0.0f) * 110.0f;
				Sound("ambience/asylum_wind_interior.wav", 0.9f);
			}

			HoldVar("sv_gravity", 120.0f);
			HoldVar("sv_friction", 0.4f);
			const Vector to = r.p[0] - Me()->v.origin;
			const Vector flat(to.x, to.y, 0.0f);
			const float dist = max(flat.Length(), 1.0f);
			const Vector in = flat * (1.0f / dist), around(-in.y, in.x, 0.0f);

			Push((around * 900.0f + in * min(dist * 8.0f, 900.0f)) * r.dt);
			if (OnGround())
				Push(Vector(0.0f, 0.0f, r.v ? 230.0f : 80.0f));
			gFrame.add_yaw = 150.0f * r.dt;

			if (Me()->v.flFallVelocity > 300.0f)
				Me()->v.flFallVelocity = 300.0f;
		} });

	add({ "badknees", "Bad Knees", CAT_MOVE, 25, USES_KEYS, { "No jumping", "Always crouching", "Squats" },
		[](Run_t &r)
		{
			if (r.v == 0)
				gFrame.release = IN_JUMP;
			else if (r.v == 1 || fmodf(r.t, 1.2f) < 0.6f)
				gFrame.press = IN_DUCK;
		} });

	add({ "drift", "Drifting Aim", CAT_MOVE, 22, USES_AIM | IS_NASTY, { "To the side", "Up and around", "Nervous" },
		[](Run_t &r)
		{
			if (r.v == 0)
				gFrame.add_yaw = (r.seed & 1 ? 22.0f : -22.0f) * r.dt;
			else if (r.v == 1)
			{
				gFrame.add_yaw = sinf(r.t * 0.9f) * 30.0f * r.dt;
				gFrame.add_pitch = cosf(r.t * 1.3f) * 18.0f * r.dt;
			}
			else
			{
				gFrame.add_yaw = Random(-110.0f, 110.0f) * r.dt;
				gFrame.add_pitch = Random(-70.0f, 70.0f) * r.dt;
			}
		} });

	add({ "turntable", "Turntable", CAT_MOVE, 14, USES_AIM | IS_NASTY, { "Slow", "Dizzy", "Scratching" },
		[](Run_t &r)
		{
			static const float c_speed[] = { 50, 200 };
			gFrame.add_yaw = (r.v == 2 ? sinf(r.t * 4.0f) * 260.0f : c_speed[r.v]) * r.dt;
		} });

	add({ "hiccups", "Hiccups", CAT_MOVE, 25, USES_KEYS, { "Jumping", "Shooting", "Looking away" },
		[](Run_t &r)
		{
			if (r.Every(Random(1.5f, 4.0f)) && !r.first)
			{
				r.f[0] = r.t + 0.12f;
				Sound("player/vocal/breathing/hold_breath.wav", 1.0f, 150);
				Punch(-5.0f, 0.0f, 2.0f);
				if (r.v == 0 && OnGround())
					Push(Vector(0.0f, 0.0f, 215.0f));
				if (r.v == 2)
					gFrame.add_yaw = Random(0.0f, 1.0f) < 0.5f ? 60.0f : -60.0f;
			}
			if (r.v == 1 && r.t < r.f[0])
				gFrame.press = IN_ATTACK;
		} });

	add({ "redlight", "Red Light, Green Light", CAT_MOVE, 30, USES_KEYS | IS_NASTY, { "Patient", "Impatient" },
		[](Run_t &r)
		{
			// i[0] is set on red, f[0] is when it changes, f[1] is when it starts to count
			if (r.t >= r.f[0])
			{
				r.i[0] = r.first ? 0 : !r.i[0];
				r.f[0] = r.t + (r.i[0] ? Random(2.0f, 3.5f) : r.v ? Random(1.6f, 3.0f) : Random(3.0f, 6.0f));
				r.f[1] = r.t + 0.6f;
				Sound(r.i[0] ? "phone/tone_zero.wav" : "phone/tone_nine.wav", 0.8f);
			}

			if (r.i[0] && r.t > r.f[1] && Speed() > 25.0f && r.t > r.f[2])
			{
				r.f[2] = r.t + 0.5f;
				Hurt(6.0f);
				Sound("debris/zap1.wav", 0.8f);
			}
			Draw2D(DrawLight, r);
		} });

	add({ "lava", "The Floor Is Lava", CAT_MOVE, 20, USES_GRAVITY | IS_NASTY, { "Keep jumping", "Keep moving" },
		[](Run_t &r)
		{
			const Vector me = Me()->v.origin;
			for (int i = 0; i < 4; i++)
			{
				const float a = i * 1.571f + r.t * 0.3f;
				Light(70 + i, Trace(me, me + Vector(cosf(a) * 110.0f, sinf(a) * 110.0f, -30.0f)), 150.0f + sinf(r.t * 4.0f + i) * 25.0f, Color(255, 80, 10));
			}

			const bool burns = OnGround() && (r.v == 0 || Speed() < 120.0f);
			r.f[0] = burns ? r.f[0] + r.dt : 0.0f;
			if (r.t < 1.5f)
				r.f[0] = 0.0f; // Time to read it
			if (r.f[0] > 0.9f)
			{
				r.f[0] = 0.0f;
				Hurt(2.0f);
				Sound("flygare/flygare_acid_hit.wav", 0.5f);
			}
			if (r.first)
				Caption(r.v ? "Do not stand still" : "Do not touch the floor");
		} });

	add({ "ghost", "Ghost", CAT_MOVE, 12, USES_GRAVITY | USES_SPEED | IS_NICE, { "Through the walls and back", "Floating" },
		[](Run_t &r)
		{
			auto &&v = Me()->v;
			if (r.first)
			{
				r.p[0] = v.origin;
				r.i[0] = v.movetype;
			}

			if (r.last)
			{
				// Always back to where it started: nobody should get stuck in a wall.
				v.movetype = MOVETYPE_WALK;
				if (r.v == 0)
				{
					v.velocity = G::ZeroVec;
					G::Server.pfnSetOrigin(Me(), r.p[0]);
					Arrive();
				}
				return;
			}

			if (r.v == 0)
				v.movetype = MOVETYPE_NOCLIP;
			else
			{
				HoldVar("sv_gravity", 1.0f);
				if (OnGround())
					Push(Vector(0.0f, 0.0f, 200.0f));
				else
				{
					// Goes where the player looks.
					auto held = [&v](int key) { return v.button & key ? 1.0f : 0.0f; };
					const Vector wish = (Forward() * (held(IN_FORWARD) - held(IN_BACK)) + Right() * (held(IN_MOVERIGHT) - held(IN_MOVELEFT))) * 190.0f;
					v.velocity = v.velocity + (wish - v.velocity) * min(r.dt * 3.0f, 1.0f);
				}
			}
			Tint(0.8f, 0.95f, 1.25f);
			gFrame.saturation = 0.5f;
		} });

	add({ "jetpack", "Jetpack", CAT_MOVE, 28, USES_GRAVITY | IS_NICE, { "Small tank", "Endless fuel" },
		[](Run_t &r)
		{
			if (r.first)
				r.f[0] = 1.0f;

			auto &&v = Me()->v;
			const bool fires = (Buttons() & IN_JUMP) && r.f[0] > 0.0f;
			if (fires)
			{
				v.velocity.z = min(v.velocity.z + 1500.0f * r.dt, 260.0f);
				v.flags &= ~FL_ONGROUND;
				r.f[0] -= r.v ? 0.0f : r.dt / 2.2f;

				const Vector at = v.origin - Vector(0.0f, 0.0f, 34.0f);
				Light(80, at, 170.0f, Color(255, 150, 40));
				if (r.Every(0.12f))
				{
					Vector spark = at;
					G::Engine.pEfxAPI->R_SparkEffect(spark, 4, -90, 60);
					Sound("ambience/flameup.wav", 0.2f, 130);
				}
			}
			else if (OnGround())
				r.f[0] = min(r.f[0] + r.dt * 0.7f, 1.0f);

			if (v.flFallVelocity > 350.0f)
				v.flFallVelocity = 350.0f;
			Draw2D(DrawFuel, r);
		} });

	add({ "superjump", "Super Jump", CAT_MOVE, 25, USES_GRAVITY | IS_NICE, { "High", "Long", "Through the roof" },
		[](Run_t &r)
		{
			auto &&v = Me()->v;
			const bool on_ground = OnGround();

			// The moment the feet leave the ground by a jump
			if (r.i[0] && !on_ground && v.velocity.z > 60.0f && (v.button & IN_JUMP))
			{
				if (r.v == 1)
					Push(FlatForward() * 420.0f + Vector(0.0f, 0.0f, 60.0f));
				else
					Push(Vector(0.0f, 0.0f, r.v ? 620.0f : 270.0f));
				Sound("player/water_jump.wav", 0.5f, 140);
			}
			r.i[0] = on_ground;

			if (v.flFallVelocity > 350.0f)
				v.flFallVelocity = 350.0f;
		} });

	add({ "rewind", "Rewind", CAT_MOVE, 0, 0, { "5 seconds back", "15 seconds back" },
		[](Run_t &r)
		{
			Vector spot;
			if (PositionAgo(r.v ? 15.0f : 5.0f, spot) && Teleport(spot))
				Arrive();
		} });

	add({ "loop", "Time Loop", CAT_MOVE, 22, IS_NASTY, { "Short", "Long" },
		[](Run_t &r)
		{
			if (r.first)
				r.p[0] = Me()->v.origin;

			const float period = r.v ? 9.0f : 5.0f;
			const float left = period - fmodf(r.t, period);
			if (r.Every(period) && !r.first && Teleport(r.p[0]))
				Arrive();
			if (left < 1.0f)
			{
				gFrame.has_tint = true;
				gFrame.saturation = left;
			}
		} });

	add({ "randomkeys", "Somebody Else Is Playing Too", CAT_MOVE, 20, USES_KEYS | IS_NASTY, { "Now and then", "All the time" },
		[](Run_t &r)
		{
			static const int c_keys[] = { IN_JUMP, IN_DUCK, IN_ATTACK, IN_RELOAD, IN_USE, IN_ATTACK2 };
			if (r.Every(r.v ? 0.7f : 2.5f))
			{
				r.i[0] = c_keys[RandomInt(0, 5)];
				r.f[0] = r.t + Random(0.1f, 0.5f);
				r.f[1] = Random(-300.0f, 300.0f);
				r.f[2] = Random(-300.0f, 300.0f);
			}
			if (r.t < r.f[0])
			{
				gFrame.press = r.i[0];
				gFrame.add_forward = r.f[1];
				gFrame.add_side = r.f[2];
			}
		} });

	add({ "stiffneck", "Stiff Neck", CAT_MOVE, 18, USES_AIM | IS_NASTY, { "Can not look up or down", "Can not turn", "Very slow" },
		[](Run_t &r)
		{
			if (r.v == 0)
				gFrame.pitch_scale = 0.0f;
			else if (r.v == 1)
				gFrame.yaw_scale = 0.0f;
			else
				gFrame.yaw_scale = gFrame.pitch_scale = 0.12f;
		} });

	add({ "sensitivity", "New Mouse", CAT_MOVE, 20, USES_AIM, { "Too sensitive", "Keeps changing" },
		[](Run_t &r)
		{
			const float k = r.v ? 1.0f + 0.9f * sinf(r.t * 1.1f) + 0.9f * (sinf(r.t * 0.7f) > 0.0f ? 1.0f : 0.0f) : 4.0f;
			gFrame.yaw_scale = gFrame.pitch_scale = k;
		} });

	add({ "heavysteps", "Heavy Steps", CAT_MOVE, 25, USES_VIEW, { "Giant", "Titan" },
		[](Run_t &r)
		{
			if (OnGround() && Speed() > 60.0f && r.Every(r.v ? 0.85f : 0.55f))
			{
				Shake(r.v ? 9.0f : 4.5f, 0.35f);
				Sound("taller/taller_stamp.wav", r.v ? 0.9f : 0.5f, r.v ? 75 : 95);
			}
		} });

	add({ "launch", "Launch Pad", CAT_MOVE, 20, USES_GRAVITY | IS_NASTY, { "Forward", "Up", "Any direction" },
		[](Run_t &r)
		{
			if (Me()->v.flFallVelocity > 350.0f)
				Me()->v.flFallVelocity = 350.0f;
			if (!r.Every(3.5f))
				return;

			const float a = Random(0.0f, 6.283f);
			Push(r.v == 0 ? FlatForward() * 620.0f + Vector(0.0f, 0.0f, 190.0f) : r.v == 1 ? Vector(0.0f, 0.0f, 560.0f) : Vector(cosf(a) * 560.0f, sinf(a) * 560.0f, 230.0f));
			Sound("weapons/explode5.wav", 0.4f, 150);
			Punch(-7.0f, 0.0f, 3.0f);
		} });

	add({ "zigzag", "Dancing Feet", CAT_MOVE, 20, USES_KEYS, { "Side to side", "Little circles" },
		[](Run_t &r)
		{
			gFrame.add_side = sinf(r.t * 5.0f) * 330.0f;
			if (r.v)
				gFrame.add_forward = cosf(r.t * 5.0f) * 330.0f;
			if (r.v == 0)
				gFrame.roll = sinf(r.t * 5.0f) * 4.0f;
		} });
}
