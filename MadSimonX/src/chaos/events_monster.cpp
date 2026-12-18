#include "events.hpp"

#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

#include <algorithm>

using namespace Chaos;

static const std::vector<const char *> c_common = { "monster_slower", "monster_slower3", "monster_faster", "monster_crazybitch", "monster_faceless", "monster_child", "monster_stranger", "monster_taller",
	"monster_sewmo", "monster_twitcher", "monster_twitcher2", "monster_twitcher3", "monster_twitcher4", "monster_facelessv", "monster_zombie" };
static const std::vector<const char *> c_weak = { "monster_slower", "monster_slower3", "monster_child", "monster_crazybitch", "monster_crab", "monster_twitcher" };

static ModelFx_t &Look()
{
	gFrame.has_models = true;
	return gFrame.models;
}

static Vector Middle(const edict_t *ent)
{
	return (ent->v.absmin + ent->v.absmax) * 0.5f;
}

static bool IsSeen(const edict_t *ent)
{
	const Vector eyes = Eyes(), to = Middle(ent) - eyes;
	if (DotProduct(to.Normalize(), Forward()) < 0.55f)
		return false;

	TraceResult tr;
	G::Server.pfnTraceLine(eyes, Middle(ent), ignore_monsters, Me(), &tr);
	return tr.flFraction > 0.98f;
}

// Stops it for this moment. Has to be repeated on every frame.
static void HoldStill(edict_t *ent)
{
	ent->v.nextthink = max(ent->v.nextthink, Now() + 0.1f);
	ent->v.framerate = 0.0f;
	ent->v.velocity.x = ent->v.velocity.y = 0.0f;
}

static void Release(edict_t *ent)
{
	if (ent->v.framerate == 0.0f)
		ent->v.framerate = 1.0f;
}

static void Throw(edict_t *ent, const Vector &velocity)
{
	ent->v.flags &= ~FL_ONGROUND;
	ent->v.groundentity = nullptr;
	ent->v.origin.z += 2.0f;
	G::Server.pfnSetOrigin(ent, ent->v.origin);
	ent->v.velocity = velocity;
}

static bool CanReach(const edict_t *ent)
{
	TraceResult tr;
	G::Server.pfnTraceLine(Eyes(), Middle(ent), ignore_monsters, Me(), &tr);
	return tr.flFraction > 0.98f;
}

static bool Swap(edict_t *ent)
{
	// The origin of monsters is at their feet, ours is in the middle.
	const Vector me = Me()->v.origin, it = ent->v.origin;
	G::Server.pfnSetOrigin(ent, me - Vector(0.0f, 0.0f, 35.0f));

	if (!Teleport(it + Vector(0.0f, 0.0f, 37.0f)))
	{
		G::Server.pfnSetOrigin(ent, it);
		return false;
	}

	G::Engine.pEfxAPI->R_TeleportSplash(ent->v.origin);
	Sound("ambience/white_noise_flash.wav", 0.6f, 130);
	return true;
}

