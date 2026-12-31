#include "movement.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>

#include "core/global.hpp"

#include "ladders.hpp"
#include "common/settings.hpp"

#include "fixes/patch.hpp"

using Fixes::Member;
using Fixes::Vars;

// Cry of Fear's own flags of the player
constexpr int FL_SPRINTING = 1 << 18;
constexpr int FL_EXHAUSTED = 1 << 19;

// The ones of Half-Life 1
constexpr float MAX_SPEED = 320.0f;
constexpr float KEY_SPEED = 400.0f;
constexpr float CLIMB_SPEED = 200.0f;
constexpr float DUCKED_CLIMB = 0.333f;
constexpr float USE_SPEED = 0.3f;

// In the order in which the game was compiled.
static_assert(offsetof(playermove_t, flDuckTime) == 0x8C && offsetof(playermove_t, onground) == 0xE0
	&& offsetof(playermove_t, maxspeed) == 0x1F4 && offsetof(playermove_t, player_mins) == 0x4F4F8
	&& offsetof(playermove_t, PM_PlayerTrace) == 0x4F584);

static cvar_t *gHalfLife;
static cvar_t *gBhopCap;

static bool gIsInstalled;
static cvar_t *gRecovery, *gWalk, *gSprint, *gHeight, *gScale;
static cvar_t *gNoFall, *gQuiet, *gNoSlow;

bool Movement::QuietBreathing()
{
	return gQuiet && gQuiet->value > 0;
}

float Movement::PlayerScale()
{
	return gScale && G::Engine.GetMaxClients() == 1 ? std::clamp(gScale->value, 50.f, 200.f) / 100.f : 1.f;
}

void Movement::ClearFall(edict_t *player)
{
	player->v.flFallVelocity = 0;
	// The Steam PostThink also checks the private landing speed.
	if (player->pvPrivateData)
		Member<float>(player->pvPrivateData, 0x22C4) = 0;
}

//
// The movement code itself
//

enum Copy_t
{
	COPY_SERVER,
	COPY_CLIENT,
	COPY_COUNT,
};

struct State_t
{
	playermove_t *pm;
	bool is_half_life;
	bool is_uncapped;
	bool ignore_wounds;
	float jump;
	char height[16];

	const Ladders::Box_t *box;
	physent_t box_ent; // Stands for the box within the code of the game

	const char *(*orgInfo)(const char *, const char *);

	void (*orgMove)(playermove_t *, int);
	physent_t *(*orgLadder)();
	void (*orgLadderMove)(physent_t *);
	void (*orgUnDuck)();
	void (*orgViewPunch)(float, float, float);
	void (*orgCheckFalling)();
	void (*orgPreventBhop)();
};

static State_t gState[COPY_COUNT];

static int GetKey(playermove_t *pm, const char *key)
{
	return atoi(pm->PM_Info_ValueForKey(pm->physinfo, key));
}

// Jumps are always of the same height, and wounds do not slow the player down.
template <Copy_t C>
static const char *hkInfo(const char *info, const char *key)
{
	auto &s = gState[C];
	if (!std::strcmp(key, "jh") && (s.is_half_life || s.jump != 1))
	{
		const int base = s.is_half_life ? 100 : atoi(s.orgInfo(info, key));
		sprintf_s(s.height, "%d", int(base * s.jump + 0.5f));
		return s.height;
	}
	if (s.ignore_wounds && !std::strcmp(key, "low"))
		return "0";

	return gState[C].orgInfo(info, key);
}

// In a game with others the server lets players walk through each other, but only once
// they have touched. Whoever ran into somebody stopped dead for that first moment, on the
// server alone, and with a few bots around that was all the time. The client did not know
// about others either way, so it ran ahead and was pulled back (B417, B500).
static void PassPlayers(playermove_t *pm)
{
	int count = 0;
	for (int i = 0; i < pm->numphysent; i++)
	{
		if (pm->physents[i].player)
			continue;
		if (count != i)
			pm->physents[count] = pm->physents[i];
		count++;
	}
	pm->numphysent = count;
}

