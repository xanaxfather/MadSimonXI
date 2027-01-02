#include "utils/ent_utils.hpp"
#include "fixes.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>

#include "core/global.hpp"
#include "common/simon.h"

#include "patch.hpp"

using Fixes::Check;
using Fixes::Member;
using Fixes::Vars;

//
// Everything about the rules of the game, in hl.dll.
//

static BYTE *gServer;

template <typename T = void>
static T *ServerAt(uintptr_t offset)
{
	return reinterpret_cast<T *>(gServer + offset);
}

static bool IsPlayer(void *entity)
{
	return entity && std::strcmp(STRING(Vars(entity)->classname), "player") == 0;
}

// Whether there is a wall between two places, at the height of the waist.
static bool IsWallBetween(const Vector &from, const Vector &to, edict_t *self)
{
	const Vector waist(0.0f, 0.0f, 36.0f);

	TraceResult trace;
	G::Server.pfnTraceLine(from + waist, to + waist, ignore_monsters, self, &trace);

	// Something that is stuck already may move out.
	return !trace.fStartSolid && trace.flFraction < 1.0f;
}

//
// B118: the engine treats most monsters like a point, because they are only 8
// units wide, and looks only at the place where a step ends. They could walk
// through thin walls and closed doors.
//

static void(*orgMoveToOrigin)(edict_t *, const Vector &, float, int);

static bool HasCrossedWall(edict_t *monster, const Vector &from)
{
	if (monster->v.size.x > 8.0f || (monster->v.flags & (FL_FLY | FL_SWIM)))
		return false;

	return (monster->v.origin - from).Length2D() >= 0.1f && IsWallBetween(from, monster->v.origin, monster);
}

static int hkWalkMove(edict_t *monster, float yaw, float distance, int mode)
{
	const Vector from = monster->v.origin;

	return G::Server.pfnWalkMove(monster, yaw, distance, mode) && !HasCrossedWall(monster, from);
}

static void hkMoveToOrigin(edict_t *monster, const Vector &goal, float distance, int type)
{
	const Vector from = monster->v.origin;

	orgMoveToOrigin(monster, goal, distance, type);

	if (HasCrossedWall(monster, from))
		G::Server.pfnSetOrigin(monster, from);
}

//
// B119: at the end of a scripted scene a monster is put where its animation ended,
// even behind a wall. The game puts it back if this function returns 0. The
// arguments after the first are what lies on the stack of the game.
//

static int hkDropAfterScript(edict_t *monster, int, int, Vector old_origin)
{
	Vector origin = monster->v.origin;
	origin.z = old_origin.z;

	if (origin != old_origin && IsWallBetween(old_origin, origin, monster))
		return 0;

	return G::Server.pfnDropToFloor(monster);
}

// B117: monsters turn once every 0.1 seconds, but the game multiplied their speed
// with the length of the frame. They were slower the higher the frame rate was.
// This is their speed at 100 FPS.
static const float gTurnFactor = 0.01f * 10.0f;

// B085: the place a monster sees from was never set and held random numbers.
static void(__fastcall *orgSetEyePosition)(void *, int);

static void __fastcall hkSetEyePosition(void *monster, int)
{
	// Only the part of the header of a model that is needed here.
	struct ModelHeader_t
	{
		int id;
		int version;
		char name[64];
		int length;
		Vector eyeposition;
	};

	entvars_t *vars = Vars(monster);
	const auto *model = static_cast<const ModelHeader_t *>(G::Server.pfnGetModelPtr(vars->pContainingEntity));

	// Without a height the one from the monster itself is right. Only the height:
	// view_ofs does not turn with the monster, and the crawlers' models put the
	// eye 50 units forward, which left it in a wall and the crawlers blind (B290).
	if (model && model->eyeposition.z > 0.0f)
		vars->view_ofs = Vector(0.0f, 0.0f, model->eyeposition.z);
}

// B105: dying with a burning flare in the hand throws it away, and 0.9 seconds
// later the throw picks the next weapon for the dead player. That could crash.
static void(__fastcall *orgFlareHolster)(void *, int);

static void __fastcall hkFlareHolster(void *flare, int)
{
	orgFlareHolster(flare, 0);

	void *player = Member<void *>(flare, 0x160);
	void *&think = Member<void *>(flare, 0x78);
	if (player && Vars(player)->health <= 0.0f && think == ServerAt(0x3F110))
		think = nullptr;
}

// B108: most env_models have no animation, but thought ten times a second for
// as long as the map ran, and sent their state again each time. Using one starts
// its thinking again, and then it stops after one more think.
static void(__fastcall *orgEnvModelThink)(void *, int);

