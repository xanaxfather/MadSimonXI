#include "bots_internal.hpp"

#include <algorithm>
#include <cstring>

#include "chaos/events.hpp"
#include "fixes/patch.hpp"
#include "utils/ent_utils.hpp"

using namespace Bots;

//
// What a bot sees, decides and does. It is the same for players of a co-op game and
// for the allies of the story, only the bodies differ.
//

// The box around a monster says little about its body, many of them stoop. So this
// asks where a bullet would hit: the head for the good ones, or else the chest.
static Vector PointToHit(edict_t *me, edict_t *foe, const Vector &eyes, const Vector &seen, bool wants_head)
{
	const Vector middle = Middle(foe);
	Vector body = seen;
	bool has_body = false;
	for (float height : { 0.90f, 0.80f, 0.70f, 0.60f, 0.50f, 0.35f, 0.20f })
	{
		if (!wants_head && height > 0.75f)
			continue;
		const Vector at(middle.x, middle.y, foe->v.absmin.z + foe->v.size.z * height);
		TraceResult tr;
		G::Server.pfnTraceLine(eyes, eyes + (at - eyes) * 1.2f, dont_ignore_monsters, me, &tr);
		if (tr.pHit != foe)
			continue;
		if (tr.iHitgroup == 1) // The head
		{
			if (wants_head)
				return at;
		}
		if (!has_body)
		{
			body = at;
			has_body = true;
			if (!wants_head)
				break;
		}
	}
	return body;
}

// What is worth shooting at the most
static void LookForFoes(Bot_t &bot)
{
	if (Now() < bot.look_again)
		return;
	const auto &talent = TalentOf(bot);
	bot.look_again = Now() + Random(0.10f, 0.16f);

	auto ent = bot.Ent();
	auto leader = LeaderOf(bot);
	const Vector eyes = Eyes(ent);
	const auto style = StyleOf(bot);
	auto current = bot.target.Get();

	edict_t *best = nullptr;
	float best_score = 1e9f;
	Vector best_at;

	auto look = [&](edict_t *foe, bool is_ordered)
		{
			const Vector middle = Middle(foe);
			const float dist = (middle - eyes).Length();
			if (dist > (is_ordered ? 4000.0f : talent.sight))
				return;
			if (foe != current && !is_ordered && dist > 180.0f && fabsf(Difference(AnglesTo(eyes, middle).y, bot.view.y)) > talent.view)
				return;

			// Those that have not noticed anybody are left alone, unless they are close.
			const bool is_awake = Fixes::Member<edict_t *>(foe->pvPrivateData, 0x184) != nullptr;
			if (!is_awake && !is_ordered && foe != current && style != STYLE_BOLD && dist > (style == STYLE_CAREFUL ? 250.0f : 500.0f))
				return;

			float score = dist - (foe == current ? 120.0f : 0.0f) - (is_ordered ? 5000.0f : 0.0f);
			if (IsKind(foe, KIND_SAW) && foe->v.skin == 1)
				score -= 2000.0f; // Now or never
			if (leader)
				score -= max(0.0f, 300.0f - (middle - Middle(leader)).Length());
			if (talent.wits >= 2)
			{
				// First who is after a person, who hits from far away, and who is nearly dead
				if (IsPerson(Fixes::Member<edict_t *>(foe->pvPrivateData, 0x184)))
					score -= 200.0f;
				if (IsKind(foe, KIND_REACH) && dist < 900.0f)
					score -= 350.0f;
				if (foe->v.health < 40.0f)
					score -= 90.0f;
				if (dist < 160.0f)
					score -= 250.0f;
			}
			if (score >= best_score)
				return;

			const Vector head(middle.x, middle.y, foe->v.absmax.z - foe->v.size.z * 0.12f);
			Vector at = talent.head ? head : middle + Vector(0.0f, 0.0f, foe->v.size.z * 0.12f);
			if (!Sees(eyes, at, ent))
			{
				at = talent.head ? middle : head;
				if (!Sees(eyes, at, ent))
					return;
			}
			best = foe;
			best_score = score;
			best_at = at;
		};

	if (gHoldFire->value <= 0.0f || bot.ordered)
	{
		auto ordered = bot.ordered.Get();
		if (ordered && !IsFoe(ordered))
			bot.ordered = {}, ordered = nullptr;
		for (auto &&ref : Foes())
		{
			auto foe = ref.Get();
			if (!IsFoe(foe) || (foe != ordered && (gHoldFire->value > 0.0f || !MayFight(foe))))
				continue;
			if (Now() < bot.ignored_until && foe == bot.ignored.Get())
				continue;
			look(foe, foe == ordered);
		}
	}

	if (!best)
	{
		// It remembers for a moment.
		if (current && (!IsFoe(current) || Now() - bot.target_seen > 1.0f))
			bot.target = {};
		return;
	}

	bot.target_seen = Now();
	bot.aim = PointToHit(ent, best, eyes, best_at, talent.head) - Middle(best);
	if (best == current)
		return;

	bot.target.Set(best);
	bot.target_since = bot.target_hurt = Now();
	bot.target_health = best->v.health;

	// Beginners are easily scared.
	const float dist = (best_at - eyes).Length();
	if (dist < 350.0f && Random(0.0f, 1.0f) < talent.panic)
	{
		if (Random(0.0f, 1.0f) < 0.5f)
			bot.freeze_until = Now() + Random(0.5f, 1.4f);
		else
			bot.panic_until = Now() + Random(1.5f, 3.0f);
		Say(bot, SAY_PANIC, 0.6f);
	}
	else
	{
		Say(bot, SAY_SPOT, 0.35f);
	}
}

