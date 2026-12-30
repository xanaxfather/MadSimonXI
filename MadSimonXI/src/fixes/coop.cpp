#include "fixes.hpp"

#include <cstring>
#include <string>
#include <utility>

#include "player/ladders.hpp"
#include "player/movement.hpp"

#include "core/global.hpp"

#include "patch.hpp"

#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

using Fixes::Member;
using Fixes::Vars;

//
// Bugs that only show when several people play together. They are fixed on the
// computer that hosts the game, except for the part at the end.
//

constexpr int MAX_PLAYERS = 32;

static BYTE *gServer;
static BYTE *gClient;

static bool IsMultiplayer()
{
	return (*P::gGlobals)->maxClients > 1;
}

static edict_t *Edict(void *entity)
{
	return Vars(entity)->pContainingEntity;
}

static int Slot(void *player)
{
	const int slot = U::Ent::IndexOf(Edict(player));
	return slot >= 1 && slot <= MAX_PLAYERS ? slot : 0;
}

static bool CallBool(void *entity, int slot)
{
	return (*static_cast<int(__thiscall ***)(void *)>(entity))[slot](entity) != 0;
}

static bool IsPlayer(void *entity)
{
	return CallBool(entity, 0xD0 / 4);
}

static bool IsAlive(void *entity)
{
	return CallBool(entity, 0xBC / 4);
}

static void *PlayerAt(int slot)
{
	auto ent = U::Ent::Get(slot);
	return ent && !ent->free && ent->v.netname ? ent->pvPrivateData : nullptr;
}

static bool &IsWaitingForScene(void *player) { return Member<bool>(player, 0x3C8); }
static void *&ActiveScene(void *player) { return Member<void *>(player, 0x252C); } // The model of its camera
static bool IsInDoor(void *player) { return Member<bool>(player, 0x1EA4); }

// The handles of the game: an entity and the number it had.
static void *GetHandle(void *object, uintptr_t offset)
{
	auto ent = Member<edict_t *>(object, offset);
	return ent && !ent->free && ent->serialnumber == Member<int>(object, offset + 4) ? ent->pvPrivateData : nullptr;
}

static void EnableControl(void *player, int is_enabled)
{
	reinterpret_cast<void(__thiscall *)(void *, int)>(gServer + 0xDEFF0)(player, is_enabled);
}

//
// B467, B468: the left hand of two weapons and the accuracy were kept once for the
// whole game, so players moved each other's. Everybody gets a copy, which is put
// in place for as long as the game deals with that player.
//

struct PlayerState_t
{
	BYTE left_hand[0x134];
	BYTE moves[6];
	int accuracy;
};

static PlayerState_t gStates[MAX_PLAYERS + 1];
static int gStateOwner;

static void CopyState(PlayerState_t &state, bool is_saving)
{
	auto copy = [is_saving](void *kept, BYTE *used, size_t size)
		{
			if (is_saving)
				std::memcpy(kept, used, size);
			else
				std::memcpy(used, kept, size);
		};

	copy(state.left_hand, gServer + 0x2118C0, sizeof(state.left_hand));
	copy(state.moves, gServer + 0x231F0A, 2);
	copy(state.moves + 2, gServer + 0x231F0E, 2);
	copy(&state.accuracy, gServer + 0x231F5C, sizeof(state.accuracy));
}

static void UseStateOf(void *player)
{
	if (!player || !IsMultiplayer())
		return;

	const int slot = Slot(player);
	if (!slot || slot == gStateOwner)
		return;

	CopyState(gStates[gStateOwner], true);
	CopyState(gStates[slot], false);
	gStateOwner = slot;
}

static void hkCmdStart(const edict_t *player, const usercmd_s *cmd, unsigned int seed)
{
	UseStateOf(player->pvPrivateData);
	G::EntityInterface.pfnCmdStart(player, cmd, seed);
}

static void hkPlayerPreThink(edict_t *player)
{
	UseStateOf(player->pvPrivateData);
	G::EntityInterface.pfnPlayerPreThink(player);
}

static void hkPlayerPostThink(edict_t *player)
{
	UseStateOf(player->pvPrivateData);
	G::EntityInterface.pfnPlayerPostThink(player);
}

// The hits of melee weapons happen while the weapon thinks, not its player.
static void hkThink(edict_t *ent)
{
	if (IsMultiplayer() && ent->pvPrivateData && !std::strncmp(U::Ent::Str(ent->v.classname), "weapon_", 7))
	{
		auto owner = ent->v.owner;
		if (owner && owner->pvPrivateData && (owner->v.flags & FL_CLIENT))
			UseStateOf(owner->pvPrivateData);
	}

	G::EntityInterface.pfnThink(ent);
}

