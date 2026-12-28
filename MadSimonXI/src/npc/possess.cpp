#include "npc_internal.hpp"

#include <algorithm>
#include <string>
#include <utility>

#include "chaos/events.hpp"
#include "common/ui.hpp"
#include "utils/catalog.hpp"
#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

using namespace Npc;

enum Action_t { DO_IDLE = 1, DO_WALK = 3, DO_RUN = 4, DO_RANGE1 = 28, DO_RANGE2, DO_MELEE1, DO_MELEE2 };

//
// One enemy in the hands of the player. Its own thinking rests meanwhile, the
// buttons choose the animation, and the game does the rest with it: walking
// speed, sounds and hits all come from the animation.
//
struct Body_t
{
	int index = 0, serial = 0;
	Side_t side = SIDE_NORMAL;
	bool had_notarget = false;
	Vector simon_angles = Vector(0, 0, 0);

	float forward = 0.0f, right = 0.0f, yaw = 0.0f;
	int buttons = 0;
	int tapped = 0;			// Pressed since the last time it thought
	bool can_leave = false;	// The key has been up since it began

	float last_think = 0.0f;
	bool is_attacking = false;

	float height = 60.0f;	// Of its model, some crawl
	Vector look = Vector(0, 0, 0);		// Where the player looks, with the mouse
	Vector camera = Vector(0, 0, 0);	// And from where
	float camera_z = 0.0f, camera_time = 0.0f;
	bool is_boss = false;	// One with its own way to move
	float frags = 0.0f;
};

static Body_t gBody;

static edict_t *Body()
{
	auto ent = gBody.index > 0 ? U::Ent::Get(gBody.index) : nullptr;
	return ent && ent->serialnumber == gBody.serial ? ent : nullptr;
}

static bool CanDo(void *monster, int action) { return Call<int>(0xE950, monster, action) >= 0; } // LookupActivity
// Some have their own version of it, with other animations.
static void SetAction(void *monster, int action) { U::Ent::CallVirtual<void>(monster, U::Ent::SLOT_SET_ACTIVITY, action); }

// How tall it looks. The box around it is as high as a man for most of them.
static float HeightOf(edict_t *ent)
{
	const float scale = ent->v.scale > 0.0f ? ent->v.scale : 1.0f;
	auto header = static_cast<studiohdr_t *>(G::Server.pfnGetModelPtr(ent));
	if (!header || ent->v.sequence < 0 || ent->v.sequence >= header->numseq)
		return std::clamp(ent->v.maxs.z, 24.0f, 120.0f);

	auto sequence = reinterpret_cast<mstudioseqdesc_t *>(reinterpret_cast<BYTE *>(header) + header->seqindex) + ent->v.sequence;
	const float top = sequence->bbmax[2] * scale;
	return std::clamp(top > 10.0f ? min(top, max(ent->v.maxs.z, 24.0f) * 1.3f) : ent->v.maxs.z, 24.0f, 130.0f);
}

bool Npc::IsPossessing() { return gBody.index > 0; }
bool Npc::IsPossessed(const edict_t *ent) { return ent && IsPossessing() && ent == Body(); }
void Npc::ForgetPossessed() { gBody = {}; }

bool Npc::Possess(edict_t *ent)
{
	auto me = Player();
	auto monster = ent->pvPrivateData;
	if (me->v.health <= 0.0f || (ent->v.movetype != MOVETYPE_STEP && ent->v.movetype != MOVETYPE_FLY) || Member<int>(monster, MonsterState) == StateScript
		|| (ent->v.effects & EF_NODRAW))
		return false;

	gBody = {};
	gBody.index = U::Ent::IndexOf(ent);
	gBody.serial = ent->serialnumber;
	gBody.had_notarget = me->v.flags & FL_NOTARGET;
	gBody.last_think = Now();
	gBody.camera_z = ent->v.origin.z;

	// The view starts where the monster looks.
	G::Engine.GetViewAngles(gBody.simon_angles);
	Vector angles(10.0f, ent->v.angles.y, 0.0f);
	gBody.yaw = angles.y;
	gBody.look = angles;
	gBody.camera = ent->v.origin + Vector(0.0f, 0.0f, 60.0f);
	G::Engine.SetViewAngles(angles);

	// The others are against it now, and leave Simon alone.
	gBody.side = SideOf(ent);
	if (gBody.side == SIDE_NORMAL)
		SetSide(ent, SIDE_ALLY);
	for (int i = 2; i < U::Ent::Count(); i++)
	{
		if (auto other = U::Ent::Get(i); IsAlive(other) && (other == ent || Member<edict_t *>(other->pvPrivateData, Enemy) == me))
			ForgetEnemies(other);
	}

	StateOf(ent).frozen = false;
	me->v.flags |= FL_NOTARGET;

	// Book Simon has another set of animations while this is not zero.
	if (Chaos::IsBoss(ent))
		gBody.frags = std::exchange(ent->v.frags, 0.0f);

	gBody.is_boss = StartBoss(ent);
	if (!gBody.is_boss || HasBossAttack())
		SetAction(monster, DO_IDLE);
	gBody.height = HeightOf(ent);
	ThinkAgain(monster, 0.02f);
	G::Server.pfnSetView(me, ent);
	return true;
}