template <Copy_t C>
static void hkMove(playermove_t *pm, int server)
{
	auto &&s = gState[C];

	if (pm->multiplayer)
	{
		PassPlayers(pm);
		// The server holds the player during phone calls and falls (B440).
		if (C == COPY_CLIENT)
			pm->fuser3 = pm->vuser4[0];
	}

	s.pm = pm;
	s.is_uncapped = GetKey(pm, "nbh") != 0;
	// A wheelchair is always as slow as it is meant to be.
	s.is_half_life = GetKey(pm, "hlm") != 0 && GetKey(pm, "chr") == 0;

	const bool local = !pm->multiplayer && gWalk;
	s.ignore_wounds = s.is_half_life || (local && gNoSlow->value > 0);
	s.jump = local ? std::clamp(gHeight->value, 25.f, 400.f) / 100.f : 1.f;
	const bool sprint = !s.is_half_life && (pm->cmd.buttons & IN_RUN) && (pm->flags & FL_SPRINTING);
	const float speed = local ? std::clamp((sprint ? gSprint : gWalk)->value, 25.f, 300.f) / 100.f : 1.f;
	if (!s.ignore_wounds && speed == 1 && s.jump == 1)
		return s.orgMove(pm, server);

	const float max_speed = pm->maxspeed;
	const float percent = pm->clientmaxspeed;

	if (s.is_half_life)
	{
		// Only the value that the game itself sets is changed, not one of the player or
		// of an event.
		if (pm->maxspeed == 300.0f)
			pm->maxspeed = MAX_SPEED;
		pm->clientmaxspeed = 100.0f;

		pm->flags &= ~(FL_SPRINTING | FL_EXHAUSTED);
		pm->cmd.buttons &= ~IN_RUN;

		// The game halves this one again.
		if (pm->cmd.forwardmove != 0.0f && pm->cmd.sidemove != 0.0f)
			pm->cmd.forwardmove *= 2.0f;

		// Ducking takes 0.4 seconds instead of 0.6, so its clock runs faster. It is kept
		// in whole numbers between two moves.
		if (pm->flDuckTime > 0.0f)
			pm->flDuckTime = max(pm->flDuckTime - static_cast<float>(pm->cmd.msec / 2), 0.0f);
	}

	// Scale both the input and its cap so walking and sprinting keep their ratio.
	pm->cmd.forwardmove *= speed;
	pm->cmd.sidemove *= speed;
	pm->maxspeed *= speed;
	s.orgInfo = pm->PM_Info_ValueForKey;
	pm->PM_Info_ValueForKey = hkInfo<C>;

	s.orgMove(pm, server);

	pm->PM_Info_ValueForKey = s.orgInfo;
	pm->maxspeed = max_speed;
	pm->clientmaxspeed = percent;
}

template <Copy_t C>
static physent_t *hkLadder()
{
	auto &&s = gState[C];
	auto pm = s.pm;

	physent_t *ladder = s.orgLadder();
	s.box = nullptr;

	if (!s.is_half_life)
		return ladder;

	if (!ladder && !pm->multiplayer && pm->movetype != MOVETYPE_NOCLIP && !(pm->flags & FL_FROZEN))
	{
		s.box = Ladders::Find(pm->origin, pm->player_mins[pm->usehull], pm->player_maxs[pm->usehull]);
		if (s.box)
			ladder = &s.box_ent;
	}

	// Half-Life slows down whoever holds the use key.
	if (pm->onground != -1 && (pm->cmd.buttons & IN_USE))
	{
		for (int i = 0; i < 3; i++)
			pm->velocity[i] *= USE_SPEED;
	}

	return ladder;
}

