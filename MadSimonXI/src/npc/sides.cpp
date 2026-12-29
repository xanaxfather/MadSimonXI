#include "npc_internal.hpp"

#include "bots/bots.hpp"
#include "entities/own_entities.hpp"

#include "world/new_game_plus.hpp"

#include <algorithm>
#include <cstring>

#include "chaos/events.hpp"
#include "utils/ent_utils.hpp"

using namespace Npc;

// What the game thinks one has for the other
enum Relation_t { ALLIED = -2, IGNORED = 0, DISLIKED = 1, HATED = 2 };

static int(__thiscall *orgRelation)(void *, void *);
static int(__thiscall *orgTakeDamage)(void *, entvars_t *, entvars_t *, float, int);
static int(__thiscall *orgPlayerDamage)(void *, entvars_t *, entvars_t *, float, int);
static void *(__thiscall *orgHullAttack)(void *, float, int, int, int, int);
static void(__thiscall *pClearSchedule)(void *);
static void(__thiscall *pRouteClear)(void *);

static int gTurn; // Who is next when they are split into two teams

Side_t Npc::SideOf(const edict_t *ent)
{
	if (!IsEnemy(ent))
		return SIDE_NORMAL;

	const int side = Member<int>(ent->pvPrivateData, Class);
	return side == SIDE_PASSIVE || side == SIDE_ALLY || side == SIDE_A || side == SIDE_B ? static_cast<Side_t>(side) : SIDE_NORMAL;
}

const char *Npc::SideName(const edict_t *ent)
{
	switch (SideOf(ent))
	{
	case SIDE_PASSIVE: return "Passive";
	case SIDE_ALLY: return "Allied";
	case SIDE_A: return "Team A";
	case SIDE_B: return "Team B";
	default: return "Normal";
	}
}

void Npc::ForgetEnemies(edict_t *ent)
{
	auto monster = ent->pvPrivateData;
	memset(&Member<BYTE>(monster, Enemy), 0, 8);
	memset(&Member<BYTE>(monster, OldEnemies), 0, 4 * 8);

	// A scene needs its place in the story, and 0 has not begun yet.
	const int state = Member<int>(monster, MonsterState);
	if (state == StateScript || state == 0)
		return;

	Member<int>(monster, Conditions) = 0;
	pRouteClear(monster);
	pClearSchedule(monster);
	Member<int>(monster, IdealState) = StateAlert;
}

void Npc::SetSide(edict_t *ent, Side_t side)
{
	const auto before = SideOf(ent);
	if (before == side)
		return;

	auto &state = StateOf(ent);
	auto &its_class = Member<int>(ent->pvPrivateData, Class);
	auto &react = Member<int>(ent->pvPrivateData, PlayerReact);

	if (before == SIDE_NORMAL)
	{
		state.original_class = its_class;
		state.original_react = react;
		state.has_original = true;
	}

	if (side == SIDE_NORMAL)
	{
		its_class = state.has_original ? state.original_class : 0;
		react = state.has_original ? state.original_react : 0;
	}
	else
	{
		its_class = side;
		react = side == SIDE_PASSIVE ? 1 : 0; // 1 ignores the player, even without the mod
	}

	ForgetEnemies(ent);
}

void Npc::ApplyMode(edict_t *ent)
{
	auto &state = StateOf(ent);
	if (state.has_mode || gSides->value < 1.0f)
		return;

	state.has_mode = true;
	if (SideOf(ent) != SIDE_NORMAL) // Chosen before, and kept in the saved game
		return;

	const int mode = static_cast<int>(gSides->value);
	SetSide(ent, mode == 1 ? SIDE_PASSIVE : mode == 2 ? SIDE_ALLY : gTurn++ % 2 ? SIDE_B : SIDE_A);
}

static int __fastcall hkRelation(void *self, int, void *target)
{
	auto ent = EntOf(self);
	if (target && Bots::AreSpared(ent, EntOf(target)))
		return IGNORED;
	if (!target || !IsSinglePlayer() || !IsEnemy(ent))
		return orgRelation(self, target);

	auto other = EntOf(target);
	if (Bots::IsCompanion(other))
		return SideOf(ent) != SIDE_ALLY && SideOf(ent) != SIDE_PASSIVE ? DISLIKED : IGNORED;
	const auto side = SideOf(ent), its_side = SideOf(other);
	if (side == SIDE_NORMAL && its_side == SIDE_NORMAL)
		return orgRelation(self, target);

	if (side == SIDE_PASSIVE || its_side == SIDE_PASSIVE)
		return IGNORED;

	if (other->v.flags & FL_CLIENT)
		return side == SIDE_ALLY ? ALLIED : DISLIKED;

	if (!IsEnemy(other))
		return IGNORED;

	// The teams go for each other first, then for Simon.
	return side == its_side ? ALLIED : HATED;
}

