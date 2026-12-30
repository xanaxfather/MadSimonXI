#include "weapons.hpp"
#include "bots/bots.hpp"
#include "common/settings.hpp"
#include "feel/feel.hpp"
#include "feel/controller.hpp"
#include "fixes/patch.hpp"
#include "utils/ent_utils.hpp"
#include <algorithm>
#include <utility>

static cvar_t *gRecoil, *gSpread, *gReload, *gAuto, *gRate;
static void (*orgThink)(edict_t *);
static void *gShooter;
static bool gFired;
static cvar_t *gPenetrate, *gSpeed, *gReach;
static int gSwingId, gSwingSequence;
static float gSwingEnd, gSwingRate, gLeftEnd, gLeftRate;
static int gDualShots;
static int gDamage, gBullet;
static int gThroughHits, gSwings, gFastSwings;
static float gLastReach, gRenderedSpeed;

void Weapons::Reset()
{
	gThroughHits = gSwings = gFastSwings = 0;
	gLastReach = 0;
	gRenderedSpeed = 1;
	gDualShots = 0;
	gLeftEnd = gSwingEnd = 0;
}

float Weapons::SwingRate(int sequence)
{
	auto me = U::Ent::Get(1);
	auto held = me ? U::Ent::HeldItem(me) : nullptr;
	if (held && held->m_iId == gSwingId && sequence == gSwingSequence && (*P::gGlobals)->time < gSwingEnd)
	{
		gRenderedSpeed = gSwingRate;
		return gSwingRate;
	}
	return 1.f;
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
	const Vector there = start + (end - start) * scale;
	G::Server.pfnTraceLine(start, there, flags, skip, tr);
	Feel::OnTrace(start, there, *tr, skip, true);
}

