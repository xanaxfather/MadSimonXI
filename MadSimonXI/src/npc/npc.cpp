#include "npc_internal.hpp"
#include "bots/bots.hpp"
#include "entities/own_entities.hpp"

#include "world/new_game_plus.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "chaos/events.hpp"
#include "entities/entity_editor.hpp"
#include "common/settings.hpp"
#include "stats/statistics.hpp"
#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"
#include "utils/rendering.hpp"

using namespace Npc;

cvar_t *Npc::gFreeze, *Npc::gNoSpawn, *Npc::gHealth, *Npc::gSpeed, *Npc::gDamage, *Npc::gSides, *Npc::gBars, *Npc::gNoScares, *Npc::gCorpses;

static void(__thiscall *orgThink)(void *);
static void(__thiscall *orgTryMake)(void *);
static void(__thiscall *orgRemove)(void *); // Never called, see hkRemove()
static void(__thiscall *pUpdateOnRemove)(void *);
static float(__thiscall *orgChangeYaw)(void *, int);
static void(__thiscall *pSetNextThink)(void *, float);

static std::vector<State_t> gStates; // By the index of the entity
static float gLastSides;

// An enemy that was killed on this map, and how it can come back
struct Fallen_t
{
	std::string classname, model;
	Vector origin, angles;
	float scale;
	int body, skin;
	int index, serial; // Its corpse
	std::string own; // Of the player's own entities
};

static std::vector<Fallen_t> gFallen;

float Npc::Now() { return (*P::gGlobals)->time; }
bool Npc::IsSinglePlayer() { return (*P::gGlobals)->maxClients == 1; }
edict_t *Npc::Player() { return U::Ent::Get(1); }
edict_t *Npc::EntOf(const void *monster) { return Member<entvars_t *>(const_cast<void *>(monster), 4)->pContainingEntity; }
void Npc::ThinkAgain(void *monster, float delay) { pSetNextThink(monster, delay); }

State_t &Npc::StateOf(const edict_t *ent)
{
	const size_t index = U::Ent::IndexOf(ent);
	if (index >= gStates.size())
		gStates.resize(index + 256);

	auto &state = gStates[index];
	if (state.serial != ent->serialnumber)
	{
		state = {};
		state.serial = ent->serialnumber;
		state.is_enemy = Chaos::IsMonsterName(U::Ent::Str(ent->v.classname));
		state.is_watro = !strcmp(U::Ent::Str(ent->v.classname), "monster_watro");
		state.home = ent->v.origin;
		state.home_angles = ent->v.angles;
	}
	return state;
}

bool Npc::IsEnemy(const edict_t *ent)
{
	if (!ent || ent->free || !ent->pvPrivateData || (ent->v.flags & (FL_CLIENT | FL_KILLME)))
		return false;

	// The Watro only counts once it has come out of the water.
	const auto &state = StateOf(ent);
	return state.is_enemy && ((ent->v.flags & FL_MONSTER) || (state.is_watro && ent->v.iuser1));
}

bool Npc::IsAlive(const edict_t *ent)
{
	return IsEnemy(ent) && ent->v.deadflag == DEAD_NO && ent->v.health > 0.0f && !(Member<int>(ent->pvPrivateData, Memory) & MemoryKilled);
}

bool Npc::IsFrozen(const edict_t *ent) { return IsAlive(ent) && StateOf(ent).frozen; }
int Npc::FallenCount() { return static_cast<int>(gFallen.size()); }

template <typename Func_t>
static void ForEach(Func_t func)
{
	for (int i = 2; i < U::Ent::Count(); i++)
	{
		if (auto ent = U::Ent::Get(i); IsAlive(ent))
			func(ent);
	}
}

// Thinking

static void PutRateBack(edict_t *ent, State_t &state)
{
	if (state.held)
	{
		ent->v.framerate = state.held_rate;
		ent->v.animtime = Now();
		state.held = false;
	}

	if (state.scaled != 0.0f && ent->v.framerate == state.scaled)
		ent->v.framerate = state.rate;
	state.scaled = 0.0f;
}

