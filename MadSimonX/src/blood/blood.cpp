#include "blood_internal.hpp"

#include "common/settings.hpp"
#include "common/outfits.hpp"
#include "inventory/inventory.hpp"
#include "inventory/inventory_internal.hpp"

#include "feel/feel.hpp"
#include "fixes/patch.hpp"

#include "utils/ent_utils.hpp"

#include <algorithm>
#include <intrin.h>

using Fixes::Member;

// Places in the classes of the game
constexpr uintptr_t PlayerKnifeHits = 0x1F08;
constexpr uintptr_t PlayerDualLeft = 0x1E70, PlayerDualRight = 0x1E74;
constexpr uintptr_t PlayerSlots = 0x21FC;
constexpr uintptr_t WeaponId = 0x168;
constexpr int BloodColorSlot = 28;
constexpr int RedBlood = 247;

constexpr int DualWeapon = 15, Knife = 6;

struct Weapon_t
{
	int id;
	int strength; // How much blood a hit brings
	uintptr_t first, last; // The functions of the game in which it hits
	const char *classnames[2];
};

static constexpr Weapon_t c_weapons[] =
{
	{ Knife, 1, 0xE80B0, 0xE8B40, { "weapon_switchblade", "weapon_knife" } },
	{ 12, 1, 0xE7140, 0xE7AF0, { "weapon_nightstick", "weapon_hammer" } },
	{ 16, 1, 0xE6E90, 0xE7140, { "weapon_branch", "weapon_branch" } },
	{ 24, 2, 0xE6BC0, 0xE6E90, { "weapon_axe", "weapon_axe" } },
	{ 18, 3, 0xE7DA0, 0xE80B0, { "weapon_sledgehammer", "weapon_sledgehammer" } }, // The shovel and the pickaxe too
};

// What it takes to get to the stages 2 to 7
static constexpr float c_amounts[] = { 1, 4, 7, 10, 14, 18 };

// The number of hits that makes the game show the same on the switchblade
static constexpr int c_knife_hits[] = { 0, 2, 6, 9 };

static cvar_t *gIsOn, *gOneHit, *gMultiplier;
static BYTE *gServer;
static void *gKnives[33]; // The switchblade that each player had in the last frame

static void(*orgApplyMultiDamage)(entvars_t *inflictor, entvars_t *attacker);
static void(*orgPostThink)(edict_t *);
static void(*orgClientCommand)(edict_t *);

// This entity variable is a part of every saved game, and the game only uses it for
// the player and for effects. Others look free as well, but are not: a weapon with
// iuser3 is gone when it is dropped.
static float &AmountOf(void *weapon)
{
	return Member<entvars_t *>(weapon, 4)->dmg_save;
}

static int StageOfAmount(float amount)
{
	int stage = Blood::FirstStage;
	while (stage < Blood::LastStage && amount >= c_amounts[stage - 1])
		stage++;

	return stage;
}

static void *WeaponOf(void *player, int id)
{
	return reinterpret_cast<void *(__thiscall *)(void *, int)>(gServer + 0xE0310)(player, id);
}

static const Weapon_t *Find(int id)
{
	auto it = std::find_if(std::begin(c_weapons), std::end(c_weapons), [&](const Weapon_t &w) { return w.id == id; });
	return it != std::end(c_weapons) ? it : nullptr;
}

static bool HasName(const Weapon_t &weapon, const char *classname)
{
	return !strcmp(classname, weapon.classnames[0]) || !strcmp(classname, weapon.classnames[1]);
}

static void *PlayerOf(edict_t *ent)
{
	return ent && !ent->free && (ent->v.flags & FL_CLIENT) ? ent->pvPrivateData : nullptr;
}

// The one who plays on this computer, null in the game of somebody else.
static edict_t *Me()
{
	auto me = G::Engine.GetLocalPlayer();
	auto ent = me ? U::Ent::Get(me->index) : nullptr;
	return PlayerOf(ent) ? ent : nullptr;
}

bool Blood::IsOn()
{
	return gIsOn->value > 0.0f;
}

bool Blood::IsMelee(const char *classname)
{
	return std::any_of(std::begin(c_weapons), std::end(c_weapons), [&](const Weapon_t &w) { return HasName(w, classname); });
}

