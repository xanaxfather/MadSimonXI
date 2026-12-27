#include "events.hpp"

#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

#include <algorithm>
#include <iterator>

using namespace Chaos;

static const std::vector<const char *> c_guns = { "weapon_glock", "weapon_vp70", "weapon_p345", "weapon_revolver", "weapon_shotgun",
	"weapon_tmp", "weapon_mp5", "weapon_m16", "weapon_famas", "weapon_rifle", "weapon_g43" };
static const std::vector<const char *> c_melee = { "weapon_branch", "weapon_nightstick", "weapon_sledgehammer", "weapon_axe", "weapon_switchblade" };
static const std::vector<const char *> c_ammo = { "ammo_glock", "ammo_vp70", "ammo_p345", "ammo_revolver", "ammo_shells", "ammo_tmp", "ammo_m16", "ammo_rifle", "ammo_g43" };

// The monster that was hit by a shot of this frame, if any.
static edict_t *Hit(TraceResult *tr)
{
	return Shots() && Aim(tr) && tr->pHit && IsMonster(tr->pHit) ? tr->pHit : nullptr;
}

static Vector Middle(const edict_t *ent)
{
	return (ent->v.absmin + ent->v.absmax) * 0.5f;
}

// Where the bullets seem to come from.
static Vector Muzzle()
{
	return Eyes() + Forward() * 22.0f + Right() * 7.0f - Vector(0.0f, 0.0f, 8.0f);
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

	const float dist = (Me()->v.origin - at).Length();
	if (dist < radius * 0.8f)
		Hurt(damage * 0.2f * (1.0f - dist / radius));
}

static void DropNear(const std::vector<const char *> &classes, int count)
{
	for (int i = 0; i < count; i++)
	{
		const Vector eyes = Eyes(), dir = FlatForward() + Right() * Random(-0.5f, 0.5f);
		const Vector at = Trace(eyes, eyes + dir * 75.0f) - dir * 20.0f;

		std::vector<const char *> loaded;
		std::copy_if(classes.begin(), classes.end(), std::back_inserter(loaded), CanSpawn);
		if (loaded.empty())
			return;

		if (auto ent = SpawnAt(loaded[RandomInt(0, static_cast<int>(loaded.size()) - 1)], at))
			KeepSpawned(ent);
	}
}

