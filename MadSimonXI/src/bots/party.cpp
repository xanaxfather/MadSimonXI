#include "bots_internal.hpp"

#include <algorithm>
#include <cstring>

#include "fixes/patch.hpp"
#include "utils/ent_utils.hpp"

using namespace Bots;

//
// Bots as players of a co-op game. The engine knows them as clients without a
// connection, for the game they are players like all the others.
//

using Fixes::Member;

constexpr uintptr_t GameRules = 0x222EE4, InLobby = 0xA8, Ready = 0xA9;
constexpr uintptr_t PlayerSlots = 0x21FC, PlayerItems = 0x2514, PlayerAmmo = 0x2540;
constexpr int SlotCount = 32;

static int gWanted; // How many should be there, as long as the server runs
static float gNextJoin;
static ULONGLONG gLeaveAt; // On the real clock, the one of the game can stand still in the lobby

int &Bots::Wanted() { return gWanted; }

static BYTE *Rules()
{
	return *reinterpret_cast<BYTE **>(reinterpret_cast<BYTE *>(M::GetModLib().Handle) + GameRules);
}

bool Bots::IsInLobby()
{
	auto rules = Rules();
	return IsCoop() && rules && rules[InLobby];
}

void Bots::Speak(edict_t *ent, const std::string &command)
{
	// The game asks the engine for the words of the command.
	std::string text = command;
	reinterpret_cast<void(__cdecl *)(char *)>(reinterpret_cast<BYTE *>(M::GetEngine().Handle) + 0x44D36)(text.data());
	P::EntityInterface->pfnClientCommand(ent);
}

static bool Join(Bot_t &bot)
{
	auto ent = G::Server.pfnCreateFakeClient(bot.name.c_str());
	if (!ent || ent->free)
		return false;

	if (ent->pvPrivateData)
		G::Server.pfnFreeEntPrivateData(ent);
	ent->pvPrivateData = nullptr;
	ent->v.frags = 0.0f;

	const int index = U::Ent::IndexOf(ent);
	auto info = G::Server.pfnGetInfoKeyBuffer(ent);
	auto set = [&](const char *key, const char *value) { G::Server.pfnSetClientKeyValue(index, info, const_cast<char *>(key), const_cast<char *>(value)); };
	set("name", bot.name.c_str());
	set("rate", "20000");
	set("cl_updaterate", "30");

	char reason[128] = {};
	P::EntityInterface->pfnClientConnect(ent, bot.name.c_str(), "127.0.0.1", reason);
	P::EntityInterface->pfnClientPutInServer(ent);
	if (!ent->pvPrivateData)
		return false;
	ent->v.flags |= FL_FAKECLIENT;
	P::EntityInterface->pfnClientUserInfoChanged(ent, G::Server.pfnGetInfoKeyBuffer(ent)); // The officer of its place

	Forget(bot);
	bot.body.Set(ent);
	bot.is_client = true;
	bot.born = Now();
	bot.view = Vector(0.0f, ent->v.angles.y, 0.0f);
	bot.next_say = Now() + 2.0f;
	return true;
}

void Bots::Leave(Bot_t &bot)
{
	if (bot.is_leaving)
		return;
	PutBack(bot);
	bot.is_leaving = true;

	// The game stops with an error when somebody leaves while the lobby counts down.
	// It stops counting when one of the players is not ready.
	if (IsInLobby())
	{
		for (int i = 1; i <= (*P::gGlobals)->maxClients; i++)
		{
			auto ent = U::Ent::Get(i);
			if (IsPerson(ent) && Rules()[Ready + i])
				Speak(ent, "readylobby");
		}
	}
	gLeaveAt = GetTickCount64() + (IsInLobby() ? 1000 : 0);
}

static void LetLeave()
{
	if (GetTickCount64() < gLeaveAt)
		return;
	for (size_t i = 0; i < gBots.size(); i++)
	{
		auto &bot = *gBots[i];
		if (!bot.is_leaving)
			continue;
		if (auto ent = bot.Ent())
		{
			char command[32];
			sprintf_s(command, "kick #%d\n", G::Server.pfnGetPlayerUserId(ent));
			G::Server.pfnServerCommand(command);
		}
		gBots.erase(gBots.begin() + i);
		gNextJoin = Now() + 1.0f;
		return; // One at a time
	}
}

static int People()
{
	int count = 0;
	for (int i = 1; i <= (*P::gGlobals)->maxClients; i++)
		count += IsPerson(U::Ent::Get(i));
	return count;
}