// How much of a hit arrives
static float Share(const edict_t *victim, const entvars_t *attacker)
{
	const bool is_player = victim->v.flags & FL_CLIENT;
	if (is_player && IsPossessing())
		return 0.0f;

	const edict_t *from = attacker ? attacker->pContainingEntity : nullptr;
	if (!from || from == victim)
		return 1.0f;

	// What is thrown belongs to the one who threw it.
	if (!IsEnemy(from) && !(from->v.flags & FL_CLIENT) && from->v.owner)
		from = from->v.owner;

	const bool by_player = from->v.flags & FL_CLIENT;
	float share = 1.0f;

	if (IsEnemy(from))
	{
		const auto side = SideOf(from);
		if (!IsPossessed(from) && (side == SIDE_PASSIVE || (side == SIDE_ALLY && is_player) || (side != SIDE_NORMAL && side == SideOf(victim))))
			return 0.0f;

		share = std::clamp(gDamage->value * NewGamePlus::Damage() * OwnEntities::DamageOf(from), 0.0f, 100.0f);
	}
	else if (!by_player)
		return 1.0f; // The map

	// Takes away less instead of giving them more, so the saved game stays as it is.
	if (!is_player && !(by_player && G::Engine.pfnGetCvarFloat(const_cast<char *>("smn_one_hit_kills")) > 0.0f))
		share /= std::clamp(gHealth->value * NewGamePlus::Health(), 0.1f, 100.0f);

	return share;
}

static int __fastcall hkTakeDamage(void *self, int, entvars_t *inflictor, entvars_t *attacker, float damage, int bits)
{
	if (!Bots::MayHurt(EntOf(self), attacker ? attacker->pContainingEntity : nullptr))
		return 0;
	const Bots::Kill_t kill(EntOf(self), attacker ? attacker->pContainingEntity : nullptr);
	if (IsSinglePlayer())
	{
		if (auto ent = EntOf(self); IsAlive(ent))
		{
			const float share = Share(ent, attacker);
			if (share <= 0.0f)
				return 0;
			damage *= share;
		}
	}
	return orgTakeDamage(self, inflictor, attacker, damage, bits);
}

static int __fastcall hkPlayerDamage(void *self, int, entvars_t *inflictor, entvars_t *attacker, float damage, int bits)
{
	if (!Bots::MayHurt(EntOf(self), attacker ? attacker->pContainingEntity : nullptr))
		return 0;
	const Bots::Hurt_t hurt(EntOf(self), attacker ? attacker->pContainingEntity : nullptr);
	if (IsSinglePlayer())
	{
		const float share = Share(EntOf(self), attacker);
		if (share <= 0.0f)
			return 0;
		if (share != 1.0f && damage > 0.0f)
			damage = max(damage * share, 1.0f); // The game cuts it down to a whole number
	}
	return orgPlayerDamage(self, inflictor, attacker, damage, bits);
}

// The taller one can only hit players. Not if it is after somebody else.
static void *__fastcall hkHullAttack(void *self, int, float dist, int damage, int bits, int players_only, int offset)
{
	if ((players_only & 0xFF) && IsSinglePlayer() && IsEnemy(EntOf(self)))
	{
		const auto enemy = Member<edict_t *>(self, Enemy);
		if (IsPossessed(EntOf(self)) || (enemy && !(enemy->v.flags & FL_CLIENT)))
			players_only = 0;
	}

	// The scene in which the chainsaw boss kills Simon stops the game with an error
	// if it was somebody else, or just a wall.
	if (IsSinglePlayer() && !strcmp(U::Ent::Str(EntOf(self)->v.classname), "monster_bosschainsaw"))
	{
		auto hit = orgHullAttack(self, dist, 0, bits, players_only, offset);
		auto ent = hit ? EntOf(hit) : nullptr;
		const bool is_friend = IsPossessed(EntOf(self)) || SideOf(EntOf(self)) == SIDE_ALLY || SideOf(EntOf(self)) == SIDE_PASSIVE;
		if (!ent || ((ent->v.flags & FL_CLIENT) && !is_friend))
			return hit;

		if (IsAlive(ent))
			Chaos::HurtMonster(ent, 80.0f);
		return nullptr;
	}
	return orgHullAttack(self, dist, damage, bits, players_only, offset);
}

bool Npc::InstallSides(const Fixes::Module &server)
{
	pClearSchedule = reinterpret_cast<decltype(pClearSchedule)>(server.At(0xAAD0));
	pRouteClear = reinterpret_cast<decltype(pRouteClear)>(server.At(0xC1A70));

	return server.Hook(0xBF7F0, reinterpret_cast<decltype(orgRelation)>(hkRelation), &orgRelation)
		&& server.Hook(0x8BC50, reinterpret_cast<decltype(orgTakeDamage)>(hkTakeDamage), &orgTakeDamage)
		&& server.Hook(0xF6030, reinterpret_cast<decltype(orgPlayerDamage)>(hkPlayerDamage), &orgPlayerDamage)
		&& server.Hook(0x87950, reinterpret_cast<decltype(orgHullAttack)>(hkHullAttack), &orgHullAttack);
}
