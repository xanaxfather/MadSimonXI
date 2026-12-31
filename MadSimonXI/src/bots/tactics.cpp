#include "bots_internal.hpp"

#include <algorithm>
#include <cstring>

#include "chaos/events.hpp"
#include "fixes/patch.hpp"
#include "utils/ent_utils.hpp"

using namespace Bots;

//
// What they know about the enemies of this game, and the tricks that players use.
// How much of it a bot knows are its wits, from 0 for noobs to 4.
//

using Fixes::Member;

struct Kind_t
{
	const char *name;
	unsigned flags;
	float keep; // Closer than this is too close
};

static constexpr Kind_t c_kinds[] = {
	{ "monster_sawrunner", KIND_CHASER | KIND_ANNOYING, 900.0f },
	{ "monster_sawcrazy", KIND_DEADLY | KIND_ANNOYING, 480.0f },
	{ "monster_bosschainsaw", KIND_SAW, 260.0f },
	{ "monster_sewerboss", KIND_SHOCK, 260.0f },
	{ "monster_roofboss", KIND_FAR, 0.0f },
	{ "roofboss_head", KIND_FAR, 0.0f },
	{ "monster_doctorboss", KIND_FAR, 400.0f },
	{ "monster_taller", KIND_FAR | KIND_ANNOYING | KIND_REACH, 420.0f },
	{ "monster_stranger", KIND_FAR | KIND_ANNOYING, 500.0f },
	{ "monster_spitter", KIND_FAR, 0.0f },
	{ "monster_watro", KIND_FAR | KIND_ROOTED, 250.0f },
	{ "monster_nerd", KIND_FAR | KIND_FLYER, 0.0f },
	{ "monster_suicider", KIND_SUICIDER, 0.0f },
	{ "monster_crazybitch", KIND_WEAK | KIND_ANNOYING, 0.0f }, // The drowned only takes over who holds a gun
	{ "monster_baby", KIND_WEAK, 0.0f },
	{ "monster_child", KIND_WEAK, 0.0f },
	{ "monster_crab", KIND_WEAK, 0.0f },
	{ "monster_krypande", KIND_SLOW, 0.0f },
	{ "monster_slower", KIND_SLOW, 0.0f },
	{ "monster_slower3", KIND_SLOW, 0.0f },
	{ "monster_slowerstuck", KIND_SLOW, 0.0f },
	{ "monster_faceless", KIND_SLOW, 0.0f },
	{ "monster_facelessv", KIND_SLOW, 0.0f },
	{ "monster_zombie", KIND_SLOW, 0.0f },
};

static const Kind_t &KindOf(const edict_t *ent)
{
	static constexpr Kind_t c_common = { "", 0, 0.0f };
	const char *name = U::Ent::Str(ent->v.classname);
	const auto it = std::find_if(std::begin(c_kinds), std::end(c_kinds), [=](auto &&kind) { return !strcmp(kind.name, name); });
	return it != std::end(c_kinds) ? *it : c_common;
}

bool Bots::IsKind(const edict_t *ent, unsigned flags) { return ent && (KindOf(ent).flags & flags); }

// Everybody who is alive, looked up once for all bots
static std::vector<Ref_t> gFoes;
static float gFoesAt;

const std::vector<Ref_t> &Bots::Foes() { return gFoes; }

static void FindFoes()
{
	if (Now() < gFoesAt)
		return;
	gFoesAt = Now() + 0.1f;
	gFoes.clear();
	for (int i = (*P::gGlobals)->maxClients + 1; i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);
		if (IsFoe(ent))
			gFoes.emplace_back().Set(ent);
	}
}

edict_t *Bots::EnemyOf(const edict_t *monster) { return Member<edict_t *>(monster->pvPrivateData, 0x184); }

static float Flat(const Vector &a, const Vector &b) { return Vector(a.x - b.x, a.y - b.y, 0.0f).Length(); }