static bool IsFriendInLine(const Bot_t &bot, const Vector &from, const Vector &dir, float dist)
{
	auto check = [&](const edict_t *ent)
		{
			if (!ent || ent == bot.Ent() || !IsUp(ent))
				return false;
			const Vector to = Middle(ent) - from;
			const float along = DotProduct(to, dir);
			return along > 0.0f && along < dist && (to - dir * along).Length() < 26.0f;
		};
	for (int i = 1; i <= (*P::gGlobals)->maxClients; i++)
	{
		if (check(U::Ent::Get(i)))
			return true;
	}
	return std::any_of(gBots.begin(), gBots.end(), [&](auto &&other) { return !other->is_client && !other->is_down && check(other->Ent()); });
}

static void Turn(Bot_t &bot, const Vector &wanted, float speed)
{
	const float most = speed * Passed();
	bot.view.x = std::clamp(TurnTo(bot.view.x, wanted.x, most), -85.0f, 85.0f);
	bot.view.y = TurnTo(bot.view.y, wanted.y, most);
	bot.view.z = 0.0f;
}

static void Fight(Bot_t &bot, edict_t *foe, Command_t &command, bool can_move)
{
	auto ent = bot.Ent();
	const auto &talent = TalentOf(bot);
	const auto style = StyleOf(bot);
	const Vector eyes = Eyes(ent);

	Vector at = Middle(foe) + bot.aim;
	const float dist = (at - eyes).Length();
	if (talent.leads)
		at = at + foe->v.velocity * 0.05f;

	// The hand is never quite still. It gets better the longer it looks.
	if (Now() - bot.error_time > 0.45f)
	{
		bot.error = bot.next_error;
		const float size = talent.error / (1.0f + 0.5f * (Now() - bot.target_since));
		bot.next_error = Vector(Random(-0.6f, 0.6f) * size, Random(-1.0f, 1.0f) * size, 0.0f);
		bot.error_time = Now();
	}
	const Vector right = AnglesTo(eyes, at);
	const Vector error = bot.error + (bot.next_error - bot.error) * std::clamp((Now() - bot.error_time) / 0.45f, 0.0f, 1.0f);
	const Vector wanted = right + error;
	Turn(bot, wanted, talent.turn);

	bool reload = false, is_melee = false;
	const bool can_fire = bot.is_client ? CanFire(bot, reload, is_melee) : true;
	if (!bot.is_client)
		is_melee = IsMelee(bot);
	command.reload = reload;

	// Ignore what can not be hurt, like bosses in their scenes.
	if (foe->v.health < bot.target_health)
		bot.target_hurt = Now();
	bot.target_health = foe->v.health;
	if (Now() - bot.target_hurt > 9.0f && !is_melee)
	{
		bot.ignored.Set(foe);
		bot.ignored_until = Now() + 12.0f;
		bot.target = {};
		return;
	}

	const bool is_seen = Now() - bot.target_seen < 0.3f;
	const float off = max(fabsf(Difference(bot.view.x, wanted.x)), fabsf(Difference(bot.view.y, wanted.y)));
	const float wide = is_melee ? bot.is_client ? 12.0f : 30.0f : max(1.0f, foe->v.size.x * 0.35f / max(dist, 30.0f) * 57.3f);
	const float reach = (bot.is_client ? 42.0f : 74.0f) + foe->v.size.x * 0.5f; // The weapons of the game are short
	const bool is_blocked = !is_melee && talent.reaction < 1.0f && is_seen && IsFriendInLine(bot, eyes, (at - eyes).Normalize(), dist);
	if (!is_blocked)
		bot.blocked_since = 0.0f;
	else if (!bot.blocked_since)
		bot.blocked_since = Now();

	// It steps aside first. Where that takes too long and nobody can be hurt, it shoots all the same.
	const bool is_free = !is_blocked || (Now() - bot.blocked_since > 1.2f && gHurtPlayer->value <= 0.0f);
	if (can_fire && is_seen && is_free && foe->v.deadflag == DEAD_NO && foe->v.health > 0.0f && off < wide && Now() - bot.target_since > talent.reaction && Now() > bot.freeze_until && (!is_melee || dist < reach))
		command.attack = true;
	if (command.attack && is_melee && Now() - bot.swung_at > 0.8f)
		bot.swung_at = Now();
	if (!command.attack)
		bot.target_hurt += Passed(); // That it is not hurt says nothing then

	if (!can_move)
		return;

	Vector away = Middle(ent) - Middle(foe);
	away.z = 0.0f;
	away = away.Length() > 1.0f ? away.Normalize() : Forward(Vector(0.0f, bot.view.y + 180.0f, 0.0f));
	const Vector feet = Feet(ent);

	if (Now() < bot.freeze_until)
		return;

	const bool is_ready = bot.is_client ? can_fire : Now() >= bot.next_shot - 0.25f;
	if (FightByPlan(bot, foe, command, reach, is_ready))
		return;

	if (is_melee)
	{
		// In for the hit, and out again while the weapon is swung back
		if (dist > reach - 14.0f && (is_ready || dist > reach + 60.0f))
			WalkTo(bot, Feet(foe), 30.0f, command);
		else if (!is_ready && talent.strafe > 0.3f)
			command.move = away, command.speed = 200.0f;
		return;
	}

	bot.stuck_time = Now(); // A step aside does not have to arrive anywhere, so nobody hops in a corner
	if (is_blocked)
	{
		// Around the enemy, until nobody is in the way
		if (Now() > bot.strafe_until || bot.strafe == 0.0f)
		{
			bot.strafe_until = Now() + 1.5f;
			bot.strafe = bot.strafe != 0.0f ? bot.strafe : Random(0.0f, 1.0f) < 0.5f ? 1.0f : -1.0f;
		}
		const Vector side = Vector(-away.y, away.x, 0.0f) * bot.strafe;
		Vector end;
		if (StepTo(feet, feet + side * 32.0f, end))
			command.move = side, command.speed = 220.0f;
		else
			bot.strafe = -bot.strafe;
		return;
	}

	const float close = max(style == STYLE_BOLD ? 130.0f : style == STYLE_CAREFUL ? 330.0f : 210.0f, KeepsFrom(foe));
	if (dist < close)
	{
		command.move = away;
		command.speed = talent.wits >= 2 ? 320.0f : 240.0f;
		Vector end;
		if (!StepTo(feet, feet + away * 32.0f, end))
			command.move = Vector(-away.y, away.x, 0.0f) * bot.side;
	}
	else if (talent.strafe > 0.0f && dist < 900.0f)
	{
		if (Now() > bot.strafe_until)
		{
			bot.strafe_until = Now() + Random(0.5f, 1.3f);
			bot.strafe = Random(0.0f, 1.0f) < talent.strafe ? Random(0.0f, 1.0f) < 0.5f ? 1.0f : -1.0f : 0.0f;
		}
		if (bot.strafe != 0.0f)
		{
			const Vector side = Vector(-away.y, away.x, 0.0f) * bot.strafe;
			Vector end;
			if (StepTo(feet, feet + side * 32.0f, end))
				command.move = side, command.speed = talent.wits >= 3 ? 230.0f : 150.0f;
			else
				bot.strafe = -bot.strafe;
		}
	}
}

