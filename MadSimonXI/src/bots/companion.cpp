#include "bots_internal.hpp"

#include <algorithm>
#include <cstring>

#include "chaos/events.hpp"
#include "fixes/patch.hpp"
#include "utils/ent_utils.hpp"

#include "hlsdk/engine/studio.h"

using namespace Bots;

//
// The body of a bot in the story. The engine only has the slot of Simon there, so
// this is a monster_generic that never thinks itself: everything it does comes from
// here. Monsters can see and hurt it like any other ally. It is never saved.
//

constexpr float Armor = 1000000.0f; // Nothing kills the monster itself. What is missing is the damage.
constexpr float PlayerFall = 800.0f;

struct Weapon_t
{
	const char *name, *part;		// Of its model
	const char *idle, *shoot, *reload;
	const char *sound;
	int clip, pellets;
	float damage, gap, spread, reload_time, range;
	int group;						// 0 pistols, 1 big ones, 2 melee
};

static const Weapon_t c_weapons[] = {
	{ "Glock 19", "glock", "pistol_idle", "pistol_shoot", "pistol_reload", "weapons/glock/glock_fire.wav", 15, 1, 13.0f, 0.24f, 0.020f, 2.1f, 2500.0f, 0 },
	{ "P345", "p345", "pistol_idle", "pistol_shoot", "p345_reload", "weapons/p345/p345_fire.wav", 8, 1, 20.0f, 0.28f, 0.018f, 2.7f, 2500.0f, 0 },
	{ "VP70", "vp70", "vp70_idle", "vp70_shoot", "vp70_reload", "weapons/vp70/vp70_fire.wav", 18, 1, 15.0f, 0.22f, 0.022f, 2.6f, 2500.0f, 0 },
	{ "Revolver", "revolver", "pistol_idle", "pistol_shoot", "revolver_reload_start", "weapons/revolver/revolver_fire.wav", 6, 1, 40.0f, 0.60f, 0.012f, 3.4f, 3000.0f, 0 },
	{ "Shotgun", "shotgun", "shotgun_idle", "shotgun_shoot", "shotgun_reload_insert", "weapons/shotgun/shoot.wav", 6, 8, 5.0f, 0.95f, 0.070f, 3.6f, 1200.0f, 1 },
	{ "M16", "m16", "m16_idle", "m16_shoot", "m16_reload", "weapons/m16/m16_fire.wav", 30, 1, 16.0f, 0.12f, 0.030f, 3.0f, 3500.0f, 1 },
	{ "Hunting rifle", "rifle", "rifle_idle", "rifle_shoot", "rifle_reload_start", "weapons/rifle/rifle_fire.wav", 5, 1, 70.0f, 1.60f, 0.004f, 3.8f, 4000.0f, 1 },
	{ "Nightstick", "nightstick", "nightstick_idle", "nightstick_attack", "", "weapons/melee_swing.wav", 0, 0, 11.0f, 1.00f, 0.0f, 0.0f, 62.0f, 2 },
	{ "Sledgehammer", "sledgehammer", "sledgehammer_idle", "sledgehammer_attack", "", "weapons/melee_swing.wav", 0, 0, 45.0f, 2.60f, 0.0f, 0.0f, 66.0f, 2 },
};
constexpr int WeaponCount = static_cast<int>(std::size(c_weapons));
constexpr int Spare = 7; // Everybody has a nightstick, too
constexpr const char *LightModel = "models/weapons/flashlight/p_flashlight.mdl";

static BYTE *gGame;

static const Weapon_t &OwnOf(const Bot_t &bot) { return c_weapons[std::clamp(bot.weapon, 0, WeaponCount - 1)]; }
static const Weapon_t &WeaponOf(const Bot_t &bot) { return bot.uses_melee ? c_weapons[Spare] : OwnOf(bot); } // In its hand
static int ClipOf(const Bot_t &bot) { return OwnOf(bot).clip * (bot.is_dual ? 2 : 1); }
bool Bots::IsMelee(const Bot_t &bot) { return WeaponOf(bot).group == 2; }
void Bots::AddPartner(const Bot_t &bot, float dist, float hits, float &damage, float &rate)
{
	const auto &weapon = OwnOf(bot);
	if (weapon.group == 2)
		return;
	damage += 1e6f; // They never run out
	const float shot = weapon.damage * (weapon.pellets > 1 ? weapon.pellets * (dist < 300.0f ? 0.6f : 0.25f) : 1.0f) * hits * gDamage->value;
	rate += shot / (weapon.gap + TalentOf(bot).pause) * 0.7f;
}
bool Bots::OwnsGun(const Bot_t &bot) { return OwnOf(bot).group != 2; }
bool Bots::IsBig(const Bot_t &bot) { return WeaponOf(bot).group == 1; }
float Bots::Loaded(const Bot_t &bot) { return OwnOf(bot).clip ? static_cast<float>(bot.clip) / ClipOf(bot) : 1.0f; }
const char *Bots::WeaponName(const Bot_t &bot) { return OwnOf(bot).name; }
const char *Bots::HandsOf(const Bot_t &bot) { return bot.is_dual ? "two guns" : WeaponOf(bot).name; }

void Bots::ChooseWeapon(Bot_t &bot)
{
	const int loadout = static_cast<int>(gLoadout->value);
	std::vector<int> fitting;
	for (int i = 0; i < WeaponCount; i++)
	{
		const int group = c_weapons[i].group;
		if (loadout == 1 ? true : loadout == 2 ? group == 1 : loadout == 3 ? group == 2 : group == 0)
			fitting.push_back(i);
	}
	bot.weapon = fitting[static_cast<size_t>(Random(0.0f, static_cast<float>(fitting.size()) - 0.01f))];
	bot.uses_melee = bot.is_dual = false;
	bot.clip = ClipOf(bot);
	bot.reload_until = 0.0f;
}