void Bots::UpdateParty()
{
	LetLeave();
	if (!People())
		return;

	const int room = min((*P::gGlobals)->maxClients, 4) - People();
	const int wanted = std::clamp(gWanted, 0, min(room, MaxBots));
	int staying = 0;
	for (auto &&bot : gBots)
		staying += !bot->is_leaving;
	if (staying > wanted)
		Leave(**std::find_if(gBots.rbegin(), gBots.rend(), [](auto &&bot) { return !bot->is_leaving; }));
	else if (staying < wanted && staying == static_cast<int>(gBots.size()))
		NewBot();

	if (Now() < gNextJoin - 5.0f) // The clock has started again
		gNextJoin = 0.0f;
	if (Now() < gNextJoin || Now() < 1.5f)
		return;
	for (auto &&bot : gBots)
	{
		if (bot->is_leaving || bot->Ent())
			continue;
		gNextJoin = Now() + (Join(*bot) ? 0.5f : 3.0f);
		return;
	}
}

void Bots::StartCoop(const std::string &map, int bots)
{
	gBots.clear();
	gWanted = std::clamp(bots, 0, MaxBots);
	std::string text = "disconnect;maxplayers 4;deathmatch 1;map " + map + "\n";
	G::Engine.pfnClientCmd(text.data());
}

// Hands. They have the real weapons of the game, with real ammo.

struct Gun_t
{
	int id;
	const char *name;
	int rank; // The best has the highest, melee weapons have none
	bool is_big;
};

static constexpr Gun_t c_guns[] = {
	{ 9, "weapon_m16", 9, true }, { 14, "weapon_tmp", 8, true }, { 4, "weapon_shotgun", 7, true }, { 26, "weapon_g43", 6, true }, { 21, "weapon_revolver", 5, false },
	{ 11, "weapon_rifle", 4, true }, { 19, "weapon_vp70", 3, false }, { 7, "weapon_p345", 2, false }, { 3, "weapon_glock", 1, false },
};
static constexpr const char *c_melee[] = { "weapon_sledgehammer", "weapon_axe", "weapon_nightstick", "weapon_branch", "weapon_switchblade" };

static const Gun_t *GunOf(int id)
{
	const auto it = std::find_if(std::begin(c_guns), std::end(c_guns), [=](auto &&gun) { return gun.id == id; });
	return it != std::end(c_guns) ? it : nullptr;
}

static int AmmoOf(edict_t *ent, CBasePlayerWeapon *gun)
{
	const int type = gun->m_iPrimaryAmmoType;
	const int spare = type >= 0 && type < 32 ? Member<int>(ent->pvPrivateData, PlayerAmmo + type * 4) : 0;
	return max(gun->m_iClip, 0) + max(spare, 0);
}

template <typename Func_t>
static void ForItems(edict_t *ent, Func_t func)
{
	for (int slot = 0; slot < 6; slot++)
	{
		auto item = Member<CBasePlayerItem *>(ent->pvPrivateData, PlayerItems + slot * 4);
		for (int guard = 0; item && guard < 32; guard++, item = item->m_pNext)
			func(reinterpret_cast<CBasePlayerWeapon *>(item));
	}
}

static int SlotOf(edict_t *ent, const char *name)
{
	const std::string wanted = std::string(name) + ".txt";
	for (int i = 0; i < SlotCount; i++)
	{
		const string_t text = Member<string_t>(ent->pvPrivateData, PlayerSlots + i * 4);
		if (text && strstr(STRING(text), wanted.c_str()))
			return i;
	}
	return -1;
}

static void Equip(edict_t *ent, const char *name)
{
	if (const int slot = SlotOf(ent, name); slot >= 0)
		reinterpret_cast<void(__thiscall *)(void *, int)>(reinterpret_cast<BYTE *>(M::GetModLib().Handle) + 0xE40E0)(ent->pvPrivateData, slot);
}

static bool Holds(edict_t *ent, const char *name)
{
	auto held = U::Ent::HeldItem(ent);
	return held && held->pev && !strcmp(U::Ent::Str(held->pev->classname), name);
}

bool Bots::HasGun(edict_t *ent)
{
	bool has = false;
	ForItems(ent, [&](CBasePlayerWeapon *gun) { has |= GunOf(gun->m_iId) != nullptr; });
	return has;
}

static bool HasMelee(edict_t *ent)
{
	return std::any_of(std::begin(c_melee), std::end(c_melee), [=](auto name) { return SlotOf(ent, name) >= 0; });
}