static void __fastcall hkEnvModelThink(void *model, int)
{
	orgEnvModelThink(model, 0);

	constexpr int LOOKS_AT_PLAYER = 8;
	const entvars_t *vars = Vars(model);
	if ((vars->spawnflags & LOOKS_AT_PLAYER) || vars->framerate != 0.0f || Member<int>(model, 0x110) || Member<int>(model, 0x114))
		return;

	reinterpret_cast<void(__thiscall *)(void *)>(ServerAt(0x17AD0))(model); // DontThink
}

// B022: all three swings of the nightstick used the sound and the shake of the
// second one.
static void(__fastcall *orgNightstick)(void *, int);

static void __fastcall hkNightstick(void *weapon, int)
{
	constexpr int ANIM_ATTACK1 = 3;
	constexpr int ANIM_ATTACK3 = 5;

	void *player = Member<void *>(weapon, 0x160);
	void *&think = Member<void *>(player, 0x78);
	const float next_attack = Member<float>(weapon, 0x1CC);

	orgNightstick(weapon, 0);

	if (Member<float>(weapon, 0x1CC) == next_attack || think != ServerAt(0xE7140))
		return;

	const int anim = Vars(player)->weaponanim;

	if (anim == ANIM_ATTACK1)
		think = ServerAt(0xE77C0);
	else if (anim == ANIM_ATTACK3)
		think = ServerAt(0xE7490);
}

// B066: the statue puzzle can be finished by nobody, which crashed the game.
static void(__fastcall *orgStatuesUse)(void *, int, void *, void *, int, float);

static void __fastcall hkStatuesUse(void *entity, int, void *activator, void *caller, int type, float value)
{
	if (activator)
		orgStatuesUse(entity, 0, activator, caller, type, value);
}

// B092: skipping a scene without a player crashed the game. It asks whether the
// player is alive, so it gets somebody who is not.

static int __fastcall IsNobodyAlive(void *, int)
{
	return 0;
}

static void *__fastcall hkSkippingPlayer(void *handle, int)
{
	static const void *functions[64];
	static const void *nobody = functions;

	functions[0xBC / sizeof(void *)] = IsNobodyAlive;

	const auto get = reinterpret_cast<void *(__fastcall *)(void *, int)>(ServerAt(0x177A0));
	void *player = Member<void *>(handle, 0) ? get(handle, 0) : nullptr;

	return player ? player : &nobody;
}

// B051: the explosion of a suicider was somewhere random instead of at the head.
static void __fastcall PlaceExplosion(void *suicider, Vector *center)
{
	Vector angles;
	G::Server.pfnGetAttachment(Vars(suicider)->pContainingEntity, 0, *center, angles);
}

static void __declspec(naked) hkHeadExplosion()
{
	__asm
	{
		mov ecx, edi
		mov edx, [esp + 8]
		call PlaceExplosion
		mov eax, gServer
		add eax, 0x1186B0
		jmp eax
	}
}

// B069: the roof boss looked for up to 96 targets with space for 32, and picked a
// random one if there was only one.
static int hkRoofBossTargets(void **list, int, const Vector &center, float radius)
{
	constexpr int MAX_TARGETS = 32;

	std::memset(list, 0, sizeof(*list) * MAX_TARGETS);

	return reinterpret_cast<int(*)(void **, int, const Vector &, float)>(ServerAt(0x6A0C0))(list, MAX_TARGETS, center, radius);
}

// B123, B006: whoever pressed a key right after the last fight got back into the
// wheelchair and was stuck.
static void(__fastcall *orgStopWheelchair)(void *, int);

static void __fastcall hkStopWheelchair(void *player, int)
{
	edict_t *&handle = Member<edict_t *>(player, 0x390);
	void *chair = handle ? handle->pvPrivateData : nullptr;

	orgStopWheelchair(player, 0);

	if (chair && !handle)
		Member<void *>(chair, 0x80) = nullptr; // Its "use" function
}

// B289: in the Doctor's Story the mask came back on after every level change. The
// game looks at this number to decide about it.
static void __declspec(naked) hkDoctorMask()
{
	__asm
	{
		mov ecx, [edi + 4]
		xorps xmm0, xmm0
		cmp dword ptr [edi + 0x2300], 1
		jne is_off
		movss xmm0, dword ptr [ecx + 0x268]
	is_off:
		ret
	}
}

// B569: the blur of a map and of a morphine trip are the same. If both happened at
// once, the screen was blurred at the wrong times for the rest of the game.
static void(__fastcall *orgBlurUse)(void *, int, void *, void *, int, float);

static void __fastcall hkBlurUse(void *entity, int, void *activator, void *caller, int type, float value)
{
	if (IsPlayer(activator) && Member<bool>(activator, 0x2278))
		reinterpret_cast<void(__fastcall *)(void *, int)>(ServerAt(0xF5C90))(activator, 0);

	orgBlurUse(entity, 0, activator, caller, type, value);
}