static Vector Direction(const Vector &from, const Vector &to)
{
	const Vector way(to.x - from.x, to.y - from.y, 0.0f);
	const float size = way.Length();
	return size > 1.0f ? way / size : Vector(0.0f, 0.0f, 0.0f);
}

static edict_t *Nearest(const Bot_t &bot, unsigned flags, float &dist)
{
	edict_t *best = nullptr;
	for (auto &&ref : gFoes)
	{
		auto foe = ref.Get();
		if (!IsKind(foe, flags))
			continue;
		const float its = (Middle(foe) - Middle(bot.Ent())).Length();
		if (its < dist && (EnemyOf(foe) || its < 300.0f))
		{
			best = foe;
			dist = its;
		}
	}
	return best;
}

// The numbers of the activities are the ones of the models.
static int ActivityOf(const edict_t *ent)
{
	auto header = static_cast<const studiohdr_t *>(G::Server.pfnGetModelPtr(const_cast<edict_t *>(ent)));
	if (!header || ent->v.sequence < 0 || ent->v.sequence >= header->numseq)
		return 0;
	return reinterpret_cast<const mstudioseqdesc_t *>(reinterpret_cast<const BYTE *>(header) + header->seqindex)[ent->v.sequence].activity;
}

static bool IsSwinging(const edict_t *foe)
{
	constexpr int MeleeAttack1 = 30, MeleeAttack2 = 31;
	const int activity = ActivityOf(foe);
	return activity == MeleeAttack1 || activity == MeleeAttack2;
}

// Ways out

// Away from somebody, where there is room, and towards what it wants if possible
static Vector WayOut(Bot_t &bot, const Vector &from, const Vector &wish)
{
	if (Now() < bot.way_until)
		return bot.way_out;
	bot.way_until = Now() + 0.2f;

	const Vector feet = Feet(bot.Ent());
	const float dist = Flat(feet, from);
	Vector best(0.0f, 0.0f, 0.0f);
	float best_score = -10.0f;
	for (int i = 0; i < 12; i++)
	{
		// How far it gets from him that way counts most, so it does not run into a corner.
		const Vector dir = Forward(Vector(0.0f, i * 30.0f, 0.0f));
		Vector end = feet;
		int steps = 0;
		while (steps < 6 && StepTo(end, end + dir * 32.0f, end))
			steps++;
		if (!steps)
			continue;
		const float passing = Flat(feet + dir * min(dist, steps * 32.0f) * 0.5f, from); // Not past him
		const float score = (Flat(end, from) - dist) / 100.0f + (passing < min(dist, 90.0f) ? -1.5f : 0.0f) + steps * 0.1f + 0.5f * DotProduct(dir, wish) + 0.2f * DotProduct(dir, bot.way_out);
		if (score > best_score)
		{
			best = dir;
			best_score = score;
		}
	}
	return bot.way_out = best;
}

void Bots::Escape(Bot_t &bot, const Vector &from, const Vector &wish, Command_t &command)
{
	const Vector dir = WayOut(bot, from, wish);
	if (dir.Length() < 0.1f)
		return;
	command.move = dir;
	command.speed = 330.0f;
	command.climb = 0.0f;
}

void Bots::Escape(Bot_t &bot, const edict_t *from, const Vector &wish, Command_t &command) { Escape(bot, Middle(from), wish, command); }