static void *InHand(edict_t *me, bool left)
{
	void *held = U::Ent::HeldItem(me);
	if (held && Member<int>(held, WeaponId) == DualWeapon)
		return WeaponOf(me->pvPrivateData, Member<int>(me->pvPrivateData, left ? PlayerDualLeft : PlayerDualRight));
	return left ? nullptr : held;
}

// Commit the clean immediately for saves and inventory. Only the view model
// keeps the old finish until the low point of the stroke.
static struct
{
	void *weapon;
	bool left;
	int stage;
	float start;
	bool sounded;
} wipe;

static void Clean(edict_t *ent, void *weapon)
{
	const int stage = StageOfAmount(AmountOf(weapon));
	AmountOf(weapon) = 0;
	if (stage == Blood::FirstStage || ent != Me() || !Blood::IsOn())
		return;

	const bool left = InHand(ent, false) != weapon;
	if (!left || InHand(ent, true) == weapon)
		wipe = { weapon, left, stage, -1.f, false };
}

float Blood::WipeProgress(bool left)
{
	if (!wipe.weapon || wipe.left != left)
		return -1.f;

	auto me = Me();
	const float now = G::Engine.GetClientTime();
	if (!me || !IsOn() || me->v.health <= 0 || InHand(me, left) != wipe.weapon ||
		AmountOf(wipe.weapon) || (wipe.start >= 0 && (now < wipe.start || now >= wipe.start + 1.1f)))
	{
		wipe = {};
		return -1.f;
	}
	if (wipe.start < 0 && Inventory::IsPanelOpen())
		return 0.f;
	if (me->v.button & (IN_ATTACK | IN_ATTACK2))
	{
		wipe = {};
		return -1.f;
	}
	if (wipe.start < 0)
		wipe.start = now;
	const float t = (now - wipe.start) / 1.1f;
	if (!wipe.sounded && t >= .29f)
	{
		wipe.sounded = true;
		G::Engine.pfnPlaySoundByName(const_cast<char *>("weapons/sleeve_generic1.wav"), .8f);
	}
	return t;
}

static int VisibleStage(void *weapon)
{
	if (weapon == wipe.weapon)
	{
		const float t = Blood::WipeProgress(wipe.left);
		if (t >= 0 && t < .46f)
			return wipe.stage;
	}
	return StageOfAmount(AmountOf(weapon));
}

int Blood::StageOf(const char *model, bool is_left)
{
	if (!IsOn())
		return 0;

	if (auto me = Me())
	{
		void *weapon = InHand(me, is_left);

		// The old weapon can still be seen when the next one has been chosen.
		if (!weapon || !Find(Member<int>(weapon, WeaponId)) || (!is_left && !Outfits::IsSameViewModel(U::Ent::Str(me->v.viewmodel), model)))
			return 0;

		return VisibleStage(weapon);
	}

	// The computer that runs the game sends it, see TellClient. Two weapons at once
	// only exist in single player.
	auto view = is_left ? nullptr : G::Engine.GetViewModel();
	if (!view || strstr(model, "switchblade"))
		return 0;

	for (auto &&weapon : c_weapons)
	{
		for (auto &&classname : weapon.classnames)
		{
			if (strstr(model, classname + sizeof("weapon_") - 1))
				return std::clamp(view->curstate.body + FirstStage, FirstStage, LastStage);
		}
	}

	return 0;
}

int Blood::DroppedStage(int index, const char *model)
{
	if (!gServer || !IsOn() || index <= 0 || !strstr(model, "/w_") || !Me() || index >= U::Ent::Count())
		return FirstStage;

	auto ent = U::Ent::Get(index);
	if (!ent || ent->free || ent->v.owner || !ent->v.model || strcmp(model, U::Ent::Str(ent->v.model)) ||
		!IsMelee(U::Ent::Str(ent->v.classname)))
		return FirstStage;

	return StageOfAmount(ent->v.dmg_save);
}

bool Blood::IsDirty(int slot, const char *classname, bool &held)
{
	held = false;
	auto me = Me();
	if (!me)
		return true;

	for (auto &&entry : c_weapons)
	{
		if (!HasName(entry, classname))
			continue;
		auto player = me->pvPrivateData;
		auto weapon = entry.id == 18 && Inventory::IsPlayer(player)
			? Inventory::FindWeapon(player, Inventory::ItemAt(player, slot)) : WeaponOf(player, entry.id);
		if (weapon)
		{
			held = IsOn() && (InHand(me, false) == weapon || InHand(me, true) == weapon);
			return AmountOf(weapon) > 0;
		}
	}

	return false;
}

