#include "god_mode.hpp"

#include "common/simon.h"
#include "fixes/patch.hpp"

static bool gWanted;    // Set by the "god" command, kept over ladders
static float gLastTime; // To notice loads and new maps

static bool IsGod(const edict_t *ent)
{
	return ent && (ent->v.flags & FL_GODMODE);
}

static edict_t *Simon()
{
	return CSimon::Instance().GetEntity();
}

static bool IsGodPlayer(void *entity)
{
	auto ent = Simon();
	return ent && entity && ent->pvPrivateData == entity && IsGod(ent);
}

// Kill moves trace for whoever is in front. A Simon that isn't solid for the moment
// is missed, so the monster swings at the air and goes on as after any miss.
template <typename Org_t, typename... Args_t>
static void NotSolid(Org_t org, void *monster, Args_t... args)
{
	auto ent = Simon();
	const bool is_god = IsGod(ent) && ent->v.solid != SOLID_NOT;
	const int solid = is_god ? ent->v.solid : 0;

	if (is_god)
		ent->v.solid = SOLID_NOT;
	org(monster, 0, args...);
	if (is_god)
		ent->v.solid = solid;
}

using AnimEvent_t = void(__fastcall *)(void *, int, void *);
static AnimEvent_t orgSawer, orgTaller, orgBookSimon;

static void __fastcall hkSawer(void *monster, int, void *event) { NotSolid(orgSawer, monster, event); }
static void __fastcall hkTaller(void *monster, int, void *event) { NotSolid(orgTaller, monster, event); }
static void __fastcall hkBookSimon(void *monster, int, void *event) { NotSolid(orgBookSimon, monster, event); }

static void(__fastcall *orgSawTouch)(void *, int, void *);

static void __fastcall hkSawTouch(void *saw, int, void *other)
{
	if (!IsGodPlayer(other))
		orgSawTouch(saw, 0, other);
}

// The last word: only Simon himself may end it.
static void(__fastcall *orgKilled)(void *, int, entvars_t *, int);

static void __fastcall hkKilled(void *player, int, entvars_t *attacker, int gib)
{
	auto ent = Simon();
	if (!IsGodPlayer(player) || (attacker && attacker == &ent->v))
		return orgKilled(player, 0, attacker, gib);

	ent->v.health = ent->v.max_health > 0.0f ? ent->v.max_health : 100.0f;
	ent->v.deadflag = DEAD_NO;
}

void God::Wanted(bool is_on)
{
	gWanted = is_on;
}

void God::Update()
{
	auto ent = Simon();
	const float now = G::Engine.GetClientTime();
	const bool is_new = now < gLastTime || now > gLastTime + 2.0f;
	gLastTime = now;

	if (!ent || ent->v.health <= 0.0f)
		return;

	// A save or a new map: as it is there, no ladder can be in use yet.
	if (is_new)
		gWanted = IsGod(ent);
	else if (gWanted && !IsGod(ent))
		ent->v.flags |= FL_GODMODE; // A ladder took it away
}

bool God::Install()
{
	const Fixes::Module server(M::GetModLib());

	struct Hook_t
	{
		uintptr_t offset;
		BYTE start[8];
		void *to, **org;
	};
	const Hook_t c_hooks[] = {
		{ 0x27B60, { 0x55, 0x8B, 0xEC, 0x53, 0x56, 0x8B, 0xF1, 0x8B }, hkSawer, reinterpret_cast<void **>(&orgSawer) },
		{ 0x7B970, { 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x88, 0x00, 0x00 }, hkTaller, reinterpret_cast<void **>(&orgTaller) },
		{ 0x24740, { 0x55, 0x8B, 0xEC, 0x56, 0x8B, 0xF1, 0x8B, 0x4D }, hkBookSimon, reinterpret_cast<void **>(&orgBookSimon) },
		{ 0x6B1C0, { 0x55, 0x8B, 0xEC, 0x56, 0x8B, 0x75, 0x08, 0x85 }, hkSawTouch, reinterpret_cast<void **>(&orgSawTouch) },
		{ 0xE59F0, { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C, 0x57, 0x8B }, hkKilled, reinterpret_cast<void **>(&orgKilled) },
	};

	for (auto &&hook : c_hooks)
	{
		if (memcmp(server.At(hook.offset), hook.start, sizeof(hook.start)))
			return false;
	}

	bool ok = true;
	for (auto &&hook : c_hooks)
		ok = server.Hook(hook.offset, hook.to, hook.org) && ok;
	return ok;
}