// Somebody who lies on the ground
static edict_t *FindPatient(Bot_t &bot)
{
	if (!bot.is_client || gRevive->value <= 0.0f || Now() < bot.patient_wait)
		return nullptr;
	auto ent = bot.Ent();
	auto best = bot.patient.Get();
	if (best && !IsUp(best) && best->v.fuser4 == 0.0f && best->v.fuser3 != 3.0f) // 3 is getting up
		return best;

	best = nullptr;
	float best_dist = 2500.0f;
	for (int i = 1; i <= (*P::gGlobals)->maxClients; i++)
	{
		auto other = U::Ent::Get(i);
		if (!other || other == ent || !other->pvPrivateData || !(other->v.flags & FL_CLIENT) || IsUp(other) || other->v.fuser4 != 0.0f || other->v.fuser3 == 3.0f)
			continue;
		const float dist = (Middle(other) - Middle(ent)).Length();
		// One helper is enough.
		const bool is_taken = std::any_of(gBots.begin(), gBots.end(), [&](auto &&b) { return b.get() != &bot && IsBotUp(*b) && b->patient.Get() == other; });
		if (!is_taken && dist < best_dist)
		{
			best = other;
			best_dist = dist;
		}
	}
	if (best)
	{
		bot.patient.Set(best);
		bot.patient_since = Now();
		bot.is_reviving = false;
	}
	return best;
}

