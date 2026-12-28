#include "npc_internal.hpp"

#include <algorithm>
#include <format>
#include <cstring>
#include <string>
#include <vector>

#include "chaos/events.hpp"
#include "utils/ent_utils.hpp"

using namespace Npc;

//
// The bosses that can not be moved like the other enemies: two fly, one shoots
// without an animation for it, and one only knows the way between four boxes. What
// their own thinking would do to Simon is done here to whoever they look at.
//
enum Kind_t { KIND_NONE, KIND_ROOF, KIND_WATRO, KIND_GUNNER, KIND_DOCTOR };

struct Head_t
{
	int index, serial;
	Vector direction;
	float until;
};

enum DoctorStep_t { STEP_HIDE, STEP_UP, STEP_AIM, STEP_BACK, STEP_RUN };

static struct
{
	Kind_t kind = KIND_NONE;
	float next_shot = 0.0f, hit_at = 0.0f;
	bool attacks = false;

	int box = 2, target = 2;
	DoctorStep_t step = STEP_HIDE;
	float aims_since = 0.0f;
	int shots = 0;
} gBoss;

static std::vector<Head_t> gHeads; // Thrown by the one on the roof

static int FindSequence(edict_t *ent, const char *name) { return Call<int>(0xE9B0, ent->pvPrivateData, name); }

static void SetSequence(edict_t *ent, const char *name)
{
	const int sequence = FindSequence(ent, name);
	if (sequence < 0)
		return;

	ent->v.sequence = sequence;
	ent->v.frame = 0.0f;
	Call<void>(0xE9E0, ent->pvPrivateData); // ResetSequenceInfo
}

static Vector Ahead(const Vector &angles)
{
	Vector forward;
	G::Engine.pfnAngleVectors(angles, forward, nullptr, nullptr);
	return forward;
}

bool Npc::StartBoss(edict_t *ent)
{
	gBoss = {};
	const std::string name = U::Ent::Str(ent->v.classname);

	if (name == "monster_roofboss")
		gBoss.kind = KIND_ROOF;
	else if (name == "monster_watro")
		gBoss.kind = KIND_WATRO;
	else if (name == "monster_booksimon")
		gBoss.kind = KIND_GUNNER;
	else if (name == "monster_doctorboss")
	{
		gBoss.kind = KIND_DOCTOR;
		gBoss.box = gBoss.target = std::clamp(Member<int>(ent->pvPrivateData, 0x370), 1, 4);
		SetSequence(ent, std::format("box{}hide", gBoss.box).c_str());
	}

	return gBoss.kind != KIND_NONE;
}

static edict_t *HeadOf(const Head_t &head)
{
	auto ent = U::Ent::Get(head.index);
	return ent && ent->serialnumber == head.serial ? ent : nullptr;
}

void Npc::StopBoss(edict_t *ent)
{
	for (auto &&head : gHeads)
		Chaos::RemoveEntity(HeadOf(head));
	gHeads.clear();

	if (IsAlive(ent))
	{
		auto boss = ent->pvPrivateData;
		switch (gBoss.kind)
		{
		case KIND_ROOF:
			Member<int>(boss, 0x368) = static_cast<int>(ent->v.origin.z); // The height it stays at
			SetSequence(ent, "idle");
			break;

		case KIND_WATRO:
			SetSequence(ent, "idle");
			ThinkAgain(boss, 0.1f);
			break;

		case KIND_DOCTOR:
			Member<int>(boss, 0x370) = gBoss.box;
			SetSequence(ent, std::format("box{}hide", gBoss.box).c_str());
			break;

		default:
			break;
		}
	}
	gBoss = {};
}

// Its thinking is a function of its own, so it can not be replaced like the others.
bool Npc::ThinksAlone() { return gBoss.kind == KIND_WATRO; }

// Where the camera looks, if that is not where the boss is
bool Npc::BossFocus(edict_t *ent, Vector &at)
{
	if (gBoss.kind != KIND_DOCTOR)
		return false;

	Vector angles;
	G::Server.pfnGetBonePosition(ent, 9, at, angles);
	return true;
}

// The first thing in the middle of the view
static Vector AimAt(edict_t *ent, const Orders_t &orders)
{
	TraceResult tr;
	G::Server.pfnTraceLine(orders.camera, orders.camera + Ahead(orders.angles) * 4096.0f, dont_ignore_monsters, ent, &tr);
	return tr.vecEndPos;
}

static void Shoot(edict_t *ent, const Orders_t &orders, const Vector &from, int count, float spread, float damage, const char *sound)
{
	const Vector direction = (AimAt(ent, orders) - from).Normalize();

	for (int i = 0; i < count; i++)
	{
		TraceResult tr;
		G::Server.pfnTraceLine(from, from + (direction + Chaos::RandomDir() * spread) * 4096.0f, dont_ignore_monsters, ent, &tr);

		if (IsAlive(tr.pHit))
			Chaos::HurtMonster(tr.pHit, damage);
		else
			G::Engine.pEfxAPI->R_SparkStreaks(tr.vecEndPos, 2, -60, 60);
	}

	Chaos::SoundAt(sound, from, 1.0f);
	Chaos::Light(140, from, 220.0f, Color(255, 190, 110), 0.1f);
}

