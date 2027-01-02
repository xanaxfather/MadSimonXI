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
constexpr uintptr_t PlayerSlots = 0x21FC, PlayerItems = 0x2514, PlayerAmmo = 0x2540, PlayerThree = 0x1E9C;
constexpr int SlotCount = 7; // From 1. What stands behind them are no names.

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

// Whoever loads slowly misses who has joined meanwhile, and the game only repeats the sign of
// the first player. So everybody is told again, as long as they wait.
void Bots::TellLobby()
{
	static float s_next;
	if (s_next > Now() + 2.0f)
		s_next = 0.0f; // Another map
	if (Now() < s_next || !IsInLobby())
		return;
	s_next = Now() + 1.0f;

	static const int *const s_message = []() -> const int *
		{
			// "mov eax, [gmsgLobby]", where the game tells who has come in
			const auto code = reinterpret_cast<const BYTE *>(M::GetModLib().Handle) + 0xC8EFD;
			return code[0] == 0xA1 && code[5] == 0x85 && code[6] == 0xC0 ? *reinterpret_cast<const int *const *>(code + 1) : nullptr;
		}();
	for (int i = 1; i <= (*P::gGlobals)->maxClients; i++)
	{
		auto ent = U::Ent::Get(i);
		if (!ent || !ent->pvPrivateData || !(ent->v.flags & FL_CLIENT))
			continue;
		if (!s_message || !*s_message)
			continue;
		G::Server.pfnMessageBegin(MSG_ALL, *s_message, nullptr, nullptr);
		G::Server.pfnWriteByte(i);
		G::Server.pfnWriteByte(Rules()[Ready + i] ? 1 : 0);
		G::Server.pfnWriteByte(0);
		G::Server.pfnMessageEnd();
	}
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

std::vector<World::Map_t> Bots::CoopMaps()
{
	std::vector<World::Map_t> maps;
	for (auto &&map : World::Maps())
	{
		if (map.name.starts_with("cof_campaign") || map.name.starts_with("cof_manhunt") || map.name.starts_with("cof_suicide") || map.name.starts_with("c_cof_"))
			maps.push_back(map);
	}

	// The campaigns first. The others all have the same title, so they show their own name.
	std::stable_partition(maps.begin(), maps.end(), [](auto &&map) { return map.name.starts_with("cof_"); });
	for (auto &map : maps)
	{
		const auto &name = map.name;
		if (name.starts_with("c_cof_"))
			map.title = name.substr(6);
		else if (const auto part = name.find("_p"); part != std::string::npos)
			map.title = "Co-op campaign " + name.substr(part + 2);
		else if (name.starts_with("cof_suicide"))
			map.title = "Suicide mode " + name.substr(11);
	}
	return maps;
}

// Hands. They have the real weapons of the game, with real ammo.

struct Gun_t
{
	int id;
	const char *name;
	int rank; // The best has the highest, melee weapons have none
	bool is_big;
	const char *ammo;
	int clip;
	float gap;		// Between two shots that are aimed
	float damage;	// Of the second gun, which the game knows nothing about
	const char *sound;
	bool is_automatic;
};

static constexpr Gun_t c_guns[] = {
	{ 9, "weapon_m16", 9, true, "ammo_m16", 30, 0.11f, 16.0f, "weapons/m16/m16_fire.wav", true },
	{ 14, "weapon_tmp", 8, true, "ammo_tmp", 30, 0.09f, 11.0f, "weapons/tmp/tmp_shoot_end.wav", true },
	{ 4, "weapon_shotgun", 7, true, "ammo_shells", 6, 0.90f, 5.0f, "weapons/shotgun/shoot.wav", false },
	{ 26, "weapon_g43", 6, true, "ammo_g43", 10, 0.45f, 40.0f, "weapons/g43/g43_fire.wav", false },
	{ 21, "weapon_revolver", 5, false, "ammo_revolver", 6, 0.55f, 40.0f, "weapons/revolver/revolver_fire.wav", false },
	{ 11, "weapon_rifle", 4, true, "ammo_rifle", 5, 1.10f, 70.0f, "weapons/rifle/rifle_fire.wav", false },
	{ 19, "weapon_vp70", 3, false, "ammo_vp70", 18, 0.24f, 15.0f, "weapons/vp70/vp70_fire.wav", false },
	{ 7, "weapon_p345", 2, false, "ammo_p345", 8, 0.28f, 20.0f, "weapons/p345/p345_fire.wav", false },
	{ 3, "weapon_glock", 1, false, "ammo_glock", 15, 0.24f, 13.0f, "weapons/glock/glock_fire.wav", false },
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
	for (int i = 1; i < SlotCount; i++)
	{
		const string_t text = Member<string_t>(ent->pvPrivateData, PlayerSlots + i * 4);
		if (text && strstr(STRING(text), wanted.c_str()))
			return i;
	}
	return -1;
}

// What the inventory does, but without its click. Everybody around heard that one.
static void Equip(edict_t *ent, const char *name)
{
	if (SlotOf(ent, name) < 0 || ent->v.movetype == MOVETYPE_FLY || ent->v.fuser3 == 10.0f)
		return;
	reinterpret_cast<void(__thiscall *)(void *, const char *)>(reinterpret_cast<BYTE *>(M::GetModLib().Handle) + 0xF1A50)(ent->pvPrivateData, U::Ent::KeepName(name));
}

// The game does not always give the weapon, like in the middle of a reload.
static void Ask(Bot_t &bot, const char *name)
{
	const int slot = SlotOf(bot.Ent(), name);
	bot.asks = slot == bot.asked_for ? bot.asks + 1 : 1;
	bot.asked_for = slot;
	bot.next_weapon = Now() + (bot.asks > 2 ? 10.0f : 1.6f);
	if (bot.asks <= 3)
		Equip(bot.Ent(), name);
	if (bot.asks > 3)
		bot.asks = 0;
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

// What is given to somebody with full pockets ends up on the ground.
static bool HasRoom(edict_t *ent)
{
	const int count = Member<bool>(ent->pvPrivateData, PlayerThree) ? 3 : 6;
	for (int i = 1; i <= count; i++)
	{
		const string_t text = Member<string_t>(ent->pvPrivateData, PlayerSlots + i * 4);
		if (!text || strlen(STRING(text)) <= 1)
			return true;
	}
	return false;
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

// There is never enough in a map for everybody. So the bots have a little of their own: a magazine
// now and then when they run low, and another dose of morphine a while after the last one.
static void Supply(Bot_t &bot)
{
	auto ent = bot.Ent();
	if (gSupplies->value <= 0.0f || !bot.was_armed || bot.is_reviving)
		return;

	if (Now() > bot.next_bullets && gLoadout->value != 3.0f)
	{
		bot.next_bullets = Now() + 2.0f;
		const Gun_t *best = nullptr;
		CBasePlayerWeapon *best_item = nullptr;
		ForItems(ent, [&](CBasePlayerWeapon *item)
			{
				if (auto gun = GunOf(item->m_iId); gun && (!best || gun->rank > best->rank))
					best = gun, best_item = item;
			});
		const int type = best ? best_item->m_iPrimaryAmmoType : -1;
		if (type >= 0 && type < 32 && AmmoOf(ent, best_item) < best->clip * 2)
		{
			auto &spare = Member<int>(ent->pvPrivateData, PlayerAmmo + type * 4);
			spare = max(spare, 0) + best->clip;
			bot.next_bullets = Now() + 12.0f;
		}
	}

	if (Now() > bot.next_dose && ent->v.health < 80.0f && Now() > bot.heal_until && SlotOf(ent, "weapon_syringe") < 0)
	{
		bot.next_dose = Now() + 2.0f;
		if (HasRoom(ent))
		{
			U::Ent::GiveTo(ent, "weapon_syringe");
			bot.next_dose = Now() + 30.0f;
		}
		else if (ent->v.health <= TalentOf(bot).heal_at)
		{
			// No pocket is free, so it uses it at once.
			ent->v.health = min(ent->v.health + 40.0f, 100.0f);
			G::Server.pfnEmitSound(ent, CHAN_ITEM, "player/police/MorphineInjection/Morphine1.wav", 1.0f, ATTN_NORM, 0, 100);
			bot.next_dose = Now() + 30.0f;
		}
	}
}

// Enough to spend some on those that a club would do for, too
bool Bots::HasPlenty(const Bot_t &bot)
{
	if (!bot.is_client)
		return OwnsGun(bot);
	bool has = false;
	ForItems(bot.Ent(), [&](CBasePlayerWeapon *item) { auto gun = GunOf(item->m_iId); has |= gun && AmmoOf(bot.Ent(), item) >= gun->clip; });
	return has;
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
	Supply(bot);
	if (Now() < bot.next_weapon || Now() < bot.heal_until || bot.is_reviving)
		return;
	auto ent = bot.Ent();
	bot.next_weapon = Now() + (in_fight ? 0.7f : 1.5f);
	if (!bot.was_armed)
	{
		if (Now() - bot.born < 2.5f)
			return;
		bot.was_armed = true;
		Arm(bot);
	}

	// The strong ones are kept for a fight, and no bullets are spent on the weak.
	const bool only_melee = gLoadout->value == 3.0f || (foe && PrefersMelee(bot, foe) && HasMelee(ent));
	const auto in_hand = U::Ent::HeldItem(ent);
	const auto gun_now = in_hand ? GunOf(in_hand->m_iId) : nullptr;
	// Nobody holds a shotgun in one hand.
	if (foe && gDual->value > 0.0f && gun_now && !gun_now->is_big && !bot.has_light && !only_melee && NeedsTwoGuns(bot, foe) && AmmoOf(ent, reinterpret_cast<CBasePlayerWeapon *>(in_hand)) > gun_now->clip)
		bot.is_dual = true;
	else if (!gun_now || gun_now->is_big || only_melee || bot.has_light || (!foe && Now() - bot.target_seen > 6.0f))
		bot.is_dual = false;
	// The next one is often only a moment away
	if (!foe && in_hand && !gun_now && bot.target_seen > 0.0f && Now() - bot.target_seen < 4.0f && HasMelee(ent))
		return;
	const float dist = foe ? (Middle(foe) - Middle(ent)).Length() : 0.0f;
	const auto rank_of = [=](const Gun_t &gun) { return !in_fight ? -gun.rank : gun.id == 4 && dist > 650.0f ? 0 : gun.rank; }; // Pellets are nothing for far away
	const Gun_t *best = nullptr;
	int best_rank = -100;
	ForItems(ent, [&](CBasePlayerWeapon *item)
		{
			auto gun = GunOf(item->m_iId);
			if (!gun || only_melee || AmmoOf(ent, item) <= 0)
				return;
			const int rank = rank_of(*gun);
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
		if (now && AmmoOf(ent, reinterpret_cast<CBasePlayerWeapon *>(held)) > 0 && (in_fight ? Now() - bot.target_since < 1.0f || rank_of(*now) >= best_rank : true))
			return;
		if (!Holds(ent, best->name))
			Ask(bot, best->name);
		return;
	}
	for (auto name : c_melee)
	{
		if (SlotOf(ent, name) < 0)
			continue;
		if (!Holds(ent, name))
			Ask(bot, name);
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
		else if (AmmoOf(ent, held) <= 0 && !bot.asks) // Or it would ask again in every frame
			bot.next_weapon = min(bot.next_weapon, Now());
		return false;
	}
	if (held->m_flNextPrimaryAttack > Now() || Now() < bot.next_shot)
		return false;
	return true;
}

// How much of it hits, from Noob to Aimbot
static constexpr float c_hits[] = { 0.2f, 0.4f, 0.7f, 0.9f, 1.0f };

void Bots::AddFirepower(const Bot_t &bot, float dist, float &damage, float &rate)
{
	const auto &talent = TalentOf(bot);
	const float hits = c_hits[talent.wits];
	if (!bot.is_client)
		return AddPartner(bot, dist, hits, damage, rate);
	float best = 0.0f;
	ForItems(bot.Ent(), [&](CBasePlayerWeapon *item)
		{
			auto gun = GunOf(item->m_iId);
			const int bullets = gun ? AmmoOf(bot.Ent(), item) : 0;
			if (bullets <= 0)
				return;
			const float shot = gun->damage * (gun->id == 4 ? dist < 300.0f ? 5.0f : 2.0f : 1.0f) * hits;
			damage += shot * bullets;
			best = max(best, shot / (gun->gap + talent.pause) * 0.7f); // It has to be loaded, too
		});
	rate += best;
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
		const auto &talent = TalentOf(bot);
		// When nothing happens, nobody waits until it gets worse.
		const bool is_calm = !foe && Now() - bot.target_seen > 3.0f && talent.wits > 0;
		if (ent->v.health > (is_calm ? max(talent.heal_at, 75.0f) : talent.heal_at) || !(ent->v.weapons & (1 << 8)) || SlotOf(ent, "weapon_syringe") < 0)
			return false;
		if (foe && (Middle(foe) - Middle(ent)).Length() < (ent->v.health < 40.0f ? 0.0f : 110.0f)) // A bite costs less than it gives
			return false;
		bot.is_dual = false;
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
			Ask(bot, "weapon_syringe");
		}
	}
	else
	{
		command.attack = true; // Held until it is empty
		bot.was_attacking = false;
	}
	return true;
}

// Seconds until the next shot. Nobody hits anything by pulling the trigger as fast as he can.
static float Pace(Bot_t &bot, const Gun_t &gun)
{
	auto foe = bot.target.Get();
	const float dist = foe ? (Middle(foe) - Middle(bot.Ent())).Length() : 0.0f;
	const float pause = gun.gap * (dist > 800.0f ? 2.0f : dist > 400.0f ? 1.35f : 1.0f) + TalentOf(bot).pause * Random(0.6f, 1.4f);
	if (!gun.is_automatic)
		return pause;
	// Short bursts
	if (++bot.burst < (dist < 200.0f ? 9 : dist < 500.0f ? 5 : 3))
		return pause;
	bot.burst = 0;
	return pause + 0.35f;
}

// The second gun. The game only knows pistols for that, and nobody at all in co-op. So the first
// one is real, and each shot of it is followed by one that takes its bullet from the pocket.
static void TendSecond(Bot_t &bot)
{
	auto ent = bot.Ent();
	auto held = reinterpret_cast<CBasePlayerWeapon *>(U::Ent::HeldItem(ent));
	auto gun = held ? GunOf(held->m_iId) : nullptr;
	const int id = gun ? gun->id : 0, clip = gun ? held->m_iClip : 0;
	if (bot.is_dual && gun && id == bot.old_gun && clip < bot.old_clip)
		bot.second_shot = Now() + 0.09f;
	bot.old_gun = id;
	bot.old_clip = clip;
	if (!bot.second_shot || Now() < bot.second_shot)
		return;
	bot.second_shot = 0.0f;
	if (gun && gun->is_big)
		return;
	const int type = gun ? held->m_iPrimaryAmmoType : -1;
	if (!bot.is_dual || !gun || type < 0 || type >= 32 || !bot.target)
		return;
	auto &spare = Member<int>(ent->pvPrivateData, PlayerAmmo + type * 4);
	if (spare <= 0)
	{
		bot.is_dual = false;
		return;
	}
	spare--;
	ent->v.effects |= EF_MUZZLEFLASH;
	G::Server.pfnEmitSound(ent, CHAN_BODY, U::Ent::KeepName(gun->sound), 0.9f, ATTN_NORM, 0, 97);
	G::Server.pfnMakeVectors(bot.view);
	const bool is_shotgun = gun->id == 4;
	ShootAs(ent, is_shotgun ? 8 : 1, Eyes(ent), Forward(bot.view), (is_shotgun ? 0.08f : 0.03f) * (is_shotgun ? 0.5f + 0.5f * SpreadOf(bot) : SpreadOf(bot)), 3000.0f, gun->damage);
}

// They never get tired. Waiting for them to catch their breath was no fun for anybody.
void Bots::KeepFit(Bot_t &bot) { Member<float>(bot.Ent()->pvPrivateData, 0x21F0) = 100.0f; }

// What a good player does with the keys and the mouse in the air: pulling across the way it flies,
// a little to the side it wants to go. That is where the speed of a bunny hop comes from.
static bool PullInAir(Bot_t &bot, const Command_t &command, float &forward, float &side)
{
	auto ent = bot.Ent();
	const Vector flat(ent->v.velocity.x, ent->v.velocity.y, 0.0f);
	const float speed = flat.Length();
	if (!command.hop || (ent->v.flags & FL_ONGROUND) || speed < 120.0f || command.move.Length() < 0.1f)
		return false;
	const float now = AnglesTo(G::ZeroVec, flat).y, turn = Difference(AnglesTo(G::ZeroVec, command.move).y, now);
	const float to = fabsf(turn) > 5.0f ? (turn > 0.0f ? 1.0f : -1.0f) : bot.hop_side;
	if (fabsf(turn) > 100.0f)
		return false; // Rather slow down
	// The game adds to the speed along the keys only up to 30
	const float angle = speed > 520.0f ? 92.0f : acosf(std::clamp(18.0f / speed, 0.0f, 1.0f)) * 57.29578f;
	const Vector pull = Forward(Vector(0.0f, now + to * angle, 0.0f)), ahead = Forward(Vector(0.0f, bot.view.y, 0.0f));
	forward = DotProduct(pull, ahead) * 400.0f;
	side = DotProduct(pull, Vector(ahead.y, -ahead.x, 0.0f)) * 400.0f;
	return true;
}

void Bots::Move(Bot_t &bot, const Command_t &command)
{
	auto ent = bot.Ent();
	KeepFit(bot);
	TendSecond(bot);
	int buttons = 0;
	const bool is_syringe = Now() < bot.heal_until;

	// Most guns want the key released before the next shot.
	if (command.attack && (is_syringe || !bot.was_attacking))
	{
		buttons |= IN_ATTACK;
		if (!is_syringe)
		{
			const auto held = U::Ent::HeldItem(ent);
			const auto gun = held ? GunOf(held->m_iId) : nullptr;
			bot.next_shot = Now() + (gun ? Pace(bot, *gun) : TalentOf(bot).pause * Random(0.6f, 1.4f));
		}
	}
	bot.was_attacking = (buttons & IN_ATTACK) != 0;
	// A key that is held does nothing on the ground. So it is pressed new for each landing.
	const bool can_jump = (ent->v.flags & FL_ONGROUND) || ent->v.waterlevel > 1 || !command.hop;
	if (command.jump && can_jump && (!command.hop || !bot.was_jumping))
	{
		buttons |= IN_JUMP;
		if (command.hop)
			bot.hop_side = -bot.hop_side;
	}
	bot.was_jumping = (buttons & IN_JUMP) != 0;
	// The game only ducks when the key goes down, and not while somebody lands hard. So it is
	// pressed again if that did nothing.
	if (!command.duck || (ent->v.flags & FL_DUCKING))
		bot.duck_since = Now();
	if (command.duck && Now() - bot.duck_since < 0.9f)
		buttons |= IN_DUCK;
	else
		bot.duck_since = Now();
	if (command.use)
		buttons |= IN_USE;
	if (command.reload)
		buttons |= IN_RELOAD;
	if (command.sprint || command.speed > 260.0f)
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
	PullInAir(bot, command, forward, side);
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

	if (bot.flight > 0.0f && command.climb == 0.0f && command.move.Length() > 0.1f && ent->v.waterlevel < 2)
	{
		// The ground takes a part of it away again. Not against a wall, there it is slow already.
		const float along = DotProduct(ent->v.velocity, command.move), wanted = bot.flight + (ent->v.flags & FL_ONGROUND ? 28.0f : 0.0f);
		if (along > 170.0f && along < wanted)
			ent->v.velocity = ent->v.velocity + command.move * (wanted - along);
	}

	ent->v.v_angle = bot.view;
	ent->v.angles = Vector(-bot.view.x / 3.0f, bot.view.y, 0.0f);

	bot.msec_left += Passed() * 1000.0f;
	const int msec = std::clamp(static_cast<int>(bot.msec_left), 0, 100);
	bot.msec_left = min(bot.msec_left - msec, 50.0f);
	if (msec > 0)
		G::Server.pfnRunPlayerMove(ent, bot.view, forward, side, 0.0f, static_cast<unsigned short>(buttons), 0, static_cast<byte>(msec));
}

// Sharing. Everybody knows what the others have in their pockets, so nobody has to ask.

static int SpareOf(edict_t *ent, int type) { return type >= 0 && type < 32 ? max(Member<int>(ent->pvPrivateData, PlayerAmmo + type * 4), 0) : 0; }

static CBasePlayerWeapon *FindItem(edict_t *ent, int id)
{
	CBasePlayerWeapon *found = nullptr;
	ForItems(ent, [&](CBasePlayerWeapon *item) { if (item->m_iId == id) found = item; });
	return found;
}

template <typename Func_t>
static void ForOthers(const Bot_t &bot, Func_t func)
{
	for (int i = 1; i <= (*P::gGlobals)->maxClients; i++)
		if (auto other = U::Ent::Get(i); other && other != bot.Ent() && other->pvPrivateData && IsUp(other))
			func(other);
}

bool Bots::NeedsAmmo(const Bot_t &bot, const char *name)
{
	const auto gun = std::find_if(std::begin(c_guns), std::end(c_guns), [=](auto &&each) { return !strcmp(each.ammo, name); });
	auto ent = bot.Ent();
	if (gun == std::end(c_guns))
		return false;
	if (auto item = FindItem(ent, gun->id))
		return AmmoOf(ent, item) < gun->clip * 5;
	bool is_needed = false;
	if (gShare->value > 0.0f)
		ForOthers(bot, [&](edict_t *other)
			{
				auto item = FindItem(other, gun->id);
				is_needed |= item && AmmoOf(other, item) < gun->clip * 3 && SpareOf(ent, item->m_iPrimaryAmmoType) < gun->clip * 2;
			});
	return is_needed;
}

// What it could give to somebody. The ones of the story have enough of everything, those of
// co-op only what is in their pockets.
static bool FindNeed(const Bot_t &bot, edict_t *other, int &gun_id, bool &gives_gun)
{
	auto ent = bot.Ent();
	bool found = false;
	int bullets = 0;
	const auto has_another = [&](int id)
		{
			bool has = false;
			ForItems(ent, [&](CBasePlayerWeapon *item)
				{
					auto gun = GunOf(item->m_iId);
					has |= gun && gun->id != id && AmmoOf(ent, item) > gun->clip;
				});
			return has;
		};
	ForItems(other, [&](CBasePlayerWeapon *item)
		{
			auto gun = GunOf(item->m_iId);
			if (!gun)
				return;
			const int has = AmmoOf(other, item);
			bullets += has;
			if (found || has >= gun->clip)
				return;
			// Its best gun must not go hungry for that
			const bool uses_it = bot.is_client && FindItem(ent, gun->id) && !has_another(gun->id);
			if (!bot.is_client || SpareOf(ent, item->m_iPrimaryAmmoType) >= gun->clip * (uses_it ? 2 : 1))
			{
				found = true;
				gun_id = gun->id;
				gives_gun = false;
			}
		});
	if (found || bullets > 8 || !bot.is_client)
		return found;

	// Almost nothing to shoot with: the weaker one of two guns
	const Gun_t *worst = nullptr;
	int count = 0;
	ForItems(ent, [&](CBasePlayerWeapon *item)
		{
			auto gun = GunOf(item->m_iId);
			if (!gun || AmmoOf(ent, item) <= 0)
				return;
			count++;
			if ((!worst || gun->rank < worst->rank) && !FindItem(other, gun->id))
				worst = gun;
		});
	if (count < 2 || !worst)
		return false;
	gun_id = worst->id;
	gives_gun = true;
	return true;
}

static void HandOver(Bot_t &bot, edict_t *other)
{
	auto ent = bot.Ent();
	auto gun = GunOf(bot.needed);
	if (!gun)
		return;
	if (!bot.gives_gun)
	{
		auto item = FindItem(other, gun->id);
		const int type = item ? item->m_iPrimaryAmmoType : -1, before = SpareOf(other, type);
		U::Ent::GiveTo(other, gun->ammo);
		if (bot.is_client && type >= 0 && type < 32)
		{
			auto &spare = Member<int>(ent->pvPrivateData, PlayerAmmo + type * 4);
			spare = max(spare - max(SpareOf(other, type) - before, 0), 0);
		}
		G::Engine.Con_DPrintf("%s gives %s to player %d, who had %d and has %d.\n", bot.name.c_str(), gun->ammo, U::Ent::IndexOf(other), before, SpareOf(other, type));
	}
	else if (const int slot = SlotOf(ent, gun->name); slot >= 0)
	{
		Speak(ent, "inventorydrop " + std::to_string(slot));
		edict_t *dropped = nullptr;
		for (int i = (*P::gGlobals)->maxClients + 1; i < U::Ent::Count(); i++)
		{
			auto item = U::Ent::Get(i);
			if (item && item->pvPrivateData && !item->v.owner && !strcmp(U::Ent::Str(item->v.classname), gun->name) && !(item->v.flags & FL_KILLME) && (item->v.origin - Middle(ent)).Length() < 90.0f)
				dropped = item;
		}
		if (dropped)
			U::Ent::PickUp(dropped, other);
		G::Engine.Con_DPrintf("%s gives %s to player %d%s.\n", bot.name.c_str(), gun->name, U::Ent::IndexOf(other), dropped ? "" : ", but it is not there");
	}
	Say(bot, SAY_GIFT);
}

bool Bots::Share(Bot_t &bot, Command_t &command)
{
	static float s_story_next = 0.0f;
	if (gShare->value <= 0.0f)
		return false;
	auto needy = bot.needy.Get();
	if (needy && (!IsUp(needy) || Now() - bot.share_since > 12.0f || !FindNeed(bot, needy, bot.needed, bot.gives_gun)))
	{
		bot.needy = {};
		bot.share_look = Now() + (Now() - bot.share_since > 12.0f ? 25.0f : 1.0f);
		return false;
	}
	if (!needy)
	{
		if (Now() < bot.share_look)
			return false;
		bot.share_look = Now() + Random(0.9f, 1.4f);
		if (s_story_next > Now() + 120.0f)
			s_story_next = 0.0f; // Another game
		if (!bot.is_client && Now() < s_story_next)
			return false;
		float best = 900.0f;
		ForOthers(bot, [&](edict_t *other)
			{
				const float dist = (Middle(other) - Middle(bot.Ent())).Length();
				const bool is_taken = std::any_of(gBots.begin(), gBots.end(), [&](auto &&mate) { return mate.get() != &bot && mate->needy.Get() == other; });
				int gun = 0;
				bool gives_gun = false;
				if (is_taken || dist > best || !FindNeed(bot, other, gun, gives_gun))
					return;
				best = dist;
				needy = other;
				bot.needed = gun;
				bot.gives_gun = gives_gun;
			});
		if (!needy)
			return false;
		bot.needy.Set(needy);
		bot.share_since = Now();
	}
	if ((Middle(needy) - Middle(bot.Ent())).Length() > 90.0f)
	{
		Follow(bot, needy, 60.0f, command);
		return true;
	}
	HandOver(bot, needy);
	bot.needy = {};
	bot.share_look = Now() + 4.0f;
	s_story_next = Now() + 45.0f;
	return true;
}