// B303: the crawlers were silent, because their models name a folder that does not
// exist.
static void(__fastcall *orgCrawlerEvent)(void *, int, MonsterEvent_t *);

static void __fastcall hkCrawlerEvent(void *monster, int, MonsterEvent_t *event)
{
	constexpr int EVENT_SOUND = 1004;
	constexpr char WRONG[] = "krypande/k_crawl";

	if (event->event != EVENT_SOUND || !event->options || std::strncmp(event->options, WRONG, sizeof(WRONG) - 1) != 0)
	{
		orgCrawlerEvent(monster, 0, event);
		return;
	}

	char sound[64];
	snprintf(sound, sizeof(sound), "slower/%s", event->options + sizeof("krypande"));

	MonsterEvent_t fixed = *event;
	fixed.options = sound;
	orgCrawlerEvent(monster, 0, &fixed);
}

// B050: one sound of custom monsters was saved twice and another one not at all.
static bool FixCustomMonsterSave(const Fixes::Module &server)
{
	struct Field_t
	{
		int type;
		const char *name;
		int offset;
		short size;
		short flags;
	};

	auto *field = server.At<Field_t>(0x212940);

	if (field->offset != 0x394 || std::strcmp(field->name, "attackhitwallsound1") != 0)
		return false;

	Field_t fixed = *field;
	fixed.name = "attackhitwallsound2";
	fixed.offset = 0x398;

	return U::Memory::WriteMemory(field, &fixed, sizeof(fixed));
}

//
// After loading, the game replaces every TMP, MP5, FAMAS, camera and axe that is not
// unlocked, even one in the player's hands. The next weapon went on pointing at it,
// and the game crashed: such a saved game could never be opened again. What the player
// carries stays.
//
static void __fastcall hkInitMessage(BYTE *entity, int, BYTE *player)
{
	constexpr uintptr_t SendInitMessage = 0x118, Weapons = 0x2514, NextWeapon = 0x164;
	constexpr int SlotCount = 6;

	for (int slot = 0; slot < SlotCount; slot++)
	{
		for (auto weapon = *reinterpret_cast<BYTE **>(player + Weapons + slot * 4); weapon; weapon = *reinterpret_cast<BYTE **>(weapon + NextWeapon))
		{
			if (weapon == entity)
				return;
		}
	}

	using SendInitMessage_t = void(__thiscall *)(void *, void *);
	(*reinterpret_cast<SendInitMessage_t **>(entity))[SendInitMessage / 4](entity, player);
}

// A gun that is deleted while a player still has it left him with a pointer to nothing, and the
// game crashed as soon as the memory was used again. So it is taken out of all pockets first.
static void LetGoOf(void *player, CBasePlayerItem *gone)
{
	bool had = false;
	for (uintptr_t hand = 0x252C; hand <= 0x2538; hand += 4) // Active, as the client knows it, last and next
	{
		if (auto &item = Member<CBasePlayerItem *>(player, hand); item == gone)
			item = nullptr, had = true;
	}
	for (uintptr_t slot = 0x2514; slot < 0x252C; slot += 4)
	{
		auto item = &Member<CBasePlayerItem *>(player, slot);
		for (int guard = 0; *item && guard < 32; guard++, item = &(*item)->m_pNext)
		{
			if (*item != gone)
				continue;
			*item = gone->m_pNext;
			had = true;
			break;
		}
	}
	if (had)
		G::Engine.Con_DPrintf(const_cast<char *>("%s was deleted while player had it.\n"), U::Ent::Str(gone->pev->classname));
}

// The game has a list of the things whose thinking or moving is still to be done in this
// frame. One that was removed without the game's own clean-up, or went back into the list
// after it, stayed there while its memory already belonged to something else. The next walk
// through the list crashed.
static void(*orgFreePrivateData)(edict_t *);

static void hkFreePrivateData(edict_t *ent)
{
	constexpr uintptr_t WORLD = 0x223190, NEXT = 0x3C;
	const auto next = [](BYTE *entity) -> BYTE *& { return *reinterpret_cast<BYTE **>(entity + NEXT); };

	const auto entity = static_cast<BYTE *>(ent->pvPrivateData);
	if (auto &world = *reinterpret_cast<BYTE **>(gServer + WORLD); entity && world)
	{
		if (entity == world)
			world = nullptr; // As at the end of a map. The game looks before it uses the list.
		else
		{
			int left = 2000;
			for (BYTE *at = world; next(at) && left-- > 0; at = next(at))
			{
				if (next(at) != entity)
					continue;
				next(at) = next(entity);
				next(entity) = nullptr;
				break;
			}
		}
	}
	if (entity && ent->v.classname && !strncmp(U::Ent::Str(ent->v.classname), "weapon_", 7))
	{
		for (int i = 1; i <= (*P::gGlobals)->maxClients; i++)
		{
			if (auto player = U::Ent::Get(i); player && !player->free && player->pvPrivateData)
				LetGoOf(player->pvPrivateData, reinterpret_cast<CBasePlayerItem *>(entity));
		}
	}
	// Whoever asks for Simon in the main menu gets nobody, not the one of the last map
	if (ent == CSimon::Instance().GetEntity())
		CSimon::Instance().Reset();

	orgFreePrivateData(ent);
}

