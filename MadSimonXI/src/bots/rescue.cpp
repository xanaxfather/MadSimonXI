#include "bots_internal.hpp"

#include <algorithm>

#include "fixes/patch.hpp"
#include "utils/ent_utils.hpp"

using namespace Bots;
using Fixes::Member;

//
// Somebody lies on the ground. Where one with a saw stands beside him, nobody can help:
// so one of them becomes the bait and leads him away, and another one helps meanwhile.
// This also works out whether they have what it takes to kill him.
//

constexpr unsigned KIND_SAWS = KIND_CHASER | KIND_DEADLY;
constexpr float HelpTime = 5.0f; // What the game takes
// The one who hunts runs 365 units in a second, and a player only 310. The good ones find a little
// more in them, but only while they are the bait.
static constexpr float c_flight[] = { 0.0f, 345.0f, 380.0f, 405.0f, 430.0f };

static Vector DirectionTo(const edict_t *from, const edict_t *to)
{
	const Vector way(Middle(to).x - Middle(from).x, Middle(to).y - Middle(from).y, 0.0f);
	const float size = way.Length();
	return size > 1.0f ? way / size : Vector(0.0f, 0.0f, 0.0f);
}

static float Between(const edict_t *a, const edict_t *b) { return (Middle(a) - Middle(b)).Length(); }

// Whether they can win

struct Judged_t
{
	Ref_t foe;
	bool is_worth = false;
};
static std::vector<Judged_t> gJudged;
static float gJudgeAt;

static bool CanBeat(edict_t *foe, bool is_fighting)
{
	float damage = 0.0f, rate = 0.0f, closest = 3000.0f;
	float led = 0.0f; // Seconds that the one he hunts can keep him busy
	auto prey = EnemyOf(foe);
	for (auto &&bot : gBots)
	{
		if (!IsBotUp(*bot))
			continue;
		const float dist = Between(bot->Ent(), foe);
		closest = min(closest, dist);
		if (prey == bot->Ent())
			led = 2.0f + 3.0f * TalentOf(*bot).wits;
		if (dist < 1600.0f && !bot->is_reviving)
			AddFirepower(*bot, dist, damage, rate);
	}
	for (int i = 1; i <= (*P::gGlobals)->maxClients; i++)
	{
		auto person = U::Ent::Get(i);
		if (!IsPerson(person) || !IsUp(person))
			continue;
		closest = min(closest, Between(person, foe));
		if (prey == person)
			led = 6.0f;
	}
	if (rate <= 0.0f)
		return false;

	// Enough bullets with some to spare, and enough time until he has caught somebody. They walk
	// backwards while they shoot, so that is more than the way to them. Once begun they go through with it.
	const float health = foe->v.health, seconds = health / rate;
	const float time = 4.0f + closest / 200.0f + led;
	return is_fighting ? damage > health && seconds < time * 1.6f : damage > health * 1.3f && seconds < time;
}

static void Judge()
{
	if (Now() < gJudgeAt)
		return;
	gJudgeAt = Now() + 0.4f;
	std::vector<Judged_t> judged;
	for (auto &&ref : Foes())
	{
		auto foe = ref.Get();
		if (!IsKind(foe, KIND_SAWS))
			continue;
		const bool was = std::any_of(gJudged.begin(), gJudged.end(), [=](auto &&j) { return j.is_worth && j.foe.Get() == foe; });
		judged.push_back({ ref, CanBeat(foe, was) });
	}
	gJudged = std::move(judged);
}

bool Bots::MayFight(const edict_t *foe)
{
	if (IsKind(foe, KIND_SHOCK))
		return false;
	return !IsKind(foe, KIND_SAWS) || std::any_of(gJudged.begin(), gJudged.end(), [=](auto &&j) { return j.is_worth && j.foe.Get() == foe; });
}

// Who does what

struct Plan_t
{
	Ref_t patient, threat;
	int bait = 0; // Its id
	bool is_alone = false; // Nobody else can help
	float since = 0.0f;
};
static Plan_t gPlan;
static float gPlanAt;

