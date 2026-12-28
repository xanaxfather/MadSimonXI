#include "events.hpp"

#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

#include <algorithm>
#include <deque>

using namespace Chaos;

//
// Objects and strangers. Nearly all of them are phantoms: only drawn, so they can
// not block a door, break the map or end up in a saved game.
//

constexpr float Degrees = 57.2958f;

template <size_t N>
static const char *Any(const char *const (&list)[N])
{
	return list[RandomInt(0, static_cast<int>(N) - 1)];
}

static float YawTo(const Vector &from, const Vector &to)
{
	return atan2f(to.y - from.y, to.x - from.x) * Degrees;
}

static Vector Flat(float yaw)
{
	return Vector(cosf(yaw / Degrees), sinf(yaw / Degrees), 0.0f);
}

static Vector OnFloor(const Vector &at)
{
	return Vector(at.x, at.y, FloorBelow(at));
}

// A place on the floor in this direction, never in a wall.
static Vector Around(float angle, float dist)
{
	const Vector dir = Flat(Yaw() + angle), eyes = Eyes();
	return OnFloor(Trace(eyes, eyes + dir * (dist + 24.0f)) - dir * 24.0f);
}

static bool IsSeen(const Vector &at)
{
	return DotProduct((at - Eyes()).Normalize(), Forward()) > 0.55f;
}

static bool IsMoving() { return Me()->v.velocity.Length2D() > 25.0f; }

// Comes and goes softly.
static int Fading(const Run_t &r, float in = 1.0f)
{
	return static_cast<int>(std::clamp(min(r.t / in, r.Left()), 0.0f, 1.0f) * 255.0f);
}

// Where the player was before
struct Step_t
{
	Vector at;
	float yaw;
	bool moves;
	float time;
};

static std::deque<Step_t> gPath;

static void RememberPath(const Run_t &r)
{
	if (r.first)
		gPath.clear();

	const auto me = Me();
	const Vector feet = me->v.origin - Vector(0.0f, 0.0f, (me->v.flags & FL_DUCKING) ? 18.0f : 36.0f);
	if (gPath.empty() || r.t - gPath.back().time > 0.03f)
		gPath.push_back({ feet, Yaw(), IsMoving(), r.t });
	while (gPath.size() > 400)
		gPath.pop_front();
}

static Step_t PathAt(float time)
{
	Step_t found = gPath.front();
	for (auto &&step : gPath)
	{
		if (step.time > time)
			break;
		found = step;
	}
	return found;
}

// The path by its length, so they keep their distance when the player stops.
static Step_t PathBehind(float dist)
{
	for (size_t i = gPath.size() - 1; i > 0; i--)
	{
		dist -= (gPath[i].at - gPath[i - 1].at).Length();
		if (dist <= 0.0f)
			return gPath[i - 1];
	}

	Step_t start = gPath.front();
	start.at = OnFloor(start.at + Vector(0.0f, 0.0f, 30.0f) - Flat(start.yaw) * min(dist, 60.0f));
	start.moves = false;
	return start;
}

static const char *const c_bossNames[] = { "THE SAW", "SOMETHING FROM THE SEWERS", "THE OTHER SIMON", "THE ROOTS" };

static void DrawBoss(const Run_t &r)
{
	using namespace U::Gfx;

	auto ent = r.refs.empty() ? nullptr : r.refs[0].Get();
	const float part = ent && IsMonster(ent) ? std::clamp(ent->v.health / max(r.f[0], 1.0f), 0.0f, 1.0f) : 0.0f;

	constexpr float Wide = 520.0f;
	const float x = (Width() - Wide) / 2.0f, y = 640.0f;
	const char *name = c_bossNames[r.v];

	SmearText((Width() - TextWidth(name, 22)) / 2.0f, y - 30.0f, name, 22, White);
	Rect(x - 2.0f, y - 2.0f, Wide + 4.0f, 14.0f, Color(0, 0, 0), 0.8f);
	Outline(x - 2.0f, y - 2.0f, Wide + 4.0f, 14.0f, Color(110, 106, 100), 0.8f);
	Rect(x, y, Wide * part, 10.0f, Red, 0.95f);
}

static void DrawHunt(const Run_t &r)
{
	using namespace U::Gfx;

	const int meters = static_cast<int>((r.p[0] - Me()->v.origin).Length() / 39.0f);
	const std::string text = std::to_string(static_cast<int>(ceilf(r.Left()))) + " s    " + std::to_string(meters) + " m";
	SmearText((Width() - TextWidth(text.c_str(), 26)) / 2.0f, 590.0f, text.c_str(), 26, Color(255, 215, 120));
}

