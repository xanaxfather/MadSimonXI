#include "chaos_internal.hpp"

#include <algorithm>

#include "bots/bots.hpp"
#include "common/simon.h"
#include "player/weapons.hpp"

#include "utils/ent_utils.hpp"

using namespace Chaos;

// Player

edict_t *Chaos::Me()
{
	return CSimon::Instance().GetEntity();
}

int Chaos::Buttons()
{
	// The input buffer and the automatic jumps hide the jump key from the game while it is
	// pressed in the air, so that one is asked itself.
	return (Me()->v.button & ~IN_JUMP) | (P::in_jump->state & 1 ? IN_JUMP : 0);
}

CBasePlayer *Chaos::Player()
{
	return CSimon::Instance().GetPlayer();
}

Vector Chaos::Eyes()
{
	// Frames are still drawn when a game breaks off and Simon is gone
	const auto me = Me();
	return me ? me->v.origin + me->v.view_ofs : Vector(0.0f, 0.0f, 0.0f);
}

static Vector ViewAngles()
{
	Vector angles;
	G::Engine.GetViewAngles(angles);
	return angles;
}

Vector Chaos::Forward()
{
	Vector v;
	G::Engine.pfnAngleVectors(ViewAngles(), v, nullptr, nullptr);
	return v;
}

Vector Chaos::Right()
{
	Vector v;
	G::Engine.pfnAngleVectors(ViewAngles(), nullptr, v, nullptr);
	return v;
}

float Chaos::Yaw()
{
	return ViewAngles().y;
}

Vector YawToDir(float yaw)
{
	const float r = yaw * 3.14159265f / 180.0f;
	return Vector(cosf(r), sinf(r), 0.0f);
}

Vector Chaos::FlatForward()
{
	return YawToDir(Yaw());
}

bool Chaos::OnGround()
{
	return (Me()->v.flags & FL_ONGROUND) != 0;
}

// The player stays on the ground if he does not go up faster than 180.
void Chaos::Push(const Vector &velocity)
{
	Bots::PushAll(velocity);
	Me()->v.velocity = Me()->v.velocity + velocity;

	if (velocity.z > 0.0f)
	{
		Me()->v.flags &= ~FL_ONGROUND;
		Me()->v.groundentity = nullptr;
	}
}

bool HasRoom(const Vector &origin, edict_t *ignore, int ignore_monsters)
{
	const int contents = G::Server.pfnPointContents(origin);
	if (contents == CONTENTS_SOLID || contents == CONTENTS_SKY || contents == CONTENTS_LAVA || contents == CONTENTS_SLIME)
		return false;

	TraceResult tr;
	G::Server.pfnTraceHull(origin, origin, ignore_monsters, human_hull, ignore, &tr);
	return !tr.fStartSolid && !tr.fAllSolid;
}

bool Chaos::Teleport(const Vector &origin)
{
	// A bit higher if it is slightly in the floor.
	for (float lift : { 0.0f, 2.0f, 8.0f, 20.0f })
	{
		const Vector to = origin + Vector(0.0f, 0.0f, lift);
		if (!HasRoom(to, Me()))
			continue;

		Me()->v.velocity = G::ZeroVec;
		G::Server.pfnSetOrigin(Me(), to);
		return true;
	}

	return false;
}

bool Chaos::CanKill()
{
	return gChaosLethal->value > 0.0f;
}

void TakeDamage(void *entity, entvars_t *by, float damage, int bits)
{
	U::Ent::CallVirtual<int>(entity, U::Ent::SLOT_TAKEDAMAGE, by, by, damage, bits);
}

void Chaos::Hurt(float damage)
{
	Bots::HurtAll(damage, CanKill());
	auto &&v = Me()->v;
	if (v.health <= 0.0f || (v.flags & FL_GODMODE))
		return;

	if (!CanKill())
		damage = min(damage, v.health - 1.0f);

	if (damage <= 0.0f)
		return;

	// Without the game's own function: it has armor, difficulty and a death that
	// may be somebody's fault to think of.
	if (damage < v.health)
	{
		v.health -= damage;
		v.dmg_take += damage;
		Punch(Random(-3.0f, 3.0f), Random(-3.0f, 3.0f), 0.0f);
		return;
	}

	auto world = &U::Ent::Get(0)->v;
	TakeDamage(Player(), reinterpret_cast<entvars_t *>(world), damage + 1.0f, DMG_GENERIC);
}

void Chaos::Heal(float amount)
{
	Bots::HealAll(amount);
	auto &&v = Me()->v;
	if (v.health > 0.0f)
		v.health = std::clamp(v.health + amount, 1.0f, max(v.health, v.max_health > 0.0f ? v.max_health : 100.0f));
}