//
// The speed of the animation also decides how far a monster walks and when its
// attacks hit. The game sets it again with every new animation.
//
static void ScaleRate(edict_t *ent, State_t &state)
{
	const float speed = std::clamp(gSpeed->value * NewGamePlus::Speed() * OwnEntities::SpeedOf(ent), 0.1f, 4.0f);
	if (speed == 1.0f || !IsAlive(ent) || Member<int>(ent->pvPrivateData, MonsterState) == StateScript)
	{
		PutRateBack(ent, state);
		return;
	}

	if (state.scaled == 0.0f || ent->v.framerate != state.scaled)
		state.rate = ent->v.framerate;

	// The players only get values below 8.
	ent->v.framerate = state.scaled = std::clamp(state.rate * speed, -7.9f, 7.9f);
}

static void Remember(const edict_t *ent, const State_t &state)
{
	if (Chaos::IsBoss(ent))
		return;

	if (gFallen.size() >= 128)
		gFallen.erase(gFallen.begin());

	gFallen.push_back({ U::Ent::Str(ent->v.classname), U::Ent::Str(ent->v.model), state.home, state.home_angles,
		ent->v.scale, ent->v.body, ent->v.skin, U::Ent::IndexOf(ent), ent->serialnumber, OwnEntities::Of(ent) ? OwnEntities::Of(ent)->id : "" });
}

static void __fastcall hkThink(void *self, int)
{
	auto ent = EntOf(self);
	if (!IsSinglePlayer() || !IsEnemy(ent))
		return orgThink(self);

	auto state = &StateOf(ent);
	if (IsAlive(ent))
	{
		ApplyMode(ent);

		if (IsPossessed(ent))
			return ThinkPossessed(ent);

		// Those in a scene go on, the story can wait for them.
		if (state->frozen || (gFreeze->value > 0.0f && Member<int>(self, MonsterState) != StateScript))
		{
			if (!state->held)
			{
				PutRateBack(ent, *state);
				state->held_rate = ent->v.framerate;
				state->held = true;
			}
			ent->v.framerate = 0.0f;
			ent->v.animtime = Now();
			ent->v.velocity.x = ent->v.velocity.y = 0.0f;
			if (ent->v.movetype == MOVETYPE_FLY)
				ent->v.velocity.z = 0.0f;
			ThinkAgain(self, 0.1f);
			return;
		}
	}

	if (state->held)
		PutRateBack(ent, *state);

	Bots::ThinkWithPartners(ent, orgThink);

	if (ent->free || ent->pvPrivateData != self)
		return;

	state = &StateOf(ent); // The list can have grown
	if (!state->killed && (Member<int>(self, Memory) & MemoryKilled))
	{
		state->killed = true;
		Remember(ent, *state);
		OwnEntities::OnDeath(ent);
		if (ent->v.deadflag != DEAD_DEAD) // Old bodies of a saved game don't count
			Statistics::OnKill();
	}
	ScaleRate(ent, *state);
}

static float __fastcall hkChangeYaw(void *self, int, int speed)
{
	// Otherwise the fast ones run in circles around the player.
	const float times = gSpeed->value * OwnEntities::SpeedOf(EntOf(self));
	if (times > 1.0f && IsSinglePlayer() && IsAlive(EntOf(self)))
		speed = static_cast<int>(speed * min(times, 4.0f));
	return orgChangeYaw(self, speed);
}

// Makers also drop keys, and fights against bosses have to begin.
static void __fastcall hkTryMake(void *self, int)
{
	if (gNoSpawn->value > 0.0f && IsSinglePlayer())
	{
		const char *name = U::Ent::Str(Member<string_t>(self, MakerClassname));
		if (Chaos::IsMonsterName(name) && !Chaos::IsBossName(name))
			return;
	}
	orgTryMake(self);
}

// Bodies come here 20 seconds after their fall, those of a maker at once.
static void __fastcall hkRemove(void *self, int)
{
	auto ent = EntOf(self);
	if (gCorpses->value > 0.0f && IsSinglePlayer() && IsEnemy(ent) && ent->v.deadflag == DEAD_DEAD && U::Ent::FreeSlots() > 200)
	{
		ThinkAgain(self, 20.0f);
		return;
	}

	// The same as the original. That one begins with a call, which does not
	// survive being moved by the hook.
	pUpdateOnRemove(self);
	if (ent->v.health > 0.0f)
		ent->v.health = 0.0f;
	G::Server.pfnRemoveEntity(ent);
}

// Bringing them back