// Running, and what is faster than that: the leap of the game, kept up by jumping
void Bots::Hurry(Bot_t &bot, Command_t &command)
{
	const int wits = TalentOf(bot).wits;
	if (wits < 1 || command.speed < 200.0f || command.climb != 0.0f || command.duck)
		return;
	command.sprint = true;
	if (wits < 2 || command.careful || bot.Ent()->v.waterlevel > 0)
		return;
	const Vector &speed = bot.is_client ? bot.Ent()->v.velocity : bot.speed;
	const float fast = Vector(speed.x, speed.y, 0.0f).Length();
	if (Now() > bot.clear_check)
	{
		bot.clear_check = Now() + 0.15f;
		const Vector feet = Feet(bot.Ent());
		TraceResult tr;
		G::Server.pfnTraceLine(feet + Vector(0.0f, 0.0f, 40.0f), feet + Vector(0.0f, 0.0f, 124.0f), ignore_monsters, bot.Ent(), &tr);
		bot.is_clear = tr.flFraction >= 1.0f && CanWalk(feet, feet + command.move * max(220.0f, fast * 0.8f)); // Not in low rooms
	}
	if (!bot.is_clear)
		return;
	// The leap is only the start. From then on each landing is the next jump, and the speed is
	// made in the air, by pulling to the side. See Move() and MoveCompanion().
	// Only from a run: against a wall they went up and down on the spot.
	if (wits >= 3 && Now() > bot.leap_at && fast > 150.0f && fast < 330.0f)
		command.leap = command.move;
	command.hop = command.leap.Length() > 0.1f || fast > 190.0f;
	command.jump |= command.hop;
}

// Out of reach while somebody swings at it
// Where the blow of a Watro lands: it hits everybody within 128 units of it who stands on the ground.
static Vector BlowOf(const edict_t *foe)
{
	return foe->v.origin + Forward(Vector(0.0f, foe->v.angles.y, 0.0f)) * 100.0f;
}

static void DodgeSwing(Bot_t &bot, Command_t &command)
{
	static constexpr float c_chances[] = { 0.0f, 0.25f, 0.55f, 0.9f, 1.0f };
	auto ent = bot.Ent();
	if (Now() < bot.leap_at || Now() < bot.swing || command.climb != 0.0f)
		return;
	for (auto &&ref : gFoes)
	{
		auto foe = ref.Get();
		if (!foe)
			continue;
		if (IsKind(foe, KIND_ROOTED))
		{
			const float left = foe->v.fuser1 - 0.55f - Now();
			if (left < 0.0f || left > 0.25f || !(ent->v.flags & FL_ONGROUND) || (BlowOf(foe) - Middle(ent)).Length() > 165.0f)
				continue;
			bot.swing = Now() + 0.6f;
			if (Random(0.0f, 1.0f) > c_chances[TalentOf(bot).wits])
				continue;
			bot.jump_until = Now() + 0.1f;
			command.jump = true;
			return;
		}
		const Vector to = Direction(Middle(foe), Middle(ent));
		if (Flat(Middle(foe), Middle(ent)) > 100.0f + foe->v.size.x * 0.5f || fabsf(Middle(foe).z - Middle(ent).z) > 80.0f
			|| DotProduct(Forward(Vector(0.0f, foe->v.angles.y, 0.0f)), to) < 0.5f || !IsSwinging(foe))
			continue;
		bot.swing = Now() + 0.8f; // One try for each blow
		if (Random(0.0f, 1.0f) > c_chances[TalentOf(bot).wits])
			continue;
		bot.way_until = 0.0f;
		command.leap = WayOut(bot, Middle(foe), command.move * 0.3f);
		return;
	}
}

// The generator of the Mace: whoever stands in the water when it goes off is hurt.

static std::vector<std::pair<Ref_t, int>> gTimers; // And which of their targets it is
static float gTimersAt, gShockAt;