static void Arm(Bot_t &bot)
{
	auto ent = bot.Ent();
	const int loadout = static_cast<int>(gLoadout->value);
	if (loadout == 3)
	{
		U::Ent::GiveTo(ent, Random(0.0f, 1.0f) < 0.5f ? "weapon_nightstick" : "weapon_sledgehammer");
		return;
	}
	if (!HasMelee(ent))
		U::Ent::GiveTo(ent, "weapon_nightstick");
	if (loadout == 0 && HasGun(ent))
		return;

	const char *const c_small[][2] = { { "weapon_glock", "ammo_glock" }, { "weapon_p345", "ammo_p345" }, { "weapon_vp70", "ammo_vp70" } };
	const char *const c_big[][2] = { { "weapon_shotgun", "ammo_shells" }, { "weapon_m16", "ammo_m16" }, { "weapon_rifle", "ammo_rifle" } };
	const bool is_big = loadout == 2 || (loadout == 1 && Random(0.0f, 1.0f) < 0.5f);
	const auto &gun = is_big ? c_big[static_cast<int>(Random(0.0f, 2.99f))] : c_small[static_cast<int>(Random(0.0f, 2.99f))];
	U::Ent::GiveTo(ent, gun[0]);
	for (int i = 0; i < 4; i++)
		U::Ent::GiveTo(ent, gun[1]);
}

bool Bots::HasBullets(const Bot_t &bot)
{
	if (!bot.is_client)
		return OwnsGun(bot);
	bool has = false;
	ForItems(bot.Ent(), [&](CBasePlayerWeapon *gun) { has |= GunOf(gun->m_iId) && AmmoOf(bot.Ent(), gun) > 0; });
	return has;
}

bool Bots::HoldsBigGun(const Bot_t &bot)
{
	if (!bot.is_client)
		return IsBig(bot);
	auto held = U::Ent::HeldItem(bot.Ent());
	auto gun = held ? GunOf(held->m_iId) : nullptr;
	return gun && gun->is_big;
}

void Bots::TendWeapons(Bot_t &bot, const edict_t *foe)
{
	const bool in_fight = foe != nullptr;
	if (Now() < bot.next_weapon || Now() < bot.heal_until || bot.is_reviving)
		return;
	auto ent = bot.Ent();
	bot.next_weapon = Now() + (in_fight ? 0.7f : 2.0f);
	if (!bot.was_armed)
	{
		if (Now() - bot.born < 2.5f)
			return;
		bot.was_armed = true;
		Arm(bot);
	}

	// The strong ones are kept for a fight, and no bullets are spent on the weak.
	const bool only_melee = gLoadout->value == 3.0f || (foe && PrefersMelee(bot, foe) && HasMelee(ent));
	const Gun_t *best = nullptr;
	int best_rank = -100;
	ForItems(ent, [&](CBasePlayerWeapon *item)
		{
			auto gun = GunOf(item->m_iId);
			if (!gun || only_melee || AmmoOf(ent, item) <= 0)
				return;
			const int rank = in_fight ? gun->rank : -gun->rank;
			if (rank > best_rank)
			{
				best = gun;
				best_rank = rank;
			}
		});
	if (best)
	{
		auto held = U::Ent::HeldItem(ent);
		const auto now = held ? GunOf(held->m_iId) : nullptr;
		// Not to and fro in the middle of it
		if (now && AmmoOf(ent, reinterpret_cast<CBasePlayerWeapon *>(held)) > 0 && (in_fight ? Now() - bot.target_since < 1.0f || now->rank >= best->rank : true))
			return;
		if (!Holds(ent, best->name))
			Equip(ent, best->name);
		return;
	}
	for (auto name : c_melee)
	{
		if (SlotOf(ent, name) < 0)
			continue;
		if (!Holds(ent, name))
			Equip(ent, name);
		return;
	}
}

bool Bots::CanFire(Bot_t &bot, bool &reload, bool &is_melee)
{
	auto ent = bot.Ent();
	auto held = reinterpret_cast<CBasePlayerWeapon *>(U::Ent::HeldItem(ent));
	if (!held)
		return false;
	is_melee = !GunOf(held->m_iId);
	if (is_melee)
		return held->m_flNextPrimaryAttack <= Now();

	if (held->m_iClip <= 0)
	{
		reload = AmmoOf(ent, held) > 0 && Now() > bot.reload_at;
		if (reload)
			bot.reload_at = Now() + 0.6f;
		else if (AmmoOf(ent, held) <= 0)
			bot.next_weapon = min(bot.next_weapon, Now());
		return false;
	}
	if (held->m_flNextPrimaryAttack > Now() || Now() < bot.next_shot)
		return false;
	return true;
}