static bool Revive(Bot_t &bot, Command_t &command)
{
	auto patient = FindPatient(bot);
	if (!patient)
	{
		if (bot.is_reviving)
			Say(bot, SAY_HELPING, 0.3f);
		bot.patient = {};
		bot.is_reviving = false;
		return false;
	}
	auto ent = bot.Ent();
	const float dist = (Middle(patient) - Middle(ent)).Length();
	auto foe = bot.target.Get();
	if (!bot.is_reviving && foe && (Middle(foe) - Middle(ent)).Length() < 280.0f)
		return false; // First things first
	if (Now() - bot.patient_since > 30.0f)
	{
		bot.patient = {};
		bot.patient_wait = Now() + 6.0f;
		bot.is_reviving = false;
		return false;
	}

	if (dist > 56.0f && !bot.is_reviving)
	{
		WalkTo(bot, Feet(patient), 20.0f, command);
		Turn(bot, AnglesTo(Eyes(ent), Eyes(ent) + command.move * 100.0f), 360.0f);
		return true;
	}

	command = {};
	command.use = true;
	Turn(bot, AnglesTo(Eyes(ent), Middle(patient)), 720.0f);
	if (!bot.is_reviving)
	{
		bot.is_reviving = true;
		bot.use_since = Now();
		bot.patient_since = Now() - 10.0f;
	}
	else if (Now() - bot.use_since > 0.15f && Now() - bot.use_since < 1.0f && ent->v.fuser3 != 2.0f && (patient->v.flags & FL_ONGROUND))
	{
		bot.use_since = Now() - 1.0f;
		G::EntityInterface.pfnUse(patient, ent);
	}
	else if (Now() - bot.use_since > 3.0f && ent->v.fuser3 != 2.0f)
	{
		bot.use_since = Now(); // It did not work, once more
	}
	return true;
}