void Npc::StopPossessing()
{
	if (!IsPossessing())
		return;

	auto ent = Body();
	auto body = gBody;
	gBody = {};

	const bool walks = !body.is_boss || HasBossAttack();
	StopBoss(ent);

	if (IsAlive(ent))
	{
		SetSide(ent, body.side);
		ForgetEnemies(ent);
		if (walks)
			SetAction(ent->pvPrivateData, DO_IDLE);
		if (body.frags != 0.0f)
			ent->v.frags = body.frags;
	}

	if (auto me = Player())
	{
		if (!body.had_notarget)
			me->v.flags &= ~FL_NOTARGET;
		G::Server.pfnSetView(me, me);
	}
	G::Engine.SetViewAngles(body.simon_angles);
}

void Npc::UpdatePossessed()
{
	if (!IsPossessing())
		return;

	auto ent = Body();
	if (!IsAlive(ent) || Player()->v.health <= 0.0f || Member<int>(ent->pvPrivateData, MonsterState) == StateScript)
		StopPossessing();
	else
	{
		UpdateBoss();
		if (ThinksAlone() && Now() > gBody.last_think)
			ThinkPossessed(ent);
	}
}

// The one in front of it
static edict_t *FindVictim(const edict_t *ent)
{
	const float yaw = gBody.yaw / 57.29578f;
	const Vector ahead(cosf(yaw), sinf(yaw), 0.0f);
	edict_t *best = nullptr;
	float best_dot = 0.8f;

	for (int i = 2; i < U::Ent::Count(); i++)
	{
		auto other = U::Ent::Get(i);
		if (other == ent || !IsAlive(other))
			continue;

		const Vector to = other->v.origin - ent->v.origin;
		const float dot = DotProduct(to.Normalize(), ahead);
		if (to.Length() < 1500.0f && dot > best_dot)
		{
			best = other;
			best_dot = dot;
		}
	}
	return best;
}

static bool Attack(edict_t *ent, std::initializer_list<int> actions)
{
	auto monster = ent->pvPrivateData;
	for (int action : actions)
	{
		if (!CanDo(monster, action))
			continue;

		// Shots look for the enemy, not all of them check if there is one.
		if (action == DO_RANGE1 || action == DO_RANGE2)
		{
			auto victim = FindVictim(ent);
			if (!victim)
				continue;
			Member<edict_t *>(monster, Enemy) = victim;
			Member<int>(monster, Enemy + 4) = victim->serialnumber;
		}

		SetAction(monster, action);
		ent->v.frame = 0.0f;
		ent->v.ideal_yaw = gBody.yaw;
		gBody.is_attacking = true;
		return true;
	}
	return false;
}

// Along a wall if the way is blocked
static void Walk(edict_t *ent, float yaw, float distance)
{
	while (distance > 0.01f)
	{
		const float step = min(distance, 16.0f);
		distance -= step;

		bool has_moved = false;
		for (float turn : { 0.0f, 45.0f, -45.0f, 75.0f, -75.0f })
		{
			constexpr int Normal = 0; // WALKMOVE_NORMAL
			has_moved = G::Server.pfnWalkMove(ent, yaw + turn, step * cosf(turn / 57.29578f), Normal);
			if (has_moved)
				break;
		}
		if (!has_moved)
			return;
	}
}

