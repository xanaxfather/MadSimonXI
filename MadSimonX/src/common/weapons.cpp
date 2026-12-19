#include "weapons.hpp"
#include "common/settings.hpp"
#include "fixes/patch.hpp"
#include "utils/ent_utils.hpp"
#include <algorithm>

static cvar_t *gRecoil, *gSpread, *gReload, *gAuto, *gRate;
static void (*orgThink)(edict_t *);
static void *gShooter;
static bool gFired;
static cvar_t *gPenetrate, *gSpeed, *gReach, *gDual;
static int gOffhand, gSerial;
static int gDamage, gBullet;
static int gThroughHits, gSwings, gFastSwings;
static float gLastReach;

void Weapons::Reset()
{
	gThroughHits = gSwings = gFastSwings = 0;
	gLastReach = 0;
	gOffhand = 0;
}

static CBasePlayerWeapon *Pinned()
{
	if (!gOffhand || !gDual || gDual->value <= 0 || (*P::gGlobals)->maxClients != 1)
		return nullptr;
	auto ent = U::Ent::Get(gOffhand);
	auto me = U::Ent::Get(1);
	if (!ent || ent->free || ent->serialnumber != gSerial || !ent->pvPrivateData || !me || ent->v.owner != me)
	{
		gOffhand = 0;
		return nullptr;
	}
	return static_cast<CBasePlayerWeapon *>(ent->pvPrivateData);
}

const char *Weapons::Offhand()
{
	auto weapon = Pinned();
	return weapon ? U::Ent::Str(weapon->pev->classname) : "None";
}

static void Pin()
{
	auto me = U::Ent::Get(1);
	if (!me || !me->pvPrivateData || (*P::gGlobals)->maxClients != 1 || !gDual->value)
		return G::Engine.Con_Printf("Enable Dual wield anything in single player first.\n");
	auto held = U::Ent::HeldItem(me);
	if (Pinned() || !held || held->m_iId == 15)
		gOffhand = 0;
	else
	{
		auto ent = held->pev->pContainingEntity;
		gOffhand = U::Ent::IndexOf(ent);
		gSerial = ent->serialnumber;
	}
	G::Engine.Con_Printf("Offhand: %s\n", Weapons::Offhand());
}

static bool Melee(int id)
{
	return id == 6 || id == 12 || id == 16 || id == 18 || id == 24;
}

static float Reach(edict_t *skip)
{
	return gReach && gReach->value > 1 && (*P::gGlobals)->maxClients == 1 && skip == U::Ent::Get(1)
		? std::clamp(gReach->value, 1.f, 10.f) : 1.f;
}

static void Swing(const Vector &start, const Vector &end, int flags, edict_t *skip, TraceResult *tr)
{
	const float scale = Reach(skip);
	gSwings++;
	gLastReach = (end - start).Length() * scale;
	G::Server.pfnTraceLine(start, start + (end - start) * scale, flags, skip, tr);
}

static void Sweep(const Vector &start, const Vector &end, int flags, int hull, edict_t *skip, TraceResult *tr)
{
	G::Server.pfnTraceHull(start, start + (end - start) * Reach(skip), flags, hull, skip, tr);
}

// Test the actual pellet segment against each monster's collision bounds.
// Keep the original trace for decals, breakables and the first hit.
static bool Crosses(const Vector &start, const Vector &delta, const entvars_t &v)
{
	float nearHit = 0, farHit = 1;
	for (int axis = 0; axis < 3; ++axis)
	{
		float lo = v.absmin[axis] - start[axis], hi = v.absmax[axis] - start[axis];
		if (fabs(delta[axis]) < 0.0001f)
		{
			if (lo > 0 || hi < 0)
				return false;
			continue;
		}
		lo /= delta[axis];
		hi /= delta[axis];
		if (lo > hi)
			std::swap(lo, hi);
		nearHit = max(nearHit, lo);
		farHit = min(farHit, hi);
		if (nearHit > farHit)
			return false;
	}
	return true;
}

static void BulletTrace(const Vector &start, const Vector &end, int flags, edict_t *skip, TraceResult *tr)
{
	G::Server.pfnTraceLine(start, end, flags, skip, tr);
	if (!gShooter || !skip || skip->pvPrivateData != gShooter || gPenetrate->value <= 0 || gDamage <= 0 || tr->flFraction >= 1)
		return;

	// The hunting rifle already continues through its first monster.
	edict_t *second = nullptr;
	if (gBullet == 23 && tr->pHit && (tr->pHit->v.flags & FL_MONSTER))
	{
		TraceResult next{};
		G::Server.pfnTraceLine(tr->vecEndPos, end, flags, tr->pHit, &next);
		second = next.pHit;
	}

	const auto count = U::Ent::Count();
	for (int i = 2; i < count; ++i)
	{
		auto ent = U::Ent::Get(i);
		if (!ent || ent->free || !ent->pvPrivateData || ent == tr->pHit || ent == second || !(ent->v.flags & FL_MONSTER)
			|| !ent->v.takedamage || ent->v.health <= 0 || !Crosses(start, end - start, ent->v))
			continue;
		const float damage = G::Engine.pfnGetCvarFloat("smn_one_hit_kills") > 0 ? max(float(gDamage), ent->v.health + ent->v.armorvalue + 1)
			: gDamage * std::clamp(G::Engine.pfnGetCvarFloat("smn_damage_multiplier"), 0.f, 100.f);
		if (damage > 0)
		{
			gThroughHits++;
			U::Ent::CallVirtual<int>(ent->pvPrivateData, U::Ent::SLOT_TAKEDAMAGE, &skip->v, &skip->v, damage, DMG_BULLET);
		}
	}
}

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
		gDamage = damage;
		gBullet = type;
		if (gSpread->value > 0)
			spread = Vector(0, 0, 0);
	}
	return orgFire(self, 0, result, shots, from, aim, spread, distance, type, tracer, damage, attacker, seed);
}