static bool IsTaken(const Vector &origin)
{
	for (int i = 1; i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);
		if (!ent || (i > 1 && !IsAlive(ent)))
			continue;

		const Vector away = ent->v.origin - origin;
		if (away.Length2D() < 40.0f && fabsf(away.z) < 80.0f)
			return true;
	}
	return false;
}

static int Respawn(bool all)
{
	int count = 0;
	for (int i = FallenCount() - 1; i >= 0 && (all || !count); i--)
	{
		const Fallen_t fallen = gFallen[i];
		if (U::Ent::FreeSlots() < 80)
			break;
		if (IsTaken(fallen.origin))
			continue;

		auto ent = U::Ent::Create(fallen.classname.c_str(), fallen.origin, fallen.angles);
		if (!ent)
			continue;

		// The same one, not just the same kind. Its model is still loaded.
		if (!fallen.model.empty() && fallen.model != U::Ent::Str(ent->v.model))
		{
			const Vector mins = ent->v.mins, maxs = ent->v.maxs;
			G::Server.pfnSetModel(ent, U::Ent::KeepName(fallen.model.c_str()));
			G::Server.pfnSetSize(ent, mins, maxs);
		}
		ent->v.body = fallen.body;
		ent->v.skin = fallen.skin;
		ent->v.scale = fallen.scale;
		for (const auto &own : OwnEntities::All())
			if (own->id == fallen.own)
				OwnEntities::Apply(ent, *own);

		auto corpse = U::Ent::Get(fallen.index);
		if (corpse && corpse->serialnumber == fallen.serial && !IsAlive(corpse))
			Chaos::RemoveEntity(corpse);

		gFallen.erase(gFallen.begin() + i);
		count++;
	}
	return count;
}

// Commands

static int Act(edict_t *ent, const std::string &action)
{
	auto &state = StateOf(ent);

	if (action == "freeze" || action == "resume")
	{
		const bool freeze = action == "freeze";
		if (state.frozen == freeze)
			return 0;
		state.frozen = freeze;
		return 1;
	}

	if (action == "face")
	{
		const Vector delta = Player()->v.origin - ent->v.origin;
		ent->v.ideal_yaw = ent->v.angles.y = atan2f(delta.y, delta.x) * 57.29578f;
		return 1;
	}

	static const std::pair<const char *, Side_t> c_sides[] = { { "normal", SIDE_NORMAL }, { "passive", SIDE_PASSIVE },
		{ "ally", SIDE_ALLY }, { "team_a", SIDE_A }, { "team_b", SIDE_B } };
	for (auto &&[name, side] : c_sides)
	{
		if (action == name)
		{
			const bool is_new = SideOf(ent) != side;
			SetSide(ent, side);
			state.has_mode = true;
			return is_new;
		}
	}
	return -1;
}

static void List()
{
	ForEach([](edict_t *ent)
		{
			const auto &state = StateOf(ent);
			G::Engine.Con_Printf("#%d %s, %.0f/%.0f, %s%s, rate %.2f, at %.0f %.0f %.0f\n", U::Ent::IndexOf(ent), U::Ent::Str(ent->v.classname),
				ent->v.health, ent->v.max_health, SideName(ent), state.held ? ", frozen" : "", ent->v.framerate,
				ent->v.origin.x, ent->v.origin.y, ent->v.origin.z);
		});

	int bodies = 0;
	for (int i = 2; i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);
		bodies += IsEnemy(ent) && ent->v.deadflag == DEAD_DEAD;
	}
	G::Engine.Con_Printf("Bodies: %d. Killed on this map: %d.\n", bodies, FallenCount());
}

// The enemy that is the nearest to the middle of the view
static edict_t *Ahead()
{
	auto me = Player();
	const Vector eyes = me->v.origin + me->v.view_ofs;
	Vector forward;
	G::Engine.pfnAngleVectors(me->v.v_angle, forward, nullptr, nullptr);

	edict_t *best = nullptr;
	float best_dot = 0.7f;
	for (int i = 2; i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);
		if (!IsAlive(ent))
			continue;

		const Vector to = (ent->v.absmin + ent->v.absmax) * 0.5f - eyes;
		const float dot = DotProduct(to.Normalize(), forward);
		if (to.Length() < 2000.0f && dot > best_dot)
		{
			best = ent;
			best_dot = dot;
		}
	}
	return best;
}

