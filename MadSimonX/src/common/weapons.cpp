#include "weapons.hpp"
#include "common/settings.hpp"
#include "fixes/patch.hpp"
#include "utils/ent_utils.hpp"
#include <algorithm>

static cvar_t *gRecoil, *gSpread, *gReload, *gAuto, *gRate;
static void (*orgThink)(edict_t *);
static void *gShooter;
static bool gFired;

// The x86 game passes the returned Vector's address before the shot count.
static Vector *__fastcall Fire(void *self, int, Vector *result, unsigned shots, Vector from, Vector aim,
	Vector spread, float distance, int type, int tracer, int damage, entvars_t *attacker, int seed);
static decltype(&Fire) orgFire;

static Vector *__fastcall Fire(void *self, int, Vector *result, unsigned shots, Vector from, Vector aim,
	Vector spread, float distance, int type, int tracer, int damage, entvars_t *attacker, int seed)
{
	if (self && self == gShooter)
	{
		gFired = true;
		if (gSpread->value > 0)
			spread = Vector(0, 0, 0);
	}
	return orgFire(self, 0, result, shots, from, aim, spread, distance, type, tracer, damage, attacker, seed);
}

static void Think(edict_t *ent)
{
	if (!ent || !ent->pvPrivateData || (*P::gGlobals)->maxClients != 1 || ent != U::Ent::Get(1)
		|| !gRate || (gRate->value == 1 && !gAuto->value && !gRecoil->value && !gSpread->value && !gReload->value))
		return orgThink(ent);

	auto gun = reinterpret_cast<CBasePlayerWeapon *>(U::Ent::HeldItem(ent));
	if (!gun || gun->m_iClip < 0 || gun->m_iClip > 200)
		return orgThink(ent);

	auto player = static_cast<CBasePlayer *>(ent->pvPrivateData);
	const int loaded = gun->m_iClip;
	const Vector punch = ent->v.punchangle, speed = ent->v.vuser3;
	// The Steam player layout differs from the SDK after the inventory.
	auto &buttons = Fixes::Member<int>(player, 0x22B0);
	const bool repeat = gAuto->value > 0 && loaded && (ent->v.button & IN_ATTACK) && !(buttons & IN_ATTACK);
	if (repeat)
		buttons |= IN_ATTACK;

	gShooter = player;
	gFired = false;
	orgThink(ent);
	gShooter = nullptr;
	if (ent->free || ent->pvPrivateData != player)
		return;
	if (repeat)
		buttons &= ~IN_ATTACK;
	if (!gFired || U::Ent::HeldItem(ent) != gun)
		return;

	// Only undo the impulse from a firing frame. Keep existing camera motion.
	if (gRecoil->value > 0)
	{
		ent->v.punchangle = punch;
		ent->v.vuser3 = speed;
		gun->m_flCurrentKick = 0;
	}
	if (gReload->value > 0 && gun->m_iClip < loaded)
		gun->m_iClip = loaded;

	const float now = (*P::gGlobals)->time;
	if (gRate->value > 1 && gun->m_flNextPrimaryAttack > now && !gun->m_fInReload)
		gun->m_flNextPrimaryAttack = now + (gun->m_flNextPrimaryAttack - now) / std::clamp(gRate->value, 1.f, 10.f);
}

void Weapons::Register()
{
	gRecoil = Settings::Register("smn_no_recoil", "0");
	gSpread = Settings::Register("smn_no_spread", "0");
	gReload = Settings::Register("smn_no_reload", "0");
	gAuto = Settings::Register("smn_full_auto", "0");
	gRate = Settings::Register("smn_fire_rate", "1");
}

bool Weapons::Install()
{
	const Fixes::Module server(M::GetModLib());
	const BYTE start[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x7C, 0x53, 0x56 };
	const BYTE trigger[] = { 0xF6, 0x80, 0xB0, 0x22, 0, 0, 1 };
	if (memcmp(server.At<BYTE>(0x446BB), trigger, sizeof(trigger))
		|| memcmp(server.At<BYTE>(0x88CA0), start, sizeof(start)) || !server.Hook(0x88CA0, Fire, &orgFire))
		return false;
	orgThink = P::EntityInterface->pfnPlayerPostThink;
	P::EntityInterface->pfnPlayerPostThink = Think;
	return true;
}