static float Now()
{
	return **ServerAt<float *>(0x223188); // gpGlobals->time
}

// B104: a save that was made without music let the music from before go on, such as
// the one of the death screen. On a level change it goes on by itself, and should. Only
// a saved game makes a new player.
static bool gLoadsGame;
static int(*orgLoadGamestate)(const char *, int);

static int hkLoadGamestate(const char *level, int with_player)
{
	gLoadsGame = with_player != 0;
	const int is_loaded = orgLoadGamestate(level, with_player);
	gLoadsGame = false;
	return is_loaded;
}

static void __fastcall StopOldMusic(void *player)
{
	if (gLoadsGame)
		reinterpret_cast<void(__fastcall *)(void *, int, float)>(ServerAt(0xEA600))(player, 0, 1.0f);
}

static void __declspec(naked) hkRestoreMusic()
{
	__asm
	{
		pop edx
		test eax, eax
		je nothing
		push ecx
		jmp edx
	nothing:
		add edx, 0x11 // Past the call that starts the music
		push edx
		mov ecx, edi
		call StopOldMusic
		ret
	}
}

// B063: the music behind a door should fade in, for as long as the map says. The time
// was read and then a zero was used.
static void __declspec(naked) hkDoorMusic()
{
	__asm
	{
		xorps xmm1, xmm1
		maxss xmm0, xmm1
		movss [esp + 4], xmm0
		ret
	}
}

// B110: during a phone call the animation of the phone was started again in every
// frame, so it stood still.
static void __fastcall hkPhoneIdle(void *weapon, int, int animation, int skip, int body)
{
	constexpr float LENGTH = 50.0f / 30.0f;
	static void *last;
	static float seen, next;

	const float now = Now();
	const bool goes_on = weapon == last && now >= seen && now - seen < 0.3f && now < next;
	seen = now;
	if (goes_on)
		return;

	last = weapon;
	next = now + LENGTH;
	reinterpret_cast<void(__fastcall *)(void *, int, int, int, int)>((*static_cast<void ***>(weapon))[0x198 / 4])(weapon, 0, animation, skip, body);
}

// B112: next to a Stranger, the same darkness was sent again in every frame.
static void(*orgScreenFade)(void *, const Vector &, float, float, int, int);

static void hkStrangerFade(void *player, const Vector &color, float fade, float hold, int alpha, int flags)
{
	static float sent;
	static int before;

	const float now = Now();
	if (alpha == before && now >= sent && now - sent < 0.1f)
		return;

	sent = now;
	before = alpha;
	orgScreenFade(player, color, fade, hold, alpha, flags);
}

// B019: the third attack of the switchblade showed the second one again.
static bool FixSwitchblade(const Fixes::Module &server)
{
	const auto fix = [&](uintptr_t offset, BYTE second)
		{
			return server.Bytes(offset, { 0x83, 0xE8, 0x01, 0x74, 0x05, 0x83, 0xE8, 0x01, 0x75, 0x18, 0x6A, 0x00, 0x6A, 0x01, 0x6A, second, 0xEB, 0x06 },
				{ 0x6A, 0x00, 0x6A, 0x01, 0x83, 0xC0, static_cast<BYTE>(second - 1), 0x50, 0xEB, 0x0E, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90 });
		};
	return fix(0x79FD0, 0x12) && fix(0x7A03F, 0x10) && fix(0x7A245, 0x10);
}

// B052: when Simon points a gun at himself in front of the Crazy Bitch, the checks for one weapon ran on
// into those for the next, which read the first weapon as if it were the second. So the scene began
// while the rifle was still being loaded. The table of weapons goes to these three now, and what
// runs on from the weapon before leaves.
static void *gFindWeapon;
static void *gAfterShotgun, *gAfterMp5, *gAfterVp70;

#define WEAPON_CASE(name, after) \
	static void __declspec(naked) name() \
	{ \
		__asm push ebx \
		__asm mov ecx, edi \
		__asm call dword ptr [gFindWeapon] \
		__asm jmp dword ptr [after] \
	}

