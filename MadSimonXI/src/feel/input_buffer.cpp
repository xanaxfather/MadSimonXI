#include "feel.hpp"

#include "common/console_commands.hpp"
#include "common/settings.hpp"
#include "common/simon.h"
#include "fixes/patch.hpp"
#include "utils/ent_utils.hpp"

//
// A button that is pressed a moment before the game can take it was lost: the next shot
// while the pistol still kicks, a swing before the last one has ended, a dodge before the
// breath is back, a jump right before the ground. It is kept for a moment here, and given
// to the game as soon as it is ready. Nothing gets faster by that.
//

static cvar_t *gBuffer;
static kbutton_t *gDodge;

static constexpr float KEEP = 0.28f; // Longer ones feel like a button that is stuck
static constexpr float KEEP_MOVE = 0.2f;

static int gKept; // One button, the last one counts
static float gKeptUntil;
static const void *gKeptWeapon;
static int gKeptClip;

static int gUsed;

int CountKept()
{
	return gUsed;
}

static float gDodgeUntil, gJumpUntil;
static bool gHadJump, gHadDodge;

static bool IsOn()
{
	return gBuffer && gBuffer->value > 0.0f;
}

void Feel::BeforeThink(edict_t *ent)
{
	if (!IsOn() || !ent || !ent->pvPrivateData || (*P::gGlobals)->maxClients != 1 || ent != U::Ent::Get(1))
		return;

	const auto weapon = reinterpret_cast<CBasePlayerWeapon *>(U::Ent::HeldItem(ent));
	if (!weapon || ent->v.health <= 0 || (ent->v.flags & FL_FROZEN) || (gKept && weapon != gKeptWeapon))
	{
		gKept = 0;
		return;
	}

	const auto player = ent->pvPrivateData;
	auto &pressed = Fixes::Member<int>(player, 0x22B0);
	const float now = (*P::gGlobals)->time, hands = Fixes::Member<float>(player, 0x308);

	const auto is_ready = [&](int button)
		{
			if (now < hands || weapon->m_fInReload)
				return false;
			return (button == IN_ATTACK2 ? weapon->m_flNextSecondaryAttack : weapon->m_flNextPrimaryAttack) < now;
		};

	for (int button : { IN_ATTACK, IN_ATTACK2, IN_RELOAD })
	{
		if (!(pressed & button))
			continue;

		gKept = 0;
		if (is_ready(button) || (button == IN_RELOAD && weapon->m_fInReload))
			continue;

		gKept = button;
		gKeptUntil = now + KEEP;
		gKeptWeapon = weapon;
		gKeptClip = weapon->m_iClip;
		return; // It has only just been pressed, the game may take it as it is
	}

	if (!gKept)
		return;

	// Too late, or the game has taken it already, like a shotgun in the middle of loading
	if (now > gKeptUntil || gKeptUntil - now > KEEP || weapon->m_iClip < gKeptClip)
	{
		gKept = 0;
		return;
	}

	if (is_ready(gKept))
	{
		ent->v.button |= gKept;
		pressed |= gKept;
		gUsed++;
		gKept = 0;
	}
}

// The game asks for the dodge key in every frame while it is held, so holding it a little
// longer is enough. Its own rules say when it works.
static bool gHolds;

void Feel::BeforeCreateMove()
{
	gHolds = false;
	if (!gDodge || !IsOn())
		return;

	const float now = G::Engine.GetClientTime();
	const bool has_dodge = (gDodge->state & 1) != 0; // The game never clears the mark for "just pressed" of this key
	if (has_dodge && !gHadDodge)
		gDodgeUntil = now + KEEP_MOVE;
	gHadDodge = has_dodge;

	if (!has_dodge && now < gDodgeUntil && gDodgeUntil - now <= KEEP_MOVE)
	{
		gDodge->state |= 1;
		gHolds = true;
	}
}

void Feel::AfterCreateMove(usercmd_s *cmd)
{
	if (gHolds)
		gDodge->state &= ~1;

	const bool has_jump = (cmd->buttons & IN_JUMP) != 0;
	const bool is_new = has_jump && !gHadJump;
	gHadJump = has_jump;

	const CSimon &me = CSimon::Instance();
	const auto ent = me.GetEntity();
	if (!IsOn() || (C::bhop && C::bhop->value > 0.0f) || !ent || ent->free || ent->v.movetype != MOVETYPE_WALK || ent->v.waterlevel > 1)
	{
		gJumpUntil = 0.0f;
		return;
	}

	const float now = G::Engine.GetClientTime();
	const bool is_down = (ent->v.flags & FL_ONGROUND) != 0;
	if (is_new && !is_down)
		gJumpUntil = now + KEEP_MOVE;

	if (now >= gJumpUntil || gJumpUntil - now > KEEP_MOVE)
		return;

	// In the air the game only remembers that the key was down, and waits for another press
	if (is_down)
	{
		cmd->buttons |= IN_JUMP;
		gUsed++;
		gJumpUntil = 0.0f;
	}
	else
		cmd->buttons &= ~IN_JUMP;
}

void RegisterBuffer()
{
	gBuffer = Settings::Register("smn_input_buffer", "1");

	// push in_dodge; call KeyDown
	const Fixes::Module client(M::GetClient());
	const auto down = client.At<BYTE>(0x78EA0);
	if (down[0] == 0x68 && down[5] == 0xE8)
		gDodge = *reinterpret_cast<kbutton_t **>(down + 1);
}