static void Npc_f()
{
	if (*P::cstate != ca_active || !Player() || !IsSinglePlayer())
	{
		G::Engine.Con_Printf("This works in single player only.\n");
		return;
	}

	const std::string action = G::Engine.Cmd_Argc() > 1 ? G::Engine.Cmd_Argv(1) : "";
	const bool all = G::Engine.Cmd_Argc() > 2 && !strcmp(G::Engine.Cmd_Argv(2), "all");

	if (action == "list")
		return List();

	if (action == "respawn")
	{
		const int left = FallenCount();
		const int count = Respawn(all);
		if (left)
			G::Engine.Con_Printf("%d of %d came back.\n", count, left);
		else
			G::Engine.Con_Printf("Nobody was killed on this map.\n");
		return;
	}

	auto target = EntEdit::GetTarget();

	if (action == "possess")
	{
		// Not all bosses are where they are drawn, so the one nearest to the middle will do.
		if (IsPossessing())
			StopPossessing();
		else if (!IsAlive(target) && !(target = Ahead()))
			G::Engine.Con_Printf("Look at an enemy.\n");
		else if (!Possess(target))
			G::Engine.Con_Printf("This one is part of a scene right now and can not be controlled.\n");
		return;
	}

	if (!all && !IsAlive(target))
	{
		G::Engine.Con_Printf("Look at an enemy or select one first.\n");
		return;
	}

	int changed = 0;
	bool is_known = true;
	auto act = [&](edict_t *ent)
		{
			const int result = Act(ent, action);
			is_known &= result >= 0;
			changed += max(result, 0);
		};

	if (all)
		ForEach(act);
	else
		act(target);

	if (is_known)
		G::Engine.Con_Printf("%s: %d changed.\n", action.c_str(), changed);
	else
		G::Engine.Con_Printf("Syntax: smn_npc <freeze|resume|face|normal|passive|ally|team_a|team_b|possess|respawn|list> [all]\n");
}

// Health bars

static void DrawBars()
{
	auto me = Player();
	const Vector eyes = me->v.origin + me->v.view_ofs;

	ForEach([&](edict_t *ent)
		{
			if (ent->v.takedamage == 0.0f || ent->v.max_health <= 0.0f || (ent->v.effects & EF_NODRAW) || IsPossessed(ent))
				return;

			const Vector head = ent->v.origin + Vector(0.0f, 0.0f, max(ent->v.maxs.z, 20.0f) + 10.0f);
			const float dist = (head - eyes).Length();
			Vector2D screen;
			if (dist > 1200.0f || !U::Draw::ToScreen(head, &screen.x))
				return;

			auto &state = StateOf(ent);
			if (Now() > state.look_again)
			{
				TraceResult tr;
				G::Server.pfnTraceLine(eyes, head, ignore_monsters, me, &tr);
				state.is_seen = tr.flFraction >= 0.95f;
				state.look_again = Now() + 0.15f;
			}
			if (!state.is_seen && !IsPossessing())
				return;

			constexpr float Height = 5.0f;
			const float left = std::clamp(ent->v.health / ent->v.max_health, 0.0f, 1.0f);
			const float w = std::clamp(15000.0f / max(dist, 1.0f), 40.0f, 96.0f);
			const float x = floorf(screen.x / U::Gfx::Scale() - w / 2.0f), y = floorf(screen.y / U::Gfx::Scale());

			const auto side = SideOf(ent);
			const Color c = side == SIDE_ALLY || side == SIDE_PASSIVE ? Color(96, 138, 84) : side == SIDE_B ? Color(82, 112, 158) : Color(158, 32, 28);

			U::Gfx::Rect(x - 1.0f, y - 1.0f, w + 2.0f, Height + 2.0f, Color(0, 0, 0), 0.65f);
			U::Gfx::Rect(x, y, w * left, Height, c, 0.9f);
		});
}

// Interface

void Npc::Update()
{
	if (!IsSinglePlayer() || !Player())
		return;

	UpdatePossessed();

	if (gSides->value != gLastSides)
	{
		gLastSides = gSides->value;
		ForEach([](edict_t *ent)
			{
				StateOf(ent).has_mode = false;
				SetSide(ent, SIDE_NORMAL);
				ApplyMode(ent);
			});
	}
}

void Npc::Draw()
{
	if (!IsSinglePlayer() || !Player())
		return;

	if (gBars->value > 0.0f)
		DrawBars();
	DrawPossessed();
}