static bool NeedsHelp(const edict_t *ent)
{
	return ent && ent->pvPrivateData && (ent->v.flags & FL_CLIENT) && !IsUp(ent) && ent->v.fuser4 == 0.0f && ent->v.fuser3 != 3.0f; // 3 is getting up
}

static void MakePlan()
{
	if (Now() < gPlanAt)
		return;
	gPlanAt = Now() + 0.2f;

	edict_t *patient = nullptr;
	for (int i = 1; IsCoop() && gRevive->value > 0.0f && i <= (*P::gGlobals)->maxClients; i++)
	{
		// People come first.
		auto ent = U::Ent::Get(i);
		if (NeedsHelp(ent) && (!patient || (IsPerson(ent) && !IsPerson(patient))))
			patient = ent;
	}
	if (!patient)
	{
		gPlan = {};
		return;
	}
	if (patient != gPlan.patient.Get())
	{
		gPlan = {};
		gPlan.patient.Set(patient);
	}

	// The one with the saw who is closest to him, or on his way there behind somebody
	edict_t *threat = nullptr;
	float closest = gPlan.threat ? 1500.0f : 1000.0f;
	for (auto &&ref : Foes())
	{
		auto foe = ref.Get();
		if (!IsKind(foe, KIND_SAWS) || Between(foe, patient) >= closest)
			continue;
		threat = foe;
		closest = Between(foe, patient);
	}
	if (threat != gPlan.threat.Get())
	{
		gPlan.threat.Set(threat);
		gPlan.since = Now();
		gPlan.bait = 0;
	}
	if (!threat)
	{
		gPlan.bait = 0;
		return;
	}

	Bot_t *best = nullptr;
	float best_score = 1e9f;
	int up = 0;
	for (auto &&bot : gBots)
	{
		if (!bot->is_client || !IsBotUp(*bot) || bot->is_reviving)
			continue;
		up++;
		// Whoever is hunted already, or else a good one close by. No changes in the middle of it.
		const float score = Between(bot->Ent(), threat) - TalentOf(*bot).wits * 200.0f
			- (EnemyOf(threat) == bot->Ent() ? 1500.0f : 0.0f) - (bot->id == gPlan.bait ? 700.0f : 0.0f);
		if (score < best_score)
		{
			best = bot.get();
			best_score = score;
		}
	}
	const bool is_helped = std::any_of(gBots.begin(), gBots.end(), [](auto &&bot) { return bot->is_reviving; });
	gPlan.is_alone = up < 2 && !is_helped;
	if (best && best->id != gPlan.bait)
	{
		gPlan.bait = best->id;
		best->lure_since = Now();
		Say(*best, SAY_LURE, 0.8f);
	}
	else if (!best)
	{
		gPlan.bait = 0;
	}
}

void Bots::PlanRescue()
{
	Judge();
	MakePlan();
}

void Bots::ForgetRescue()
{
	gPlan = {};
	gJudged.clear();
	gPlanAt = gJudgeAt = 0.0f;
}

bool Bots::IsBait(const Bot_t &bot) { return gPlan.bait && bot.id == gPlan.bait; }

// Is he far enough away, or busy with somebody else?
static bool IsClear(const Bot_t &bot)
{
	auto threat = gPlan.threat.Get();
	auto patient = gPlan.patient.Get();
	if (!threat || !patient)
		return true;
	const float dist = Between(threat, patient);
	auto prey = EnemyOf(threat);
	if (Now() < bot.dares_until)
		return dist > 250.0f; // It will not get any better
	if (prey == bot.Ent())
		return dist > 1600.0f;
	if (!bot.is_reviving)
	{
		// Not past his nose
		const Vector from = Middle(bot.Ent()), way = Middle(patient) - from, to = Middle(threat) - from;
		const float part = std::clamp(DotProduct(to, way) / max(DotProduct(way, way), 1.0f), 0.0f, 1.0f);
		if (to.Length() < 1500.0f && (to - way * part).Length() < 260.0f)
			return false;
	}
	return dist > (prey && prey != patient && IsUp(prey) ? bot.is_reviving ? 260.0f : 420.0f : 800.0f);
}