WEAPON_CASE(hkShotgunCase, gAfterShotgun)
WEAPON_CASE(hkMp5Case, gAfterMp5)
WEAPON_CASE(hkVp70Case, gAfterVp70)

static bool FixCrazyBitch(const Fixes::Module &server)
{
	constexpr uintptr_t TABLE = 0x55EE4, LEAVE = 0x55EDC;
	constexpr struct { uintptr_t code; int entry; } CASES[] = { { 0x55CEA, 1 }, { 0x55DAD, 6 }, { 0x55E42, 2 } };
	void(*const own[])() = { hkShotgunCase, hkMp5Case, hkVp70Case };

	gFindWeapon = server.At(0xE0310);
	gAfterShotgun = server.At(CASES[0].code + 8);
	gAfterMp5 = server.At(CASES[1].code + 8);
	gAfterVp70 = server.At(CASES[2].code + 8);

	for (const auto &one : CASES)
	{
		const auto code = server.At<BYTE>(one.code);
		int distance;
		memcpy(&distance, code + 4, sizeof(distance));
		if (memcmp(code, "\x53\x8B\xCF\xE8", 4) || code + 8 + distance != gFindWeapon || *server.At<void *>(TABLE + one.entry * 4) != code)
			return false;
	}

	bool is_done = true;
	for (int i = 0; i < 3; i++)
	{
		const auto &one = CASES[i];
		is_done &= server.Value(TABLE + one.entry * 4, server.At(one.code), reinterpret_cast<const void *>(own[i]))
			&& server.Jump(one.code, { 0x53, 0x8B, 0xCF, 0xE8 }, LEAVE);
	}
	return is_done;
}

// B570: the Camera of Death only saw monsters by their eyes. Those of the spitters outside the train are
// behind the frame of the window, so it never worked on them. Their middle counts as well now.
static int __fastcall hkCameraSees(void *player, int, void *entity)
{
	if (!entity)
		return 0;

	const auto table = *static_cast<void ***>(player);
	if (reinterpret_cast<int(__thiscall *)(void *, void *)>(table[0x114 / 4])(player, entity))
		return 1;

	const auto v = Vars(entity);
	if ((v->flags & FL_NOTARGET) || (v->waterlevel == 3) != (Vars(player)->waterlevel == 3))
		return 0;

	const Vector middle = (Vector(v->absmin) + Vector(v->absmax)) * 0.5f;
	return reinterpret_cast<int(__thiscall *)(void *, const Vector &)>(ServerAt(0x88250))(player, middle);
}

// B068: the keypads and computers ask the keyboard itself, so they also took what was typed into another
// program while the game was behind it.
static decltype(&GetAsyncKeyState) orgServerKeyState;

static SHORT WINAPI hkServerKeyState(int key)
{
	DWORD process = 0;
	GetWindowThreadProcessId(GetForegroundWindow(), &process);
	return process == GetCurrentProcessId() ? orgServerKeyState(key) : 0;
}

// B589, B591: a map can give any command to the console, and so can the file of a campaign. One from the
// internet could change the keys of the player for good. What maps need stays.
static bool IsAllowed(std::string command)
{
	static constexpr const char *REFUSED[] = { "alias", "bind", "unbind", "unbindall", "exec", "writecfg", "quit", "exit", "_restart",
		"connect", "retry", "reconnect", "rcon", "rcon_password", "rcon_address", "setinfo", "fullserverinfo", "servercfgfile",
		"mapchangecfgfile", "lservercfgfile", "logaddress", "logaddress_add", "log", "condump", "plugin_load", "cl_filterstuffcmd", "motdfile", "motd_write", "banid", "addip",
		"writeid", "writeip", "kick", "record", "startmovie", "removedemo", "swapdemo", "con_logfile", "name" };

	const size_t start = command.find_first_not_of(" \t\"");
	if (start == command.npos)
		return true;
	command = command.substr(start, command.find_first_of(" \t\"", start) - start);
	return std::none_of(std::begin(REFUSED), std::end(REFUSED), [&](const char *name) { return !_stricmp(name, command.c_str()); });
}

static void hkMapCommand(const char *text)
{
	std::string kept, part;
	bool is_quoted = false;
	const auto take = [&]
		{
			if (IsAllowed(part))
				kept += part + "\n";
			else
				G::Engine.Con_Printf("Mad Simon XI: the map is not allowed to run \"%s\".\n", part.c_str());
			part.clear();
		};

	for (; text && *text; text++)
	{
		if (*text == '"')
			is_quoted = !is_quoted;
		if (*text == '\n' || (*text == ';' && !is_quoted))
		{
			take();
			is_quoted = false;
		}
		else
			part += *text;
	}
	if (!part.empty())
		take();
	if (kept.find_first_not_of(" \n") != kept.npos)
		G::Server.pfnServerCommand(const_cast<char *>(kept.c_str()));
}