static void Sweep(const Vector &start, const Vector &end, int flags, int hull, edict_t *skip, TraceResult *tr)
{
	const Vector there = start + (end - start) * Reach(skip);
	G::Server.pfnTraceHull(start, there, flags, hull, skip, tr);
	Feel::OnTrace(start, there, *tr, skip, true);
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
	Feel::OnTrace(start, end, *tr, skip, false);
	Pad::OnShot(skip);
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
static int gShots;

static Vector *__fastcall Fire(void *self, int, Vector *result, unsigned shots, Vector from, Vector aim,
	Vector spread, float distance, int type, int tracer, int damage, entvars_t *attacker, int seed)
{
	if (auto simon = U::Ent::Get(1); self && simon && self == simon->pvPrivateData)
		gShots++;
	if (self && self == gShooter)
	{
		gFired = true;
		gDamage = damage;
		gBullet = type;
		if (gSpread->value > 0)
			spread = Vector(0, 0, 0);
	}
	Bots::SteadyShot(self, shots, from, aim, spread);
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
	gSwingRate = speed;
	gSwingId = weapon->m_iId;
	gSwingSequence = ent->v.weaponanim;
	gSwingEnd = weapon->m_flNextPrimaryAttack;
	weapon->m_flNextPrimaryAttack = now + (weapon->m_flNextPrimaryAttack - now) / speed;
	ent->v.nextthink = now + (ent->v.nextthink - now) / speed;
}

float Weapons::LeftSwingRate()
{
	if (gLeftEnd > 0 && (*P::gGlobals)->time < gLeftEnd)
	{
		gRenderedSpeed = gLeftRate;
		return gLeftRate;
	}
	return 1;
}

static bool Gun(int id)
{
	return id == 3 || id == 7 || id == 14 || id == 19 || id == 21;
}

static void DualThink(edict_t *ent, CBasePlayerWeapon *gun)
{
	using Fixes::Member;
	auto player = ent->pvPrivateData;
	const int left = Member<int>(player, 0x1E70), right = Member<int>(player, 0x1E74);
	const float primary = gun->m_flNextPrimaryAttack, secondary = gun->m_flNextSecondaryAttack;
	const float think = ent->v.nextthink;
	auto server = M::GetModLib().Handle;
	// The left baton and branch schedule their impact on the dual controller.
	auto &impact = Member<float>(server, 0x2119DC);
	const float oldImpact = impact;
	auto &buttons = Member<int>(player, 0x22B0);
	const int mask = (Gun(left) && Member<int>(player, 0x5DC) > 0 ? IN_ATTACK : 0)
		| (Gun(right) && Member<int>(player, 0x5E0) > 0 ? IN_ATTACK2 : 0);
	const int added = gAuto->value > 0 ? mask & ent->v.button & ~buttons : 0;
	buttons |= added;
	orgThink(ent);
	if (ent->free || ent->pvPrivateData != player)
		return;
	buttons &= ~added;
	if (U::Ent::HeldItem(ent) != gun)
		return;

	const float now = (*P::gGlobals)->time;
	const bool l = (ent->v.button & IN_ATTACK) && primary <= now && gun->m_flNextPrimaryAttack > now;
	const bool r = (ent->v.button & IN_ATTACK2) && secondary <= now && gun->m_flNextSecondaryAttack > now;
	gDualShots += (l && Gun(left)) + (r && Gun(right));
	const float rate = std::clamp(gSpeed->value, 1.f, 5.f);
	if (rate <= 1)
		return;
	auto shorten = [=](float &time) { time = now + (time - now) / rate; };
	if (l && Melee(left))
	{
		gFastSwings++;
		gLeftRate = rate;
		gLeftEnd = gun->m_flNextPrimaryAttack;
		shorten(gun->m_flNextPrimaryAttack);
		if (left != 6 && impact != oldImpact && impact > now)
			shorten(impact);
	}
	if (r && Melee(right))
	{
		gFastSwings++;
		gSwingRate = rate;
		gSwingId = 15;
		gSwingSequence = ent->v.weaponanim;
		gSwingEnd = gun->m_flNextSecondaryAttack;
		shorten(gun->m_flNextSecondaryAttack);
	}
	if (((l && left == 6) || (r && Melee(right))) && ent->v.nextthink != think && ent->v.nextthink > now)
		shorten(ent->v.nextthink);
}

static void Think(edict_t *ent)
{
	Feel::BeforeThink(ent);

	if (!ent || !ent->pvPrivateData || (*P::gGlobals)->maxClients != 1 || ent != U::Ent::Get(1)
		|| !gRate || (gRate->value == 1 && !gAuto->value && !gRecoil->value && !gSpread->value && !gReload->value && !gPenetrate->value && gSpeed->value == 1))
		return orgThink(ent);

	auto gun = reinterpret_cast<CBasePlayerWeapon *>(U::Ent::HeldItem(ent));
	if (!gun || ent->v.health <= 0)
		return orgThink(ent);
	if (gun->m_iId == 15)
		return DualThink(ent, gun);

	auto player = static_cast<CBasePlayer *>(ent->pvPrivateData);
	const int loaded = gun->m_iClip;
	const float primary = gun->m_flNextPrimaryAttack, think = ent->v.nextthink;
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
	if (U::Ent::HeldItem(ent) != gun)
		return;
	SpeedSwing(ent, gun, primary, think);
	if (!gFired)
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
	G::Engine.pfnAddCommand("smn_weapon_stats", [] {
		G::Engine.Con_Printf("Dual firearm attacks: %i\n", gDualShots);
		G::Engine.Con_Printf("Melee traces: %i, accelerated swings: %i, last reach: %.1f units, penetrating hits: %i, last swing animation: %.1fx.\n",
			gSwings, gFastSwings, gLastReach, gThroughHits, gRenderedSpeed);
	});
	gRecoil = Settings::Register("smn_no_recoil", "0");
	gSpread = Settings::Register("smn_no_spread", "0");
	gReload = Settings::Register("smn_no_reload", "0");
	gAuto = Settings::Register("smn_full_auto", "0");
	gRate = Settings::Register("smn_fire_rate", "1");
}

bool Weapons::IsGun(int id)
{
	return Gun(id);
}

int Weapons::TakeShots()
{
	return orgFire ? std::exchange(gShots, 0) : -1;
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