// B426: nobody could hear the others, as the game ignored the answer of their
// voice chat.
// In co-op the game only takes a new gun into the hands when it is heavier than the old one,
// and a pair weighs nothing: it lay in the inventory and nothing happened.
static void HoldPair(void *player)
{
	constexpr uintptr_t Items = 0x2514, Active = 0x252C;
	auto bytes = reinterpret_cast<const BYTE *>(player);
	for (int slot = 0; slot < 6; slot++)
	{
		auto item = *reinterpret_cast<CBasePlayerItem *const *>(bytes + Items + slot * 4);
		for (int guard = 0; item && guard < 32; guard++, item = item->m_pNext)
		{
			if (strcmp(U::Ent::Str(item->pev->classname), "weapon_dualweapon"))
				continue;
			if (item != *reinterpret_cast<CBasePlayerItem *const *>(bytes + Active) && !memcmp(gServer + 0xF5E50, "\x55\x8B\xEC", 3))
				reinterpret_cast<int(__thiscall *)(void *, void *)>(gServer + 0xF5E50)(player, item);
			return;
		}
	}
}

static void hkClientCommand(edict_t *player)
{
	const char *command = G::Server.pfnCmd_Argv(0);

	if (player->pvPrivateData && IsMultiplayer())
	{
		UseStateOf(player->pvPrivateData);

		if (!_stricmp(command, "VModEnable"))
		{
			auto rules = *reinterpret_cast<void **>(gServer + 0x222EE4);
			if (rules)
				reinterpret_cast<int(__thiscall *)(void *, void *, const char *)>(gServer + 0xC7290)(rules, player->pvPrivateData, command);
			return;
		}

		// Two weapons at once. The game ignores the wish in co-op, all of the rest is there. Only
		// for the host: the game knows a single left hand, which two players would fight over.
		static cvar_t *const s_dual = G::Engine.pfnGetCvarPointer("smn_coop_dual");
		if (!_stricmp(command, "inventorydualwield") && s_dual && s_dual->value > 0.0f && player == U::Ent::Get(1) && !memcmp(gServer + 0xDE990, "\x55\x8B\xEC", 3))
		{
			// Places of the inventory. The game looks at them before it checks that they exist.
			const int first = atoi(G::Server.pfnCmd_Argv(1)), second = atoi(G::Server.pfnCmd_Argv(2));
			if (first >= 1 && first <= 6 && second >= 1 && second <= 6)
			{
				reinterpret_cast<void(__thiscall *)(void *, int, int)>(gServer + 0xDE990)(player->pvPrivateData, first, second);
				HoldPair(player->pvPrivateData);
			}
			return;
		}
	}

	G::EntityInterface.pfnClientCommand(player);
}

//
// B101, B121: what players carry into the next map was stored with the place of
// their name in the engine instead of the name. Whoever joined in another order got
// the things of somebody else.
//

static char gNames[2][MAX_PLAYERS + 1][64];

// The game compares places, so the right entries get the one of this player.
static void LinkNames(void *player, bool is_linked)
{
	auto manager = *reinterpret_cast<BYTE **>(gServer + 0x222E10);
	if (!manager)
		return;

	const char *name = U::Ent::Str(Vars(player)->netname);
	constexpr uintptr_t Tables[] = { 0x4, 0x87A0 };

	for (int t = 0; t < 2; t++)
	{
		for (int i = 0; i <= MAX_PLAYERS; i++)
		{
			BYTE *entry = manager + Tables[t] + i * 0x41C;
			if (!entry[0])
				continue;

			const char *&kept = Member<const char *>(entry, 0x8);
			char *copy = gNames[t][i];

			if (is_linked && kept == copy && !std::strcmp(copy, name))
			{
				kept = name;
			}
			else if (!is_linked && kept == name)
			{
				strncpy_s(gNames[t][i], name, _TRUNCATE);
				kept = copy;
			}
		}
	}
}

static void(__fastcall *orgSetVariables)(void *, int, void *);

static void __fastcall hkSetVariables(void *self, int edx, void *player)
{
	if (player)
		LinkNames(player, true);
	orgSetVariables(self, edx, player);
	if (player)
		LinkNames(player, false);
}

static void(__fastcall *orgGiveVariables)(void *, int, void *);