static void LookForShock()
{
	if (Now() > gTimersAt)
	{
		gTimersAt = Now() + 2.0f;
		gTimers.clear();
		auto next = [](edict_t *after, const char *name) { auto ent = G::Server.pfnFindEntityByString(after, "classname", name); return ent && U::Ent::IndexOf(ent) > 0 ? ent : nullptr; };
		for (auto cracker = next(nullptr, "cof_cracker"); cracker; cracker = next(cracker, "cof_cracker"))
		{
			for (auto timer = next(nullptr, "multi_manager"); timer; timer = next(timer, "multi_manager"))
			{
				for (int i = 0; timer->pvPrivateData && i < min(Member<int>(timer->pvPrivateData, 0xE0), 16); i++)
				{
					if (cracker->v.targetname && !strcmp(U::Ent::Str(Member<string_t>(timer->pvPrivateData, 0xEC + i * 4)), U::Ent::Str(cracker->v.targetname)))
						gTimers.emplace_back().first.Set(timer), gTimers.back().second = i;
				}
			}
		}
	}

	gShockAt = 0.0f;
	for (auto &&[ref, target] : gTimers)
	{
		auto timer = ref.Get();
		if (!timer || timer->v.nextthink <= 0.0f)
			continue;
		const float at = Member<float>(timer->pvPrivateData, 0xE8) + Member<float>(timer->pvPrivateData, 0x12C + target * 4);
		if (at > Now() && at < Now() + 20.0f && (!gShockAt || at < gShockAt))
			gShockAt = at;
	}
}

static void DodgeShock(Bot_t &bot, Command_t &command)
{
	static constexpr float c_errors[] = { 0.0f, 0.5f, 0.2f, 0.07f, 0.0f };
	const int wits = TalentOf(bot).wits;
	if (!gShockAt || !wits)
		return;
	if (fabsf(bot.shock - gShockAt) > 0.05f)
	{
		bot.shock = gShockAt;
		bot.shock_jump = gShockAt - 0.25f + Random(-c_errors[wits], c_errors[wits]);
	}
	// No other jump shortly before, or it comes down at the wrong moment.
	command.jump = Now() >= bot.shock_jump;
	command.duck = false;
	command.leap = Vector(0.0f, 0.0f, 0.0f);
}

// Who is fought with what

static int CloseTo(const Vector &at, float range)
{
	return static_cast<int>(std::count_if(gFoes.begin(), gFoes.end(), [&](auto &&ref) { auto foe = ref.Get(); return foe && (Middle(foe) - at).Length() < range; }));
}

bool Bots::PrefersMelee(const Bot_t &bot, const edict_t *foe)
{
	const int wits = TalentOf(bot).wits;
	const unsigned flags = KindOf(foe).flags;
	if (!wits || (flags & (KIND_FAR | KIND_SUICIDER | KIND_SHOCK)))
		return false;
	if (flags & (KIND_SAW | KIND_WEAK))
		return true;
	const float health = bot.is_client ? bot.Ent()->v.health : bot.health;
	// A bullet is better than a bruise, as long as there are some
	return (flags & KIND_SLOW) && wits >= 2 && !HasBullets(bot) && health > 45.0f && (Middle(foe) - Middle(bot.Ent())).Length() < 420.0f && CloseTo(Middle(foe), 300.0f) < 2;
}

bool Bots::NeedsTwoGuns(const Bot_t &bot, const edict_t *foe)
{
	return TalentOf(bot).wits >= 2 && (foe->v.health > 130.0f || CloseTo(Middle(bot.Ent()), 700.0f) > 1);
}