void Chaos::AddEntityEvents()
{
	auto add = [](Event_t &&e) { Events().push_back(std::move(e)); };

	// Strangers

	add({ "crowd", "The Crowd", CAT_ENTITY, 28, IS_NASTY, { "They only stand there", "They do not want to see you", "One of them is real" },
		[](Run_t &r)
		{
			static Vector s_spots[12];
			static const char *const c_models[] = { "models/slower.mdl", "models/slower3.mdl", "models/stranger.mdl", "models/faster.mdl", "models/crazywoman.mdl", "models/sewmo.mdl" };

			if (r.first)
				r.i[0] = 0;

			// One by one, a search for all of them at once would be slow.
			if (r.i[0] < 12)
			{
				Vector spot;
				if (FindSpot(spot, Where::Anywhere, 130.0f, 520.0f))
					s_spots[r.i[0]++] = OnFloor(spot);
			}

			const int real = r.seed % 6;
			for (int i = 0; i < r.i[0]; i++)
			{
				const float yaw = YawTo(s_spots[i], Eyes());
				const char *model = c_models[(r.seed + i) % 6];

				if (r.v == 2 && i == real && r.t > 9.0f)
				{
					// It was one of them all the time.
					if (!r.i[1]++)
						SpawnAt(strstr(model, "slower") ? "monster_slower" : strstr(model, "faster") ? "monster_faster" : "monster_crazybitch", s_spots[i] + Vector(0.0f, 0.0f, 2.0f));
					continue;
				}

				Phantom(i, model, s_spots[i], Vector(0.0f, r.v == 1 ? yaw + 180.0f : yaw, 0.0f), "idle", Fading(r, 2.0f), 0.1f);
			}
		} });

	add({ "conga", "Conga Line", CAT_ENTITY, 32, 0, { "Monsters", "Clowns", "Too many Simons" },
		[](Run_t &r)
		{
			static const char *const c_monsters[] = { "models/slower.mdl", "models/children.mdl", "models/faceless.mdl", "models/crazywoman.mdl", "models/slower3.mdl", "models/faster.mdl", "models/stranger.mdl", "models/baby.mdl" };

			RememberPath(r);
			for (int i = 0; i < 8; i++)
			{
				const Step_t at = PathBehind(70.0f + i * 48.0f);
				const char *model = r.v == 0 ? c_monsters[i] : r.v == 1 ? "models/faster_clown.mdl" : "models/player.mdl";

				// Everybody leans to the same side.
				const float lean = sinf(r.t * 5.0f) * 9.0f;
				const Vector lift(0.0f, 0.0f, r.v == 2 ? 36.0f : 0.0f);
				Phantom(i, model, at.at + lift, Vector(0.0f, at.yaw + lean * 2.0f, lean), IsMoving() ? "walk" : "idle", Fading(r));
			}

			if (r.Every(1.0f))
				SoundAt("common/npc_step2.wav", PathBehind(80.0f).at, 0.6f);
		} });

	add({ "mimic", "Copycat", CAT_ENTITY, 28, 0, { "Does what you do", "Like in a mirror", "Walks in your footsteps" },
		[](Run_t &r)
		{
			RememberPath(r);
			const Step_t now = gPath.back();

			if (r.first)
			{
				r.f[0] = Yaw();
				r.p[0] = now.at;
				r.p[1] = Around(r.v == 1 ? 0.0f : 35.0f, 150.0f);
			}

			Vector at;
			float yaw;
			bool moves = now.moves;

			if (r.v == 2)
			{
				const Step_t before = PathAt(r.t - 1.3f);
				at = before.at;
				yaw = before.yaw;
				moves = before.moves;
				if ((at - now.at).Length2D() < 34.0f)
					at = at - Flat(now.yaw) * 60.0f;
			}
			else
			{
				Vector moved = now.at - r.p[0];
				const Vector ahead = Flat(r.f[0]);
				if (r.v == 1)
					moved = moved - ahead * (DotProduct(moved, ahead) * 2.0f);

				const Vector from = r.p[1] + Vector(0.0f, 0.0f, 30.0f);
				at = OnFloor(Trace(from, from + moved));
				yaw = r.v == 1 ? 2.0f * r.f[0] + 180.0f - now.yaw : now.yaw;
			}

			Phantom(0, "models/player.mdl", at + Vector(0.0f, 0.0f, 36.0f), Vector(0.0f, yaw, 0.0f), moves ? "walk" : "idle", Fading(r));
			Light(0, at + Vector(0.0f, 0.0f, 70.0f), 130.0f, Color(120, 130, 160));
		} });

	add({ "ceiling", "Look Up", CAT_ENTITY, 26, IS_NASTY, { "Somebody walks on the ceiling", "The whole family", "It drips" },
		[](Run_t &r)
		{
			static const char *const c_models[] = { "models/slower2.mdl", "models/crazywoman.mdl", "models/children.mdl", "models/stranger.mdl", "models/faceless.mdl" };
			static const char *const c_crawl[] = { "slower/k_crawl1.wav", "slower/k_crawl2.wav", "slower/k_crawl3.wav", "slower/k_crawl4.wav", "slower/k_crawl5.wav" };

			const int count = r.v == 1 ? 5 : 1;
			for (int i = 0; i < count; i++)
			{
				const float a = r.t * (0.35f + i * 0.07f) + i * 1.3f + r.seed;
				const float radius = 70.0f + 60.0f * sinf(r.t * 0.3f + i * 2.0f) + i * 25.0f;
				const Vector eyes = Eyes(), side(cosf(a), sinf(a), 0.0f);
				const Vector under = Trace(eyes, eyes + side * radius) - side * 12.0f;
				const Vector top = Trace(under, under + Vector(0.0f, 0.0f, 400.0f));

				// The head is down, so it walks the other way around.
				Phantom(i, c_models[(r.v == 1 ? i : r.seed) % 5], top, Vector(0.0f, a * Degrees + 90.0f, 180.0f), "walk", Fading(r));

				if (r.v == 2 && r.Every(0.25f))
				{
					Spark(top - Vector(0.0f, 0.0f, 60.0f), Vector(0.0f, 0.0f, -60.0f), Color(150, 8, 8), 2.0f, true);
					if (!(r.i[0]++ % 5))
						SoundAt("ambience/drip.wav", under);
				}
				else if (i == 0 && r.v != 2 && r.Every(0.7f))
					SoundAt(Any(c_crawl), top, 0.8f);
			}
		} });

	add({ "eyes", "Eyes in the Dark", CAT_ENTITY, 28, IS_NASTY, { "A few", "Everywhere", "They close when you look" },
		[](Run_t &r)
		{
			static Vector s_eyes[16], s_side[16];

			const int count = r.v == 1 ? 16 : 8;
			if (r.i[0] < count)
			{
				const Vector eyes = Eyes();
				Vector dir = RandomDir();
				dir.z *= 0.25f;
				dir = dir.Normalize();
				const Vector at = Trace(eyes, eyes + dir * 700.0f) - dir * 8.0f;
				if ((at - eyes).Length() > 110.0f)
				{
					s_side[r.i[0]] = Vector(-dir.y, dir.x, 0.0f).Normalize() * 3.2f;
					s_eyes[r.i[0]++] = at;
				}
			}

			for (int i = 0; i < r.i[0]; i++)
			{
				// Every pair blinks on its own.
				const bool blinks = fmodf(r.t + i * 0.77f, 3.1f) < 0.12f;
				if (blinks || (r.v == 2 && DotProduct((s_eyes[i] - Eyes()).Normalize(), Forward()) > 0.93f))
					continue;

				const Color color = i % 4 ? Color(255, 40, 20) : Color(255, 200, 60);
				Glow(i * 2, "sprites/glow01.spr", s_eyes[i] + s_side[i], 0.07f, color, Fading(r));
				Glow(i * 2 + 1, "sprites/glow01.spr", s_eyes[i] - s_side[i], 0.07f, color, Fading(r));
			}
		} });

	add({ "pet", "A New Pet", CAT_ENTITY, 40, IS_NICE, { "A crab", "A baby", "A bride of nobody" },
		[](Run_t &r)
		{
			static const char *const c_pets[] = { "models/slower2.mdl", "models/baby.mdl", "models/children.mdl" };
			static const char *const c_happy[] = { "slower/k_crawl6.wav", "saker/babylaugh12.wav", "children/child_alert10.wav" };

			if (r.first)
			{
				r.p[0] = Around(25.0f, 110.0f);
				Caption("It likes you");
			}

			// Goes for a monster, otherwise stays close to its owner.
			Vector target = Me()->v.origin;
			float reach = 85.0f;
			auto near_ones = Monsters(420.0f);
			if (!near_ones.empty())
			{
				target = near_ones[0]->v.origin;
				reach = 38.0f;
			}

			Vector to = target - r.p[0];
			to.z = 0.0f;
			const float dist = to.Length();
			const bool moves = dist > reach;
			if (dist > 900.0f)
				r.p[0] = Around(25.0f, 110.0f);
			else if (moves)
			{
				const Vector from = r.p[0] + Vector(0.0f, 0.0f, 30.0f), step = to.Normalize() * min(260.0f * r.dt, dist);
				r.p[0] = OnFloor(Trace(from, from + step));
			}
			else if (!near_ones.empty() && r.t > r.f[0])
			{
				r.f[0] = r.t + 0.8f;
				HurtMonster(near_ones[0], 14.0f);
				SoundAt("debris/flesh2.wav", r.p[0]);
			}

			Phantom(0, c_pets[r.v], r.p[0], Vector(0.0f, YawTo(r.p[0], target), 0.0f), moves ? "walk" : "idle", Fading(r));
			if (r.Every(7.0f))
				SoundAt(c_happy[r.v], r.p[0], 0.8f);
		} });

	add({ "paparazzi", "Paparazzi", CAT_ENTITY, 18, IS_FLASHING, { "Three photographers", "You are famous" },
		[](Run_t &r)
		{
			if (!r.Every(r.v ? Random(0.12f, 0.4f) : Random(0.5f, 1.3f)))
				return;

			const Vector at = Around(Random(-100.0f, 100.0f), Random(120.0f, 260.0f)) + Vector(0.0f, 0.0f, 60.0f);
			Light(r.i[0]++ % 4, at, 420.0f, Color(235, 240, 255), 0.18f);
			SoundAt("weapons/camera/take_photo.wav", at);
		} });

	// Things

	add({ "statues", "Statues", CAT_ENTITY, 34, IS_NASTY, { "They stand around you", "They move when you look away" },
		[](Run_t &r)
		{
			static Vector s_at[6];
			static const char *const c_models[] = { "models/props/utomhusd/lion.mdl", "models/props/utomhusd/owl.mdl", "models/props/utomhusd/horse.mdl", "models/props/utomhusd/eagle.mdl" };

			if (r.first)
			{
				for (int i = 0; i < 6; i++)
					s_at[i] = Around(i * 60.0f + 30.0f, r.v ? 420.0f : 130.0f);
				Sound("statue_puzzle/statue_switch.wav", 1.0f);
			}

			bool moved = false;
			for (int i = 0; i < 6; i++)
			{
				const Vector to = Me()->v.origin - s_at[i];
				if (r.v && !IsSeen(s_at[i] + Vector(0.0f, 0.0f, 30.0f)))
				{
					const Vector from = s_at[i] + Vector(0.0f, 0.0f, 30.0f);
					Vector dir = to;
					dir.z = 0.0f;

					if (dir.Length() > 62.0f)
					{
						s_at[i] = OnFloor(Trace(from, from + dir.Normalize() * 105.0f * r.dt));
						moved = true;
					}
					else if (r.t > r.f[0])
					{
						r.f[0] = r.t + 1.5f;
						Hurt(8.0f);
						Push(dir.Normalize() * 260.0f + Vector(0.0f, 0.0f, 90.0f));
						Punch(10.0f, 0.0f, 8.0f);
						Sound("debris/concrete2.wav", 1.0f);
						s_at[i] = Around(i * 60.0f + 180.0f, 420.0f);
					}
				}
				Phantom(i, c_models[i % 4], s_at[i] + Lift(c_models[i % 4]), Vector(0.0f, YawTo(s_at[i], Eyes()), 0.0f), "idle", Fading(r), 0.0f);
			}

			if (moved && r.Every(1.7f))
				SoundAt("statue_puzzle/statue_move.wav", s_at[r.i[0]++ % 6], 0.7f);
		} });

	add({ "poltergeist", "Poltergeist", CAT_ENTITY, 24, IS_NASTY, { "Everything floats", "It throws things at you", "A storm of furniture" },
		[](Run_t &r)
		{
			struct Thing_t { Vector at, way; float since; };
			static Thing_t s_things[8];
			static const char *const c_models[] = { "models/props/mobler/ostol1.mdl", "models/props/mobler/pc_chair.mdl", "models/props/inomhusd/bordslampa.mdl", "models/props/inomhusd/monitor.mdl",
				"models/props/inomhusd/wine_bottle.mdl", "models/props/inomhusd/kartong1.mdl", "models/props/inomhusd/saucepan.mdl", "models/props/fpsc/toolbox_red.mdl" };
			static const char *const c_hits[] = { "debris/wood1.wav", "debris/wood2.wav", "debris/metal2.wav", "debris/bustcrate2.wav" };

			for (int i = 0; i < 8; i++)
			{
				auto &&thing = s_things[i];
				Vector spin(r.t * (30.0f + i * 11.0f), r.t * (50.0f - i * 9.0f), r.t * 20.0f);

				if (r.v == 2)
				{
					const float a = r.t * 2.2f + i * 0.785f, dist = 90.0f + 50.0f * sinf(r.t * 0.8f + i);
					const Vector eyes = Eyes(), side(cosf(a), sinf(a), 0.0f);
					thing.at = Trace(eyes, eyes + side * dist) - side * 10.0f + Vector(0.0f, 0.0f, 22.0f * sinf(r.t * 1.7f + i * 2.0f) - 12.0f);
				}
				else if (r.first || (r.v == 1 && r.t > thing.since + 2.6f))
				{
					thing.at = Around(Random(-110.0f, 110.0f), Random(120.0f, 300.0f)) + Vector(0.0f, 0.0f, 12.0f);
					thing.since = r.t + i * 0.45f * (r.first ? 1.0f : 0.2f);
					thing.way = Vector(0.0f, 0.0f, 0.0f);
				}

				const float age = r.t - thing.since;
				Vector at = thing.at;
				if (r.v == 0)
					at = at + Vector(0.0f, 0.0f, min(r.t * 25.0f, 45.0f) + 9.0f * sinf(r.t * 1.5f + i));
				else if (r.v == 1 && age > 0.0f)
				{
					// Rises, waits, and comes.
					at = at + Vector(0.0f, 0.0f, min(age * 60.0f, 50.0f));
					if (age > 1.3f)
					{
						if (thing.way.Length() < 1.0f)
							thing.way = (Eyes() - at).Normalize() * 620.0f;
						at = at + thing.way * (age - 1.3f);

						if ((at - Eyes()).Length() < 34.0f)
						{
							thing.since = r.t - 9.0f;
							Hurt(4.0f);
							Punch(Random(-9.0f, 9.0f), Random(-9.0f, 9.0f), Random(-9.0f, 9.0f));
							Sound(Any(c_hits), 1.0f);
						}
					}
				}
				else
					spin = r.v == 1 ? Vector(0.0f, i * 50.0f, 0.0f) : spin;

				Phantom(i, c_models[i], at, spin, "idle", Fading(r), 0.0f);
			}

			if (r.Every(2.2f))
				SoundAt("cutscene/door_creak.wav", Around(Random(0.0f, 360.0f), 150.0f));
		} });

	add({ "home", "Make Yourself at Home", CAT_ENTITY, 30, IS_NICE, { "Living room", "Bathroom", "Office" },
		[](Run_t &r)
		{
			struct Place_t { const char *model; float angle, dist, yaw, height; };
			static const Place_t c_rooms[3][5] =
			{
				{ { "models/props/mobler/2msoffa.mdl", 0, 150, 180, 0 }, { "models/props/mobler/stormyslampaon1.mdl", 38, 150, 180, 0 }, { "models/bidentv.mdl", 180, 130, 0, 0 },
					{ "models/props/mobler/obord2.mdl", 0, 85, 90, 0 }, { "models/props/inomhusd/blomma1.mdl", -40, 150, 0, 0 } },
				{ { "models/props/mobler/badkar.mdl", 0, 130, 90, 0 }, { "models/props/mobler/toalett.mdl", 45, 130, 225, 0 }, { "models/props/mobler/handfat.mdl", -45, 120, 135, 0 },
					{ "models/props/inomhusd/shampoo_bottle.mdl", 12, 100, 0, 0 }, { "models/props/blandat/soap.mdl", -12, 90, 0, 0 } },
				{ { "models/outofit/props/computer_chair1.mdl", 0, 100, 180, 0 }, { "models/props/mobler/obord3.mdl", 0, 150, 90, 0 }, { "models/outofit/props/old_monitor.mdl", 0, 150, 180, 30 },
					{ "models/outofit/props/trashcan1.mdl", 35, 130, 0, 0 }, { "models/outofit/props/coffee_machine.mdl", -35, 140, 180, 0 } },
			};

			static Vector s_at[5];
			if (r.first)
			{
				r.f[0] = Yaw();
				for (int i = 0; i < 5; i++)
					s_at[i] = Around(c_rooms[r.v][i].angle, c_rooms[r.v][i].dist);
				Sound(r.v == 1 ? "ambience/waterstream.wav" : "doors/asy_door_open2.wav", 0.8f);
			}

			for (int i = 0; i < 5; i++)
			{
				auto &&place = c_rooms[r.v][i];
				Phantom(i, place.model, s_at[i] + Lift(place.model) + Vector(0.0f, 0.0f, place.height), Vector(0.0f, r.f[0] + place.yaw, 0.0f), "idle", Fading(r), 0.0f);
			}

			Light(0, s_at[0] + Vector(0.0f, 0.0f, 90.0f), 330.0f, r.v == 1 ? Color(210, 230, 255) : Color(255, 190, 110));
			if (r.Every(2.0f))
				Heal(1.0f);
		} });

	add({ "campfire", "Burning Barrels", CAT_ENTITY, 30, 0, { "One to warm up", "Ring of fire" },
		[](Run_t &r)
		{
			static Vector s_at[8];
			const int count = r.v ? 8 : 1;
			if (r.first)
			{
				for (int i = 0; i < count; i++)
					s_at[i] = r.v ? Around(i * 45.0f, 170.0f) : Around(0.0f, 130.0f);
			}

			Loop("ambience/burning_barrel.wav", 0.5f);

			for (int i = 0; i < count; i++)
			{
				const Vector top = s_at[i] + Vector(0.0f, 0.0f, 34.0f);
				Phantom(i, "models/props/utomhusd/barrel_new.mdl", s_at[i] + Lift("models/props/utomhusd/barrel_new.mdl"), Vector(0.0f, i * 40.0f, 0.0f), "idle", Fading(r), 0.0f);
				Glow(i + 8, "sprites/fire.spr", top + Vector(0.0f, 0.0f, 14.0f), 0.55f, Color(255, 255, 255), Fading(r));
				Light(i, top + Vector(0.0f, 0.0f, 20.0f), 250.0f + 30.0f * sinf(r.t * 13.0f + i * 2.0f), Color(255, 140, 50));
			}

			// Warm is nice, hot is not.
			float nearest = 9999.0f;
			for (int i = 0; i < count; i++)
				nearest = min(nearest, (s_at[i] - Me()->v.origin).Length2D());
			if (nearest < 34.0f ? r.Every(0.5f) : !r.v && nearest < 140.0f && r.Every(1.0f))
				nearest < 34.0f ? Hurt(3.0f) : Heal(2.0f);
		} });

	add({ "ghosttraffic", "Ghost Traffic", CAT_ENTITY, 24, IS_NASTY, { "Police cars", "Fire engine", "An airplane" },
		[](Run_t &r)
		{
			static const char *const c_models[] = { "models/props/fordon/polisbil.mdl", "models/props/fordon/fire_engine.mdl", "models/outofit/biplane.mdl" };
			constexpr float Reach = 1400.0f;
			const float speed = r.v == 2 ? 750.0f : 620.0f;

			if (r.Every(r.v == 1 ? 7.0f : 5.5f))
			{
				// Straight through the walls, and just past the player or not quite.
				r.f[0] = Random(0.0f, 360.0f);
				r.p[0] = Me()->v.origin - Vector(0.0f, 0.0f, 34.0f) + Flat(r.f[0] + 90.0f) * Random(-90.0f, 90.0f);
				r.f[1] = r.t;
				r.i[0] = 0;
				Sound(r.v == 2 ? "ambience/truckhorn.wav" : "saker/cars4.wav", 1.0f);
				if (r.v == 1)
					Sound("ambience/truckhorn.wav", 0.9f);
			}

			const float along = (r.t - r.f[1]) * speed - Reach;
			if (along > Reach)
				return;

			const Vector at = r.p[0] + Flat(r.f[0]) * along + (r.v == 2 ? Vector(0.0f, 0.0f, 90.0f) : Lift(c_models[r.v]));
			Phantom(0, c_models[r.v], at, Vector(0.0f, r.f[0], r.v == 2 ? 14.0f * sinf(r.t * 2.0f) : 0.0f), "idle", 255, r.v == 2 ? 1.0f : 0.0f);
			Light(0, at + Flat(r.f[0]) * 160.0f + Vector(0.0f, 0.0f, 40.0f), 380.0f, Color(255, 245, 215));
			if (r.v < 2)
				Light(1, at + Vector(0.0f, 0.0f, 90.0f), 360.0f, fmodf(r.t, 0.5f) < 0.25f ? Color(30, 60, 255) : Color(255, 20, 20));

			if (!r.i[0] && (at - Me()->v.origin).Length2D() < 80.0f)
			{
				r.i[0] = 1;
				Punch(6.0f, 0.0f, 12.0f);
				Shake(9.0f, 1.0f);
				if (r.v < 2)
				{
					Push(Flat(r.f[0]) * 380.0f + Vector(0.0f, 0.0f, 210.0f));
					Hurt(6.0f);
					Sound("cutscene/car_smack2.wav", 1.0f);
				}
			}
		} });

	add({ "bowling", "Bowling Night", CAT_ENTITY, 24, 0, { "You are the pin", "Strike!" },
		[](Run_t &r)
		{
			// p[0] is the ball, p[1] is where it goes
			if (r.first || r.t > r.f[0] + 3.4f)
			{
				r.f[0] = r.t;
				r.i[0] = 0;
				const Vector from = Around(r.v ? 180.0f : Random(-50.0f, 50.0f), r.v ? 40.0f : 600.0f);

				Vector to = Me()->v.origin;
				if (r.v)
				{
					auto all = Monsters(900.0f);
					to = all.empty() ? Around(0.0f, 600.0f) : all[0]->v.origin;
				}

				r.p[0] = from;
				r.p[1] = (Vector(to.x, to.y, from.z) - from).Normalize();
				SoundAt("debris/pushbox2.wav", from);
			}

			const float way = (r.t - r.f[0]) * 420.0f;
			const Vector start = r.p[0] + Vector(0.0f, 0.0f, 12.0f);
			const Vector end = Trace(start, start + r.p[1] * way);
			const Vector at = OnFloor(end) + Vector(0.0f, 0.0f, 8.0f);
			Phantom(0, "models/props/blandat/bowling_ball.mdl", at, Vector(way * 6.0f, YawTo(Vector(0, 0, 0), r.p[1]), 0.0f), "idle", 255, 0.0f);
			Light(0, at + Vector(0.0f, 0.0f, 24.0f), 110.0f, Color(120, 160, 255));

			if (r.i[0])
				return;

			if (r.v == 0 && (at - Me()->v.origin).Length2D() < 34.0f)
			{
				r.i[0] = 1;
				Push(r.p[1] * 260.0f + Vector(0.0f, 0.0f, 330.0f));
				Punch(20.0f, 0.0f, 15.0f);
				Sound("debris/wood3.wav", 1.0f);
				Caption("STRIKE!", 1.5f, 40);
			}

			if (r.v == 1)
			{
				for (auto ent : Monsters(1200.0f))
				{
					if ((ent->v.origin - at).Length2D() > 46.0f)
						continue;
					r.i[0] = 1;
					HurtMonster(ent, 90.0f);
					SoundAt("debris/wood3.wav", at);
					Caption("STRIKE!", 1.5f, 40);
					break;
				}
			}
		} });

	add({ "oddoor", "Door to Nowhere", CAT_ENTITY, 30, 0, { "Go in, if you dare", "One of three is the right one" },
		[](Run_t &r)
		{
			static Vector s_at[3];
			const int count = r.v ? 3 : 1;

			if (r.first)
			{
				for (int i = 0; i < count; i++)
					s_at[i] = Around(r.v ? (i - 1) * 42.0f : 0.0f, 170.0f);
				Sound("doors/asy_door_open.wav", 1.0f);
				Caption(r.v ? "Choose one" : "It was not there before");
			}

			if (r.i[0])
				return;

			for (int i = 0; i < count; i++)
			{
				const bool is_good = !r.v || i == r.seed % 3;
				// The middle of this door is 48 units away from its origin.
				const char *model = "models/props/psycho/metal_door.mdl";
				const float yaw = YawTo(s_at[i], Eyes());
				Phantom(i, model, s_at[i] + Lift(model) + Flat(yaw) * 48.0f, Vector(0.0f, yaw, 0.0f), "idle", Fading(r), 0.0f);
				Light(i, s_at[i] + Vector(0.0f, 0.0f, 50.0f), 170.0f + 20.0f * sinf(r.t * 3.0f + i), Hue(0.1f + i * 0.3f));

				if ((s_at[i] - Me()->v.origin).Length2D() > 44.0f || r.t < 1.0f)
					continue;

				r.i[0] = 1;
				r.duration = r.t + 1.0f;
				Sound("ambience/asy_door_slam.wav", 1.0f);
				Vector spot;
				if (FindSpot(spot, Where::Far, 400.0f, 1500.0f))
					Teleport(spot);
				if (is_good)
					Heal(25.0f);
				else
					SpawnNear("monster_twitcher2", Where::Behind);
				break;
			}
		} });

	add({ "oldfriend", "An Old Friend", CAT_ENTITY, 24, IS_NICE, { "He has a name", "Made of gold" },
		[](Run_t &r)
		{
			if (r.first)
			{
				r.p[0] = Around(0.0f, 110.0f);
				Sound("stephano/i_am_stephano.wav", 1.0f);
			}
			if (r.i[0])
				return;

			const char *model = r.v ? "models/props/tos/simon_gold.mdl" : "models/props/utomhusd/owl.mdl";
			const Vector at = r.p[0] + Lift(model);
			Phantom(0, model, at, Vector(0.0f, r.t * 40.0f, 0.0f), "idle", Fading(r), 0.0f);
			Light(0, at + Vector(0.0f, 0.0f, 40.0f), 190.0f, Color(255, 205, 90));
			if (r.Every(0.15f))
				Spark(at + RandomDir() * Random(10.0f, 34.0f) + Vector(0.0f, 0.0f, 20.0f), Vector(0.0f, 0.0f, 22.0f), Color(255, 220, 110), 0.9f);

			if ((r.p[0] - Me()->v.origin).Length2D() < 42.0f)
			{
				r.i[0] = 1;
				r.duration = r.t + 0.5f;
				Heal(40.0f);
				Sound("common/survival_timeplus.wav", 1.0f);
			}
		} });

	// Real ones

	add({ "treasure", "Treasure Hunt", CAT_ENTITY, 32, IS_NICE, { "Medicine", "Ammunition", "A weapon" },
		[](Run_t &r)
		{
			if (r.first)
			{
				static const std::vector<const char *> c_prizes[] =
				{
					{ "weapon_syringe" },
					{ "ammo_glock", "ammo_shells", "ammo_m16", "ammo_revolver", "ammo_rifle", "ammo_tmp" },
					{ "weapon_shotgun", "weapon_revolver", "weapon_tmp", "weapon_mp5", "weapon_m16", "weapon_famas", "weapon_rifle", "weapon_g43" },
				};
				auto prize = SpawnAny(c_prizes[r.v], Where::Far);
				if (!prize)
					prize = SpawnAny(c_prizes[r.v], Where::Anywhere);
				if (!prize)
				{
					r.duration = 0.0f;
					return;
				}
				r.refs.push_back(prize);
			}

			auto prize = r.refs.empty() ? nullptr : r.refs[0].Get();
			const bool is_taken = !prize || prize->v.owner || (prize->v.effects & EF_NODRAW);
			if (r.last)
			{
				if (!is_taken)
				{
					RemoveEntity(prize);
					Caption("Too late");
				}
				return;
			}

			if (is_taken)
			{
				r.refs.clear();
				r.duration = r.t;
				Sound("common/survival_timeplus.wav", 1.0f);
				Caption("It is yours");
				return;
			}

			r.p[0] = prize->v.origin;
			Beam(r.p[0], r.p[0] + Vector(0.0f, 0.0f, 400.0f), Color(255, 210, 110), 1.6f, 0.0f, 0.05f);
			Light(0, r.p[0] + Vector(0.0f, 0.0f, 24.0f), 200.0f, Color(255, 205, 90));
			Draw2D(DrawHunt, r);
		} });

	add({ "delivery", "Special Delivery", CAT_ENTITY, 9, 0, { "One crate", "Three crates" },
		[](Run_t &r)
		{
			static Vector s_at[3];
			const int count = r.v ? 3 : 1;
			if (r.first)
			{
				for (int i = 0; i < count; i++)
					s_at[i] = Around((i - count / 2) * 40.0f, 130.0f);
				Sound("buttons/drop_package.wav", 1.0f);
				Caption("You have got mail");
			}

			for (int i = 0; i < count; i++)
			{
				const float opens = 3.0f + i * 1.6f;
				if (r.t < opens)
				{
					const float shake = r.t > opens - 1.2f ? Random(-5.0f, 5.0f) : 0.0f;
					const float falls = max(0.0f, 150.0f - r.t * r.t * 400.0f);
					Phantom(i, "models/props/fpsc/milkcrate_blue.mdl", s_at[i] + Vector(0.0f, 0.0f, falls), Vector(0.0f, i * 30.0f + shake, shake), "idle", 255, 0.0f);
					continue;
				}

				if (r.i[0] & (1 << i))
					continue;
				r.i[0] |= 1 << i;

				SoundAt("debris/bustcrate1.wav", s_at[i]);
				G::Engine.pEfxAPI->R_SparkShower(s_at[i]);
				const Vector at = s_at[i] + Vector(0.0f, 0.0f, 4.0f);
				switch ((r.seed >> i * 2) % 4)
				{
				case 0: SpawnAt("weapon_syringe", at + Vector(0.0f, 0.0f, 10.0f)); break;
				case 1: SpawnAt(RandomInt(0, 1) ? "ammo_shells" : "ammo_glock", at + Vector(0.0f, 0.0f, 10.0f)); break;
				case 2: SpawnAt("monster_baby", at); break;
				case 3: Explosion(at + Vector(0.0f, 0.0f, 20.0f), 1.5f); Push((Me()->v.origin - at).Normalize() * 300.0f + Vector(0.0f, 0.0f, 120.0f)); break;
				}
			}
		} });

	add({ "grabbag", "Grab Bag", CAT_ENTITY, 40, 0, { "Useful things", "Useless things", "One of each kind" },
		[](Run_t &r)
		{
			if (r.first)
			{
				using namespace U::Catalog;

				for (int i = 0; i < 5; i++)
				{
					static const Kind_t c_useful[] = { KIND_WEAPON, KIND_AMMO, KIND_ITEM, KIND_AMMO, KIND_ITEM };
					const int kind = r.v == 0 ? c_useful[i] : r.v == 1 ? KIND_MISC : i;

					std::vector<const U::Catalog::Entry_t *> list;
					for (auto &&entry : All())
					{
						if (entry.kind == kind && !(entry.flags & (IS_BOSS | IS_STRONG)) && entry.id != "item_padlock" && entry.id != "tape_recorder")
							list.push_back(&entry);
					}

					if (!list.empty())
						r.refs.push_back(SpawnEntry(*list[RandomInt(0, static_cast<int>(list.size()) - 1)], Where::Front));
				}
				Sound("buttons/drop_package.wav", 1.0f);
			}

			// What is of use can stay.
			for (size_t i = 0; r.last && i < r.refs.size(); i++)
			{
				if (auto ent = r.refs[i].Get(); ent && (r.v == 1 || (r.v == 2 && i == U::Catalog::KIND_MISC)))
					RemoveEntity(ent);
			}
		} });

	add({ "wrongboss", "Wrong Boss Fight", CAT_ENTITY, 32, USES_HUD | IS_NASTY, { "The saw", "The sewers", "The book", "The roots" },
		[](Run_t &r)
		{
			static const char *const c_bosses[] = { "monster_bosschainsaw", "monster_sewerboss", "monster_booksimon", "monster_watro" };

			if (r.first)
			{
				if (auto boss = SpawnNear(c_bosses[r.v], Where::Front, 250.0f, 600.0f))
				{
					r.refs.push_back(boss);
					r.f[0] = boss->v.health;
					Sound("roofboss/rb_appear.wav", 0.8f);
				}
				else
					r.duration = 0.0f;
				return;
			}

			auto boss = r.refs.empty() ? nullptr : r.refs[0].Get();
			if (r.last)
			{
				// Came by mistake, so it leaves.
				if (boss && IsMonster(boss))
				{
					G::Engine.pEfxAPI->R_TeleportSplash(boss->v.origin);
					RemoveEntity(boss);
				}
				return;
			}

			if (!IsMonster(boss) && !r.i[0]++)
			{
				r.duration = r.t + 2.0f;
				Caption("It is gone", 2.0f, 30);
				Heal(30.0f);
			}
			Draw2D(DrawBoss, r);
		} });

	add({ "newfaces", "Strangers in Town", CAT_ENTITY, 0, IS_NASTY, { "Twitchers", "From the sewers", "Crawling", "Flying", "Stuck together" },
		[](Run_t &r)
		{
			static const std::vector<const char *> c_groups[] =
			{
				{ "monster_twitcher", "monster_twitcher2", "monster_twitcher3", "monster_twitcher4" },
				{ "monster_sewmo" },
				{ "monster_crab", "monster_krypande" },
				{ "monster_spitter", "monster_nerd" },
				{ "monster_slowerstuck", "monster_zombie" },
			};
			// The flying ones are with Simon in less than a second, so they start further away.
			if (r.v == 3)
			{
				for (int i = 0; i < 2; i++)
					if (!SpawnNear(c_groups[3][RandomInt(0, 1)], Where::Anywhere, 320.0f, 700.0f))
						SpawnAny(c_groups[3], Where::Anywhere); // A shaft without room
				return;
			}
			for (int i = 0; i < 3; i++)
				SpawnAny(c_groups[r.v], i ? Where::Anywhere : Where::Behind);
		} });
}