// The bait: close enough to be hunted, but never close enough to be caught
bool Bots::Lure(Bot_t &bot, Command_t &command)
{
	auto threat = gPlan.threat.Get();
	auto patient = gPlan.patient.Get();
	if (!IsBait(bot) || !threat || !patient || bot.is_reviving)
		return false;
	auto ent = bot.Ent();
	bot.is_helping = false;
	bot.provoked = {};
	const float to_me = Between(threat, ent), to_patient = Between(threat, patient);
	if (Now() - bot.lure_check > 1.0f)
	{
		bot.is_followed = Now() - bot.lure_check < 2.0f && (Middle(threat) - bot.lure_at).Length() > 60.0f;
		bot.lure_check = Now();
		bot.lure_at = Middle(threat);
	}

	// Alone it has to do both, and leaves him behind when he is far enough.
	if (gPlan.is_alone && to_patient > max(900.0f, 1800.0f - 40.0f * (Now() - bot.lure_since)) && to_me > 250.0f)
	{
		if (IsClear(bot) || (gCatchUp->value > 0.0f && CatchUp(bot, patient, "somebody needs help and it gets no closer")))
		{
			gPlan.bait = 0;
			gPlanAt = Now() + HelpTime + 1.0f;
			bot.dares_until = gPlanAt;
			return false;
		}
	}

	const bool is_seen = Sees(Eyes(ent), Middle(threat), ent);
	if (EnemyOf(threat) != ent)
	{
		if (to_me > 330.0f || !is_seen)
		{
			WalkTo(bot, Feet(threat), 200.0f, command);
			if (to_me > 600.0f)
				Hurry(bot, command);
			return true;
		}
		// Here I am!
		Member<edict_t *>(threat->pvPrivateData, 0x184) = ent;
		Member<int>(threat->pvPrivateData, 0x188) = ent->serialnumber;
	}

	// Not so fast that he loses interest
	if (!bot.is_followed && is_seen && to_me < 420.0f && Now() - bot.lure_since > 1.0f)
		bot.provoked.Set(threat);
	if (!bot.is_followed && to_me > 260.0f)
	{
		WalkTo(bot, Feet(threat), 200.0f, command);
		return true;
	}
	if (to_me > 520.0f && is_seen && to_patient < 1400.0f)
		return true;
	const int whose = U::Ent::IndexOf(patient);
	const Vector away = DirectionTo(patient, threat);
	if (to_me < 200.0f || !IsPerson(patient) || !RunBack(bot, whose, Feet(threat), command))
		Escape(bot, threat, away, command);
	command.speed = 330.0f;
	Hurry(bot, command);
	bot.flight = c_flight[TalentOf(bot).wits];
	return true;
}

// The others keep out of the way while he is led past them, and try to get around him.
bool Bots::StandAside(Bot_t &bot, Command_t &command)
{
	auto threat = gPlan.threat.Get();
	auto patient = gPlan.patient.Get();
	if (!threat || !patient || !gPlan.bait || IsBait(bot) || bot.is_reviving || bot.is_helping)
		return false;
	const float dist = Between(threat, bot.Ent());
	if (dist > 900.0f)
		return false;
	if (dist < 450.0f)
	{
		Escape(bot, threat, DirectionTo(bot.Ent(), patient) * 1.6f, command);
		Hurry(bot, command);
	}
	return true;
}

// The one who helps

static edict_t *FindPatient(Bot_t &bot)
{
	if (!bot.is_client || gRevive->value <= 0.0f || Now() < bot.patient_wait)
		return nullptr;
	auto ent = bot.Ent();
	auto best = bot.patient.Get();
	if (NeedsHelp(best))
		return best;

	best = nullptr;
	float best_score = 1e9f;
	for (int i = 1; i <= (*P::gGlobals)->maxClients; i++)
	{
		auto other = U::Ent::Get(i);
		if (other == ent || !NeedsHelp(other))
			continue;
		// One helper is enough, the closest.
		const float dist = Between(other, ent);
		const bool is_taken = std::any_of(gBots.begin(), gBots.end(), [&](auto &&b) { return b.get() != &bot && IsBotUp(*b) && b->patient.Get() == other && (b->is_reviving || Between(b->Ent(), other) < dist + 150.0f); });
		const float score = dist + (IsPerson(other) ? 0.0f : 2000.0f);
		if (!is_taken && score < best_score)
		{
			best = other;
			best_score = score;
		}
	}
	if (best)
	{
		bot.patient.Set(best);
		bot.patient_since = bot.patient_closer = Now();
		bot.patient_dist = 1e9f;
		bot.is_reviving = false;
	}
	return best;
}