// The saw is only hurt from behind while it lies there. Until then every blow brings
// it closer to that, and one of its own is the end.
static void FightSaw(Bot_t &bot, edict_t *foe, Command_t &command, float reach, bool is_ready)
{
	auto ent = bot.Ent();
	const Vector facing = Forward(Vector(0.0f, foe->v.angles.y, 0.0f)), to = Direction(Middle(foe), Middle(ent));
	const float front = DotProduct(facing, to), dist = Flat(Middle(foe), Middle(ent));

	if (foe->v.skin == 1)
	{
		// All at its back, side by side
		const Vector side = Vector(-facing.y, facing.x, 0.0f);
		const Vector back = Feet(foe) - facing * 40.0f + side * ((bot.id % 3 - 1) * 26.0f);
		command.attack &= front < -0.1f;
		if (front > -0.3f && dist < 90.0f)
		{
			const float turn = DotProduct(to, side) >= 0.0f ? 1.0f : -1.0f;
			command.move = (Vector(-to.y, to.x, 0.0f) * turn + to * (dist < 50.0f ? 0.5f : 0.0f)).Normalize();
			command.speed = 320.0f;
		}
		else if (dist > reach - 14.0f || front > -0.3f)
		{
			WalkTo(bot, back, 14.0f, command);
			if (dist > 200.0f)
				Hurry(bot, command);
		}
		return;
	}

	const bool is_after_me = EnemyOf(foe) == ent, is_behind = front < 0.3f;
	if (is_ready && (is_behind || (!is_after_me && !IsSwinging(foe))))
	{
		if (dist > reach - 14.0f)
			WalkTo(bot, Feet(foe), 24.0f, command);
		return;
	}
	if (is_ready && !is_after_me)
	{
		// It swings at somebody else: around it, outside of its reach
		const Vector side = Vector(-facing.y, facing.x, 0.0f) * (DotProduct(to, Vector(-facing.y, facing.x, 0.0f)) >= 0.0f ? 1.0f : -1.0f);
		if (WalkTo(bot, Feet(foe) + (front > 0.8f ? side : side * 0.7f - facing * 0.7f) * 150.0f, 20.0f, command))
			return;
	}
	if (dist < KindOf(foe).keep)
	{
		Escape(bot, foe, Vector(-to.y, to.x, 0.0f) * bot.side * 0.5f, command);
		Hurry(bot, command);
		// The blow has landed, away from here
		if (dist < 130.0f && Now() > bot.leap_at && Now() - bot.swung_at > 0.35f && TalentOf(bot).wits >= 2)
			command.leap = command.move;
	}
}

// Somebody with a gun for himself: he uses it when anybody stands in front of him.
static bool RushSuicider(Bot_t &bot, edict_t *foe, Command_t &command)
{
	const int wits = TalentOf(bot).wits;
	const float health = bot.is_client ? bot.Ent()->v.health : bot.health;
	const float dist = (Middle(foe) - Middle(bot.Ent())).Length();
	const bool is_dry = !HasBullets(bot);
	if (!(wits >= 3 && health > 40.0f && dist < 500.0f) && !(wits >= 1 && is_dry))
		return false;
	// A player has to be the one he has seen. And if it takes too long, it does not work here.
	if ((bot.is_client && EnemyOf(foe) != bot.Ent()) || Now() - bot.target_since > 8.0f)
		return false;
	WalkTo(bot, Feet(foe), 24.0f, command);
	if (dist > 160.0f)
		Hurry(bot, command);
	else
		command.sprint = true;
	command.attack &= dist > 200.0f;
	return true;
}

bool Bots::FightByPlan(Bot_t &bot, edict_t *foe, Command_t &command, float reach, bool is_ready)
{
	const unsigned flags = KindOf(foe).flags;
	if ((flags & KIND_SAW) && TalentOf(bot).wits)
		return FightSaw(bot, foe, command, reach, is_ready), true;
	if (flags & KIND_ROOTED)
		return true; // From where they are. LeaveReach() moves them when that is too close.
	return (flags & KIND_SUICIDER) && RushSuicider(bot, foe, command);
}

float Bots::KeepsFrom(const edict_t *foe) { return KindOf(foe).keep; }

// The one that hunts with the saw takes a hundred bullets. They run with the player, unless they can win.
bool Bots::RunAway(Bot_t &bot, edict_t *leader, Command_t &command)
{
	float dist = 900.0f;
	auto hunter = Nearest(bot, KIND_CHASER, dist);
	if (!hunter || MayFight(hunter))
		return false;
	auto ent = bot.Ent();
	if (leader && bot.order == ORDER_FOLLOW)
		Follow(bot, leader, 80.0f, command);
	const Vector to = Direction(Middle(ent), Middle(hunter));
	const bool is_wrong_way = command.speed > 50.0f ? DotProduct(command.move, to) > 0.3f && dist < 500.0f : dist < 380.0f;
	if (is_wrong_way)
		Escape(bot, hunter, leader ? Direction(Middle(ent), Middle(leader)) : G::ZeroVec, command);
	if (command.speed < 50.0f)
		return false; // Far enough for now
	command.speed = 330.0f;
	Hurry(bot, command);
	return true;
}