// The nightstick for what is not worth a bullet, and a second gun for what needs many
void Bots::TendHands(Bot_t &bot, const edict_t *foe)
{
	if (Now() < bot.next_weapon || Now() < bot.act_until)
		return;
	const bool uses_melee = OwnsGun(bot) && foe && PrefersMelee(bot, foe);
	const bool is_dual = gDual->value > 0.0f && OwnOf(bot).group == 0 && !uses_melee && !bot.has_light && foe && NeedsTwoGuns(bot, foe);
	if (uses_melee == bot.uses_melee && (is_dual == bot.is_dual || (foe && bot.is_dual && !bot.has_light && !uses_melee)))
		return;
	bot.next_weapon = Now() + 1.5f;
	bot.reload_until = 0.0f;
	bot.uses_melee = uses_melee;
	if (is_dual != bot.is_dual)
	{
		bot.is_dual = is_dual;
		bot.clip = is_dual ? bot.clip + OwnOf(bot).clip : min(bot.clip, OwnOf(bot).clip);
	}
}

static std::string HandModel(const Weapon_t &weapon)
{
	const std::string part = weapon.part;
	return "police/models/weapons/" + part + "/p_" + part + ".mdl";
}

static std::string BodyModel(const Bot_t &bot)
{
	const std::string name = "police" + std::to_string(bot.look);
	return "models/player/" + name + "/" + name + ".mdl";
}

static bool Load(const Bot_t &bot)
{
	const bool is_first = std::none_of(gBots.begin(), gBots.end(), [](auto &&other) { return other->Ent() != nullptr; });
	if (!U::Ent::LateLoading::HasRoom(5, is_first ? 40 : 2))
		return U::Ent::LateLoading::FindModel(HandModel(OwnOf(bot)).c_str()) && U::Ent::LateLoading::FindModel(BodyModel(bot).c_str());
	U::Ent::LateLoading loading;
	for (auto &&model : { HandModel(OwnOf(bot)), HandModel(c_weapons[Spare]), std::string(LightModel) })
	{
		if (!U::Ent::LateLoading::FindModel(model.c_str()))
			G::Server.pfnPrecacheModel(const_cast<char *>(U::Ent::KeepName(model.c_str())));
	}
	for (auto sound : { OwnOf(bot).sound, "weapons/melee_hit.wav", "weapons/weapon_fire_empty.wav", "common/npc_step1.wav", "common/npc_step2.wav", "common/npc_step3.wav", "common/npc_step4.wav",
		"player/police/MorphineInjection/Morphine1.wav", "player/police/Pain/Pain1.wav", "player/police/Pain/Pain2.wav", "player/police/Pain/Pain3.wav", "player/police/Death/death1.wav" })
		G::Server.pfnPrecacheSound(const_cast<char *>(sound));
	for (int i = 1; i <= 7; i++)
		G::Server.pfnPrecacheSound(const_cast<char *>(U::Ent::KeepName(("player/police/adlib/follow_" + std::to_string(i) + ".wav").c_str())));
	for (int i = 1; i <= 5; i++)
		G::Server.pfnPrecacheSound(const_cast<char *>(U::Ent::KeepName(("player/police/adlib/help_" + std::to_string(i) + ".wav").c_str())));
	for (int i = 1; i <= 9; i++)
		G::Server.pfnPrecacheSound(const_cast<char *>(U::Ent::KeepName(("player/police/adlib/something_" + std::to_string(i) + ".wav").c_str())));
	return true;
}

void Bots::PlaceAt(Bot_t &bot, const Vector &feet)
{
	auto ent = bot.Ent();
	G::Server.pfnSetOrigin(ent, feet + Vector(0.0f, 0.0f, bot.is_ducked ? 18.0f : 36.0f));
	ent->v.effects |= EF_NOINTERP;
	bot.fall = 0.0f;
	bot.speed = Vector(0.0f, 0.0f, 0.0f);
}

bool Bots::Appear(Bot_t &bot, edict_t *leader)
{
	Vector feet;
	bot.why = !gGame ? "This copy of the game is not supported" : U::Ent::FreeSlots() < 48 ? "This map is full" : !SpotBeside(leader, feet) ? "No room beside you" : "";
	if (*bot.why)
		return false;

	if (bot.weapon < 0)
		ChooseWeapon(bot);
	if (!Load(bot))
	{
		// This map has no room for more models. Two can share theirs.
		const auto other = std::find_if(gBots.begin(), gBots.end(), [](auto &&other) { return other->Ent() != nullptr; });
		bot.why = "This map can not load more models or sounds";
		if (other == gBots.end())
			return false;
		bot.look = (*other)->look;
		bot.weapon = (*other)->weapon;
		bot.why = "";
	}

	const std::string model = BodyModel(bot);
	const auto string = [](const char *text) { return static_cast<string_t>(U::Ent::KeepName(text) - (*P::gGlobals)->pStringBase); };

	edict_t *ent = nullptr;
	{
		U::Ent::LateLoading loading;
		ent = G::Server.pfnCreateNamedEntity(string("monster_generic"));
		if (!ent || ent->free || !ent->pvPrivateData)
			return false;
		ent->v.model = string(model.c_str());
		ent->v.origin = feet + Vector(0.0f, 0.0f, 36.0f);
		ent->v.angles = Vector(0.0f, leader->v.v_angle.y, 0.0f);
		G::EntityInterface.pfnSpawn(ent);
	}
	if (ent->free || (ent->v.flags & FL_KILLME))
		return false;

	bot.body.Set(ent);
	bot.is_client = false;
	bot.born = Now();
	bot.is_ducked = false;
	bot.view = Vector(0.0f, leader->v.v_angle.y, 0.0f);
	bot.last_health = bot.health;

	auto &v = ent->v;
	G::Server.pfnSetSize(ent, Vector(-16.0f, -16.0f, -36.0f), Vector(16.0f, 16.0f, 36.0f));
	v.solid = SOLID_SLIDEBOX;
	v.movetype = MOVETYPE_NOCLIP;
	v.gravity = 0.0f;
	v.velocity = Vector(0.0f, 0.0f, 0.0f);
	v.flags |= FL_MONSTER;
	v.flags &= ~FL_ONGROUND;
	v.health = v.max_health = Armor;
	v.takedamage = DAMAGE_AIM;
	v.view_ofs = Vector(0.0f, 0.0f, 28.0f);
	v.owner = leader; // They walk through each other
	v.nextthink = 0.0f;
	G::Server.pfnSetOrigin(ent, v.origin);
	return true;
}

