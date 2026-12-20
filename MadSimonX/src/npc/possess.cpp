#include "npc_internal.hpp"

#include <algorithm>
#include <string>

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

	Vector camera = Vector(0, 0, 0);
	float camera_time = 0.0f;
};

static Body_t gBody;

static edict_t *Body()
{
	auto ent = gBody.index > 0 ? U::Ent::Get(gBody.index) : nullptr;
	return ent && ent->serialnumber == gBody.serial ? ent : nullptr;
}

template <typename Result_t, typename... Args_t>
static Result_t Call(uintptr_t at, void *self, Args_t... args)
{
	using Func_t = Result_t(__thiscall *)(void *, Args_t...);
	return reinterpret_cast<Func_t>(reinterpret_cast<BYTE *>(M::GetModLib().Handle) + at)(self, args...);
}

static bool CanDo(void *monster, int action) { return Call<int>(0xE950, monster, action) >= 0; } // LookupActivity
static void SetAction(void *monster, int action) { Call<void>(0xC1F50, monster, action); } // SetActivity

bool Npc::IsPossessing() { return gBody.index > 0; }
bool Npc::IsPossessed(const edict_t *ent) { return ent && IsPossessing() && ent == Body(); }
void Npc::ForgetPossessed() { gBody = {}; }

bool Npc::Possess(edict_t *ent)
{
	auto me = Player();
	auto monster = ent->pvPrivateData;
	if (me->v.health <= 0.0f || Chaos::IsBoss(ent) || ent->v.movetype != MOVETYPE_STEP || Member<int>(monster, MonsterState) == StateScript
		|| (!CanDo(monster, DO_WALK) && !CanDo(monster, DO_RUN)))
		return false;

	gBody = {};
	gBody.index = U::Ent::IndexOf(ent);
	gBody.serial = ent->serialnumber;
	gBody.had_notarget = me->v.flags & FL_NOTARGET;
	gBody.last_think = Now();
	gBody.camera = ent->v.origin;

	// The view starts where the monster looks.
	G::Engine.GetViewAngles(gBody.simon_angles);
	Vector angles(10.0f, ent->v.angles.y, 0.0f);
	gBody.yaw = angles.y;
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
	SetAction(monster, DO_IDLE);
	ThinkAgain(monster, 0.03f);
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

	if (IsAlive(ent))
	{
		SetSide(ent, body.side);
		ForgetEnemies(ent);
		SetAction(ent->pvPrivateData, DO_IDLE);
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

void Npc::ThinkPossessed(edict_t *ent)
{
	auto monster = ent->pvPrivateData;
	const float passed = std::clamp(Now() - gBody.last_think, 0.0f, 0.1f);
	gBody.last_think = Now();
	ThinkAgain(monster, 0.03f);

	if (gBody.is_attacking && Member<int>(monster, SequenceFinished))
		gBody.is_attacking = false;

	const int buttons = gBody.buttons | gBody.tapped;
	gBody.tapped = 0;

	if (!gBody.is_attacking && !((buttons & IN_ATTACK) && Attack(ent, { DO_MELEE1, DO_MELEE2, DO_RANGE1 }))
		&& !((buttons & IN_ATTACK2) && Attack(ent, { DO_MELEE2, DO_RANGE1, DO_RANGE2, DO_MELEE1 })))
	{
		int action = DO_IDLE;
		if (gBody.forward != 0.0f || gBody.right != 0.0f)
		{
			action = (buttons & (IN_RUN | IN_DUCK)) ? DO_WALK : DO_RUN;
			if (!CanDo(monster, action))
				action = action == DO_WALK ? DO_RUN : DO_WALK;
			ent->v.ideal_yaw = gBody.yaw - atan2f(gBody.right, gBody.forward) * 57.29578f;
		}

		if (Member<int>(monster, MonsterActivity) != action || (action == DO_IDLE && Member<int>(monster, SequenceFinished)))
			SetAction(monster, action);
	}

	ent->v.framerate = std::clamp(gSpeed->value, 0.1f, 4.0f);

	const float turn = remainderf(ent->v.ideal_yaw - ent->v.angles.y, 360.0f), most = 540.0f * passed;
	ent->v.angles.y = fmodf(ent->v.angles.y + std::clamp(turn, -most, most) + 360.0f, 360.0f);

	const int action = Member<int>(monster, MonsterActivity);
	if (action == DO_WALK || action == DO_RUN)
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

void Npc::OnCalcRefdef(ref_params_t *params)
{
	auto ent = IsPossessing() ? Body() : nullptr;
	if (!ent)
		return;

	Vector angles(std::clamp(params->cl_viewangles[0], -60.0f, 80.0f), params->cl_viewangles[1], 0.0f);
	Vector forward, right, up;
	G::Engine.pfnAngleVectors(angles, forward, right, up);

	// It moves in small steps, the camera does not.
	const float passed = std::clamp(params->time - gBody.camera_time, 0.0f, 0.2f);
	gBody.camera_time = params->time;
	if ((ent->v.origin - gBody.camera).Length() > 200.0f)
		gBody.camera = ent->v.origin;
	gBody.camera = gBody.camera + (ent->v.origin - gBody.camera) * (1.0f - expf(-passed * 14.0f));

	const Vector head = gBody.camera + Vector(0.0f, 0.0f, std::clamp(ent->v.maxs.z, 24.0f, 90.0f));
	TraceResult tr;
	G::Server.pfnTraceLine(head, head - forward * 120.0f + right * 14.0f, ignore_monsters, ent, &tr);
	const Vector hit = tr.vecEndPos;
	const Vector at = hit + (head - hit).Normalize() * 5.0f;

	for (int i = 0; i < 3; i++)
	{
		params->vieworg[i] = at[i];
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
	const std::string hint = std::to_string(static_cast<int>(ent->v.health)) + " health.  Fire attacks, Use returns to Simon.";

	const float w = max(U::Gfx::TextWidth(name.c_str(), 20), U::Gfx::TextWidth(hint.c_str(), 13)) + 40.0f;
	const float x = (U::Gfx::Width() - w) / 2.0f, y = U::Gfx::Height - 92.0f;
	U::Gfx::Panel(x, y, w, 62.0f);
	U::Gfx::SmearText(x + 18.0f, y + 10.0f, name.c_str(), 20, U::Gfx::White);
	U::Gfx::Text(x + 18.0f, y + 38.0f, hint.c_str(), 13, U::Gfx::Dim);
}