static void SpeedSwing(edict_t *ent, CBasePlayerWeapon *weapon, float before, float think)
{
	const float now = (*P::gGlobals)->time;
	if (!Melee(weapon->m_iId) || gSpeed->value <= 1 || weapon->m_flNextPrimaryAttack <= now
		|| weapon->m_flNextPrimaryAttack == before || ent->v.nextthink == think || ent->v.nextthink <= now)
		return;
	gFastSwings++;
	const float speed = std::clamp(gSpeed->value, 1.f, 5.f);
	weapon->m_flNextPrimaryAttack = now + (weapon->m_flNextPrimaryAttack - now) / speed;
	ent->v.nextthink = now + (ent->v.nextthink - now) / speed;
}

static void Think(edict_t *ent)
{
	if (!ent || !ent->pvPrivateData || (*P::gGlobals)->maxClients != 1 || ent != U::Ent::Get(1)
		|| !gRate || (gRate->value == 1 && !gAuto->value && !gRecoil->value && !gSpread->value && !gReload->value && !gPenetrate->value && gSpeed->value == 1 && !gOffhand))
		return orgThink(ent);

	if (gDual->value <= 0)
		gOffhand = 0;
	auto gun = reinterpret_cast<CBasePlayerWeapon *>(U::Ent::HeldItem(ent));
	if (!gun || gun->m_iId == 15 || ent->v.health <= 0)
		return orgThink(ent);

	auto player = static_cast<CBasePlayer *>(ent->pvPrivateData);
	const int loaded = gun->m_iClip;
	const float primary = gun->m_flNextPrimaryAttack, think = ent->v.nextthink;
	auto other = Pinned();
	const bool off = other && other != gun && (ent->v.button & IN_ATTACK2) && !(ent->v.flags & FL_FROZEN);
	if (off)
		ent->v.button &= ~IN_ATTACK2;
	const Vector punch = ent->v.punchangle, speed = ent->v.vuser3;
	// The Steam player layout differs from the SDK after the inventory.
	auto &buttons = Fixes::Member<int>(player, 0x22B0);
	const bool repeat = gAuto->value > 0 && loaded > 0 && (ent->v.button & IN_ATTACK) && !(buttons & IN_ATTACK);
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
	if (off)
		ent->v.button |= IN_ATTACK2;
	if (U::Ent::HeldItem(ent) != gun)
		return;
	SpeedSwing(ent, gun, primary, think);
	if (off && other == Pinned() && other->m_pPlayer == player && other->m_iClip != 0 && other->m_flNextPrimaryAttack <= (*P::gGlobals)->time
		&& ((buttons & IN_ATTACK2) || gAuto->value > 0 || Melee(other->m_iId)))
	{
		const int old = buttons, animation = ent->v.weaponanim, clip = other->m_iClip;
		const auto input = ent->v.button;
		const float delay = other->m_flNextPrimaryAttack, pending = ent->v.nextthink;
		buttons |= IN_ATTACK;
		ent->v.button |= IN_ATTACK;
		const bool mainShot = gFired;
		gFired = false;
		gShooter = player;
		// CBasePlayerWeapon::PrimaryAttack on the actual inventory weapon.
		U::Ent::CallVirtual<void>(other, static_cast<U::Ent::VirtualSlot_t>(105));
		gShooter = nullptr;
		buttons = old;
		ent->v.button = input;
		ent->v.weaponanim = animation;
		if (other == Pinned())
		{
			SpeedSwing(ent, other, delay, pending);
			if (gFired && gRecoil->value > 0)
			{
				ent->v.punchangle = punch;
				ent->v.vuser3 = speed;
				other->m_flCurrentKick = 0;
			}
			if (gFired && gReload->value > 0 && other->m_iClip < clip)
				other->m_iClip = clip;
		}
		gFired = mainShot;
	}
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
	gPenetrate = Settings::Register("smn_infinite_penetration", "0");
	gSpeed = Settings::Register("smn_melee_speed", "1");
	gReach = Settings::Register("smn_melee_reach", "1");
	gDual = Settings::Register("smn_dual_anything", "0");
	G::Engine.pfnAddCommand("smn_offhand", Pin);
	G::Engine.pfnAddCommand("smn_weapon_stats", [] {
		G::Engine.Con_Printf("Melee traces: %i, accelerated swings: %i, last reach: %.1f units, penetrating hits: %i. Offhand: %s\n",
			gSwings, gFastSwings, gLastReach, gThroughHits, Weapons::Offhand());
	});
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
	if (!server.Call(0x88FEC, 0x11A800, BulletTrace))
		return false;
	for (auto line : { 0xE6C50, 0xE6F20, 0xE71D5, 0xE7525, 0xE7855, 0xE7B80, 0xE7E35, 0xE8171, 0xE8500, 0xE887A })
		if (!server.Call(line, 0x11A800, Swing))
			return false;
	for (auto hull : { 0xE6C87, 0xE6F57, 0xE7226, 0xE757A, 0xE78AA, 0xE7BB7, 0xE7EA2, 0xE81C6, 0xE8555, 0xE88CF })
		if (!server.Call(hull, 0x11A7E0, Sweep))
			return false;
	orgThink = P::EntityInterface->pfnPlayerPostThink;
	P::EntityInterface->pfnPlayerPostThink = Think;
	return true;
}