bool Bots::NeedsReload(const Bot_t &bot)
{
	auto ent = bot.Ent();
	auto held = reinterpret_cast<CBasePlayerWeapon *>(U::Ent::HeldItem(ent));
	return held && GunOf(held->m_iId) && !held->m_fInReload && held->m_iClip < 4 && AmmoOf(ent, held) > held->m_iClip;
}

bool Bots::Heal(Bot_t &bot, Command_t &command)
{
	if (!bot.is_client)
		return false;
	auto ent = bot.Ent();
	const bool is_healing = Now() < bot.heal_until;
	if (!is_healing)
	{
		auto foe = bot.target.Get();
		if (ent->v.health > TalentOf(bot).heal_at || !(ent->v.weapons & (1 << 8)) || (foe && (Middle(foe) - Middle(ent)).Length() < 220.0f) || SlotOf(ent, "weapon_syringe") < 0)
			return false;
		bot.heal_until = Now() + 6.0f;
		bot.last_health = ent->v.health;
	}
	if (ent->v.health > bot.last_health + 5.0f || !(ent->v.weapons & (1 << 8)))
	{
		bot.heal_until = Now() + (is_healing && bot.heal_until - Now() > 0.8f ? 0.8f : 0.0f);
		return true;
	}
	if (!Holds(ent, "weapon_syringe"))
	{
		if (Now() > bot.next_weapon)
		{
			bot.next_weapon = Now() + 1.0f;
			Equip(ent, "weapon_syringe");
		}
	}
	else
	{
		command.attack = true; // Held until it is empty
		bot.was_attacking = false;
	}
	return true;
}

void Bots::Move(Bot_t &bot, const Command_t &command)
{
	auto ent = bot.Ent();
	int buttons = 0;
	const bool is_syringe = Now() < bot.heal_until;

	// Most guns want the key released before the next shot.
	if (command.attack && (is_syringe || !bot.was_attacking))
	{
		buttons |= IN_ATTACK;
		if (!is_syringe)
			bot.next_shot = Now() + TalentOf(bot).pause * Random(0.6f, 1.4f);
	}
	bot.was_attacking = (buttons & IN_ATTACK) != 0;
	if (command.jump)
		buttons |= IN_JUMP;
	if (command.duck)
		buttons |= IN_DUCK;
	if (command.use)
		buttons |= IN_USE;
	if (command.reload)
		buttons |= IN_RELOAD;
	if (command.sprint)
		buttons |= IN_RUN;
	if (command.leap.Length() > 0.1f && Now() > bot.leap_at)
	{
		// The game knows four directions, as seen from the player.
		static constexpr const char *c_dodges[] = { "dodgeforward", "dodgeleft", "dodgebackward", "dodgeright" };
		const float turn = Difference(AnglesTo(G::ZeroVec, command.leap).y, bot.view.y);
		bot.leap_at = Now() + 1.05f;
		ent->v.v_angle = bot.view;
		Speak(ent, c_dodges[static_cast<int>(floorf((turn + 405.0f) / 90.0f)) % 4]);
	}

	float forward = 0.0f, side = 0.0f;
	if (command.speed > 1.0f && command.move.Length() > 0.1f)
	{
		const Vector ahead = Forward(Vector(0.0f, bot.view.y, 0.0f));
		forward = DotProduct(command.move, ahead) * command.speed;
		side = DotProduct(command.move, Vector(ahead.y, -ahead.x, 0.0f)) * command.speed;
	}
	if (command.climb != 0.0f)
	{
		forward = 200.0f;
		buttons |= IN_FORWARD;
	}
	else
	{
		buttons |= forward > 20.0f ? IN_FORWARD : forward < -20.0f ? IN_BACK : 0;
		buttons |= side > 20.0f ? IN_MOVERIGHT : side < -20.0f ? IN_MOVELEFT : 0;
	}

	ent->v.v_angle = bot.view;
	ent->v.angles = Vector(-bot.view.x / 3.0f, bot.view.y, 0.0f);

	bot.msec_left += Passed() * 1000.0f;
	const int msec = std::clamp(static_cast<int>(bot.msec_left), 0, 100);
	bot.msec_left = min(bot.msec_left - msec, 50.0f);
	if (msec > 0)
		G::Server.pfnRunPlayerMove(ent, bot.view, forward, side, 0.0f, static_cast<unsigned short>(buttons), 0, static_cast<byte>(msec));
}