// The shafts are hardly wider than the player, so the climber is kept on the line
// that the scene would have used.
static void HoldOnLine(playermove_t *pm, const Ladders::Box_t &box)
{
	if (pm->frametime <= 0.0f)
		return;

	const Vector line = box.center - box.forward * (box.half_depth + Ladders::Box_t::Gap);

	for (auto &&axis : { box.forward, box.right })
	{
		const float missing = DotProduct(line - Vector(pm->origin), axis) / pm->frametime;
		const float change = std::clamp(missing, -CLIMB_SPEED, CLIMB_SPEED) - DotProduct(Vector(pm->velocity), axis);

		for (int i = 0; i < 3; i++)
			pm->velocity[i] += axis[i] * change;
	}
}

template <Copy_t C>
static void hkLadderMove(physent_t *ladder)
{
	auto &&s = gState[C];
	auto pm = s.pm;

	if (!s.is_half_life)
	{
		s.orgLadderMove(ladder);
		return;
	}

	if (pm->movetype == MOVETYPE_NOCLIP)
		return;

	pm->movetype = MOVETYPE_FLY;
	pm->gravity = 0.0f;

	Vector feet = pm->origin;
	feet.z += pm->player_mins[pm->usehull][2] - 1.0f;
	const bool is_on_floor = pm->PM_PointContents(feet, nullptr) == CONTENTS_SOLID;

	// The side of the ladder that the player is at
	Vector normal;
	if (s.box && ladder == &s.box_ent)
	{
		normal = s.box->forward * -1.0f;
	}
	else
	{
		Vector mins, maxs;
		pm->PM_GetModelBounds(ladder->model, mins, maxs);
		Vector center = (mins + maxs) * 0.5f + Vector(ladder->origin);

		trace_t trace;
		pm->PM_TraceModel(ladder, pm->origin, center, &trace);
		if (trace.fraction == 1.0f)
			return;
		normal = trace.plane.normal;
	}

	if (pm->cmd.buttons & IN_JUMP)
	{
		pm->movetype = MOVETYPE_WALK;
		for (int i = 0; i < 3; i++)
			pm->velocity[i] = normal[i] * 270.0f;
		return;
	}

	float speed = min(CLIMB_SPEED, pm->maxspeed);
	if (pm->flags & FL_DUCKING)
		speed *= DUCKED_CLIMB;

	auto held = [pm](int key) { return (pm->cmd.buttons & key) ? 1.0f : 0.0f; };
	const float forward = held(IN_FORWARD) - held(IN_BACK);
	const float right = held(IN_MOVERIGHT) - held(IN_MOVELEFT);

	Vector velocity(0.0f, 0.0f, 0.0f);
	if (forward != 0.0f || right != 0.0f)
	{
		Vector ahead, aside, above;
		G::Engine.pfnAngleVectors(pm->angles, ahead, aside, above);
		const Vector wish = ahead * (forward * speed) + aside * (right * speed);

		// Walking into the ladder goes up, walking away from it goes down.
		const float into = DotProduct(wish, normal);
		const Vector along = CrossProduct(Vector(0.0f, 0.0f, 1.0f), normal).Normalize();

		velocity = wish - normal * into - CrossProduct(normal, along) * into;
		if (is_on_floor && into > 0.0f)
			velocity = velocity + normal * CLIMB_SPEED;
	}

	for (int i = 0; i < 3; i++)
		pm->velocity[i] = velocity[i];

	if (s.box && ladder == &s.box_ent && !is_on_floor)
		HoldOnLine(pm, *s.box);
}

// Letting go of duck at once lifts the player a step up, the "ducktap". The game
// only does that at the end of ducking.
template <Copy_t C>
static void hkUnDuck()
{
	auto &&s = gState[C];
	auto pm = s.pm;

	if (!s.is_half_life || pm->onground == -1)
	{
		s.orgUnDuck();
		return;
	}

	const int flags = pm->flags;
	const qboolean in_duck = pm->bInDuck;

	pm->flags |= FL_DUCKING;
	pm->bInDuck = false;

	s.orgUnDuck();

	// There was no room.
	if (pm->flags & FL_DUCKING)
	{
		pm->flags = flags;
		pm->bInDuck = in_duck;
	}
}