// All hits go through here, so the place they come from tells the weapon.
static void hkApplyMultiDamage(entvars_t *inflictor, entvars_t *attacker)
{
	const uintptr_t from = static_cast<BYTE *>(_ReturnAddress()) - gServer;
	const auto hit = std::find_if(std::begin(c_weapons), std::end(c_weapons), [&](const Weapon_t &w) { return from >= w.first && from < w.last; });

	// Read first, as a hit can be the end of the monster.
	auto target = *reinterpret_cast<void **>(gServer + 0x231F34);
	const bool bleeds = hit != std::end(c_weapons) && Blood::IsOn() && target
		&& (*static_cast<int(__thiscall ***)(void *)>(target))[BloodColorSlot](target) == RedBlood;

	// Only change the pending direct hit from the local player. Scripted
	// damage, self damage and breakable map objects keep their normal rules.
	if (target && attacker && gOneHit && gMultiplier && (*P::gGlobals)->maxClients == 1
		&& (gOneHit->value > 0 || gMultiplier->value != 1) && attacker->pContainingEntity == Me())
	{
		auto victim = Member<entvars_t *>(target, 4);
		auto &amount = *reinterpret_cast<float *>(gServer + 0x231F38);
		if (victim && victim != attacker && (victim->flags & FL_MONSTER) && amount > 0)
			amount = gOneHit->value > 0 ? max(amount, victim->health + victim->armorvalue + 1)
				: amount * std::clamp(gMultiplier->value, 0.0f, 100.0f);
	}

	const auto hurt = target ? Member<entvars_t *>(target, 4) : nullptr;
	const auto victim = hurt ? hurt->pContainingEntity : nullptr;
	const float health = hurt ? hurt->health : 0.0f, amount = *reinterpret_cast<float *>(gServer + 0x231F38);
	const bool is_red = victim && attacker && attacker->pContainingEntity == Me() && (hurt->flags & FL_MONSTER)
		&& (*static_cast<int(__thiscall ***)(void *)>(target))[BloodColorSlot](target) == RedBlood;

	orgApplyMultiDamage(inflictor, attacker);

	if (victim && attacker && attacker->pContainingEntity == Me() && !victim->free)
		Feel::OnDamage(victim, amount, health, is_red);

	auto player = bleeds && attacker ? PlayerOf(attacker->pContainingEntity) : nullptr;
	void *weapon = player ? U::Ent::HeldItem(attacker->pContainingEntity) : nullptr;

	if (weapon && Member<int>(weapon, WeaponId) != hit->id)
		weapon = WeaponOf(player, hit->id);

	if (weapon)
		AmountOf(weapon) = min(AmountOf(weapon) + hit->strength, c_amounts[std::size(c_amounts) - 1]);
}

//
// The game counts the hits of the switchblade for itself. It only keeps showing the
// right one of its four models if it has the same opinion.
//
static void UpdateKnife(edict_t *ent, void *player)
{
	auto &known = gKnives[U::Ent::IndexOf(ent)];
	auto &hits = Member<int>(player, PlayerKnifeHits);
	auto knife = WeaponOf(player, Knife);

	if (!knife)
		hits = 0;
	else
	{
		auto &amount = AmountOf(knife);

		// From a game that was saved without this
		if (knife != known && !amount && hits >= c_knife_hits[1])
			amount = c_amounts[hits >= c_knife_hits[3] ? 2 : hits >= c_knife_hits[2] ? 1 : 0];

		hits = c_knife_hits[min(VisibleStage(knife), 4) - 1];
	}

	known = knife;
}

//
// In co-op the others only know their weapon by its model and the number of its
// body. These models have one body, which the game shows for any number, so the
// number is free. Somebody without this mod sees no difference.
//
static void TellClient(edict_t *ent, void *player)
{
	void *weapon = U::Ent::HeldItem(ent);
	const auto entry = weapon ? Find(Member<int>(weapon, WeaponId)) : nullptr;

	if (!entry || entry->id == Knife)
		return;

	auto &body = Member<entvars_t *>(weapon, 4)->body;
	const int wanted = StageOfAmount(AmountOf(weapon)) - Blood::FirstStage;

	if (body != wanted)
	{
		body = wanted;
		reinterpret_cast<void(__thiscall *)(void *, void *, int)>(gServer + 0x11F640)(weapon, player, body);
	}
}