static void __fastcall hkGiveVariables(void *self, int edx, void *player)
{
	if (!player)
	{
		orgGiveVariables(self, edx, player);
		return;
	}

	// Melee weapons have no ammunition, and theirs was written over this one.
	const auto item = Member<void *>(player, 0x253C);

	LinkNames(player, true);
	orgGiveVariables(self, edx, player);
	LinkNames(player, false);

	Member<void *>(player, 0x253C) = item;
}

static void hkClientDisconnect(edict_t *player)
{
	auto object = player->pvPrivateData;
	if (object)
		LinkNames(object, true);

	G::EntityInterface.pfnClientDisconnect(player);

	if (object && player->pvPrivateData == object)
		LinkNames(object, false);
}

// B097: after a map with several players, the next one used memory that was free.
static void(__fastcall *orgWorldPrecache)(void *, int);

static void __fastcall hkWorldPrecache(void *self, int edx)
{
	orgWorldPrecache(self, edx);

	if (!IsMultiplayer())
		*reinterpret_cast<void **>(gServer + 0x222E10) = nullptr;
}

//
// Rules and votes
//

// B371: some of the rules started with whatever was in the memory, and a vote that
// nobody had started could crash the game.
static void *(__fastcall *orgRules)(void *, int);

static void *__fastcall hkRules(void *self, int edx)
{
	std::memset(self, 0, 0xE4);
	return orgRules(self, edx);
}

// B016
static void(__fastcall *orgStartVoteKick)(void *, int, void *, void *);

static void __fastcall hkStartVoteKick(void *self, int edx, void *caller, void *victim)
{
	if (victim && G::Server.pfnGetPlayerAuthId(Edict(victim)))
		orgStartVoteKick(self, edx, caller, victim);
}

// B017: the check of the lobby was only made for the first player.
static void(__fastcall *orgRulesThink)(void *, int);

static void __fastcall hkRulesThink(void *self, int edx)
{
	orgRulesThink(self, edx);

	float &next_check = Member<float>(self, 0xA4);
	const float now = (*P::gGlobals)->time;

	if (Member<bool>(self, 0xA8) && now > next_check)
		next_check = now + 1.0f;
}

// B432: the game crashed when a player died without a killer.
static void(__fastcall *orgPlayerKilled)(void *, int, void *, entvars_t *, entvars_t *);

static void __fastcall hkPlayerKilled(void *self, int edx, void *victim, entvars_t *killer, entvars_t *inflictor)
{
	if (!killer)
		killer = &U::Ent::Get(0)->v;

	orgPlayerKilled(self, edx, victim, killer, inflictor ? inflictor : killer);
}

// B443: and when the damage had no source.
static int(__fastcall *orgCanTakeDamage)(void *, int, void *, void *);

static int __fastcall hkCanTakeDamage(void *self, int edx, void *player, void *attacker)
{
	return attacker ? orgCanTakeDamage(self, edx, player, attacker) : TRUE;
}

// B320: players who had left were still found.
static void *(*orgPlayerByIndex)(int);

static void *hkPlayerByIndex(int index)
{
	void *player = orgPlayerByIndex(index);

	if (player && IsMultiplayer() && G::Server.pfnGetPlayerUserId(Edict(player)) == -1)
		return nullptr;

	return player;
}

//
// Scenes and dying
//

constexpr int SCENE_CAMERA = 0x4D44;

static bool IsSceneRunning(const void *except)
{
	for (int i = 1; i <= (*P::gGlobals)->maxClients; i++)
	{
		void *player = PlayerAt(i);
		if (!player || player == except)
			continue;

		void *scene = ActiveScene(player);
		if (scene && Vars(scene)->iuser3 == SCENE_CAMERA)
			return true;
	}

	return false;
}

struct Cameras_t
{
	void *of[MAX_PLAYERS + 1] = {};

	Cameras_t()
	{
		for (int i = 1; i <= (*P::gGlobals)->maxClients; i++)
		{
			if (void *player = PlayerAt(i))
				of[i] = ActiveScene(player);
		}
	}
};

// B448: somebody who joined while another one climbed a ladder waited for the end of
// a cutscene that did not exist. The cameras of real ones get a mark.
static void(__fastcall *orgSceneUse)(void *, int, void *, void *, int, float);