void Bots::Vanish(Bot_t &bot)
{
	PutBack(bot);
	if (auto ent = bot.Ent())
	{
		ent->v.owner = nullptr;
		U::Ent::Remove(ent);
	}
	bot.body = {};
}

// Animation

static int SequenceOf(edict_t *ent, const char *name, float *seconds = nullptr)
{
	auto header = static_cast<studiohdr_t *>(G::Server.pfnGetModelPtr(ent));
	if (!header || !*name)
		return -1;
	auto sequence = reinterpret_cast<mstudioseqdesc_t *>(reinterpret_cast<BYTE *>(header) + header->seqindex);
	for (int i = 0; i < header->numseq; i++)
	{
		if (_stricmp(sequence[i].label, name))
			continue;
		if (seconds)
			*seconds = sequence[i].numframes / max(sequence[i].fps, 1.0f);
		return i;
	}
	return -1;
}

static void Play(edict_t *ent, int sequence, bool again = false)
{
	if (sequence < 0 || (ent->v.sequence == sequence && !again))
		return;
	ent->v.sequence = sequence;
	ent->v.frame = 0.0f;
	ent->v.animtime = Now();
	ent->v.framerate = 1.0f;
}

static void Act(Bot_t &bot, const char *name)
{
	float seconds = 0.5f;
	auto ent = bot.Ent();
	const int sequence = SequenceOf(ent, name, &seconds);
	if (sequence < 0)
		return;
	Play(ent, sequence, true);
	bot.act_until = Now() + seconds * 0.95f;
}

static void Sound(edict_t *ent, int channel, const char *name, float volume = 1.0f)
{
	G::Server.pfnEmitSound(ent, channel, name, volume, ATTN_NORM, 0, static_cast<int>(Random(96.0f, 104.0f)));
}

static void Animate(Bot_t &bot)
{
	auto ent = bot.Ent();
	const auto &weapon = WeaponOf(bot);
	if (bot.is_down)
	{
		bot.gait = 0;
		if (Now() < bot.act_until)
			return;
		// It stays on the last picture.
		const int lying = SequenceOf(ent, "death");
		if (ent->v.sequence != lying)
			Play(ent, lying);
		ent->v.frame = 254.0f;
		ent->v.framerate = 0.0f;
		return;
	}

	const float speed = bot.speed.Length();
	bot.gait = max(SequenceOf(ent, bot.is_ducked ? speed > 10.0f ? "crouch_crouch" : "crouch_idle" : speed > 260.0f ? "run" : speed > 10.0f ? "walk" : "idle"), 0);
	if (Now() >= bot.act_until)
		Play(ent, SequenceOf(ent, weapon.idle));

	if (speed > 60.0f && bot.on_ground && Now() > bot.step_at)
	{
		static constexpr const char *c_steps[] = { "common/npc_step1.wav", "common/npc_step2.wav", "common/npc_step3.wav", "common/npc_step4.wav" };
		bot.step_at = Now() + (speed > 260.0f ? 0.31f : 0.48f);
		Sound(ent, CHAN_BODY, c_steps[static_cast<int>(Random(0.0f, 3.99f))], 0.35f);
	}
}

// Weapons

// Lets shots go through, or not, as the player has chosen.
struct Pass_t
{
	edict_t *ent;
	edict_t *owner;
	Pass_t(edict_t *ent, bool is_solid) : ent(ent), owner(ent->v.owner)
	{
		if (is_solid)
			ent->v.owner = nullptr;
	}
	~Pass_t() { ent->v.owner = owner; }
};

void Bots::ShootAs(edict_t *ent, int pellets, const Vector &from, const Vector &dir, float spread, float range, float damage)
{
	using Fire_t = void(__thiscall *)(void *, unsigned long, Vector, Vector, Vector, float, int, int, int, entvars_t *);
	reinterpret_cast<Fire_t>(gGame + 0x884F0)(ent->pvPrivateData, pellets, from, dir, Vector(spread, spread, spread), range, 3, 2, max(static_cast<int>(damage + 0.5f), 1), &ent->v);
}

// The saw counts the blows until it falls. Lying there, it is only hurt from behind.
static void HitSaw(Bot_t &bot, edict_t *saw, float damage)
{
	auto ent = bot.Ent();
	constexpr int Melee = DMG_CLUB | 1 << 26;
	if (saw->v.skin == 1)
	{
		if (DotProduct(Forward(Vector(0.0f, saw->v.angles.y, 0.0f)), Middle(ent) - Middle(saw)) < 0.0f)
			U::Ent::CallVirtual<int>(saw->pvPrivateData, U::Ent::SLOT_TAKEDAMAGE, &ent->v, &ent->v, damage * 2.0f, Melee);
		return;
	}
	TraceResult tr = {};
	tr.vecEndPos = Middle(saw);
	tr.pHit = saw;
	tr.iHitgroup = 2; // The chest
	U::Ent::CallVirtual<void>(saw->pvPrivateData, U::Ent::SLOT_TRACEATTACK, &ent->v, damage, Forward(bot.view), &tr, Melee);
}