// A shot of morphine for Simon
static bool Medic(Bot_t &bot, Command_t &command)
{
	if (bot.is_client || gMedic->value <= 0.0f || Now() < bot.medic_at)
		return false;
	auto leader = LeaderOf(bot);
	if (!leader || !IsUp(leader) || leader->v.health > 35.0f || bot.target)
		return false;
	Turn(bot, AnglesTo(Eyes(bot.Ent()), Middle(leader)), 360.0f);
	if ((Middle(leader) - Middle(bot.Ent())).Length() > 72.0f)
	{
		WalkTo(bot, Feet(leader), 50.0f, command);
		return true;
	}
	bot.medic_at = Now() + 90.0f;
	leader->v.health = min(leader->v.health + 40.0f, max(leader->v.max_health, 100.0f));
	G::Server.pfnEmitSound(leader, CHAN_ITEM, "player/police/MorphineInjection/Morphine1.wav", 1.0f, ATTN_NORM, 0, 100);
	Say(bot, SAY_MEDIC);
	return true;
}

// Ammo, guns and morphine
static bool Wants(const Bot_t &bot, const edict_t *item)
{
	const char *name = U::Ent::Str(item->v.classname);
	if (item->v.owner || !item->v.model || (item->v.effects & EF_NODRAW) || item->v.solid == SOLID_NOT)
		return false;
	if (!strncmp(name, "ammo_", 5))
		return NeedsAmmo(bot, name);
	if (!strcmp(name, "weapon_syringe"))
		return !(bot.Ent()->v.weapons & (1 << 8));
	static const std::pair<const char *, int> c_guns[] = { { "weapon_glock", 3 }, { "weapon_shotgun", 4 }, { "weapon_p345", 7 }, { "weapon_m16", 9 }, { "weapon_rifle", 11 },
		{ "weapon_vp70", 19 }, { "weapon_revolver", 21 }, { "weapon_g43", 26 }, { "weapon_tmp", 14 } };
	return std::any_of(std::begin(c_guns), std::end(c_guns), [&](auto &&gun) { return !strcmp(name, gun.first) && !(bot.Ent()->v.weapons & (1 << gun.second)); });
}

static bool Loot(Bot_t &bot, Command_t &command)
{
	const int mode = static_cast<int>(gLoot->value);
	if (!bot.is_client || mode <= 0 || bot.target)
		return false;

	auto ent = bot.Ent();
	auto is_left = [&](const edict_t *item)
		{
			for (int i = 0; i < 4; i++)
			{
				if (Now() < bot.left_until[i] && bot.left_item[i].Get() == item)
					return true;
			}
			return false;
		};

	auto item = bot.item.Get();
	if (item && !Wants(bot, item))
		item = nullptr;
	if (!item && Now() > bot.item_look)
	{
		bot.item_look = Now() + 0.8f;
		auto leader = LeaderOf(bot);
		float best = 500.0f;
		for (int i = (*P::gGlobals)->maxClients + 1; i < U::Ent::Count(); i++)
		{
			auto other = U::Ent::Get(i);
			if (!other || !other->pvPrivateData || !Wants(bot, other) || is_left(other))
				continue;
			const float dist = (other->v.origin - Middle(ent)).Length();
			if (dist > best || (leader && (other->v.origin - Middle(leader)).Length() > 700.0f))
				continue;
			// What the players have not taken, they leave behind.
			if (mode == 1 && leader && (other->v.origin - Middle(leader)).Length() < 350.0f)
				continue;
			if (!Sees(Eyes(ent), other->v.origin + Vector(0.0f, 0.0f, 6.0f), ent))
				continue;
			item = other;
			best = dist;
		}
		bot.item.Set(item);
		bot.item_since = Now();
	}
	if (!item)
	{
		bot.item = {};
		return false;
	}

	const Vector way = item->v.origin - Middle(ent);
	bool is_tried = false;
	if (Vector(way.x, way.y, 0.0f).Length() < 48.0f && fabsf(way.z) < 70.0f)
	{
		// Once. With full pockets each try only makes a noise.
		U::Ent::PickUp(item, ent);
		is_tried = true;
	}
	else
	{
		WalkTo(bot, item->v.origin, 30.0f, command);
		Turn(bot, AnglesTo(Eyes(ent), item->v.origin), 300.0f);
	}
	if (is_tried || Now() - bot.item_since > 6.0f)
	{
		const auto oldest = std::min_element(std::begin(bot.left_until), std::end(bot.left_until)) - std::begin(bot.left_until);
		bot.left_item[oldest].Set(item);
		bot.left_until[oldest] = Now() + 120.0f;
		bot.item = {};
	}
	return true;
}