static void __fastcall hkSceneUse(void *self, int edx, void *activator, void *caller, int type, float value)
{
	if (!IsMultiplayer())
	{
		orgSceneUse(self, edx, activator, caller, type, value);
		return;
	}

	const Cameras_t before;
	orgSceneUse(self, edx, activator, caller, type, value);
	const Cameras_t after;

	for (int i = 1; i <= MAX_PLAYERS; i++)
	{
		if (after.of[i] && after.of[i] != before.of[i])
			Vars(after.of[i])->iuser3 = SCENE_CAMERA;
	}
}

// B447: the cameras stayed on the map after the scene.
static void(__fastcall *orgSceneNext)(void *, int);

static void __fastcall hkSceneNext(void *self, int edx)
{
	if (!IsMultiplayer())
	{
		orgSceneNext(self, edx);
		return;
	}

	const Cameras_t before;
	orgSceneNext(self, edx);
	const Cameras_t after;

	for (int i = 1; i <= MAX_PLAYERS; i++)
	{
		if (before.of[i] && !after.of[i] && Vars(before.of[i]) && !(Vars(before.of[i])->flags & FL_KILLME))
			P::UTIL_Remove(static_cast<CBaseEntity *>(before.of[i]));
	}
}

static void StopWaiting(void *player)
{
	constexpr int HideHealthAndWeapons = (1 << 0) | (1 << 3);

	IsWaitingForScene(player) = false;
	EnableControl(player, TRUE);
	Member<int>(player, 0x2500) &= ~HideHealthAndWeapons;
	Vars(player)->flags &= ~FL_NOTARGET;

	const Vector black(0.0f, 0.0f, 0.0f);
	reinterpret_cast<void(*)(void *, const Vector &, float, float, int, int)>(gServer + 0x119C00)(player, black, 1.0f, 0.0f, 255, 0);
}

// B430: the player stayed invisible for the others after going through a door.
static bool gIsHiddenByDoor[MAX_PLAYERS + 1];

static void(__fastcall *orgPostThink)(void *, int);

static void __fastcall hkPostThink(void *self, int edx)
{
	orgPostThink(self, edx);

	if (!IsMultiplayer())
		return;

	bool &is_hidden = gIsHiddenByDoor[Slot(self)];

	if (IsInDoor(self))
	{
		is_hidden = is_hidden || (Vars(self)->effects & EF_NODRAW);
	}
	else if (is_hidden)
	{
		Vars(self)->effects &= ~EF_NODRAW;
		is_hidden = false;
	}

	if (IsWaitingForScene(self) && !IsSceneRunning(self))
		StopWaiting(self);
}

// B441: after dying in a phone call or a fall, the player could not move.
static void(__fastcall *orgSpawn)(void *, int);

static void __fastcall hkSpawn(void *self, int edx)
{
	if (IsMultiplayer())
	{
		Vars(self)->fuser3 = 0.0f;
		Vars(self)->vuser4.x = 0.0f;
		Member<bool>(self, 0x1EE8) = false; // In a phone call
		Member<bool>(self, 0x1ED0) = false; // Falling
		gIsHiddenByDoor[Slot(self)] = false;
	}

	orgSpawn(self, edx);
}

// B100: somebody who was helped up after a scene had ended kept its camera and could
// not move.
static void(__fastcall *orgDeathThink)(void *, int);

static void __fastcall hkDeathThink(void *self, int edx)
{
	const bool was_alive = IsAlive(self);

	orgDeathThink(self, edx);

	if (was_alive || !IsAlive(self) || GetHandle(self, 0x2348))
		return;

	G::Server.pfnSetView(Edict(self), Edict(self));
	Vars(self)->flags &= ~FL_NOTARGET;
	Vars(self)->takedamage = DAMAGE_AIM;
	EnableControl(self, TRUE);
}

// B445: who joins a running scene was not held, but the player before was once more.
static void hkSetSceneView(edict_t *player, edict_t *camera)
{
	constexpr int TakesControl = 4;

	G::Server.pfnSetView(player, camera);

	if (camera && (camera->v.spawnflags & TakesControl) && player->pvPrivateData)
		EnableControl(player->pvPrivateData, FALSE);
}

// B587: the policemen of the intros came back for everybody when somebody joined.
static void(__fastcall *orgAffect)(void *, int, void *, int);

static void __fastcall hkAffect(void *self, int edx, void *target, int type)
{
	orgAffect(self, edx, target, type);

	if (!IsMultiplayer() || !target || std::strcmp(U::Ent::Str(Vars(target)->classname), "env_model") != 0)
		return;

	auto vars = Vars(target);
	const bool is_hidden = (vars->effects & EF_NODRAW) != 0;

	// Who it belongs to. The game only looks at the first one.
	if (is_hidden ? vars->iuser1 > 0 : vars->iuser2 > 0 && vars->iuser1 == 0)
		std::swap(vars->iuser1, vars->iuser2);
}