static void Fire(Bot_t &bot)
{
	auto ent = bot.Ent();
	const auto &weapon = WeaponOf(bot);
	if (Now() < bot.next_shot || Now() < bot.reload_until)
		return;

	if (weapon.group != 2 && bot.clip <= 0)
	{
		bot.reload_until = Now() + weapon.reload_time * (bot.is_dual ? 1.6f : 1.0f);
		Act(bot, weapon.reload);
		bot.act_until = bot.reload_until;
		return;
	}

	// Slower at what is far away, and automatic ones in short bursts
	auto aimed = bot.target.Get();
	const float dist = aimed ? (Middle(aimed) - Eyes(ent)).Length() : 0.0f;
	bot.next_shot = Now() + (weapon.gap * (dist > 800.0f ? 1.8f : dist > 400.0f ? 1.3f : 1.0f) + TalentOf(bot).pause * Random(0.6f, 1.4f)) * (bot.is_dual ? 0.6f : 1.0f);
	if (weapon.group == 1 && weapon.gap < 0.2f && ++bot.burst >= (dist < 200.0f ? 9 : dist < 500.0f ? 5 : 3))
	{
		bot.burst = 0;
		bot.next_shot += 0.35f;
	}
	Act(bot, weapon.shoot);
	Sound(ent, CHAN_WEAPON, weapon.sound);

	const float damage = weapon.damage * std::clamp(gDamage->value, 0.0f, 10.0f);
	const Vector dir = Forward(bot.view), from = Eyes(ent);

	if (weapon.group == 2)
	{
		auto target = bot.target.Get();
		if (!target || (Middle(target) - from).Length() > weapon.range + 24.0f + target->v.size.x * 0.5f)
			return;
		Sound(ent, CHAN_ITEM, "weapons/melee_hit.wav");
		if (damage > 0.0f && IsKind(target, KIND_SAW))
			HitSaw(bot, target, damage);
		else if (damage > 0.0f)
			U::Ent::CallVirtual<int>(target->pvPrivateData, U::Ent::SLOT_TAKEDAMAGE, &ent->v, &ent->v, damage, static_cast<int>(DMG_CLUB));
		return;
	}

	bot.clip--;
	ent->v.effects |= EF_MUZZLEFLASH;
	G::Server.pfnMakeVectors(bot.view);
	const Pass_t pass(ent, gHurtPlayer->value > 0.0f);
	if (damage <= 0.0f)
		return;
	ShootAs(ent, weapon.pellets, from, dir, weapon.spread * (bot.is_dual ? 1.5f : 1.0f) * (weapon.pellets > 1 ? 0.5f + 0.5f * SpreadOf(bot) : SpreadOf(bot)), weapon.range, damage);
}

// Walking. The game moves monsters in another way, which gets stuck too easily.

static void Trace(const Bot_t &bot, const Vector &from, const Vector &to, TraceResult &tr)
{
	G::Server.pfnTraceHull(from, to, ignore_monsters, bot.is_ducked ? head_hull : human_hull, nullptr, &tr);
}

static Vector Slide(const Bot_t &bot, Vector at, Vector way)
{
	for (int i = 0; i < 3 && way.Length() > 0.05f; i++)
	{
		TraceResult tr;
		Trace(bot, at, at + way, tr);
		if (tr.fAllSolid)
			break;
		at = tr.vecEndPos;
		if (tr.flFraction >= 1.0f)
			break;
		way = way * (1.0f - tr.flFraction);
		way = way - tr.vecPlaneNormal * (DotProduct(way, tr.vecPlaneNormal) * 1.01f);
	}
	return at;
}