// Nobody stops where a Watro strikes, whatever they do there. Dodging alone is no way to fight it:
// it strikes every second, and whoever jumps can neither shoot nor load for almost as long.
static void LeaveReach(Bot_t &bot, edict_t *leader, Command_t &command)
{
	const Vector here = Middle(bot.Ent());
	const bool is_passing = command.speed > 200.0f && leader && (Middle(leader) - here).Length() > 400.0f;
	if (!TalentOf(bot).wits || command.climb != 0.0f || is_passing)
		return;
	float dist = 180.0f;
	Vector from;
	for (auto &&ref : gFoes)
	{
		auto foe = ref.Get();
		if (!foe || !IsKind(foe, KIND_ROOTED) || Flat(BlowOf(foe), here) >= dist)
			continue;
		from = BlowOf(foe);
		dist = Flat(from, here);
	}
	if (dist < 180.0f && (command.speed < 50.0f || DotProduct(command.move, Direction(here, from)) > -0.3f))
		Escape(bot, from, leader ? Direction(here, Middle(leader)) : G::ZeroVec, command);
}

void Bots::UseTricks(Bot_t &bot, edict_t *leader, Command_t &command)
{
	LeaveReach(bot, leader, command);
	// Around those that are better left alone, whatever else it does
	float dist = 480.0f;
	// The one who helps goes closer: somebody else is being hunted.
	const float room = bot.is_helping ? 230.0f : 480.0f;
	if (auto foe = IsBait(bot) ? nullptr : Nearest(bot, KIND_DEADLY | KIND_SHOCK | KIND_CHASER, dist); foe && dist < min(KindOf(foe).keep, room) && command.climb == 0.0f)
	{
		const Vector to = Direction(Middle(bot.Ent()), Middle(foe));
		if (command.speed < 50.0f || DotProduct(command.move, to) > -0.3f)
			Escape(bot, foe, command.speed > 50.0f ? command.move : leader ? Direction(Middle(bot.Ent()), Middle(leader)) : G::ZeroVec, command);
		if (dist < 280.0f)
			Hurry(bot, command);
	}
	// Two blows of the long arms are the end. Whatever it does, it gets out of there first, and shoots
	// on the way.
	else if (float arms = 260.0f; auto tall = TalentOf(bot).wits && command.climb == 0.0f ? Nearest(bot, KIND_REACH, arms) : nullptr)
	{
		const Vector to = Direction(Middle(bot.Ent()), Middle(tall));
		if (command.speed < 200.0f || DotProduct(command.move, to) > -0.3f)
			Escape(bot, tall, leader ? Direction(Middle(bot.Ent()), Middle(leader)) : G::ZeroVec, command);
		command.duck = command.use = false;
		if (arms < 190.0f)
			Hurry(bot, command);
	}
	DodgeSwing(bot, command);
	DodgeShock(bot, command);
}

void Bots::LookAtDangers()
{
	FindFoes();
	LookForShock();
	PlanRescue();
}

void Bots::ForgetDangers()
{
	ForgetRescue();
	gFoes.clear();
	gTimers.clear();
	gFoesAt = gTimersAt = gShockAt = 0.0f;
}

// Enemies that only know players

bool Bots::AreSpared(const edict_t *monster, const edict_t *target)
{
	if (gBots.empty() || !BotOf(target))
		return false;
	if (IsBait(*BotOf(target)))
		return false; // It wants to be hunted, or nobody could help the player
	const int mode = static_cast<int>(gHunted->value);
	unsigned spared = mode > 1 ? KIND_ANNOYING : 0;
	if (gRunnerHunts->value <= 0.0f)
		spared |= KIND_CHASER;
	if (gCrazyHunts->value <= 0.0f)
		spared |= KIND_DEADLY;
	return mode <= 0 || (spared && IsKind(monster, spared));
}