//
// Weapons
//

// B444: weapons that are gone were still remembered, and taken out again later.
static void ForgetItem(void *player, const void *item)
{
	for (const uintptr_t offset : { 0x3F0, 0x253C, 0x2538 })
	{
		void *&kept = Member<void *>(player, offset);
		if (!item || kept == item)
			kept = nullptr;
	}
}

static int(__fastcall *orgRemoveItem)(void *, int, void *);

static int __fastcall hkRemoveItem(void *self, int edx, void *item)
{
	const int result = orgRemoveItem(self, edx, item);

	if (result && item && IsMultiplayer())
		ForgetItem(self, item);

	return result;
}

static void(__fastcall *orgRemoveAll)(void *, int, int);

static void __fastcall hkRemoveAll(void *self, int edx, int with_suit)
{
	orgRemoveAll(self, edx, with_suit);

	if (IsMultiplayer())
		ForgetItem(self, nullptr);
}

// B588: weapons could be changed while lying on the ground.
static void(__fastcall *orgSelectItem)(void *, int, const char *);

static void __fastcall hkSelectItem(void *self, int edx, const char *name)
{
	if (!IsMultiplayer() || IsAlive(self))
		orgSelectItem(self, edx, name);
}

static void(__fastcall *orgEquip)(void *, int, int);

static void __fastcall hkEquip(void *self, int edx, int item)
{
	if (!IsMultiplayer() || IsAlive(self))
		orgEquip(self, edx, item);
}

// B033: the syringe for somebody else was aimed at where the last shot of anybody
// had gone.
static void(__fastcall *orgSyringe)(void *, int);

static void __fastcall hkSyringe(void *self, int edx)
{
	if (void *player = Member<void *>(self, 0x160))
		reinterpret_cast<void(*)(const Vector &)>(gServer + 0x119320)(Vars(player)->v_angle);

	orgSyringe(self, edx);
}

//
// Monsters
//

// B099: the drowned one always made the first player shoot himself.
static edict_t *__fastcall GetDrownedVictim(void *monster)
{
	void *enemy = GetHandle(monster, 0x184);
	return enemy && IsPlayer(enemy) ? Edict(enemy) : U::Ent::Get(1);
}

static void __declspec(naked) hkDrownedVictim()
{
	__asm
	{
		mov ecx, esi
		jmp GetDrownedVictim
	}
}

// B461: a swing that could reach several players hit the last one, not the nearest.
static void __declspec(naked) hkNearestPlayer()
{
	__asm
	{
		pop edx
		add esp, 14h
		mov eax, [ebp - 58h]
		test eax, eax
		je done
		movss xmm0, dword ptr [ebp - 78h]
		comiss xmm0, dword ptr [ebp - 40h]
		jae done
		movss dword ptr [ebp - 40h], xmm0
		mov [ebp - 20h], eax
	done:
		jmp edx
	}
}

// B462: the chainsaw started once more with every alert, and went on after its owner
// was gone.
static void StopChainsaw(void *monster)
{
	constexpr int StopSound = 1 << 5;

	G::Server.pfnEmitSound(Edict(monster), CHAN_AUTO, "boss/sawer/chainsaw_loop.wav", 0.0f, 0.0f, StopSound, 100);
}

static void(__fastcall *orgSawrunnerAlert)(void *, int);
static void(__fastcall *orgSawBossAlert)(void *, int);
static void(__fastcall *orgSawBossRemove)(void *, int);

static void __fastcall hkSawrunnerAlert(void *self, int edx)
{
	StopChainsaw(self);
	orgSawrunnerAlert(self, edx);
}

static void __fastcall hkSawBossAlert(void *self, int edx)
{
	StopChainsaw(self);
	orgSawBossAlert(self, edx);
}

static void __fastcall hkSawBossRemove(void *self, int edx)
{
	StopChainsaw(self);
	orgSawBossRemove(self, edx);
}

//
// Things that only one player can use at a time
//

using Use_t = void(__fastcall *)(void *, int, void *, void *, int, float);

// B098, B449: a second climber took the ladder away from the first one, who was stuck.
static Use_t orgUseLadder;