void Bots::MoveCompanion(Bot_t &bot, const Command_t &command)
{
	auto ent = bot.Ent();
	auto &v = ent->v;
	const float dt = min(Passed(), 0.1f);
	const Vector feet = Feet(ent);

	// It only stands up where there is room.
	const bool ducks = command.duck || (bot.is_ducked && !Fits(feet, false));
	if (ducks != bot.is_ducked)
	{
		bot.is_ducked = ducks;
		G::Server.pfnSetSize(ent, Vector(-16.0f, -16.0f, ducks ? -18.0f : -36.0f), Vector(16.0f, 16.0f, ducks ? 18.0f : 36.0f));
		G::Server.pfnSetOrigin(ent, feet + Vector(0.0f, 0.0f, ducks ? 18.0f : 36.0f));
		v.view_ofs = Vector(0.0f, 0.0f, ducks ? 12.0f : 28.0f);
	}

	// Lifts and trains take it along.
	if (auto ground = bot.on_ground ? bot.ground.Get() : nullptr; ground && ground->v.velocity.Length() > 1.0f)
	{
		TraceResult tr;
		const Vector there = v.origin + ground->v.velocity * dt;
		Trace(bot, there + Vector(0.0f, 0.0f, 4.0f), there, tr);
		if (!tr.fStartSolid)
			G::Server.pfnSetOrigin(ent, tr.vecEndPos);
	}

	const Vector start = v.origin;
	Vector at = start;
	const Vector wanted = bot.is_down ? Vector(0.0f, 0.0f, 0.0f) : command.move * (ducks ? min(command.speed, 110.0f) : command.speed);
	const Vector change = wanted - bot.speed;
	// In the air it keeps its speed. Chaos can make the ground slippery, and people light.
	static cvar_t *const s_friction = G::Engine.pfnGetCvarPointer("sv_friction"), *const s_gravity = G::Engine.pfnGetCvarPointer("sv_gravity");
	const float grip = s_friction ? std::clamp(s_friction->value / 4.0f, 0.06f, 1.0f) : 1.0f;
	const float most = (bot.on_ground ? 1400.0f * grip : bot.speed.Length() > wanted.Length() ? 150.0f : 900.0f) * dt, size = change.Length();
	const float fast = bot.speed.Length();
	const bool lands = bot.on_ground && command.jump;
	if (command.hop && !bot.is_down && !ducks && fast > 150.0f && (!bot.on_ground || lands))
	{
		// A bunny hop: no ground slows it down, and pulling to the side in the air makes it faster
		const float now = AnglesTo(G::ZeroVec, bot.speed).y, to = AnglesTo(G::ZeroVec, command.move).y;
		bot.speed = Forward(Vector(0.0f, TurnTo(now, to, 190.0f * dt), 0.0f)) * (fast < 500.0f ? fast + 75.0f * dt : fast);
		if (lands)
			bot.hop_side = -bot.hop_side;
	}
	else
	{
		bot.speed = size > most ? bot.speed + change * (most / size) : wanted;
	}
	if (command.leap.Length() > 0.1f && Now() > bot.leap_at && !bot.is_down && !ducks)
	{
		bot.leap_at = Now() + 1.0f;
		bot.speed = command.leap * 600.0f;
		Sound(ent, CHAN_BODY, "weapons/melee_swing.wav", 0.5f);
	}
	const Vector way = bot.speed * dt;

	if (command.climb != 0.0f && !bot.is_down)
	{
		at = Slide(bot, at, Vector(way.x * 0.5f, way.y * 0.5f, command.climb * 130.0f * dt));
		bot.fall = 0.0f;
		bot.on_ground = false;
	}
	else
	{
		if (way.Length() > 0.01f)
		{
			at = Slide(bot, start, way);
			const Vector flat = at - start;
			if (Vector(flat.x, flat.y, 0.0f).Length() < way.Length() * 0.9f)
			{
				// Up a step
				TraceResult tr;
				Trace(bot, start, start + Vector(0.0f, 0.0f, StepHeight), tr);
				const Vector high = Slide(bot, tr.vecEndPos, way);
				Trace(bot, high, Vector(high.x, high.y, start.z), tr);
				const Vector end = tr.vecEndPos, across = end - start;
				if (!tr.fStartSolid && (tr.flFraction >= 1.0f || tr.vecPlaneNormal.z > 0.7f) && Vector(across.x, across.y, 0.0f).Length() > Vector(flat.x, flat.y, 0.0f).Length() + 0.01f)
					at = end;
			}
		}

		if (command.jump && bot.on_ground && !bot.is_down)
		{
			bot.fall = IsDeep(feet) ? 110.0f : 270.0f;
			bot.on_ground = false;
		}

		TraceResult tr;
		if (bot.on_ground)
		{
			// Down a step or a slope
			Trace(bot, at, at - Vector(0.0f, 0.0f, StepHeight + 2.0f), tr);
			if (!tr.fStartSolid && tr.flFraction < 1.0f && tr.vecPlaneNormal.z > 0.6f)
			{
				at = tr.vecEndPos;
				bot.ground.Set(tr.pHit && U::Ent::IndexOf(tr.pHit) > 0 ? tr.pHit : nullptr);
			}
			else
			{
				bot.on_ground = false;
			}
		}
		if (!bot.on_ground)
		{
			bot.fall = IsDeep(feet) ? min(bot.fall + 300.0f * dt, 90.0f) : max(bot.fall - (s_gravity ? s_gravity->value : PlayerFall) * dt, -900.0f);
			Trace(bot, at, at + Vector(0.0f, 0.0f, bot.fall * dt), tr);
			if (!tr.fStartSolid)
				at = tr.vecEndPos;
			if (tr.flFraction < 1.0f && bot.fall < 0.0f)
			{
				if (tr.vecPlaneNormal.z > 0.6f || tr.fStartSolid)
					bot.on_ground = true;
				bot.fall = 0.0f;
			}
			else if (tr.flFraction < 1.0f)
			{
				bot.fall = 0.0f;
			}
		}
	}

	if (at != start)
		G::Server.pfnSetOrigin(ent, at);
	const Vector moved = at - start;
	if (dt > 0.0f && Vector(moved.x, moved.y, 0.0f).Length() < way.Length() * 0.2f)
		bot.speed = bot.speed * 0.5f;

	v.velocity = Vector(0.0f, 0.0f, 0.0f);
	v.angles = Vector(-bot.view.x / 3.0f, bot.view.y, 0.0f);
	v.v_angle = bot.view;
	v.nextthink = 0.0f;
	if (Now() - bot.last_warp > 0.1f)
		v.effects &= ~EF_NOINTERP;

	if (!bot.is_down)
	{
		if (command.reload && WeaponOf(bot).group != 2 && Now() > bot.reload_until && bot.clip < ClipOf(bot))
		{
			bot.clip = 0;
			bot.next_shot = 0.0f;
			Fire(bot);
		}
		else if (command.attack)
		{
			Fire(bot);
		}
		if (bot.reload_until && Now() > bot.reload_until)
		{
			bot.reload_until = 0.0f;
			bot.clip = ClipOf(bot);
		}
	}
	Animate(bot);
}

// Health, and getting up again