// Quick at first, and calm at the end, so that it does not swing around.
static void TurnTo(edict_t *ent, float yaw, float passed)
{
	const float turn = remainderf(yaw - ent->v.angles.y, 360.0f), most = 420.0f * passed;
	ent->v.angles.y = fmodf(ent->v.angles.y + std::clamp(turn * (1.0f - expf(-passed * 12.0f)), -most, most) + 360.0f, 360.0f);
}

void Npc::ThinkPossessed(edict_t *ent)
{
	auto monster = ent->pvPrivateData;
	const float passed = std::clamp(Now() - gBody.last_think, 0.0f, 0.1f);
	gBody.last_think = Now();
	ThinkAgain(monster, 0.02f);

	if (gBody.is_attacking && Member<int>(monster, SequenceFinished))
		gBody.is_attacking = false;

	const int buttons = gBody.buttons | gBody.tapped;
	gBody.tapped = 0;

	Orders_t orders;
	orders.forward = gBody.forward;
	orders.right = gBody.right;
	orders.buttons = buttons;
	orders.camera = gBody.camera;
	orders.angles = gBody.look;
	orders.passed = passed;

	const bool flies = ent->v.movetype == MOVETYPE_FLY;
	if (MoveBoss(ent, orders))
	{
		if (flies)
			TurnTo(ent, gBody.yaw, passed);
		if (!ThinksAlone())
			Call<float>(0xEDA0, monster, 0.0f);
		return;
	}

	if (!gBody.is_attacking && !HasBossAttack() && !((buttons & IN_ATTACK) && Attack(ent, { DO_MELEE1, DO_MELEE2, DO_RANGE1 }))
		&& !((buttons & IN_ATTACK2) && Attack(ent, { DO_MELEE2, DO_RANGE1, DO_RANGE2, DO_MELEE1 })) || HasBossAttack())
	{
		int action = DO_IDLE;
		if (gBody.forward != 0.0f || gBody.right != 0.0f)
		{
			action = (buttons & (IN_RUN | IN_DUCK)) ? DO_WALK : DO_RUN;
			if (!CanDo(monster, action))
				action = action == DO_WALK ? DO_RUN : DO_WALK;
			if (!CanDo(monster, action))
				action = DO_IDLE; // It slides, better than not at all
			ent->v.ideal_yaw = gBody.yaw - atan2f(gBody.right, gBody.forward) * 57.29578f;
		}

		if (Member<int>(monster, MonsterActivity) != action || (action == DO_IDLE && Member<int>(monster, SequenceFinished)))
			SetAction(monster, action);
	}

	ent->v.framerate = std::clamp(gSpeed->value, 0.1f, 4.0f);

	TurnTo(ent, ent->v.ideal_yaw, passed);

	const bool wants_to_move = gBody.forward != 0.0f || gBody.right != 0.0f;
	if (flies)
		FlyPossessed(ent, orders, 180.0f * ent->v.framerate);
	else if (wants_to_move && !gBody.is_attacking)
	{
		const float speed = Member<float>(monster, GroundSpeed);
		Walk(ent, ent->v.ideal_yaw, (speed > 1.0f ? speed : 60.0f) * ent->v.framerate * passed);
	}

	const float interval = Call<float>(0xEDA0, monster, 0.0f); // StudioFrameAdvance
	Call<void>(0xE5F0, monster, interval); // DispatchAnimEvents, where the hits are
}

// Takes the keys away from Simon.
void Npc::AfterCreateMove(usercmd_t *cmd)
{
	if (!IsPossessing())
		return;

	gBody.yaw = cmd->viewangles[1];
	gBody.look = Vector(cmd->viewangles[0], cmd->viewangles[1], 0.0f);
	gBody.forward = fabsf(cmd->forwardmove) > 1.0f ? cmd->forwardmove : 0.0f;
	gBody.right = fabsf(cmd->sidemove) > 1.0f ? cmd->sidemove : 0.0f;
	gBody.buttons = cmd->buttons;
	gBody.tapped |= cmd->buttons;

	const bool uses = cmd->buttons & IN_USE;
	const bool leaves = uses && gBody.can_leave;
	gBody.can_leave |= !uses;

	for (int i = 0; i < 3; i++)
		cmd->viewangles[i] = gBody.simon_angles[i];
	cmd->forwardmove = cmd->sidemove = cmd->upmove = 0.0f;
	cmd->buttons = 0;
	cmd->impulse = 0;
	cmd->weaponselect = 0;

	if (leaves)
		StopPossessing();
}