static void __fastcall hkUseLadder(void *self, int edx, void *activator, void *caller, int type, float value)
{
	if (activator && !IsPlayer(activator))
		return;

	if (IsMultiplayer())
	{
		void *climber = Member<void *>(self, 0x114);

		for (int i = 1; climber && i <= (*P::gGlobals)->maxClients; i++)
		{
			if (PlayerAt(i) == climber && climber != activator && ActiveScene(climber) && IsAlive(climber))
				return;
		}
	}
	// With the movement of Half-Life this is a ladder to walk up.
	else if (Movement::IsHalfLife() && Ladders::IsConverted(Edict(self)))
	{
		return;
	}

	orgUseLadder(self, edx, activator, caller, type, value);
}

static void *GetOtherUser(void *object, const void *activator)
{
	void *user = GetHandle(object, 0xDC);
	return user && user != activator && IsPlayer(user) && IsAlive(user) && Vars(user)->fuser4 == 0.0f ? user : nullptr;
}

// B450
static Use_t orgUseTelephone;

static void __fastcall hkUseTelephone(void *self, int edx, void *activator, void *caller, int type, float value)
{
	void *user = GetOtherUser(self, activator);

	if (!user || Member<void *>(user, 0x368) != self)
		orgUseTelephone(self, edx, activator, caller, type, value);
}

static void(__fastcall *orgTelephoneRight)(void *, int);
static void(__fastcall *orgTelephoneWrong)(void *, int);

static void __fastcall hkTelephoneRight(void *self, int edx)
{
	if (GetHandle(self, 0xDC))
		orgTelephoneRight(self, edx);
}

static void __fastcall hkTelephoneWrong(void *self, int edx)
{
	if (GetHandle(self, 0xDC))
		orgTelephoneWrong(self, edx);
}

// B469
static Use_t orgUseTelescope;

static void __fastcall hkUseTelescope(void *self, int edx, void *activator, void *caller, int type, float value)
{
	if (Vars(self)->health == 0.0f || !GetOtherUser(self, activator))
		orgUseTelescope(self, edx, activator, caller, type, value);
}

//
// On the computer of each player
//

// B330: the numbers of messages from an earlier server were still in use, so the
// game read the wrong ones and lost the connection.
struct UserMsg_t
{
	int number;
	int size;
	char name[16];
	UserMsg_t *next;
};

static BYTE *gEngine;

static int hkReadMessageNumber()
{
	const int number = reinterpret_cast<int(*)()>(gEngine + 0x47FDC)();

	for (auto msg = *reinterpret_cast<UserMsg_t **>(gEngine + 0x1F47BC); msg; msg = msg->next)
	{
		if (msg->number == number)
			msg->number = 0;
	}

	return number;
}

// B552: with several players, the camera on a ladder only moved as often as the
// server sent something.
static double(__fastcall *orgEstimateFrame)(void *, int, void *);

static double __fastcall hkEstimateFrame(void *self, int edx, void *sequence)
{
	int &is_smooth = Member<int>(self, 0x18);
	auto camera = *reinterpret_cast<void **>(gClient + 0x542BC0);

	if (is_smooth || !camera || Member<void *>(self, 0x30) != camera || G::Engine.GetMaxClients() <= 1)
		return orgEstimateFrame(self, edx, sequence);

	is_smooth = 1;
	const double frame = orgEstimateFrame(self, edx, sequence);
	is_smooth = 0;

	return frame;
}

// B580: what is typed into the chat could not be seen.
void Fixes::DrawChat()
{
	constexpr int Size = 18;

	if (*P::key_dest != 1 || G::Engine.GetMaxClients() <= 1)
		return;

	const auto typed = reinterpret_cast<const char *>(gEngine + 0xAF8C40);
	const std::string text = "Say: " + std::string(typed, strnlen(typed, 127)) + "_";

	U::Gfx::Text(24.0f, U::Gfx::Height * 0.62f, text.c_str(), Size, U::Gfx::White);
}

// B102: some things of the maps looked for "the player" and found only the host: the announcements in the subway, the
// texts of the truck ride, what is said when a door is unlocked, and the picture turning grey. Everybody gets them now.
static void(__cdecl *gProMessage)(void *, const char *, int, bool);

static void __cdecl hkProMessage(void *player, const char *text, int color, bool to_all)
{
	gProMessage(player, text, color, to_all || IsMultiplayer());
}

static void hkGreyFadeBegin(int dest, int type, const float *origin, edict_t *player)
{
	if (IsMultiplayer())
		G::Server.pfnMessageBegin(MSG_ALL, type, nullptr, nullptr);
	else
		G::Server.pfnMessageBegin(dest, type, origin, player);
}