static void GoDown(Bot_t &bot)
{
	auto ent = bot.Ent();
	bot.is_down = true;
	bot.health = 0.0f;
	bot.down_since = Now();
	bot.help = 0.0f;
	ent->v.takedamage = DAMAGE_NO;
	ent->v.solid = SOLID_NOT;
	ent->v.flags &= ~FL_MONSTER; // Nobody goes for it now
	G::Server.pfnSetOrigin(ent, ent->v.origin);
	Act(bot, "death");
	Sound(ent, CHAN_VOICE, "player/police/Death/death1.wav");
	Say(bot, SAY_DOWN);
}

static void GetUp(Bot_t &bot, float health, bool is_helped)
{
	auto ent = bot.Ent();
	bot.is_down = false;
	bot.health = health;
	bot.hurt_at = Now();
	ent->v.takedamage = DAMAGE_AIM;
	ent->v.solid = SOLID_SLIDEBOX;
	ent->v.flags |= FL_MONSTER;
	ent->v.health = Armor;
	G::Server.pfnSetOrigin(ent, ent->v.origin);
	Act(bot, "revived");
	if (is_helped)
		Say(bot, SAY_THANKS);
}

void Bots::UpdateCompanion(Bot_t &bot)
{
	auto ent = bot.Ent();
	auto leader = LeaderOf(bot);

	const float lost = Armor - ent->v.health;
	ent->v.health = Armor;
	ent->v.deadflag = DEAD_NO;
	if (lost > 0.0f && !bot.is_down)
	{
		if (gImmortal->value <= 0.0f)
		{
			bot.health -= min(lost, 200.0f);
			bot.hurt_at = Now();
			if (bot.health <= 0.0f)
				return GoDown(bot);
			static constexpr const char *c_pain[] = { "player/police/Pain/Pain1.wav", "player/police/Pain/Pain2.wav", "player/police/Pain/Pain3.wav" };
			Sound(ent, CHAN_VOICE, c_pain[static_cast<int>(Random(0.0f, 2.99f))]);
			if (bot.health < 40.0f)
				Say(bot, SAY_HURT, 0.5f);
		}
	}

	if (bot.is_down)
	{
		// The use key beside it, for three seconds. It also gets up alone after a while.
		const bool helps = leader && IsUp(leader) && (leader->v.button & IN_USE) && (Middle(leader) - Middle(ent)).Length() < 90.0f;
		bot.help = helps ? bot.help + Passed() : 0.0f;
		if (bot.help > 3.0f)
			GetUp(bot, 60.0f, true);
		else if (Now() - bot.down_since > 45.0f)
			GetUp(bot, 30.0f, false);
		return;
	}

	if (Now() - bot.hurt_at > 4.0f && bot.health < 100.0f)
		bot.health = min(bot.health + 4.0f * Passed(), 100.0f);
}

// Drawing: the client can only move legs and upper body on their own for players, so
// it is told that this is one.

static engine_studio_api_t *gStudio;
static r_studio_interface_t *gRenderer;
static model_s *gDrawnModel;
static player_info_t *gDrawnInfo;
static player_info_t gInfos[MaxBots + 1];

static model_s *OurModel(int) { return gDrawnModel; }
static player_info_t *OurInfo(int) { return gDrawnInfo; }

void Bots::InitDrawing(void *studio, void *renderer)
{
	gStudio = static_cast<engine_studio_api_t *>(studio);
	gRenderer = static_cast<r_studio_interface_t *>(renderer);
}

bool Bots::IsDrawnAsPlayer(int index)
{
	if (index < 2 || !gStudio)
		return false;
	for (auto &&bot : gBots)
	{
		if (!bot->is_client && bot->body.index == index)
			return bot->Ent() != nullptr;
	}
	return false;
}

// The second gun: the officers have no animation for it, so the left arm is turned to the
// side, and the gun is drawn once more with nothing of the body but the hand.
enum Pose_t { POSE_NONE, POSE_ARM, POSE_SECOND };
static Pose_t gPose;
static Vector gBeam; // Where the light in the hand has to point, or 0 for a gun

using Bones_t = float(*)[3][4];

struct Arm_t
{
	int upper = -1, lower = -1, hand = -1, right = -1;
	int fingers[4] = { -1, -1, -1, -1 };
};

// Puts a bone somewhere else, with everything that hangs on it.
static void PutBone(const mstudiobone_t *names, int count, Bones_t bones, int bone, const Vector (&to)[3])
{
	float turn[3][3];
	for (int row = 0; row < 3; row++)
	{
		for (int column = 0; column < 3; column++)
			turn[row][column] = to[0][row] * bones[bone][column][0] + to[1][row] * bones[bone][column][1] + to[2][row] * bones[bone][column][2];
	}
	const Vector at(bones[bone][0][3], bones[bone][1][3], bones[bone][2][3]);
	for (int i = bone; i < count; i++)
	{
		int parent = i;
		while (parent > bone)
			parent = names[parent].parent;
		if (parent != bone)
			continue;
		for (int column = 0; column < 4; column++)
		{
			const Vector old = Vector(bones[i][0][column], bones[i][1][column], bones[i][2][column]) - (column == 3 ? at : Vector(0.0f, 0.0f, 0.0f));
			for (int row = 0; row < 3; row++)
				bones[i][row][column] = turn[row][0] * old.x + turn[row][1] * old.y + turn[row][2] * old.z + (column == 3 ? at[row] : 0.0f);
		}
	}
}