static void hkPostThink(edict_t *ent)
{
	orgPostThink(ent);

	auto player = Blood::IsOn() ? PlayerOf(ent) : nullptr;
	if (!player)
		return;

	UpdateKnife(ent, player);

	if ((*P::gGlobals)->maxClients > 1)
		TellClient(ent, player);
}

// "inventoryclean 2" cleans what is in the second place of the inventory.
static void hkClientCommand(edict_t *ent)
{
	if (strcmp(G::Server.pfnCmd_Argv(0), "inventoryclean"))
		return orgClientCommand(ent);

	auto player = PlayerOf(ent);
	const int slot = atoi(G::Server.pfnCmd_Argv(1));

	if (!player || slot < 1 || slot > 6)
		return;

	auto item = const_cast<char *>(U::Ent::Str(Member<string_t>(player, PlayerSlots + slot * sizeof(string_t))));
	const char *classname = reinterpret_cast<const char *(__thiscall *)(void *, const char *, char *)>(gServer + 0xDFF70)(player, "classname", item);

	if (!classname)
		return;

	for (auto &&entry : c_weapons)
	{
		if (!HasName(entry, classname))
			continue;
		auto weapon = entry.id == 18 && Inventory::IsPlayer(player)
			? Inventory::FindWeapon(player, item) : WeaponOf(player, entry.id);
		if (weapon)
			Clean(ent, weapon);
	}
}

// "smn_blood 7" makes the weapon in the hand as bloody as it gets.
static void *HeldMelee()
{
	auto me = Me();
	void *weapon = me ? U::Ent::HeldItem(me) : nullptr;

	if (weapon && Member<int>(weapon, WeaponId) == DualWeapon)
	{
		const int left = Member<int>(me->pvPrivateData, PlayerDualLeft);
		weapon = WeaponOf(me->pvPrivateData, Find(left) ? left : Member<int>(me->pvPrivateData, PlayerDualRight));
	}

	return weapon && Find(Member<int>(weapon, WeaponId)) ? weapon : nullptr;
}

int Blood::HeldStage()
{
	auto weapon = gServer && IsOn() ? HeldMelee() : nullptr;
	return weapon ? StageOfAmount(AmountOf(weapon)) : 0;
}

static void SetStage()
{
	auto weapon = HeldMelee();
	if (!weapon)
	{
		G::Engine.Con_Printf("Take a melee weapon into your hand first.\n");
		return;
	}

	if (G::Engine.Cmd_Argc() > 1)
	{
		const int stage = std::clamp(atoi(G::Engine.Cmd_Argv(1)), Blood::FirstStage, Blood::LastStage);
		AmountOf(weapon) = stage > Blood::FirstStage ? c_amounts[stage - Blood::FirstStage - 1] : 0;
	}

	G::Engine.Con_Printf("Blood on this weapon: %i of %i. 1 is clean.\n", StageOfAmount(AmountOf(weapon)), Blood::LastStage);
}

void Blood::Register()
{
	gOneHit = Settings::Register("smn_one_hit_kills", "0");
	gMultiplier = Settings::Register("smn_damage_multiplier", "1");
	gIsOn = Settings::Register("smn_weapon_blood", "1");
	G::Engine.pfnAddCommand("smn_blood", SetStage);
	G::Engine.pfnAddCommand("smn_clean", [] {
		if (auto weapon = gServer && IsOn() ? HeldMelee() : nullptr)
			Clean(Me(), weapon);
	});
}

void Blood::OnMapStart()
{
	wipe = {};
	std::fill(std::begin(gKnives), std::end(gKnives), nullptr);
}

bool Blood::Install()
{
	const Fixes::Module server(M::GetModLib());
	gServer = server.At<BYTE>(0);

	if (!server.Hook(0x11B8F0, hkApplyMultiDamage, &orgApplyMultiDamage))
		return false;

	orgPostThink = P::EntityInterface->pfnPlayerPostThink;
	P::EntityInterface->pfnPlayerPostThink = hkPostThink;
	orgClientCommand = P::EntityInterface->pfnClientCommand;
	P::EntityInterface->pfnClientCommand = hkClientCommand;

	return InstallPictures() && InstallButton();
}