// Where the model is drawn. The game lets it run after the real place, and a
// camera at the real one would make it jump on the screen.
static Vector DrawnOrigin(const edict_t *ent)
{
	auto drawn = G::Engine.GetEntityByIndex(U::Ent::IndexOf(ent));
	if (!drawn || (drawn->origin - ent->v.origin).Length() > 300.0f)
		return ent->v.origin;

	const float now = G::Engine.GetClientTime(), time = drawn->curstate.animtime, before = drawn->latched.prevanimtime;
	if (drawn->curstate.movetype != MOVETYPE_STEP)
		return drawn->origin;

	const float part = now < time + 1.0f && time != before ? (now - time) / (time - before) : 0.0f;
	const Vector step = drawn->origin - drawn->latched.prevorigin;
	return step.Length() > 100.0f ? drawn->origin : drawn->origin + step * std::clamp(part - 1.0f, -1.0f, 1.0f);
}

void Npc::OnCalcRefdef(ref_params_t *params)
{
	auto ent = IsPossessing() ? Body() : nullptr;
	if (!ent)
		return;

	Vector angles(std::clamp(params->cl_viewangles[0], -60.0f, 80.0f), params->cl_viewangles[1], 0.0f);
	Vector forward, right, up;
	G::Engine.pfnAngleVectors(angles, forward, right, up);

	Vector at = DrawnOrigin(ent);
	float height = gBody.height * 0.85f;
	if (BossFocus(ent, at))
		height = 10.0f;

	// Only steps and stairs are smoothed.
	const float passed = std::clamp(params->time - gBody.camera_time, 0.0f, 0.2f);
	gBody.camera_time = params->time;
	if (fabsf(at.z - gBody.camera_z) > 80.0f)
		gBody.camera_z = at.z;
	gBody.camera_z += (at.z - gBody.camera_z) * (1.0f - expf(-passed * 12.0f));
	at.z = gBody.camera_z;

	// Over the shoulder, further away from the big ones. The view goes over the
	// head of a small one, not along the floor.
	const float distance = std::clamp(gBody.height * 1.4f, 80.0f, 170.0f);
	const Vector head = at + Vector(0.0f, 0.0f, max(height, 10.0f) + max(40.0f - gBody.height, 0.0f) * 0.5f);
	TraceResult tr;
	G::Server.pfnTraceLine(head, head - forward * distance + right * (distance * 0.16f), ignore_monsters, ent, &tr);
	const Vector hit = tr.vecEndPos;
	gBody.camera = hit + (head - hit).Normalize() * 6.0f;

	for (int i = 0; i < 3; i++)
	{
		params->vieworg[i] = gBody.camera[i];
		params->viewangles[i] = angles[i];
		params->forward[i] = forward[i];
		params->right[i] = right[i];
		params->up[i] = up[i];
	}
}

void Npc::DrawPossessed()
{
	auto ent = IsPossessing() ? Body() : nullptr;
	if (!ent || Ui::IsOpen())
		return;

	const auto entry = U::Catalog::Find(U::Ent::Str(ent->v.classname));
	const std::string name = entry ? entry->name : "Enemy";
	const std::string hint = std::to_string(static_cast<int>(ent->v.health)) + " health.  " + BossKeys() + " Use returns to Simon.";

	const float w = max(U::Gfx::TextWidth(name.c_str(), 20), U::Gfx::TextWidth(hint.c_str(), 13)) + 40.0f;
	const float x = (U::Gfx::Width() - w) / 2.0f, y = 22.0f;
	U::Gfx::Panel(x, y, w, 62.0f);
	U::Gfx::SmearText(x + 18.0f, y + 10.0f, name.c_str(), 20, U::Gfx::White);
	U::Gfx::Text(x + 18.0f, y + 38.0f, hint.c_str(), 13, U::Gfx::Dim);
}