void Chaos::Shake(float amplitude, float duration)
{
	Vector origin = Me()->v.origin;
	P::UTIL_ScreenShake(&origin, amplitude, 120.0f, duration, 1000.0f);
}

void Chaos::Punch(float pitch, float yaw, float roll)
{
	Me()->v.punchangle = Me()->v.punchangle + Vector(pitch, yaw, roll);
}

void Chaos::Run(const std::string &command)
{
	G::Engine.pfnClientCmd(const_cast<char *>((command + "\n").c_str()));
}

// Weapons

CBasePlayerWeapon *Chaos::Gun()
{
	auto item = U::Ent::HeldItem();
	if (!item || !item->pev)
		return nullptr;

	// Melee weapons have no clip. Too many bullets means it is something else.
	auto gun = reinterpret_cast<CBasePlayerWeapon *>(item);
	return gun->m_iClip >= 0 && gun->m_iClip <= 200 ? gun : nullptr;
}

// Two weapons at once are an item of their own, and their bullets are in Simon's own data.
std::vector<int *> Chaos::Clips()
{
	auto gun = Gun();
	if (!gun)
		return {};
	if (strcmp(U::Ent::Str(gun->pev->classname), "weapon_dualweapon"))
		return { &gun->m_iClip };

	auto simon = static_cast<BYTE *>(Me()->pvPrivateData);
	auto both = reinterpret_cast<BYTE *>(gun);
	std::vector<int *> clips; // The other hand can hold a phone or a knife
	if (Weapons::IsGun(*reinterpret_cast<int *>(both + 0x204)))
		clips.push_back(reinterpret_cast<int *>(simon + 0x5DC));
	if (Weapons::IsGun(*reinterpret_cast<int *>(both + 0x200)))
		clips.push_back(reinterpret_cast<int *>(simon + 0x5E0));
	return clips;
}

void Chaos::ClipsChanged()
{
	auto gun = Gun();
	auto update = reinterpret_cast<void(__fastcall *)(void *, int)>(reinterpret_cast<BYTE *>(M::GetModLib().Handle) + 0x36540);
	const BYTE start[] = { 0x53, 0x56, 0x57, 0x8B, 0xF9, 0xBB, 0x14, 0x25 };
	if (gun && !strcmp(U::Ent::Str(gun->pev->classname), "weapon_dualweapon") && !memcmp(update, start, sizeof(start)))
		update(gun, 0);
}

static int gShots;

int Chaos::Shots()
{
	return gShots;
}

namespace Chaos
{
	void CountShots()
	{
		static CBasePlayerWeapon *s_gun;
		static int s_clip;
		static float s_trigger;

		// With Infinite ammo or two weapons no magazine gets empty, so most of the events about
		// bullets did nothing. The game's own function for a shot knows better.
		if (const int fired = Weapons::TakeShots(); fired >= 0)
		{
			gShots = min(fired, 3);
			return;
		}

		auto gun = Gun();
		gShots = 0;

		// A burst goes on for a moment after the trigger is released.
		if ((Me()->v.button & IN_ATTACK) || s_trigger > Now())
			s_trigger = Now();

		// More than that at once is a magazine that was taken out.
		if (gun && gun == s_gun && gun->m_iClip < s_clip && s_clip - gun->m_iClip <= 3 && Now() - s_trigger < 0.4f)
			gShots = s_clip - gun->m_iClip;

		s_gun = gun;
		s_clip = gun ? gun->m_iClip : 0;
	}
}

bool Chaos::Aim(TraceResult *tr)
{
	const Vector eyes = Eyes();
	G::Server.pfnTraceLine(eyes, eyes + Forward() * 8192.0f, dont_ignore_monsters, Me(), tr);
	return tr->flFraction < 1.0f && !tr->fStartSolid;
}

void Chaos::Decal(const TraceResult &tr, const char *name)
{
	// The game has its own decals. The ones of the engine are never drawn.
	const int message = G::Server.pfnRegUserMsg("customdecal", -1); // It already exists, this finds it
	if (!message)
		return;

	G::Server.pfnMessageBegin(MSG_BROADCAST, message, nullptr, nullptr);
	for (int i = 0; i < 3; i++)
		G::Server.pfnWriteCoord((&tr.vecEndPos.x)[i]);
	for (int i = 0; i < 3; i++)
		G::Server.pfnWriteCoord((&tr.vecPlaneNormal.x)[i]);
	G::Server.pfnWriteByte(0); // Not kept in saved games
	G::Server.pfnWriteString(name);
	G::Server.pfnMessageEnd();
}