static void ThrowHead(edict_t *ent, const Orders_t &orders)
{
	Vector from, angles;
	G::Server.pfnGetAttachment(ent, 0, from, angles);
	const Vector direction = (AimAt(ent, orders) - from).Normalize();

	using Create_t = CBaseEntity *(__cdecl *)(const char *, const Vector &, const Vector &, edict_t *);
	auto create = reinterpret_cast<Create_t>(reinterpret_cast<BYTE *>(M::GetModLib().Handle) + 0x17950);
	auto created = create("roofboss_head", from, orders.angles, ent);
	if (!created)
		return;

	// It would look for Simon on its own.
	auto head = EntOf(created);
	head->v.nextthink = Now() + 20.0f;
	head->v.solid = SOLID_NOT;
	gHeads.push_back({ U::Ent::IndexOf(head), head->serialnumber, direction, Now() + 6.0f });
	Chaos::SoundAt("roofboss/rb_headshoot.wav", from, 1.0f);
}

void Npc::UpdateBoss()
{
	if (gHeads.empty())
		return;

	const float passed = std::clamp((*P::gGlobals)->frametime, 0.0f, 0.1f);
	std::erase_if(gHeads, [=](Head_t &head)
		{
			auto ent = HeadOf(head);
			if (!ent)
				return true;

			TraceResult tr;
			const Vector from = ent->v.origin, to = from + head.direction * (450.0f * passed);
			G::Server.pfnTraceLine(from, to, ignore_monsters, ent, &tr);
			bool is_over = tr.flFraction < 1.0f || Now() > head.until;

			ent->v.velocity = Vector(0.0f, 0.0f, 0.0f);
			G::Server.pfnSetOrigin(ent, to);

			for (int i = 2; i < U::Ent::Count() && !is_over; i++)
			{
				auto other = U::Ent::Get(i);
				if (other != ent->v.owner && other != ent && IsAlive(other) && strcmp(U::Ent::Str(other->v.classname), "roofboss_head")
					&& ((other->v.absmin + other->v.absmax) * 0.5f - to).Length() < 55.0f)
				{
					Chaos::HurtMonster(other, 25.0f);
					is_over = true;
				}
			}

			if (is_over)
			{
				Chaos::SoundAt("roofboss/rb_headhit.wav", from, 1.0f);
				Chaos::RemoveEntity(ent);
			}
			return is_over;
		});
}

// Through the air, along what is in the way
static void Fly(edict_t *ent, const Orders_t &orders, float speed)
{
	const float yaw = orders.angles.y / 57.29578f;
	Vector way(cosf(yaw) * orders.forward + sinf(yaw) * orders.right, sinf(yaw) * orders.forward - cosf(yaw) * orders.right, 0.0f);
	if (way.Length() > 0.0f)
		way = way.Normalize();
	if (orders.buttons & IN_JUMP)
		way.z += 0.7f;
	if (orders.buttons & IN_DUCK)
		way.z -= 0.7f;
	if (way.Length() <= 0.0f)
		return;

	Vector left = way * (speed * orders.passed);
	for (int i = 0; i < 3; i++)
	{
		TraceResult tr;
		G::Server.pfnTraceMonsterHull(ent, ent->v.origin, ent->v.origin + left, ignore_monsters, ent, &tr);
		if (tr.fAllSolid || tr.fStartSolid)
			return;

		G::Server.pfnSetOrigin(ent, tr.vecEndPos);
		if (tr.flFraction >= 1.0f)
			return;

		left = left * (1.0f - tr.flFraction);
		left = left - tr.vecPlaneNormal * (DotProduct(left, tr.vecPlaneNormal) - 0.1f);
	}
}

void Npc::FlyPossessed(edict_t *ent, const Orders_t &orders, float speed) { Fly(ent, orders, speed); }

static void MoveRoofBoss(edict_t *ent, const Orders_t &orders)
{
	const bool attacks = orders.buttons & (IN_ATTACK | IN_ATTACK2);
	if (attacks != gBoss.attacks)
	{
		gBoss.attacks = attacks;
		gBoss.next_shot = Now() + 0.8f; // It has to open first
		SetSequence(ent, attacks ? "attack" : "idle");
		Chaos::SoundAt(attacks ? "roofboss/rb_stomopen.wav" : "roofboss/rb_stomclose.wav", ent->v.origin, 1.0f);
	}
	if (attacks && Now() >= gBoss.next_shot)
	{
		gBoss.next_shot = Now() + 0.7f;
		ThrowHead(ent, orders);
	}

	Fly(ent, orders, 200.0f);
}