static void hkCampaignCommand(edict_t *player, char *command, ...)
{
	// "map <name>", and nothing behind the name
	std::string text = command;
	text = text.substr(0, text.find_first_of(";\"\r\n"));
	G::Server.pfnClientCommand(player, const_cast<char *>("%s\n"), text.c_str());
}

//
// Some doors lead to a place that is not in their map, like the one behind Simon at
// the start of the asylum. They took him away from the screen and his controls, found
// no place to put him, and never gave them back.
//

static constexpr uintptr_t c_door_locked_message = 0x194;

static void(__fastcall *orgDoorStart)(void *);

static bool LeadsNowhere(void *door)
{
	const char *target = STRING(Vars(door)->target);
	if (!std::strncmp(target, "closegame", 9) || !std::strcmp(target, "endingcheck"))
		return false; // The ends of the game

	if (!*target)
		return true;

	const auto place = G::Server.pfnFindEntityByString(nullptr, "targetname", target);
	return !place || place == G::Server.pfnPEntityOfEntIndex(0);
}

static void __fastcall hkDoorStart(void *door)
{
	auto pev = Vars(door);
	if (!pev->owner || !LeadsNowhere(door))
		return orgDoorStart(door);

	const auto user = std::exchange(pev->owner, nullptr);
	const auto message = Member<string_t>(door, c_door_locked_message);

	ServerAt<void __cdecl(void *, const char *, int, int)>(0x119810)(user->pvPrivateData, message ? STRING(message) : "We don't have to go back.", 5, 0);
	if (pev->noise2)
		G::Server.pfnEmitSound(pev->pContainingEntity, CHAN_BODY, STRING(pev->noise2), 1.0f, ATTN_NORM, 0, PITCH_NORM);
}

//
// Bodies vanished when they were looked at from some places. A monster is a narrow box
// for the game, even when it lies on the ground: only the part of the map with its feet
// had to be in view, and that can be the one behind a tree or a doorstep.
//

static void(__cdecl *gFindTouchedLeafs)(edict_t *, void *, int *);
static BYTE **gServerWorld;

bool Fixes::IsBodyInView(edict_t *entity, unsigned char *set)
{
	if (!gFindTouchedLeafs || !set || entity->free || !(entity->v.flags & FL_MONSTER) || entity->v.deadflag == DEAD_NO
		|| !entity->v.modelindex || (entity->v.effects & EF_NODRAW) || !*gServerWorld)
		return false;

	// A copy, as the real box also counts for hits and touches
	static edict_t s_body;
	s_body = *entity;
	s_body.v.absmin = entity->v.origin - Vector(72.0f, 72.0f, 8.0f);
	s_body.v.absmax = entity->v.origin + Vector(72.0f, 72.0f, 40.0f);
	s_body.headnode = -1;
	s_body.num_leafs = 0;

	int top = -1;
	gFindTouchedLeafs(&s_body, *reinterpret_cast<void **>(*gServerWorld + 0xA4), &top);
	if (s_body.num_leafs > MAX_ENT_LEAFS)
	{
		s_body.num_leafs = 0;
		std::fill(std::begin(s_body.leafnums), std::end(s_body.leafnums), static_cast<short>(-1));
		s_body.headnode = top;
	}

	return G::Server.pfnCheckVisibility(&s_body, set) != 0;
}

static bool FixBodies()
{
	const Fixes::Module engine(GetModuleHandleA("hw.dll"));
	static constexpr BYTE c_find[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x1C, 0x8B, 0x45, 0x0C, 0x83, 0x38, 0xFE };
	static constexpr BYTE c_link[] = { 0x8B, 0x91, 0xA4, 0x00, 0x00, 0x00, 0x52, 0x8B, 0x45, 0x08, 0x50, 0xE8, 0x8F, 0xFD, 0xFF, 0xFF };
	if (std::memcmp(engine.At(0x10FF1F), c_find, sizeof(c_find)) || std::memcmp(engine.At(0x110180), c_link, sizeof(c_link)))
		return false;

	gServerWorld = *engine.At<BYTE **>(0x11017C);
	gFindTouchedLeafs = engine.At<void __cdecl(edict_t *, void *, int *)>(0x10FF1F);
	return true;
}