void Chaos::AddMonsterEvents()
{
	auto add = [](Event_t e) { Events().push_back(std::move(e)); };

	// Company

	add({ "ambush", "Ambush", CAT_MONSTER, 0, IS_NASTY, { "Right behind you", "In front of you", "From two sides", "Surrounded" },
		[](Run_t &r)
		{
			if (r.v == 0)
				SpawnAny(c_common, Where::Behind);
			else if (r.v == 1)
				SpawnAny(c_common, Where::Front);
			else
			{
				SpawnAny(c_common, Where::Front);
				SpawnAny(c_common, Where::Behind);
				for (int i = 0; i < (r.v == 3 ? 2 : 0); i++)
					SpawnAny(c_weak, Where::Anywhere);
			}
			Sound("slower/scream1.wav", 0.7f);
		} });

	add({ "chainsaw", "Chainsaw Visit", CAT_MONSTER, 22, IS_NASTY, { "From afar", "Very close", "Two of them" },
		[](Run_t &r)
		{
			// They are only here for the time of the event.
			if (r.first)
			{
				for (int i = 0; i < (r.v == 2 ? 2 : 1); i++)
				{
					auto ent = SpawnNear(i ? "monster_sawcrazy" : "monster_sawrunner", r.v == 1 ? Where::Behind : Where::Far, r.v == 1 ? 180.0f : 500.0f, r.v == 1 ? 320.0f : 1100.0f);
					if (ent)
					{
						KeepSpawned(ent);
						r.refs.push_back(ent);
					}
				}
				Sound("sawrunner/sawrunner_alert10.wav", 0.9f);
				Caption("Run", 3.0f, 40);
			}
			if (r.last)
			{
				for (auto &&ref : r.refs)
				{
					if (auto ent = ref.Get())
					{
						G::Engine.pEfxAPI->R_TeleportSplash(ent->v.origin);
						RemoveEntity(ent);
					}
				}
			}
		} });

	add({ "childrenparty", "Birthday Party", CAT_MONSTER, 0, IS_NASTY, { "Small", "Everybody came" },
		[](Run_t &r)
		{
			for (int i = 0; i < (r.v ? 5 : 3); i++)
				SpawnNear("monster_child", Where::Anywhere, 140.0f, 420.0f);
			Sound("ambience/laugh2.wav", 1.0f);
		} });

	add({ "monsterrain", "Monster Rain", CAT_MONSTER, 14, IS_NASTY, { "A few", "Pouring" },
		[](Run_t &r)
		{
			if (!r.Every(r.v ? 2.2f : 4.5f))
				return;

			Vector spot;
			if (!FindSpot(spot, Where::Anywhere, 120.0f, 380.0f))
				return;

			spot = Trace(spot, spot + Vector(0.0f, 0.0f, 420.0f)) - Vector(0.0f, 0.0f, 85.0f);
			if (auto ent = SpawnAt(c_weak[RandomInt(0, 3)], spot))
				ent->v.velocity = Vector(Random(-60.0f, 60.0f), Random(-60.0f, 60.0f), -120.0f);
			SoundAt("slower/scream1.wav", spot, 0.6f);
		} });

	add({ "gunmen", "Wrong Neighborhood", CAT_MONSTER, 0, IS_NASTY, { "One gunman", "Two gunmen" },
		[](Run_t &r)
		{
			for (int i = 0; i <= r.v; i++)
				SpawnNear("monster_suicider", Where::Front, 250.0f, 520.0f);
		} });

	add({ "stalker", "Stalker", CAT_MONSTER, 40, IS_NASTY, { "Only behind your back", "Closer every time" },
		[](Run_t &r)
		{
			// Stands behind the player, gone as soon as it is seen for a moment.
			auto ent = r.refs.empty() ? nullptr : r.refs[0].Get();
			if (r.last)
			{
				RemoveEntity(ent);
				return;
			}

			if (!ent && r.t >= r.f[0])
			{
				const float dist = r.v ? max(420.0f - r.i[0] * 55.0f, 110.0f) : 260.0f;
				ent = SpawnNear("monster_stranger", Where::Behind, dist * 0.8f, dist * 1.1f);
				r.refs.clear();
				r.f[0] = r.t + 1.0f;
				if (ent)
				{
					KeepSpawned(ent);
					r.refs.push_back(ent);
					r.i[0]++;
				}
			}

			if (!ent)
				return;

			HoldStill(ent);
			r.f[1] = IsSeen(ent) ? r.f[1] + r.dt : 0.0f;
			if (r.f[1] > 0.35f)
			{
				Sound("ambience/asy_startle.wav", 0.5f, RandomInt(80, 105));
				RemoveEntity(ent);
				r.refs.clear();
				r.f[0] = r.t + Random(3.0f, 6.0f);
				r.f[1] = 0.0f;
			}
		} });

	// Looks

	add({ "tiny", "Tiny Monsters", CAT_MONSTER, 35, USES_MODELS | NEEDS_MONSTER, { "Half the size", "Ants" },
		[](Run_t &r) { Look().x = Look().y = Look().z = r.v ? 0.18f : 0.5f; } });

	add({ "giant", "Giant Monsters", CAT_MONSTER, 35, USES_MODELS | NEEDS_MONSTER, { "Big", "Huge", "Growing" },
		[](Run_t &r) { Look().x = Look().y = Look().z = r.v == 0 ? 1.5f : r.v == 1 ? 2.4f : 1.0f + 1.6f * r.t / r.duration; } });

	add({ "bighead", "Big Heads", CAT_MONSTER, 40, USES_MODELS | NEEDS_MONSTER, { "Big", "Balloons", "Very small", "Inflating" },
		[](Run_t &r)
		{
			static const float c_size[] = { 2.2f, 4.0f, 0.35f };
			Look().head = r.v == 3 ? 1.0f + 2.6f * fabsf(sinf(r.t * 1.6f)) : c_size[r.v];
		} });

	add({ "paper", "Squashed Monsters", CAT_MONSTER, 35, USES_MODELS | NEEDS_MONSTER, { "Pancakes", "Paper thin", "Stretched", "Wide" },
		[](Run_t &r)
		{
			auto &&fx = Look();
			if (r.v == 0) { fx.z = 0.15f; fx.x = fx.y = 1.5f; }
			else if (r.v == 1) fx.x = 0.06f;
			else if (r.v == 2) { fx.z = 1.9f; fx.x = fx.y = 0.6f; }
			else { fx.x = fx.y = 1.9f; fx.z = 0.8f; }
		} });

	add({ "invisible", "Invisible Monsters", CAT_MONSTER, 25, USES_MODELS | NEEDS_MONSTER | IS_NASTY, { "Completely", "Almost", "Now you see them" },
		[](Run_t &r)
		{
			auto &&fx = Look();
			fx.rendermode = kRenderTransTexture;
			fx.renderamt = r.v == 1 ? 45 : static_cast<int>(127.0f + 127.0f * sinf(r.t * 1.7f));
			fx.hidden = r.v == 0;
		} });

	add({ "golden", "Statues of Metal", CAT_MONSTER, 35, USES_MODELS | NEEDS_MONSTER, { "Gold", "Silver", "Neon", "Emerald" },
		[](Run_t &r)
		{
			static const Color c_colors[] = { Color(255, 190, 40), Color(220, 225, 235), Color(255, 30, 220), Color(20, 220, 90) };
			Look().renderfx = kRenderFxGlowShell;
			Look().renderamt = 4;
			Look().color = r.v == 2 ? Hue(r.t * 0.5f) : c_colors[r.v];
		} });

	add({ "spinning", "Spinning Monsters", CAT_MONSTER, 30, USES_MODELS | NEEDS_MONSTER, { "Slowly", "Like a top", "Cartwheels" },
		[](Run_t &r)
		{
			if (r.v == 2)
				Look().tip = r.t * 260.0f;
			else
				Look().spin = r.t * (r.v ? 900.0f : 140.0f);
		} });

	add({ "headstand", "Headstand", CAT_MONSTER, 35, USES_MODELS | NEEDS_MONSTER, { "Upside down", "Lying down" },
		[](Run_t &r) { Look().tip = r.v ? 90.0f : 180.0f; } });

	add({ "jelly", "Jelly Monsters", CAT_MONSTER, 35, USES_MODELS | NEEDS_MONSTER, { "Wobbling", "Bouncing", "Breathing" },
		[](Run_t &r)
		{
			auto &&fx = Look();
			const float s = sinf(r.t * (r.v == 2 ? 2.0f : 7.0f));
			if (r.v == 1)
			{
				fx.lift = fabsf(s) * 30.0f;
				fx.z = 0.8f + fabsf(s) * 0.35f;
			}
			else
			{
				fx.z = 1.0f + s * 0.3f;
				fx.x = fx.y = 1.0f - s * 0.3f;
			}
		} });

	add({ "disguise", "Masquerade", CAT_MONSTER, 35, USES_MODELS | NEEDS_MONSTER, { "Simon", "Children", "Chainsaw men", "Keeps changing" },
		[](Run_t &r)
		{
			static const char *c_models[] = { "models/player.mdl", "models/children.mdl", "models/sawrunner.mdl", "models/faceless.mdl", "models/taller.mdl", "models/suicider.mdl" };
			const int i = r.v == 3 ? static_cast<int>(r.t / 2.5f) % 6 : r.v;
			Look().model = ClientModelPtr(c_models[i]);
		} });

	// Behavior

	add({ "hyper", "Hyperactive Monsters", CAT_MONSTER, 22, USES_AI | NEEDS_MONSTER | IS_NASTY, { "Faster", "Much faster" },
		[](Run_t &r)
		{
			for (auto ent : Monsters())
			{
				// Walks a bit further on every frame.
				const Vector v = ent->v.velocity;
				ent->v.framerate = r.last ? 1.0f : r.v ? 2.2f : 1.5f;
				if (!r.last && ent->v.nextthink > Now())
					ent->v.nextthink = max(Now() + 0.01f, ent->v.nextthink - r.dt * (r.v ? 1.0f : 0.5f));
				(void)v;
			}
		} });

	add({ "frozen", "Frozen Monsters", CAT_MONSTER, 14, USES_AI | NEEDS_MONSTER | IS_NICE, { "All of them", "The nearest three" },
		[](Run_t &r)
		{
			if (r.first)
				Sound("debris/glass1.wav", 0.8f, 70);

			int n = 0;
			for (auto ent : Monsters())
			{
				if (r.v && n++ == 3)
					break;
				if (r.last)
					Release(ent);
				else
					HoldStill(ent);
			}
		} });

	add({ "dontblink", "Do Not Look Away", CAT_MONSTER, 28, USES_AI | NEEDS_MONSTER | IS_NASTY, { "They only move unseen", "They only move when seen" },
		[](Run_t &r)
		{
			if (r.first)
				Caption(r.v ? "Do not look at them" : "Do not look away");

			for (auto ent : Monsters())
			{
				if (!r.last && IsSeen(ent) != (r.v == 1))
					HoldStill(ent);
				else
					Release(ent);
			}
		} });

	add({ "liftoff", "Lift-off", CAT_MONSTER, 0, NEEDS_MONSTER, { "Into the air", "Away from you", "To you" },
		[](Run_t &r)
		{
			for (auto ent : Monsters(1200.0f))
			{
				if (IsBoss(ent))
					continue;
				const Vector away = (ent->v.origin - Me()->v.origin).Normalize();
				Throw(ent, r.v == 0 ? Vector(0.0f, 0.0f, 620.0f) : away * (r.v == 1 ? 700.0f : -600.0f) + Vector(0.0f, 0.0f, 260.0f));
			}
			Sound("weapons/explode5.wav", 0.5f, 130);
		} });

	add({ "hopping", "Hopping Monsters", CAT_MONSTER, 28, USES_AI | NEEDS_MONSTER, { "Small hops", "Great leaps" },
		[](Run_t &r)
		{
			if (!r.Every(1.1f))
				return;

			for (auto ent : Monsters(1800.0f))
			{
				if (!IsBoss(ent) && (ent->v.flags & FL_ONGROUND) && RandomInt(0, 2))
				{
					const Vector to = (Me()->v.origin - ent->v.origin).Normalize();
					Throw(ent, Vector(to.x, to.y, 0.0f) * (r.v ? 280.0f : 70.0f) + Vector(0.0f, 0.0f, r.v ? 330.0f : 190.0f));
				}
			}
		} });

	add({ "swap", "Trading Places", CAT_MONSTER, 0, NEEDS_MONSTER, { "With the nearest", "With the farthest" },
		[](Run_t &r)
		{
			auto found = Monsters(3500.0f);
			if (r.v)
				std::reverse(found.begin(), found.end());
			for (auto ent : found)
			{
				// Only where the player could walk to: no skipping of locked doors.
				if (!IsBoss(ent) && CanReach(ent) && Swap(ent))
					break;
			}
		} });

	add({ "magnet", "Monster Magnet", CAT_MONSTER, 18, USES_AI | NEEDS_MONSTER, { "Pulls them in", "Pushes them away", "They circle around you" },
		[](Run_t &r)
		{
			for (auto ent : Monsters(1200.0f))
			{
				if (IsBoss(ent))
					continue;

				Vector to = Me()->v.origin - ent->v.origin;
				to.z = 0.0f;
				const float dist = to.Length();
				to = to.Normalize();

				if (r.v == 0 && dist < 70.0f)
					continue;

				Vector v = to * (r.v == 1 ? -260.0f : 170.0f);
				if (r.v == 2)
					v = Vector(-to.y, to.x, 0.0f) * 260.0f + to * ((dist - 190.0f) * 2.0f);

				// Friction would hold them on the ground.
				if (ent->v.flags & FL_ONGROUND)
					Throw(ent, v + Vector(0.0f, 0.0f, 40.0f));
				else
				{
					ent->v.velocity.x = v.x;
					ent->v.velocity.y = v.y;
				}
			}
		} });

	add({ "unseen", "Nobody Sees You", CAT_MONSTER, 25, USES_AI | IS_NICE, { "A while", "Until you shoot" },
		[](Run_t &r)
		{
			auto &&v = Me()->v;
			if (r.first)
				r.i[0] = v.flags & FL_NOTARGET;

			if (r.v && Shots())
				r.i[1] = 1;

			if (!r.last && !r.i[1])
				v.flags |= FL_NOTARGET;
			else if (!r.i[0])
				v.flags &= ~FL_NOTARGET;
			gFrame.has_tint = true;
			gFrame.saturation = r.i[1] ? 1.0f : 0.6f;
		} });

	add({ "stronger", "Vitamins", CAT_MONSTER, 0, NEEDS_MONSTER | IS_NASTY, { "All healed", "Twice as healthy" },
		[](Run_t &r)
		{
			for (auto ent : Monsters())
			{
				if (IsBoss(ent))
					continue;
				ent->v.health = r.v ? ent->v.health * 2.0f : max(ent->v.health, ent->v.max_health);
				Vector at = Middle(ent);
				G::Engine.pEfxAPI->R_ParticleExplosion2(at, 112, 8);
			}
			Sound("player/go_to_heal.wav", 0.8f);
		} });

	add({ "weaker", "Bad Day for Monsters", CAT_MONSTER, 0, NEEDS_MONSTER | IS_NICE, { "Half the health", "One more hit" },
		[](Run_t &r)
		{
			for (auto ent : Monsters())
			{
				if (!IsBoss(ent))
					ent->v.health = r.v ? 1.0f : max(ent->v.health * 0.5f, 1.0f);
				Vector at = Middle(ent);
				G::Engine.pEfxAPI->R_BlobExplosion(at);
			}
		} });

	add({ "heartattack", "Heart Attack", CAT_MONSTER, 0, NEEDS_MONSTER | IS_NICE, { "The nearest one", "Everyone near" },
		[](Run_t &r)
		{
			for (auto ent : Monsters(900.0f))
			{
				if (IsBoss(ent))
					continue;
				HurtMonster(ent, ent->v.health + 10.0f);
				if (r.v == 0)
					break;
			}
			Sound("player/heartbeat_death.wav", 0.7f);
		} });

	add({ "clones", "Clones", CAT_MONSTER, 0, NEEDS_MONSTER | IS_NASTY, { "One copy", "Copies of everyone near" },
		[](Run_t &r)
		{
			int n = 0;
			for (auto ent : Monsters(1500.0f))
			{
				if (IsBoss(ent) || n == (r.v ? 3 : 1))
					continue;

				const float a = Random(0.0f, 6.283f);
				const Vector spot = Trace(Middle(ent), Middle(ent) + Vector(cosf(a), sinf(a), 0.0f) * 80.0f) - Vector(cosf(a), sinf(a), 0.0f) * 20.0f;
				const Vector feet(spot.x, spot.y, ent->v.origin.z + 2.0f);
				if (SpawnAt(U::Ent::Str(ent->v.classname), feet))
					n++;
				G::Engine.pEfxAPI->R_TeleportSplash(const_cast<float *>(static_cast<const float *>(feet)));
			}
		} });

	add({ "deathblast", "Volatile", CAT_MONSTER, 35, USES_AI, { "Monsters explode when they die", "Fireworks when they die" },
		[](Run_t &r)
		{
			// Those that were alive on the last frame and are not anymore.
			for (auto &&ref : r.refs)
			{
				auto ent = ref.Get();
				if (!ent || IsMonster(ent) || ent->v.health > 0.0f)
					continue;

				const Vector at = Middle(ent);
				Explosion(at, r.v ? 0.8f : 2.2f);
				if (r.v)
				{
					for (int i = 0; i < 3; i++)
					{
						Vector spot = at + RandomDir() * 40.0f;
						G::Engine.pEfxAPI->R_ParticleExplosion(spot);
					}
					continue;
				}
				for (auto other : Monsters(3000.0f))
				{
					if ((other->v.origin - at).Length() < 190.0f)
						HurtMonster(other, 60.0f);
				}
				const float dist = (Me()->v.origin - at).Length();
				if (dist < 190.0f)
					Hurt((190.0f - dist) * 0.16f);
			}

			r.refs.clear();
			for (auto ent : Monsters())
				r.refs.push_back(ent);
		} });

	add({ "undead", "They Come Back", CAT_MONSTER, 38, NEEDS_MONSTER | IS_NASTY, { "Once", "Again and again" },
		[](Run_t &r)
		{
			struct Seen_t { Ref_t ref; Vector at; };
			struct Grave_t { float opens; std::string name; Vector at; };
			static std::vector<Seen_t> s_seen;
			static std::vector<Grave_t> s_graves;

			if (r.first)
			{
				s_seen.clear();
				s_graves.clear();
			}

			std::erase_if(s_seen, [&](auto &&seen)
				{
					auto ent = seen.ref.Get();
					if (!ent)
						return true;
					if (IsMonster(ent))
					{
						seen.at = ent->v.origin;
						return false;
					}
					if (ent->v.health <= 0.0f && !IsBoss(ent) && s_graves.size() < 12)
						s_graves.push_back({ r.t + 3.5f, U::Ent::Str(ent->v.classname), seen.at });
					return true;
				});

			if (r.v || r.first)
			{
				for (auto ent : Monsters())
				{
					if (std::none_of(s_seen.begin(), s_seen.end(), [=](auto &&seen) { return seen.ref.Get() == ent; }))
						s_seen.push_back({ ent, ent->v.origin });
				}
			}

			for (size_t i = 0; i < s_graves.size(); i++)
			{
				auto &&grave = s_graves[i];
				if (r.t > grave.opens - 1.2f)
					Light(static_cast<int>(i), grave.at + Vector(0.0f, 0.0f, 30.0f), 160.0f, Color(80, 255, 90));
				if (r.t > grave.opens && !r.last)
				{
					SpawnAt(grave.name.c_str(), grave.at + Vector(0.0f, 0.0f, 2.0f));
					SoundAt("slower/scream1.wav", grave.at);
				}
			}
			std::erase_if(s_graves, [&](auto &&grave) { return r.t > grave.opens; });
		} });

	add({ "civilwar", "Civil War", CAT_MONSTER, 28, NEEDS_MONSTER | IS_NICE, { "Everybody against everybody", "The strongest one gets all of it" },
		[](Run_t &r)
		{
			if (!r.Every(0.6f))
				return;

			static const char *const c_hits[] = { "debris/flesh1.wav", "debris/flesh3.wav", "debris/flesh5.wav", "slower/hammer_strike1.wav" };
			auto all = Monsters();
			for (size_t i = 0; i < all.size(); i++)
			{
				for (size_t j = i + 1; j < all.size(); j++)
				{
					const Vector between = all[j]->v.origin - all[i]->v.origin;
					if (between.Length() > 170.0f)
						continue;

					// The one that dies first is not there anymore afterwards.
					const Vector at = all[i]->v.origin + between * 0.5f + Vector(0.0f, 0.0f, 45.0f);
					const bool i_is_strong = all[i]->v.health > all[j]->v.health;
					if (!r.v || !i_is_strong)
						HurtMonster(all[j], 9.0f);
					if (!r.v || i_is_strong)
						HurtMonster(all[i], 9.0f);

					for (int k = 0; k < 6; k++)
						Spark(at, RandomDir() * 70.0f, Color(150, 10, 10), 0.6f, true);
					SoundAt(c_hits[RandomInt(0, 3)], at);
					break;
				}
			}
		} });

	add({ "bounty", "Bounty", CAT_MONSTER, 45, NEEDS_MONSTER | IS_NICE, { "Health for every kill", "Something drops from every kill" },
		[](Run_t &r)
		{
			for (auto &&ref : r.refs)
			{
				auto ent = ref.Get();
				if (!ent || ent->v.health > 0.0f)
					continue;

				const Vector at = ent->v.origin;
				if (r.v == 0)
					Heal(20.0f);
				else
				{
					static const char *const c_drops[] = { "ammo_glock", "ammo_shells", "ammo_revolver", "ammo_tmp", "weapon_syringe" };
					SpawnAt(c_drops[RandomInt(0, 4)], at + Vector(0.0f, 0.0f, 24.0f));
				}
				Sound("common/survival_timeplus.wav", 0.6f, 120);
				Light(0, at + Vector(0.0f, 0.0f, 30.0f), 220.0f, Color(255, 215, 90), 0.6f);
			}

			r.refs.clear();
			for (auto ent : Monsters())
				r.refs.push_back(ent);
		} });
}