static void LookAround(Bot_t &bot, const Command_t &command)
{
	auto ent = bot.Ent();
	const auto &talent = TalentOf(bot);
	if (command.speed > 60.0f && command.move.Length() > 0.1f)
	{
		const Vector way = AnglesTo(G::ZeroVec, command.move);
		// In the air the eyes go along to the side it pulls to, like those of somebody with a mouse
		Turn(bot, Vector(command.climb != 0.0f ? -60.0f * command.climb : 4.0f, way.y + (command.hop ? bot.hop_side * 14.0f : 0.0f), 0.0f), 300.0f);
		bot.idle_until = 0.0f;
		return;
	}

	if (Now() > bot.idle_until)
	{
		bot.idle_until = Now() + Random(1.5f, 5.0f);
		auto leader = LeaderOf(bot);
		const float chance = Random(0.0f, 1.0f);
		if (leader && chance < 0.35f)
			bot.idle_view = AnglesTo(Eyes(ent), Eyes(leader));
		else if (leader && chance < 0.6f)
			bot.idle_view = Vector(0.0f, leader->v.v_angle.y, 0.0f); // Where he looks
		else if (leader && chance < 0.8f && talent.tidy)
			bot.idle_view = Vector(0.0f, leader->v.v_angle.y + 180.0f + Random(-30.0f, 30.0f), 0.0f); // His back
		else
			bot.idle_view = Vector(Random(-10.0f, 12.0f), Random(0.0f, 360.0f), 0.0f);
		Say(bot, talent.panic > 0.3f ? SAY_NOOB : SAY_IDLE, 0.03f);
	}
	Turn(bot, bot.idle_view, 140.0f);
}

// Never inside somebody, as at the start of a map with a single place
static void KeepApart(Bot_t &bot, const edict_t *leader, Command_t &command)
{
	if (command.speed > 60.0f || command.climb != 0.0f)
		return;
	auto ent = bot.Ent();
	const auto stands_on = [&](const edict_t *body)
	{
		const Vector over = Middle(ent) - Middle(body);
		return over.z > 30.0f && over.z < 90.0f && Vector(over.x, over.y, 0.0f).Length() < 34.0f;
	};
	const edict_t *other = leader && ((Middle(leader) - Middle(ent)).Length() < 44.0f || stands_on(leader)) ? leader : nullptr;
	for (auto &&partner : gBots)
	{
		// One of the two stays.
		auto body = partner.get() != &bot ? partner->Ent() : nullptr;
		if (body && IsBotUp(*partner) && ((partner->id < bot.id && (Middle(body) - Middle(ent)).Length() < 44.0f) || stands_on(body)))
			other = body;
	}
	if (!other)
		return;

	Vector away = Middle(ent) - Middle(other);
	const float yaw = Vector(away.x, away.y, 0.0f).Length() > 4.0f ? AnglesTo(G::ZeroVec, away).y : other->v.v_angle.y + 180.0f + bot.id * 80.0f;
	for (int i = 0; i < 8; i++)
	{
		const Vector way = Forward(Vector(0.0f, yaw + (i % 2 ? i + 1 : -i) * 22.5f, 0.0f));
		Vector end;
		if (!StepTo(Feet(ent), Feet(ent) + way * 40.0f, end))
			continue;
		command.move = way;
		command.speed = 160.0f;
		return;
	}
}