void Chaos::AddWeaponEvents()
{
	auto add = [](Event_t e) { Events().push_back(std::move(e)); };

	add({ "bottomless", "Bottomless Magazine", CAT_WEAPON, 30, USES_WEAPON | NEEDS_GUN | IS_NICE, { "Never runs out", "Refills itself" },
		[](Run_t &r)
		{
			auto gun = Gun();
			if (!gun)
				return;

			// Another gun in hand: its own count from now on
			const int id = U::Ent::IndexOf(gun->pev->pContainingEntity);
			if (r.i[0] != id)
			{
				r.i[0] = id;
				r.i[1] = r.i[2] = 0;
			}

			const auto clips = Clips();
			const bool fills = r.v == 0 || r.Every(1.5f);
			for (size_t i = 0; i < clips.size(); i++)
			{
				int &most = r.i[1 + i];
				most = max(most, max(*clips[i], 5));
				if (fills)
					*clips[i] = most;
			}
			if (fills)
				ClipsChanged();
		} });

	add({ "emptymag", "Where Did My Bullets Go", CAT_WEAPON, 0, NEEDS_GUN | IS_NASTY, { "Empty magazine", "Half of them", "One left" },
		[](Run_t &r)
		{
			for (auto clip : Clips())
				*clip = r.v == 0 ? min(*clip, 0) : r.v == 1 ? *clip / 2 : min(*clip, 1);
			ClipsChanged();
			Sound("weapons/generic_ammo_drop.wav");
		} });

	add({ "present", "A Present", CAT_WEAPON, 0, IS_NICE, { "A gun", "Something heavy", "Ammo" },
		[](Run_t &r)
		{
			DropNear(r.v == 0 ? c_guns : r.v == 1 ? c_melee : c_ammo, r.v == 2 ? 3 : 1);
			Sound("weapons/weapon_get.wav", 0.8f);
		} });

	add({ "explosive", "Explosive Bullets", CAT_WEAPON, 25, USES_WEAPON | NEEDS_GUN | IS_NICE, { "Firecrackers", "Grenades", "With a delay" },
		[](Run_t &r)
		{
			TraceResult tr;
			if (Shots() && Aim(&tr))
			{
				if (r.v < 2)
					Blast(tr.vecEndPos, r.v ? 230.0f : 120.0f, r.v ? 110.0f : 35.0f, r.v ? 2.4f : 1.0f);
				else
				{
					r.p[0] = tr.vecEndPos;
					r.f[0] = r.t + 0.9f;
				}
			}

			if (r.v == 2 && r.f[0] > 0.0f)
			{
				Light(90, r.p[0], 110.0f, fmodf(r.t, 0.2f) < 0.1f ? Color(255, 40, 10) : Color(80, 10, 0));
				if (r.t >= r.f[0])
				{
					r.f[0] = 0.0f;
					Blast(r.p[0], 230.0f, 120.0f, 2.4f);
				}
			}
		} });

	add({ "recoil", "Recoil", CAT_WEAPON, 28, USES_WEAPON | NEEDS_GUN, { "Kicks up", "Pushes you back", "Rocket engine" },
		[](Run_t &r)
		{
			if (!Shots())
				return;

			Punch(r.v ? -8.0f : -22.0f, Random(-6.0f, 6.0f), Random(-4.0f, 4.0f));
			if (r.v)
			{
				const Vector back = Forward() * (r.v == 1 ? -330.0f : -560.0f);
				Push(Vector(back.x, back.y, r.v == 1 ? 90.0f : max(back.z, 130.0f)));
				if (r.v == 2)
					Sound("weapons/explode4.wav", 0.4f, 130);
			}
		} });

	add({ "onehit", "One Shot, One Kill", CAT_WEAPON, 22, USES_WEAPON | NEEDS_GUN | IS_NICE, { "Every bullet", "Every third bullet" },
		[](Run_t &r)
		{
			r.i[0] += Shots() ? 1 : 0;
			TraceResult tr;
			auto ent = Hit(&tr);
			if (ent && !IsBoss(ent) && (r.v == 0 || r.i[0] % 3 == 0))
			{
				HurtMonster(ent, ent->v.health + 10.0f);
				Beam(Muzzle(), tr.vecEndPos, Color(255, 220, 120), 2.5f, 0.0f, 0.25f);
			}
		} });

	add({ "rubber", "Wrong Ammo", CAT_WEAPON, 18, USES_WEAPON | NEEDS_GUN | IS_NASTY, { "Blanks", "Medicine", "Angry pills" },
		[](Run_t &r)
		{
			// Nobody can be hurt while it lasts. The old value is put back at the end.
			if (r.last)
			{
				for (auto &&ref : r.refs)
				{
					auto ent = ref.Get();
					if (ent && ent->v.takedamage == DAMAGE_NO && ent->v.health > 0.0f)
						ent->v.takedamage = DAMAGE_AIM;
				}
				return;
			}

			for (auto ent : Monsters(5000.0f))
			{
				if (ent->v.takedamage == DAMAGE_AIM && !IsBoss(ent))
				{
					ent->v.takedamage = DAMAGE_NO;
					r.refs.push_back(ent);
				}
			}

			TraceResult tr;
			if (auto ent = r.v ? Hit(&tr) : nullptr)
			{
				ent->v.health = min(ent->v.health + 25.0f, 600.0f);
				if (r.v == 2)
					ent->v.framerate = min(ent->v.framerate + 0.25f, 2.0f);
				Vector at = tr.vecEndPos;
				G::Engine.pEfxAPI->R_ParticleExplosion2(at, r.v == 2 ? 64 : 112, 8);
			}
		} });

	add({ "teleportgun", "Teleport Gun", CAT_WEAPON, 25, USES_WEAPON | NEEDS_GUN, { "You go where you shoot", "They come to you", "Trading places" },
		[](Run_t &r)
		{
			TraceResult tr;
			if (!Shots() || !Aim(&tr))
				return;

			const Vector me = Me()->v.origin;
			auto ent = tr.pHit && IsMonster(tr.pHit) && !IsBoss(tr.pHit) ? tr.pHit : nullptr;

			if (r.v == 0)
			{
				const Vector to = tr.vecEndPos + tr.vecPlaneNormal * 40.0f;
				if (!Teleport(to) && !Teleport(to - Forward() * 40.0f))
					return;
			}
			else
			{
				if (!ent)
					return;
				const Vector its = ent->v.origin;
				G::Server.pfnSetOrigin(ent, r.v == 1 ? me + FlatForward() * 90.0f - Vector(0.0f, 0.0f, 35.0f) : me - Vector(0.0f, 0.0f, 35.0f));
				if (r.v == 2 && !Teleport(its + Vector(0.0f, 0.0f, 37.0f)))
					G::Server.pfnSetOrigin(ent, its);
			}

			Beam(Muzzle(), tr.vecEndPos, Color(90, 220, 255), 3.0f, 0.1f, 0.4f);
			Sound("ambience/white_noise_flash.wav", 0.5f, 140);
		} });

	add({ "butterfingers", "Butterfingers", CAT_WEAPON, 22, USES_WEAPON | IS_NASTY, { "Every few seconds", "After every shot" },
		[](Run_t &r)
		{
			constexpr float Length = 1.3f;
			if (r.first)
				r.f[0] = -Length; // When it slipped

			const float since = r.t - r.f[0];
			if (since > Length && (r.v ? Shots() > 0 : r.Every(3.5f)))
			{
				r.f[0] = r.t;
				r.i[0] = RandomInt(0, 1);
				Sound("weapons/generic_ammo_drop.wav", 0.9f);
				Punch(6.0f, Random(-3.0f, 3.0f), 0.0f);

				// One bullet is gone every time.
				if (r.v == 0)
				{
					for (auto clip : Clips())
						*clip -= *clip > 0;
					ClipsChanged();
				}
			}

			// Falls down, is caught and comes up again
			if (since >= 0.0f && since < Length)
			{
				const float k = since / Length;
				gFrame.gun_down = sinf(min(k * 1.35f, 1.0f) * 3.14159f) * 22.0f;
				gFrame.gun_roll = sinf(k * 3.14159f) * (r.i[0] ? 70.0f : -70.0f);
				gFrame.release |= IN_ATTACK | IN_ATTACK2 | IN_RELOAD;
			}
		} });

	add({ "bloodprice", "Blood Price", CAT_WEAPON, 25, USES_WEAPON | NEEDS_GUN | IS_NASTY, { "1 for a bullet", "4 for a bullet" },
		[](Run_t &r)
		{
			if (Shots())
			{
				Hurt((r.v ? 4.0f : 1.0f) * Shots());
				Vector at = Muzzle(), dir = Forward();
				G::Engine.pEfxAPI->R_BloodStream(at, dir, 70, 100);
			}
		} });

	add({ "vampire", "Vampire", CAT_WEAPON, 30, USES_WEAPON | USES_HEALTH | IS_NICE, { "Bullets bring life", "Drinks from those near" },
		[](Run_t &r)
		{
			TraceResult tr;
			if (r.v == 0)
			{
				// Goes by the damage, so pellets that fly wide and the last shot count too.
				float total = 0.0f;
				for (auto ent : Monsters())
					total += ent->v.health;

				if (Shots())
					r.f[1] = r.t + 0.15f;

				if (!r.first && total < r.f[0] && r.t < r.f[1])
				{
					r.f[1] = 0.0f;
					Heal(4.0f);
					if (Aim(&tr))
						Beam(tr.vecEndPos, Muzzle(), Color(220, 10, 10), 2.0f, 0.15f, 0.3f);
				}
				r.f[0] = total;
				return;
			}

			if (!r.Every(0.5f))
				return;

			for (auto ent : Monsters(320.0f))
			{
				HurtMonster(ent, 4.0f);
				Heal(1.0f);
				Beam(Middle(ent), Me()->v.origin, Color(200, 10, 10), 3.0f, 0.2f, 0.5f);
			}
		} });

	add({ "knockback", "Knockback", CAT_WEAPON, 28, USES_WEAPON | NEEDS_GUN | IS_NICE, { "Strong", "To the moon" },
		[](Run_t &r)
		{
			TraceResult tr;
			auto ent = Hit(&tr);
			if (!ent || IsBoss(ent))
				return;

			ent->v.flags &= ~FL_ONGROUND;
			ent->v.groundentity = nullptr;
			G::Server.pfnSetOrigin(ent, ent->v.origin + Vector(0.0f, 0.0f, 2.0f));
			ent->v.velocity = FlatForward() * (r.v ? 900.0f : 480.0f) + Vector(0.0f, 0.0f, r.v ? 800.0f : 210.0f);
			SoundAt("debris/bustcrate1.wav", tr.vecEndPos, 0.8f);
		} });

	add({ "jam", "Jammed Gun", CAT_WEAPON, 22, USES_WEAPON | NEEDS_GUN | IS_NASTY, { "Now and then", "After every few shots" },
		[](Run_t &r)
		{
			r.i[0] += Shots();
			if (r.v == 0 ? r.Every(Random(2.0f, 5.0f)) && !r.first : r.i[0] >= 5)
			{
				r.i[0] = 0;
				r.f[0] = r.t + Random(1.8f, 3.0f);
			}

			if (r.t < r.f[0])
			{
				gFrame.release = IN_ATTACK;
				const bool pulls = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
				if (pulls && !r.i[1])
					Sound("weapons/weapon_fire_empty.wav", 0.8f);
				r.i[1] = pulls;
			}
		} });

	add({ "confetti", "Party Gun", CAT_WEAPON, 30, NEEDS_GUN | IS_NICE, { "Confetti", "Sparks", "Laser beams" },
		[](Run_t &r)
		{
			TraceResult tr;
			if (!Shots() || !Aim(&tr))
				return;

			const Vector from = Muzzle();
			Vector at = tr.vecEndPos + tr.vecPlaneNormal * 4.0f;

			if (r.v == 0)
			{
				for (int i = 0; i < 90; i++)
					Spark(from + Forward() * 8.0f, Forward() * Random(90.0f, 330.0f) + RandomDir() * 70.0f, Hue(Random(0.0f, 1.0f)), Random(0.7f, 2.0f), true);
				Sound("items/padl_turn.wav", 0.4f, 180);
			}
			else if (r.v == 1)
			{
				for (int i = 0; i < 4; i++)
					G::Engine.pEfxAPI->R_SparkShower(at);
				Light(91, at, 200.0f, Color(255, 190, 90), 0.2f);
			}
			else
			{
				const Color c = Hue(Random(0.0f, 1.0f));
				Beam(from, at, c, 5.0f, 0.0f, 0.5f);
				Light(91, at, 260.0f, c, 0.4f);
			}
		} });

	add({ "glowbullets", "Glowing Bullets", CAT_WEAPON, 40, NEEDS_GUN | IS_NICE, { "Every color", "Burning", "Cold light" },
		[](Run_t &r)
		{
			// A light stays where a bullet lands.
			TraceResult tr;
			if (!Shots() || !Aim(&tr))
				return;

			r.i[0]++;
			const Color c = r.v == 0 ? Hue(r.i[0] * 0.17f) : r.v == 1 ? Color(255, 120, 20) : Color(90, 170, 255);
			const Vector at = tr.vecEndPos + tr.vecPlaneNormal * 12.0f;
			Light(100 + r.i[0] % 12, at, 230.0f, c, 9.0f);
			for (int i = 0; i < 25; i++)
				Spark(at, RandomDir() * 60.0f, c, Random(0.3f, 0.9f), true);
		} });

	add({ "trigger", "Nervous Trigger", CAT_WEAPON, 18, USES_WEAPON | NEEDS_GUN | USES_KEYS, { "Everything is automatic", "Shoots on its own" },
		[](Run_t &r)
		{
			if (r.v == 0)
			{
				// Lets the button go for a moment again and again.
				if (fmodf(r.t, 0.1f) < 0.05f)
					gFrame.release = IN_ATTACK;
				return;
			}
			if (r.Every(Random(0.8f, 3.0f)))
				r.f[0] = r.t + Random(0.05f, 0.5f);
			if (r.t < r.f[0])
				gFrame.press = IN_ATTACK;
		} });

	add({ "aimhelp", "Guided Hand", CAT_WEAPON, 25, USES_AIM | NEEDS_MONSTER, { "Helps you aim", "Does not want to shoot" },
		[](Run_t &r)
		{
			Vector angles;
			G::Engine.GetViewAngles(angles);

			for (auto ent : Monsters(1800.0f))
			{
				const Vector to = Middle(ent) + Vector(0.0f, 0.0f, 12.0f) - Eyes();
				TraceResult tr;
				G::Server.pfnTraceLine(Eyes(), Middle(ent), ignore_monsters, Me(), &tr);
				if (tr.flFraction < 0.98f)
					continue;

				const float yaw = remainderf(atan2f(to.y, to.x) * 57.2958f - angles.y, 360.0f);
				const float pitch = -atan2f(to.z, to.Length2D()) * 57.2958f - angles.x;
				if (fabsf(yaw) > (r.v ? 12.0f : 60.0f) || fabsf(pitch) > 50.0f)
					continue;

				const float k = min(r.dt * 7.0f, 1.0f);
				gFrame.add_yaw = r.v ? (yaw > 0.0f ? -60.0f : 60.0f) * r.dt : yaw * k;
				gFrame.add_pitch = r.v ? 0.0f : pitch * k;
				break;
			}
		} });

	add({ "blackholebullets", "Black Hole Bullets", CAT_WEAPON, 25, USES_WEAPON | USES_AI | NEEDS_GUN, { "Pull", "Push" },
		[](Run_t &r)
		{
			TraceResult tr;
			if (Shots() && Aim(&tr))
			{
				r.p[0] = tr.vecEndPos + tr.vecPlaneNormal * 30.0f;
				r.f[0] = r.t + 1.2f;
				Vector at = r.p[0];
				G::Engine.pEfxAPI->R_Implosion(at, 190.0f, 60, 0.6f);
				SoundAt("ambience/white_noise_flash.wav", at, 0.5f);
			}

			if (r.t >= r.f[0])
				return;

			Light(92, r.p[0], 260.0f, Color(255, 255, 255), 0.05f, true);
			Light(93, r.p[0], 120.0f, Color(130, 40, 255));

			for (auto ent : Monsters(2500.0f))
			{
				const Vector to = r.p[0] - Middle(ent);
				const float dist = to.Length();
				if (IsBoss(ent) || dist > 450.0f)
					continue;

				if (ent->v.flags & FL_ONGROUND)
				{
					ent->v.flags &= ~FL_ONGROUND;
					G::Server.pfnSetOrigin(ent, ent->v.origin + Vector(0.0f, 0.0f, 2.0f));
				}
				ent->v.velocity = to.Normalize() * (r.v ? -430.0f : min(dist * 4.0f, 430.0f)) + Vector(0.0f, 0.0f, 30.0f);
			}
		} });

	add({ "lightningbullets", "Electric Bullets", CAT_WEAPON, 25, USES_WEAPON | NEEDS_GUN | IS_NICE, { "Jumps to three more", "Jumps to everyone" },
		[](Run_t &r)
		{
			TraceResult tr;
			auto hit = Hit(&tr);
			if (!hit)
				return;

			Vector from = tr.vecEndPos;
			int left = r.v ? 20 : 3;
			for (auto ent : Monsters())
			{
				const Vector to = Middle(ent);
				if (ent == hit || (to - from).Length() > 600.0f || left-- <= 0)
					continue;
				Beam(from, to, Color(130, 180, 255), 5.0f, 0.4f, 0.35f, "sprites/lgtning.spr");
				Light(94 + left % 6, to, 190.0f, Color(130, 180, 255), 0.3f);
				HurtMonster(ent, 30.0f);
				from = to;
			}
			SoundAt("debris/zap1.wav", tr.vecEndPos);
		} });
}