// B329: what a guest took or where he was changed the echo of the host. It is a setting of the computer that
// hosts the game, so only the host changes it now. In all of these places ESI is the player.
static void *gSetFloat;

static bool __cdecl HasOwnEcho(void *player)
{
	return !IsMultiplayer() || Slot(player) == 1;
}

static void __declspec(naked) hkSetEcho()
{
	__asm
	{
		push esi
		call HasOwnEcho
		add esp, 4
		test al, al
		jz leave_it
		jmp dword ptr [gSetFloat]
	leave_it:
		ret
	}
}

// The names of the lobby come from a list that is only filled when somebody's points change. Whoever
// comes in after that has a "-" instead of a name until the game begins.
static int(__cdecl *orgMsgLobby)(const char *, int, void *);

static int __cdecl hkMsgLobby(const char *name, int size, void *data)
{
	const int result = orgMsgLobby(name, size, data);
	const Fixes::Module client(M::GetClient());
	void *const viewport = *client.At<void *>(0x1B2600);
	if (viewport && Fixes::Member<void *>(viewport, 0x13E0) /* the list of points */)
		reinterpret_cast<void(__thiscall *)(void *)>(client.At(0xA8F80))(viewport);
	return result;
}

void Fixes::InstallCoop()
{
	const Module server(M::GetModLib());
	const Module client(M::GetClient());
	const Module engine(M::GetEngine());

	gServer = server.At<BYTE>(0);
	gClient = client.At<BYTE>(0);
	gEngine = engine.At<BYTE>(0);

	for (auto &&state : gStates)
		CopyState(state, true);

	const auto message = client.At<BYTE>(0x39F40), refill = client.At<BYTE>(0xA8F80);
	Check("lobby names", message[0] == 0x55 && message[3] == 0xA1 && *reinterpret_cast<void **>(message + 4) == client.At(0x1B2600)
		&& !memcmp(refill, "\x53\x56\x57\x8B\xD9\xBF\x01\x00\x00\x00\xBE", 11)
		&& client.Hook(0x39F40, hkMsgLobby, &orgMsgLobby));

	// BackupOriginalCode() has a copy of these.
	P::EntityInterface->pfnCmdStart = hkCmdStart;
	P::EntityInterface->pfnPlayerPreThink = hkPlayerPreThink;
	P::EntityInterface->pfnPlayerPostThink = hkPlayerPostThink;
	P::EntityInterface->pfnThink = hkThink;
	P::EntityInterface->pfnClientCommand = hkClientCommand;
	P::EntityInterface->pfnClientDisconnect = hkClientDisconnect;

	gProMessage = server.At<void __cdecl(void *, const char *, int, bool)>(0x119810);
	Check("B102", server.Call(0xA4CFA, 0x119810, hkProMessage)
		&& server.Call(0x15A7B, 0x119810, hkProMessage)
		&& server.Call(0x15B7C, 0x119810, hkProMessage)
		&& server.Call(0xA4208, 0x223000, hkGreyFadeBegin));

	// B244: guests got only 30 updates a second, so ladders, lifts and other players moved in jerks.
	if (const auto rate = G::Engine.pfnGetCvarPointer(const_cast<char *>("sv_maxupdaterate")); rate && rate->value == 30.0f)
		G::Engine.Cvar_SetValue(const_cast<char *>("sv_maxupdaterate"), 100.0f);

	gSetFloat = *server.At<void *>(0x223034);
	Check("B329", server.Call(0xE8E71, 0x223034, hkSetEcho)
		&& server.Call(0xEF8A1, 0x223034, hkSetEcho)
		&& server.Call(0xEF919, 0x223034, hkSetEcho)
		&& server.Call(0xEF95D, 0x223034, hkSetEcho)
		&& server.Call(0xF5D0F, 0x223034, hkSetEcho));

	// Rules and votes
	// B014: one vote was counted for every free place. Counts, then leaves the loop:
	// neg edi; sbb ecx, ecx; inc [eax + ecx * 4 + 14h]; jmp
	Check("B014", server.Bytes(0xC74EE,
		{ 0x85, 0xFF, 0x74, 0x05, 0xFF, 0x40, 0x10, 0xEB, 0x03, 0xFF, 0x40, 0x14 },
		{ 0xF7, 0xDF, 0x19, 0xC9, 0xFF, 0x44, 0x88, 0x14, 0xEB, 0x0D, 0x90, 0x90 }));
	// B015: the search for the survival mode went on until it found nothing.
	Check("B015", server.Bytes(0xC77C5, { 0x68, 0x14 }, { 0xEB, 0x12 }));
	Check("B016", server.Hook(0xAFF70, hkStartVoteKick, &orgStartVoteKick));
	Check("B017", server.Bytes(0xC9CBA, { 0xF3, 0x0F, 0x11, 0x83, 0xA4, 0x00, 0x00, 0x00 }, { 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90 })
		&& server.Hook(0xC9AE0, hkRulesThink, &orgRulesThink));
	Check("B371", server.Hook(0xC5180, hkRules, &orgRules));
	Check("B432", server.Hook(0xC9160, hkPlayerKilled, &orgPlayerKilled));
	Check("B443", server.Hook(0xC8700, hkCanTakeDamage, &orgCanTakeDamage));
	Check("B320", server.Hook(0x119680, hkPlayerByIndex, &orgPlayerByIndex));

	// The next map
	Check("B097", server.Hook(0x120EB0, hkWorldPrecache, &orgWorldPrecache));
	Check("B101", server.Hook(0x2A480, hkSetVariables, &orgSetVariables)
		&& server.Hook(0x29090, hkGiveVariables, &orgGiveVariables));

	// Scenes and dying
	Check("B448", server.Hook(0xA4670, hkSceneUse, &orgSceneUse));
	Check("B447", server.Hook(0x9F4A0, hkSceneNext, &orgSceneNext));
	Check("B430", server.Hook(0xEAD70, hkPostThink, &orgPostThink));
	Check("B441", server.Hook(0xF4090, hkSpawn, &orgSpawn));
	Check("B100", server.Hook(0xE9AB0, hkDeathThink, &orgDeathThink));
	Check("B445", server.Call(0xF74B2, 0x117180, hkSetSceneView)
		&& server.Bytes(0xF74B7, { 0x8B, 0x47, 0x04 }, { 0x8B, 0x43, 0x04 })
		&& server.Bytes(0xF74C9, { 0x8B, 0x47, 0x04 }, { 0x8B, 0x43, 0x04 }));
	Check("B587", server.Hook(0x108F00, hkAffect, &orgAffect));

	// Weapons
	Check("B444", server.Hook(0xF1350, hkRemoveItem, &orgRemoveItem)
		&& server.Hook(0xF0BA0, hkRemoveAll, &orgRemoveAll));
	Check("B588", server.Hook(0xF1A50, hkSelectItem, &orgSelectItem)
		&& server.Hook(0xE40E0, hkEquip, &orgEquip));
	Check("B033", server.Bytes(0x7B2D5, { 0x8B, 0x45, 0xD8 }, { 0x8B, 0x45, 0xA0 })
		&& server.Hook(0x7B110, hkSyringe, &orgSyringe));

	// Monsters
	Check("B099", server.Call(0x55A7D, 0x223068, hkDrownedVictim));
	Check("B461", server.Code(0x87A7E, { 0x8B, 0x45, 0xA8, 0x83, 0xC4, 0x14, 0x8B, 0x4D, 0xE0, 0x85, 0xC0, 0x0F, 0x45, 0xC8, 0x89, 0x4D, 0xE0 }, hkNearestPlayer));
	Check("B462", server.Hook(0x6B620, hkSawrunnerAlert, &orgSawrunnerAlert)
		&& server.Hook(0x27A80, hkSawBossAlert, &orgSawBossAlert)
		&& server.Hook(0x27D20, hkSawBossRemove, &orgSawBossRemove));

	// Things on the map
	// B062: doors for several players looked for the wrong kind of door, and for the
	// wrong entity when they moved the monsters away.
	Check("B062", server.Address(0x4BF7E, 0x1B0C84, "inter_door_coop")
		&& server.Bytes(0x4B97B, { 0x8B, 0x4D, 0xFC }, { 0x8B, 0xCE, 0x90 }));
	Check("B098", server.Hook(0x4FB50, hkUseLadder, &orgUseLadder));
	Check("B450", server.Hook(0x7CF70, hkUseTelephone, &orgUseTelephone)
		&& server.Hook(0x7CDF0, hkTelephoneRight, &orgTelephoneRight)
		&& server.Hook(0x7CEB0, hkTelephoneWrong, &orgTelephoneWrong));
	Check("B469", server.Hook(0x7D430, hkUseTelescope, &orgUseTelescope));

	// Each player
	Check("B330", engine.Call(0x3476B, 0x47FDC, hkReadMessageNumber));
	Check("B552", client.Hook(0x8E160, hkEstimateFrame, &orgEstimateFrame));
}