static void Decide(Bot_t &bot, edict_t *leader, Command_t &command)
{
	auto ent = bot.Ent();
	const auto &talent = TalentOf(bot);
	const auto style = StyleOf(bot);

	LookForFoes(bot);
	auto foe = bot.target.Get();
	bot.is_client ? TendWeapons(bot, foe) : TendHands(bot, foe);

	if (!bot.is_reviving && RunAway(bot, leader, command))
		return LookAround(bot, command);
	if (Revive(bot, command) || Heal(bot, command))
		return;

	const float distance = std::clamp(gDistance->value, 50.0f, 600.0f) * (style == STYLE_CAREFUL ? 0.8f : 1.0f);
	const float from_leader = leader ? (Middle(leader) - Middle(ent)).Length() : 0.0f;

	// In a fight they do not run too far away.
	const float leash = distance + (style == STYLE_BOLD ? 900.0f : style == STYLE_CAREFUL ? 300.0f : 550.0f);
	const bool must_stay = bot.order == ORDER_WAIT;
	const bool must_come = !must_stay && !bot.is_ashore && leader && from_leader > leash;

	if (foe)
	{
		Fight(bot, foe, command, !must_stay && !must_come && Now() > bot.panic_until);
		if (Now() < bot.panic_until && leader && !must_stay)
		{
			// Back to somebody who knows what to do
			command.attack = command.attack && Random(0.0f, 1.0f) < 0.3f;
			Follow(bot, leader, 60.0f, command);
			command.speed = 320.0f;
		}
		else if (must_come)
		{
			Follow(bot, leader, distance, command);
		}
		else if (must_stay)
		{
			WalkTo(bot, bot.place, 40.0f, command);
		}
		return;
	}

	// The good ones do not go around with an empty gun.
	if (Now() - bot.target_seen > 1.5f && Now() > bot.reload_at && (bot.is_client ? NeedsReload(bot) : Loaded(bot) < (talent.tidy ? 0.7f : 0.01f)))
	{
		command.reload = true;
		bot.reload_at = Now() + 5.0f;
	}

	if (must_stay)
	{
		// Those who were sent to the same place share it.
		WalkTo(bot, bot.place, 28.0f + 24.0f * gBots.size(), command);
		KeepApart(bot, leader, command);
		LookAround(bot, command);
		return;
	}
	if (bot.is_ashore)
	{
		KeepApart(bot, nullptr, command);
		LookAround(bot, command);
		return;
	}
	if (Medic(bot, command) || Share(bot, command) || Loot(bot, command) || !leader)
		return;
	if (Fetch(bot, leader, command))
		return LookAround(bot, command);

	Follow(bot, leader, distance, command);
	if (from_leader > max(distance * 1.7f, 230.0f))
		Hurry(bot, command);

	// Out of the way of somebody who wants through
	if (from_leader < 60.0f && command.speed < 60.0f && leader->v.velocity.Length() > 40.0f)
	{
		Vector way = Middle(ent) - Middle(leader);
		way.z = 0.0f;
		const Vector dir = leader->v.velocity.Normalize();
		if (DotProduct(way, dir) > 0.0f)
		{
			const float side = way.x * -dir.y + way.y * dir.x > 0.0f ? 1.0f : -1.0f;
			command.move = Vector(-dir.y, dir.x, 0.0f) * side;
			command.speed = 200.0f;
		}
	}
	KeepApart(bot, leader, command);
	command.duck |= (leader->v.flags & FL_DUCKING) && from_leader < 250.0f && command.climb == 0.0f;
	LookAround(bot, command);
}

void Bots::Think(Bot_t &bot, Command_t &command)
{
	auto leader = LeaderOf(bot);
	Decide(bot, leader, command);
	if (!bot.is_reviving)
		UseTricks(bot, leader, command);
}