// The saw takes everybody it hits for a player, and starts a scene with him that a
// partner of the story breaks. So its blade goes through them, and the harm is done here.
static void ThinkOfSaw(edict_t *saw, MonsterThink_t think)
{
	std::vector<std::pair<edict_t *, int>> solids;
	for (auto &&bot : gBots)
	{
		if (auto ent = bot->is_client ? nullptr : bot->Ent())
			solids.emplace_back(ent, std::exchange(ent->v.solid, SOLID_NOT));
	}
	think(saw->pvPrivateData);
	for (auto &&[ent, solid] : solids)
		ent->v.solid = solid;

	if (saw->free || (saw->v.flags & FL_KILLME) || saw->v.frame < 90.0f || saw->v.frame > 170.0f || !IsSwinging(saw))
		return;
	for (auto &&bot : gBots)
	{
		auto ent = bot->is_client ? nullptr : bot->Ent();
		if (ent && !bot->is_down && Now() - bot->hurt_at > 1.5f && (Middle(ent) - Middle(saw)).Length() < 78.0f
			&& DotProduct(Forward(Vector(0.0f, saw->v.angles.y, 0.0f)), Direction(Middle(saw), Middle(ent))) > 0.6f)
			ent->v.health -= 200.0f;
	}
}

static void ThinkOfSuicider(edict_t *ent, MonsterThink_t think)
{
	think(ent->pvPrivateData);
	if (ent->free || !ent->pvPrivateData || !IsFoe(ent))
		return;
	auto &next = Member<float>(ent->pvPrivateData, 0x37C);
	auto enemy = EnemyOf(ent);
	if (Now() < next || Member<int>(ent->pvPrivateData, 0x224) == 6) // In a scene
		return;

	// Whoever stands right in front of him, or else the one he is after
	const Vector eyes = Eyes(ent);
	float dist = 768.0f;
	Vector at;
	bool has_target = false;
	for (auto &&bot : gBots)
	{
		auto body = bot->is_client || bot->is_down ? nullptr : bot->Ent();
		const float its = body ? Flat(Middle(body), eyes) : dist;
		if (its >= dist || (body != enemy && its > 60.0f) || !Sees(eyes, Middle(body), ent))
			continue;
		dist = its;
		at = Middle(body);
		has_target = true;
	}
	if (!has_target)
		return;
	next = Now() + Random(0.2f, 0.8f);
	if (dist <= 60.0f || Random(0.0f, 1.0f) < 0.07f) // Too close, or the last bullet
	{
		Member<bool>(ent->pvPrivateData, 0x378) = true;
		U::Ent::CallVirtual<int>(ent->pvPrivateData, U::Ent::SLOT_TAKEDAMAGE, &ent->v, &ent->v, ent->v.health, static_cast<int>(DMG_CRUSH));
		return;
	}
	static cvar_t *const s_skill = G::Engine.pfnGetCvarPointer("skill");
	const std::string damage = "sk_suicider_bullet" + std::to_string(s_skill ? std::clamp(static_cast<int>(s_skill->value), 1, 4) : 2);
	G::Server.pfnEmitSound(ent, CHAN_WEAPON, "weapons/glock/glock_fire.wav", 1.0f, ATTN_NORM, 0, 100);
	ShootAs(ent, 1, eyes, (at - eyes).Normalize(), 0.07f, 768.0f, max(G::Engine.pfnGetCvarFloat(const_cast<char *>(damage.c_str())), 1.0f));
}

void Bots::ThinkWithPartners(edict_t *ent, MonsterThink_t think)
{
	const unsigned flags = gBots.empty() ? 0 : KindOf(ent).flags;
	if (flags & KIND_SAW)
		ThinkOfSaw(ent, think);
	else if (flags & KIND_SUICIDER)
		ThinkOfSuicider(ent, think);
	else
		think(ent->pvPrivateData);
}