template <Copy_t C>
static void hkViewPunch(float pitch, float yaw, float roll)
{
	if (!gState[C].is_half_life)
		gState[C].orgViewPunch(pitch, yaw, roll);
}

template <Copy_t C>
static void hkCheckFalling()
{
	auto &&s = gState[C];
	const Vector punch = s.pm->vuser3;

	s.orgCheckFalling();

	if (s.is_half_life)
	{
		for (int i = 0; i < 3; i++)
			s.pm->vuser3[i] = punch[i];
	}
}

template <Copy_t C>
static void hkPreventBhop()
{
	if (!gState[C].is_uncapped)
		gState[C].orgPreventBhop();
}

//
// What the rules of the game do to a moving player
//

static void SetKey(edict_t *player, const char *key, bool is_on)
{
	auto current = G::Server.pfnGetPhysicsKeyValue(player, key);

	if ((atoi(current) != 0) != is_on)
		G::Server.pfnSetPhysicsKeyValue(player, key, is_on ? "1" : "0");
}

bool Movement::IsHalfLife()
{
	return gIsInstalled && gHalfLife->value > 0.0f;
}

static float &Stamina(void *player)
{
	return Member<float>(player, 0x21F0);
}

static void(__fastcall *orgPreThink)(void *, int);

static void __fastcall hkPreThink(void *self, int edx)
{
	auto vars = Vars(self);
	auto player = vars->pContainingEntity;

	SetKey(player, "nbh", gBhopCap->value <= 0.0f);
	SetKey(player, "hlm", Movement::IsHalfLife());

	if (Movement::IsHalfLife())
	{
		vars->button &= ~IN_RUN;

		if ((*P::gGlobals)->maxClients == 1)
			Ladders::Update(player);
	}

	orgPreThink(self, edx);
	if ((*P::gGlobals)->maxClients != 1 || !gNoFall)
		return;
	if (gNoFall->value > 0)
		Movement::ClearFall(player);
}

static void(__fastcall *orgJump)(void *, int);

static void __fastcall hkJump(void *self, int edx)
{
	const float stamina = Stamina(self);
	const Vector punch = Vars(self)->vuser3;

	orgJump(self, edx);

	if (Movement::IsHalfLife())
	{
		Stamina(self) = stamina;
		Vars(self)->vuser3 = punch;
	}
}

// Stamina still comes back, as hitting and holding the breath need it.
static void(__fastcall *orgStaminaThink)(void *, int);

static void __fastcall hkStaminaThink(void *self, int edx)
{
	const auto vars = Vars(self);
	const int buttons = vars->button;
	const bool is_half_life = Movement::IsHalfLife();

	// When the game changes it next. Only the waiting for more of it gets shorter.
	auto &next = Member<float>(self, 0x21F4);
	const float before = Stamina(self), last = next, now = (*P::gGlobals)->time;

	if (is_half_life)
		vars->button &= ~IN_RUN;
	orgStaminaThink(self, edx);

	const float faster = std::clamp(gRecovery->value, 50.0f, 400.0f) / 100.0f;
	if (faster != 1.0f && next != last && next > now && Stamina(self) > before)
		next = now + (next - now) / faster;

	if (is_half_life)
	{
		vars->button = buttons;
		vars->flags &= ~(FL_SPRINTING | FL_EXHAUSTED);
	}
}

// The game lowers the weapon on a ladder.
static int(__fastcall *orgIsOnLadder)(void *, int);

static int __fastcall hkIsOnLadder(void *self, int edx)
{
	return Movement::IsHalfLife() ? FALSE : orgIsOnLadder(self, edx);
}

// Makes weapons play their jump.
static int(__fastcall *orgIsOffTheGround)(void *, int);

static int __fastcall hkIsOffTheGround(void *self, int edx)
{
	return Movement::IsHalfLife() ? FALSE : orgIsOffTheGround(self, edx);
}