// Like a police officer: the fist beside the shoulder, and the flashlight comes out of it on the
// side of the little finger. So neither the wrist has to bend, nor does the gun have to go.
static void RaiseLight(const mstudiobone_t *names, int count, Bones_t bones, const Arm_t &arm)
{
	const Vector up(0.0f, 0.0f, 1.0f), flat = Vector(gBeam.x, gBeam.y, 0.0f).Normalize(), side(-flat.y, flat.x, 0.0f);
	const auto place = [&](int bone) { return Vector(bones[bone][0][3], bones[bone][1][3], bones[bone][2][3]); };

	// The shortest way from where the upper arm is to where it has to be
	const Vector from = (place(arm.lower) - place(arm.upper)).Normalize(), to = (flat * 0.55f + side * 0.45f - up * 0.7f).Normalize();
	const Vector half = (from + to).Normalize();
	Vector axes[3];
	for (int column = 0; column < 3; column++)
	{
		const Vector axis(bones[arm.upper][0][column], bones[arm.upper][1][column], bones[arm.upper][2][column]);
		const Vector mirrored = axis - from * (2.0f * DotProduct(axis, from)); // Two mirrors are one turn
		axes[column] = mirrored - half * (2.0f * DotProduct(mirrored, half));
	}
	PutBone(names, count, bones, arm.upper, axes);

	// The lower arm straight up, as seen from the light, and the hand in line with it
	Vector along = up * 0.9f + flat * 0.1f - side * 0.05f;
	along = (along - gBeam * DotProduct(along, gBeam)).Normalize();
	const Vector hand[3] = { along, CrossProduct(gBeam, along), gBeam };
	PutBone(names, count, bones, arm.lower, hand);
	PutBone(names, count, bones, arm.hand, hand);

	// A fist, the same one that the other hand makes around a nightstick
	static constexpr float c_fist[4][3][4] = {
		{ { 0.699f, -0.555f, 0.452f, 1.53f }, { 0.639f, 0.768f, -0.045f, 0.11f }, { -0.322f, 0.320f, 0.891f, -1.66f } },
		{ { 0.699f, -0.555f, 0.452f, 2.18f }, { 0.639f, 0.768f, -0.045f, 0.70f }, { -0.322f, 0.320f, 0.891f, -1.96f } },
		{ { 0.999f, 0.0f, -0.044f, 2.68f }, { 0.0f, 1.0f, 0.001f, -0.43f }, { 0.044f, -0.001f, 0.999f, -0.04f } },
		{ { -0.266f, -0.957f, -0.115f, 4.12f }, { 0.945f, -0.283f, 0.167f, -0.43f }, { -0.193f, -0.064f, 0.979f, 0.02f } },
	};
	for (int i = 0; i < 4; i++)
	{
		if (arm.fingers[i] < 0)
			continue;
		for (int row = 0; row < 3; row++)
		{
			for (int column = 0; column < 4; column++)
				bones[arm.fingers[i]][row][column] = hand[0][row] * c_fist[i][0][column] + hand[1][row] * c_fist[i][1][column] + hand[2][row] * c_fist[i][2][column] + (column == 3 ? bones[arm.hand][row][3] : 0.0f);
		}
	}
}

void Bots::PoseBones(const studiohdr_t *header, float (*bones)[3][4])
{
	if (gPose == POSE_NONE || !header || !bones)
		return;
	const auto names = reinterpret_cast<const mstudiobone_t *>(reinterpret_cast<const BYTE *>(header) + header->boneindex);
	Arm_t arm;
	const std::pair<const char *, int *> c_parts[] = { { "Bip01 L Arm1", &arm.upper }, { "Bip01 L Arm2", &arm.lower }, { "Bip01 L Hand", &arm.hand }, { "Bip01 R Hand", &arm.right },
		{ "Bip01 L Finger0", &arm.fingers[0] }, { "Bip01 L Finger01", &arm.fingers[1] }, { "Bip01 L Finger1", &arm.fingers[2] }, { "Bip01 L Finger11", &arm.fingers[3] } };
	for (int i = 0; i < header->numbones; i++)
	{
		for (auto &&[name, bone] : c_parts)
		{
			if (!strcmp(names[i].name, name))
				*bone = i;
		}
	}
	const int shoulder = arm.upper, left = arm.hand, right = arm.right;
	if (shoulder < 0 || left < 0 || right < 0)
		return;

	const bool is_light = gBeam.Length() > 0.1f && arm.lower >= 0;
	if (is_light)
		RaiseLight(names, header->numbones, bones, arm);

	constexpr float Turn = 0.7f; // About 40 degrees
	const float c = cosf(Turn), s = sinf(Turn), x = bones[shoulder][0][3], y = bones[shoulder][1][3];
	for (int i = shoulder; i < header->numbones && !is_light; i++)
	{
		int parent = i;
		while (parent > shoulder)
			parent = names[parent].parent;
		if (parent != shoulder)
			continue;
		bones[i][0][3] -= x;
		bones[i][1][3] -= y;
		for (int k = 0; k < 4; k++)
		{
			const float a = bones[i][0][k], b = bones[i][1][k];
			bones[i][0][k] = a * c - b * s;
			bones[i][1][k] = a * s + b * c;
		}
		bones[i][0][3] += x;
		bones[i][1][3] += y;
	}
	if (gPose != POSE_SECOND)
		return;
	Vector axes[3]; // Of the left hand
	for (int column = 0; column < 3; column++)
		axes[column] = Vector(bones[left][0][column], bones[left][1][column], bones[left][2][column]);
	for (int i = 0; i < header->numbones; i++)
	{
		for (int row = 0; row < 3; row++)
		{
			if (i != right)
				bones[i][row][0] = bones[i][row][1] = bones[i][row][2] = 0.0f;
			if (i != left)
				bones[i][row][3] = bones[left][row][3];
		}
	}
	if (is_light)
	{
		// From the right hand, for which it was made, into the fist of the left one
		for (int row = 0; row < 3; row++)
		{
			const auto hand = bones[right][row];
			for (int column = 0; column < 3; column++)
				hand[column] = axes[column][row];
			hand[3] += axes[0][row] * -0.36f + axes[1][row] * 0.2f + axes[2][row] * -2.5f;
		}
	}
}