void Npc::OnSave()
{
	StopPossessing();

	// They would stand still or run in a game without the mod otherwise.
	for (int i = 2; i < U::Ent::Count(); i++)
	{
		if (auto ent = U::Ent::Get(i); IsEnemy(ent))
			PutRateBack(ent, StateOf(ent));
	}
}

void Npc::Reset()
{
	ForgetPossessed();
	gStates.clear();
	gFallen.clear();
}

void Npc::Register()
{
	gFreeze = Settings::Register("smn_npc_freeze", "0");
	gNoSpawn = Settings::Register("smn_npc_no_spawn", "0");
	gHealth = Settings::Register("smn_npc_health", "1");
	gSpeed = Settings::Register("smn_npc_speed", "1");
	gDamage = Settings::Register("smn_npc_damage", "1");
	gSides = Settings::Register("smn_npc_sides", "0");
	gBars = Settings::Register("smn_npc_health_bars", "0");
	gCorpses = Settings::Register("smn_npc_keep_corpses", "0");
	gNoScares = Settings::Register("smn_no_jumpscares", "0");
	G::Engine.pfnAddCommand("smn_npc", Npc_f);
}

bool Npc::Install()
{
	const Fixes::Module server(M::GetModLib());

	// All of them belong to 1.6a. If one differs, nothing is touched.
	static const struct { uintptr_t at; std::initializer_list<BYTE> bytes; } c_code[] =
	{
		{ 0x1160, { 0x8B, 0x01, 0xFF, 0xA0, 0x34, 0x01, 0x00, 0x00 } },			// CBaseMonster::CallMonsterThink
		{ 0xBC070, { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x5C, 0x56, 0x8B, 0xF1 } },		// CMonsterMaker::TryMakeMonster
		{ 0x1028E0, { 0x56, 0x8B, 0xF1, 0xE8, 0x68, 0x03, 0x00, 0x00 } },			// CBaseEntity::SUB_Remove
		{ 0xBCDC0, { 0x55, 0x8B, 0xEC, 0x51, 0x56, 0x8B, 0xF1, 0x51 } },			// CBaseMonster::ChangeYaw
		{ 0xBF7F0, { 0x55, 0x8B, 0xEC, 0x56, 0x8B, 0xF1, 0x8B, 0x4D, 0x08 } },		// CBaseMonster::IRelationship
		{ 0x8BC50, { 0x53, 0x8B, 0xDC, 0x83, 0xEC, 0x08 } },						// CBaseMonster::TakeDamage
		{ 0xF6030, { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x2C, 0x53, 0x56 } },			// CBasePlayer::TakeDamage
		{ 0x87950, { 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x88, 0x00, 0x00, 0x00 } },		// CBaseMonster::CheckTraceHullAttack
		{ 0x1182B0, { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x30 } },						// UTIL_EmitAmbientSound
		{ 0xAAD0, { 0xC7, 0x81, 0x2C, 0x02, 0x00, 0x00 } },						// CBaseMonster::ClearSchedule
		{ 0xC1A70, { 0x56, 0x8B, 0xF1, 0xE8 } },									// CBaseMonster::RouteClear
		{ 0xEDA0, { 0x55, 0x8B, 0xEC, 0xF3, 0x0F, 0x10, 0x55, 0x08 } },			// CBaseAnimating::StudioFrameAdvance
	};
	for (auto &&code : c_code)
	{
		if (memcmp(server.At<BYTE>(code.at), code.bytes.begin(), code.bytes.size()))
			return false;
	}

	pSetNextThink = reinterpret_cast<decltype(pSetNextThink)>(server.At(0xE1F0));

	pUpdateOnRemove = reinterpret_cast<decltype(pUpdateOnRemove)>(server.At(0x102C50));

	return server.Hook(0x1160, reinterpret_cast<decltype(orgThink)>(hkThink), &orgThink)
		&& server.Hook(0xBC070, reinterpret_cast<decltype(orgTryMake)>(hkTryMake), &orgTryMake)
		&& server.Hook(0x1028E0, reinterpret_cast<decltype(orgRemove)>(hkRemove), &orgRemove)
		&& server.Hook(0xBCDC0, reinterpret_cast<decltype(orgChangeYaw)>(hkChangeYaw), &orgChangeYaw)
		&& InstallSides(server) && InstallScares(server);
}