// Those who stand in the way have to go first, unless somebody else sees to them.
static bool IsBusy(const Bot_t &bot, const edict_t *patient)
{
	auto foe = bot.target.Get();
	if (!foe)
		return false;
	const bool has_others = std::any_of(gBots.begin(), gBots.end(), [&](auto &&b) { return b.get() != &bot && IsBotUp(*b) && Between(b->Ent(), patient) < 700.0f; });
	const float to_me = Between(foe, bot.Ent()), to_patient = Between(foe, patient);
	return has_others ? to_me < 110.0f : to_me < 200.0f || (to_patient < 200.0f && to_me < 700.0f);
}

bool Bots::Revive(Bot_t &bot, Command_t &command)
{
	auto patient = FindPatient(bot);
	bot.is_helping = false;
	if (!patient)
	{
		if (bot.is_reviving)
			Say(bot, SAY_HELPING, 0.3f);
		bot.patient = {};
		bot.is_reviving = false;
		return false;
	}

	auto ent = bot.Ent();
	const bool is_done_soon = bot.is_reviving && Now() - bot.help_since > HelpTime - 0.8f;
	if (!is_done_soon && !IsClear(bot))
	{
		bot.is_reviving = false; // He comes back
		bot.patient_closer = Now();
		return false;
	}
	if (!bot.is_reviving && IsBusy(bot, patient))
	{
		bot.patient_closer = Now();
		return false;
	}

	bot.is_helping = true;
	const float dist = Between(patient, ent);
	if (dist > 56.0f && !bot.is_reviving)
	{
		// Somewhere it can't get to on foot, or not soon enough
		if (dist < bot.patient_dist - 24.0f)
		{
			bot.patient_dist = dist;
			bot.patient_closer = Now();
		}
		if (Now() - bot.patient_closer > 2.5f || (dist > 1200.0f && Now() - bot.patient_since > 4.0f))
		{
			if (gCatchUp->value > 0.0f && CatchUp(bot, patient, "somebody needs help and it gets no closer"))
			{
				bot.patient_dist = 1e9f;
				bot.patient_closer = bot.patient_since = Now();
				return true;
			}
			if (Now() - bot.patient_closer > 12.0f)
			{
				bot.patient = {};
				bot.patient_wait = Now() + 3.0f;
				return bot.is_helping = false;
			}
		}
		// The way he came himself is the best one.
		if (dist > 250.0f && IsPerson(patient))
			Follow(bot, patient, 40.0f, command);
		if (command.speed < 100.0f && command.climb == 0.0f)
			WalkTo(bot, Feet(patient), 20.0f, command);
		if (command.climb == 0.0f)
			command.speed = max(command.speed, 320.0f);
		if (dist > 300.0f)
			Hurry(bot, command);
		Turn(bot, AnglesTo(Eyes(ent), Eyes(ent) + command.move * 100.0f), 360.0f);
		return true;
	}

	command = {};
	command.use = true;
	Turn(bot, AnglesTo(Eyes(ent), Middle(patient)), 720.0f);
	if (!bot.is_reviving)
	{
		bot.is_reviving = true;
		bot.use_since = bot.help_since = Now();
	}
	else if (Now() - bot.use_since > 0.15f && Now() - bot.use_since < 1.0f && ent->v.fuser3 != 2.0f && (patient->v.flags & FL_ONGROUND))
	{
		bot.use_since = Now() - 1.0f;
		G::EntityInterface.pfnUse(patient, ent);
	}
	else if (Now() - bot.use_since > 3.0f && ent->v.fuser3 != 2.0f)
	{
		bot.use_since = bot.help_since = Now(); // It did not work, once more
	}
	return true;
}