Bot_t *Bots::DrawnClient(int index)
{
	if (!gStudio)
		return nullptr;
	for (auto &&bot : gBots)
	{
		if (bot->is_client && bot->body.index == index)
			return bot->Ent() && ((bot->is_dual && Now() > bot->heal_until && !HoldsBigGun(*bot)) || bot->has_light) && IsBotUp(*bot) ? bot.get() : nullptr;
	}
	return nullptr;
}

// A player of the game, with something in the left hand, too
int Bots::DrawClient(Bot_t &bot, int flags, entity_state_s *state, int (*draw)(int, entity_state_s *))
{
	const bool holds_light = bot.has_light && !HoldsBigGun(bot);
	const int second = holds_light ? U::Ent::LateLoading::FindModel(LightModel) : bot.is_dual ? state->weaponmodel : 0;
	auto info = second ? gStudio->PlayerInfo(state->number - 1) : nullptr;
	if (!info)
		return draw(flags, state);

	const player_info_t before = *info;
	gBeam = holds_light ? Forward(bot.view) : Vector(0.0f, 0.0f, 0.0f);
	gPose = POSE_ARM;
	const int result = draw(flags, state);
	if (result && (flags & STUDIO_RENDER))
	{
		const player_info_t after = *info;
		*info = before; // Or the legs would go twice as fast
		gPose = POSE_SECOND;
		entity_state_s copy = *state;
		copy.weaponmodel = second;
		draw(STUDIO_RENDER, &copy);
		*info = after;
	}
	gPose = POSE_NONE;
	return result;
}

int Bots::DrawCompanion(int flags)
{
	auto ent = gStudio->GetCurrentEntity();
	size_t number = 0;
	while (number < gBots.size() && gBots[number]->body.index != ent->index)
		number++;
	if (number >= gBots.size() || number >= std::size(gInfos))
		return 0;
	auto &bot = *gBots[number];

	entity_state_s state = ent->curstate;
	state.number = 1;
	state.gaitsequence = bot.gait;
	state.weaponmodel = bot.is_down ? 0 : U::Ent::LateLoading::FindModel(HandModel(WeaponOf(bot)).c_str());
	state.velocity = bot.speed;

	gDrawnModel = ent->model;
	gDrawnInfo = &gInfos[number];
	const auto model = std::exchange(gStudio->SetupPlayerModel, reinterpret_cast<decltype(gStudio->SetupPlayerModel)>(OurModel));
	const auto info = std::exchange(gStudio->PlayerInfo, reinterpret_cast<decltype(gStudio->PlayerInfo)>(OurInfo));
	const bool holds_light = bot.has_light && WeaponOf(bot).group == 0;
	const bool has_second = !bot.is_down && Now() >= bot.reload_until && (bot.is_dual || holds_light);
	player_info_t copy = *gDrawnInfo; // Or the legs would go twice as fast
	gBeam = holds_light ? Forward(bot.view) : Vector(0.0f, 0.0f, 0.0f);
	gPose = has_second ? POSE_ARM : POSE_NONE;
	const int result = gRenderer->StudioDrawPlayer(flags, &state);
	if (has_second && result && (flags & STUDIO_RENDER))
	{
		gDrawnInfo = &copy;
		gPose = POSE_SECOND;
		if (holds_light)
			state.weaponmodel = U::Ent::LateLoading::FindModel(LightModel);
		gRenderer->StudioDrawPlayer(STUDIO_RENDER, &state);
	}
	gPose = POSE_NONE;
	gStudio->SetupPlayerModel = model;
	gStudio->PlayerInfo = info;
	return result;
}

// The shots of the player only hit them if that is wanted. For walking they stay
// transparent, or they would block every corridor.
template <typename Func_t>
static void WithTargets(edict_t *player, Func_t func)
{
	if ((*P::gGlobals)->maxClients != 1 || gHurtBots->value <= 0.0f)
		return func();
	for (auto &&bot : gBots)
	{
		if (auto ent = bot->is_client ? nullptr : bot->Ent())
			ent->v.owner = nullptr;
	}
	func();
	for (auto &&bot : gBots)
	{
		if (auto ent = bot->is_client ? nullptr : bot->Ent())
			ent->v.owner = player;
	}
}

static void(*orgPostThink)(edict_t *);
static void(*orgThink)(edict_t *);

static void hkPostThink(edict_t *player)
{
	WithTargets(player, [=] { orgPostThink(player); });
}

static void hkThink(edict_t *ent)
{
	auto owner = ent ? ent->v.owner : nullptr;
	if (owner && !gBots.empty() && (owner->v.flags & FL_CLIENT) && !strncmp(U::Ent::Str(ent->v.classname), "weapon_", 7))
		WithTargets(owner, [=] { orgThink(ent); });
	else
		orgThink(ent);
}

bool Bots::Install()
{
	const Fixes::Module server(M::GetModLib());
	if (memcmp(server.At<BYTE>(0x884F0), "\x55\x8B\xEC\x81\xEC\x80\x00\x00\x00", 9))
		return false;
	// The fixes for co-op can have a jump of theirs here already.
	if (*server.At<BYTE>(0xE40E0) != 0xE9 && memcmp(server.At<BYTE>(0xE40E0), "\x55\x8B\xEC\x81\xEC\x88\x00\x00\x00", 9))
		return false;
	gGame = server.At<BYTE>(0);

	orgPostThink = P::EntityInterface->pfnPlayerPostThink;
	orgThink = P::EntityInterface->pfnThink;
	U::Memory::WritePointer(&P::EntityInterface->pfnPlayerPostThink, hkPostThink);
	U::Memory::WritePointer(&P::EntityInterface->pfnThink, hkThink);
	return true;
}