void Fixes::InstallServer()
{
	const Module server(M::GetModLib());
	gServer = server.At<BYTE>(0);

	const Module engine(M::GetEngine());
	Check("removed objects", !memcmp(engine.At(0xA857E), "\x55\x8B\xEC\x8B\x45\x08\x83\x78\x7C\x00\x74\x25", 12)
		&& !memcmp(server.At(0xC4164), "\x8B\x40\x3C\x85\xC0", 5) && *server.At<BYTE *>(0xC4140) == server.At<BYTE>(0x223190)
		&& engine.Hook(0xA857E, hkFreePrivateData, &orgFreePrivateData));

	// Crashes
	Check("B052", FixCrazyBitch(server));
	Check("B570", server.Code(0x274BC, { 0xFF, 0x90, 0x14, 0x01, 0x00, 0x00 }, hkCameraSees));
	orgServerKeyState = *server.At<decltype(orgServerKeyState)>(0x1A119C);
	Check("B068", server.Value(0x1A119C, reinterpret_cast<const void *>(orgServerKeyState), reinterpret_cast<const void *>(hkServerKeyState)));
	Check("B589", server.Call(0x114826, 0x222FE4, hkMapCommand)
		&& server.Call(0x11465D, 0x222FE4, hkMapCommand)
		&& server.Call(0x112906, 0x222FE4, hkMapCommand));
	Check("B591", server.Call(0xDFC5B, 0x222FEC, hkCampaignCommand));
	// B087: a click without rounds while aiming asked for an animation that the MP5 doesn't have,
	// and it was drawn again. It stays at the eye now, as with the TMP.
	Check("B087", server.Bytes(0x5B4E7, { 0x6A, 0x14, 0xEB, 0x86 }, { 0x6A, 0x09, 0xEB, 0x86 }));
	// B020: after a sprint the switchblade waited for the wrong animation, twice as long as its own.
	Check("B020", server.Bytes(0x79E4D, { 0x6A, 0x0B, 0x50 }, { 0x6A, 0x0C, 0x50 }));
	Check("B066", server.Hook(0x75A20, hkStatuesUse, &orgStatuesUse));
	Check("B069", server.Call(0x691C0, 0x6A0C0, hkRoofBossTargets));
	Check("B092", server.Call(0x11037C, 0x177A0, hkSkippingPlayer));

	// Getting stuck
	Check("B123", server.Hook(0xF5D50, hkStopWheelchair, &orgStopWheelchair));

	// Monsters
	orgMoveToOrigin = server.At<void(edict_t *, const Vector &, float, int)>(0x119420);
	Check("B118", server.Call(0xBD6CF, 0x222FB4, hkWalkMove)
		&& server.Call(0xC0F7A, 0x119420, hkMoveToOrigin)
		&& server.Call(0xC101C, 0x119420, hkMoveToOrigin));
	Check("B119", server.Call(0xFA7D1, 0x222FB0, hkDropAfterScript));
	Check("B117", server.Bytes(0xBCE14, { 0xF3, 0x0F, 0x59, 0x48, 0x04 }, { 0x90, 0x90, 0x90, 0x90, 0x90 })
		&& server.Address(0xBCE25, 0x1A1EE0, &gTurnFactor));
	Check("B085", server.Hook(0xC2010, hkSetEyePosition, &orgSetEyePosition));
	Check("B051", server.Call(0x77EB5, 0x1186B0, hkHeadExplosion));
	Check("B303", server.Hook(0x578B0, hkCrawlerEvent, &orgCrawlerEvent));
	Check("B050", FixCustomMonsterSave(server));

	// B047: the saw hit with every frame, and the timer of another sound was set
	// instead of the one for the next hit.
	Check("B047", server.Bytes(0x6B0A2, { 0x58 }, { 0x5C }));

	// B048: a dead baby died again with every hit, or never became dead.
	Check("B048", server.Bytes(0x540B1, { 0xEB, 0x1D }, { 0x90, 0x90 })
		&& server.Jump(0x542CF, { 0xFF, 0x75, 0x0C, 0xE8 }, 0x5443B));

	// B025, B026: the fourth Twitcher and the Faceless have health and damage of
	// their own in skill.cfg, but used the ones of another monster.
	Check("B025", server.Address(0x82CE3, 0x226744, server.At(0x226768))
		&& server.Address(0x8258A, 0x22674C, server.At(0x226770))
		&& server.Address(0x82641, 0x226748, server.At(0x22676C))
		&& server.Address(0x826CD, 0x226748, server.At(0x22676C)));
	Check("B026", server.Address(0x39BF1, 0x2267B0, server.At(0x2267E8))
		&& server.Address(0x3957A, 0x2267B8, server.At(0x2267F0))
		&& server.Address(0x39631, 0x2267B4, server.At(0x2267EC))
		&& server.Address(0x396BD, 0x2267B4, server.At(0x2267EC))
		&& server.Address(0x3A8C1, 0x2267B0, server.At(0x2267E8))
		&& server.Address(0x39FEA, 0x2267B8, server.At(0x2267F0))
		&& server.Address(0x3A0A1, 0x2267B4, server.At(0x2267EC))
		&& server.Address(0x3A12D, 0x2267B4, server.At(0x2267EC)));

	// The player and the story
	Check("held weapons", server.Code(0xF29D4, { 0xFF, 0x90, 0x18, 0x01, 0x00, 0x00 }, hkInitMessage));
	Check("B022", server.Hook(0x5D210, hkNightstick, &orgNightstick));
	Check("B105", server.Hook(0x3DC60, hkFlareHolster, &orgFlareHolster));
	Check("B108", server.Hook(0xA0B90, hkEnvModelThink, &orgEnvModelThink));

	// B111: while a camera with a target was on, every frame searched all entities
	// for the target and then did nothing with it.
	Check("B111", server.Jump(0xEDE29, { 0x8D, 0x8F, 0x48, 0x23, 0x00, 0x00 }, 0xEDE6A));

	// B107: whoever looks for monsters went through all 4096 places for things, most of them
	// empty, and each monster looks ten times per second. The engine knows the last one in use.
	static BYTE *used = reinterpret_cast<BYTE *>(P::sv_numedicts) - 0x94; // As if it was gpGlobals, with maxEntities there
	Check("B107", server.Address(0x1183AB, 0x223188, &used) && server.Address(0x118442, 0x223188, &used)
		&& server.Address(0x119354, 0x223188, &used) && server.Address(0x119403, 0x223188, &used));

	// B046: the chainsaw of the Sawrunner played its miss sound on a hit and its
	// hit sound on a miss.
	Check("B046", server.Address(0x212C20, 0x1B8854, server.At(0x1B8830))
		&& server.Address(0x212C24, 0x1B8830, server.At(0x1B8854)));

	// B027: a shot at the Faster's head made sparks and the sound twice.
	Check("B027", server.Bytes(0x3D610, { 0x74, 0x07 }, { 0x74, 0x1A }));
	Check("B289", server.Code(0xEB715, { 0x8B, 0x4F, 0x04, 0xF3, 0x0F, 0x10, 0x81, 0x68, 0x02, 0x00, 0x00 }, hkDoctorMask));
	Check("B569", server.Hook(0xA5BB0, hkBlurUse, &orgBlurUse));

	Check("B104", Module(GetModuleHandleA("hw.dll")).Hook(0x8405B, hkLoadGamestate, &orgLoadGamestate) && server.Code(0xF1774, { 0x85, 0xC0, 0x74, 0x12, 0x51 }, hkRestoreMusic));
	Check("B063", server.Code(0x484D5, { 0xC7, 0x04, 0x24, 0x00, 0x00, 0x00, 0x00 }, hkDoorMusic));
	Check("doors to nowhere", !std::memcmp(server.At(0x48CB0), "\x55\x8B\xEC\x83\xEC\x0C\x56\x8B\xF1\x8B\x46\x04", 12)
		&& server.Hook(0x48CB0, hkDoorStart, &orgDoorStart));
	Check("vanishing bodies", FixBodies());
	Check("B110", server.Code(0x5349D, { 0xFF, 0x90, 0x98, 0x01, 0x00, 0x00 }, hkPhoneIdle));
	orgScreenFade = reinterpret_cast<decltype(orgScreenFade)>(server.At(0x119C00));
	Check("B112", server.Call(0xE2759, 0x119C00, hkStrangerFade) && server.Call(0xE2800, 0x119C00, hkStrangerFade)
		&& server.Call(0xE28A6, 0x119C00, hkStrangerFade) && server.Call(0xE2943, 0x119C00, hkStrangerFade));
	Check("B019", FixSwitchblade(server));

	// B126: one of nine steps on twigs was silent, and the ninth sound was never used
	Check("B126", server.Address(0x8920, 0x8819, *server.At<const void *>(0x8940)));

	// B080: 9 to 12 points at the end gave no grade at all, shown as an F.
	Check("B080", server.Bytes(0xA564E, { 0x8D, 0x41, 0xF3, 0x0F, 0x46, 0xDA, 0x83, 0xF8, 0x03 }, { 0x8D, 0x41, 0xF7, 0x0F, 0x46, 0xDA, 0x83, 0xF8, 0x07 }));

	// B079: with three players the trigger of the first one was checked.
	Check("B079", server.Bytes(0xA4BAE, { 0x83, 0xBE, 0xDC }, { 0x83, 0xBE, 0xE4 }));

	// B567: pages of the book and hoodies were gone as soon as a later one had
	// been found.
	bool is_installed = true;
	for (const uintptr_t offset : { 0x9B810, 0x9B82D, 0x9B84A, 0x9B867, 0x9B884 })
		is_installed &= server.Jump(offset, { 0x8B, 0xCF, 0xE8 }, 0x9B8A1);
	Check("B567", is_installed);
}