static void(__fastcall *orgTripOver)(void *, int);

static void __fastcall hkTripOver(void *self, int edx)
{
	if (!Movement::IsHalfLife())
		orgTripOver(self, edx);
}

static void(__fastcall *orgDodge)(void *, int, int);

static void __fastcall hkDodge(void *self, int edx, int direction)
{
	if (!Movement::IsHalfLife())
		orgDodge(self, edx, direction);
}

//
// The keys
//

void Movement::AfterCreateMove(usercmd_s *cmd)
{
	static cvar_t *s_forward = G::Engine.pfnGetCvarPointer("cl_forwardspeed");
	static cvar_t *s_back = G::Engine.pfnGetCvarPointer("cl_backspeed");
	static cvar_t *s_side = G::Engine.pfnGetCvarPointer("cl_sidespeed");

	if (atoi(G::Engine.PhysInfo_ValueForKey("hlm")) == 0)
		return;

	auto scale = [](float &move, const cvar_t *speed)
		{
			if (speed && speed->value > 0.0f)
				move *= KEY_SPEED / speed->value;
		};

	scale(cmd->forwardmove, cmd->forwardmove > 0.0f ? s_forward : s_back);
	scale(cmd->sidemove, s_side);
}

void Movement::OnMapStart()
{
	Ladders::Clear();
}

void Movement::Register()
{
	gWalk = Settings::Register("smn_move_speed", "100");
	gRecovery = Settings::Register("smn_stamina_recovery", "150");
	gSprint = Settings::Register("smn_sprint_speed", "100");
	gHeight = Settings::Register("smn_jump_height", "100");
	gScale = Settings::Register("smn_player_scale", "100");
	gNoFall = Settings::Register("smn_no_fall_damage", "0");
	gQuiet = Settings::Register("smn_no_breathing", "0");
	gNoSlow = Settings::Register("smn_no_slowdown", "0");
	gHalfLife = Settings::Register("smn_hl_movement", "0");
	gBhopCap = Settings::Register("smn_bhop_cap", "0");
}

template <Copy_t C>
static bool HookCopy(const Fixes::Module &module, std::initializer_list<uintptr_t> at)
{
	auto &&s = gState[C];
	auto next = at.begin();

	return module.Hook(*next++, hkMove<C>, &s.orgMove)
		&& module.Hook(*next++, hkLadder<C>, &s.orgLadder)
		&& module.Hook(*next++, hkLadderMove<C>, &s.orgLadderMove)
		&& module.Hook(*next++, hkUnDuck<C>, &s.orgUnDuck)
		&& module.Hook(*next++, hkViewPunch<C>, &s.orgViewPunch)
		&& module.Hook(*next++, hkCheckFalling<C>, &s.orgCheckFalling)
		&& module.Hook(*next++, hkPreventBhop<C>, &s.orgPreventBhop);
}

bool Movement::Install()
{
	const Fixes::Module server(M::GetModLib());
	const Fixes::Module client(M::GetClient());

	gIsInstalled = HookCopy<COPY_SERVER>(server, { 0x6F30, 0x6930, 0x6A40, 0x95B0, 0x9DD0, 0x3EF0, 0x8E70 })
		&& HookCopy<COPY_CLIENT>(client, { 0x13B70, 0x13570, 0x13680, 0x16300, 0x16B20, 0x10B40, 0x15B00 })
		&& server.Hook(0xE5030, hkJump, &orgJump)
		&& server.Hook(0xF4D70, hkStaminaThink, &orgStaminaThink)
		&& server.Hook(0xE4ED0, hkIsOnLadder, &orgIsOnLadder)
		&& server.Hook(0xF5DA0, hkIsOffTheGround, &orgIsOffTheGround)
		&& server.Hook(0xF6AA0, hkTripOver, &orgTripOver)
		&& server.Hook(0xDDE70, hkDodge, &orgDodge)
		&& server.Hook(0xEF2D0, hkPreThink, &orgPreThink);

	return gIsInstalled;
}