static void MoveWatro(edict_t *ent, const Orders_t &orders)
{
	ThinkAgain(ent->pvPrivateData, 0.5f);

	if (!gBoss.attacks && (orders.buttons & (IN_ATTACK | IN_ATTACK2)))
	{
		gBoss.attacks = true;
		gBoss.hit_at = Now() + 0.45f;
		gBoss.next_shot = Now() + 1.2f;
		SetSequence(ent, "attack");
		Chaos::SoundAt("watro/watro_swing.wav", ent->v.origin, 1.0f);
	}

	if (gBoss.hit_at > 0.0f && Now() >= gBoss.hit_at)
	{
		gBoss.hit_at = 0.0f;
		const Vector at = ent->v.origin + Ahead(Vector(0.0f, ent->v.angles.y, 0.0f)) * 100.0f;
		for (int i = 2; i < U::Ent::Count(); i++)
		{
			auto other = U::Ent::Get(i);
			if (other != ent && IsAlive(other) && (other->v.origin - at).Length() < 128.0f)
			{
				Chaos::HurtMonster(other, 25.0f);
				Chaos::SoundAt("watro/watro_hit.wav", at, 1.0f);
			}
		}
	}

	if (gBoss.attacks && Now() >= gBoss.next_shot)
	{
		gBoss.attacks = false;
		SetSequence(ent, "idle");
	}

	Fly(ent, orders, 150.0f);
	Call<float>(0xEDA0, ent->pvPrivateData, 0.0f); // StudioFrameAdvance
}

static void MoveDoctor(edict_t *ent, const Orders_t &orders)
{
	const bool attacks = orders.buttons & (IN_ATTACK | IN_ATTACK2);
	const bool is_over = Member<int>(ent->pvPrivateData, SequenceFinished);
	auto play = [&](const char *what, DoctorStep_t step)
		{
			SetSequence(ent, std::format("box{}{}", gBoss.box, what).c_str());
			gBoss.step = step;
		};

	switch (gBoss.step)
	{
	case STEP_HIDE:
		if (attacks)
			play("getup", STEP_UP);
		else if (orders.right != 0.0f || orders.forward != 0.0f)
		{
			// The boxes are in a row. Whichever of the keys, it is the next or the one before.
			const int target = gBoss.box + ((orders.right != 0.0f ? orders.right : orders.forward) > 0.0f ? 1 : -1);
			const auto name = std::format("box{}runtobox{}", gBoss.box, target);
			if (target >= 1 && target <= 4 && FindSequence(ent, name.c_str()) >= 0)
			{
				gBoss.target = target;
				gBoss.step = STEP_RUN;
				SetSequence(ent, name.c_str());
			}
		}
		break;

	case STEP_UP:
		if (is_over)
		{
			play("shoot", STEP_AIM);
			gBoss.aims_since = Now();
		}
		break;

	case STEP_AIM:
		if (attacks)
		{
			gBoss.aims_since = Now();
			if (Now() >= gBoss.next_shot)
			{
				const bool has_revolver = ent->v.body == 1;
				Vector from;
				BossFocus(ent, from);
				Shoot(ent, orders, from, 1, 0.01f, has_revolver ? 60.0f : 30.0f, has_revolver ? "weapons/revolver/revolver_fire.wav" : "weapons/p345/p345_fire.wav");
				gBoss.next_shot = Now() + (has_revolver ? 0.9f : 0.45f);
			}
		}
		else if (Now() > gBoss.aims_since + 0.5f)
			play("getback", STEP_BACK);
		break;

	case STEP_BACK:
		if (is_over)
			play("hide", STEP_HIDE);
		break;

	case STEP_RUN:
		if (is_over)
		{
			gBoss.box = gBoss.target;
			play("hide", STEP_HIDE);
		}
		break;
	}
}

bool Npc::MoveBoss(edict_t *ent, const Orders_t &orders)
{
	switch (gBoss.kind)
	{
	case KIND_ROOF:
		MoveRoofBoss(ent, orders);
		return true;

	case KIND_WATRO:
		MoveWatro(ent, orders);
		return true;

	case KIND_DOCTOR:
		MoveDoctor(ent, orders);
		return true;

	case KIND_GUNNER:
		// It walks on its own, only the shots are missing.
		if ((orders.buttons & (IN_ATTACK | IN_ATTACK2)) && Now() >= gBoss.next_shot)
		{
			gBoss.next_shot = Now() + 1.1f;
			Shoot(ent, orders, ent->v.origin + Vector(0.0f, 0.0f, 45.0f), 5, 0.05f, 10.0f, "weapons/shotgun/shoot.wav");
		}
		return false;

	default:
		return false;
	}
}

// Those with a gun never hit with something else.
bool Npc::HasBossAttack() { return gBoss.kind == KIND_GUNNER; }

const char *Npc::BossKeys()
{
	switch (gBoss.kind)
	{
	case KIND_ROOF:
		return "Hold fire to throw heads, Jump and Duck change the height.";
	case KIND_WATRO:
		return "Fire hits, Jump and Duck change the height.";
	case KIND_DOCTOR:
		return "Left and right run to the next box, hold fire to shoot.";
	default:
		return "Fire attacks.";
	}
}
