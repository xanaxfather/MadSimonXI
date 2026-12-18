#include "medkit.hpp"
#include "chaos/events.hpp"

#include "utils/ent_utils.hpp"
#include "utils/file_utils.hpp"
#include "utils/mem_utils.hpp"

namespace Medkit
{
static bool IsKit(CBasePlayerItem *item)
{
	static_assert(offsetof(CBasePlayerItem, script) == 0x110);
	return item && item->pev && !strcmp(U::Ent::Str(item->pev->classname), "weapon_syringe") &&
		!strcmp(U::Ent::Str(item->script), Script);
}

bool Configure(edict_t *ent)
{
	auto set = [&](const char *key, const char *value)
	{
		KeyValueData data{ const_cast<char *>("weapon_syringe"), const_cast<char *>(key),
			const_cast<char *>(value), 0 };
		G::EntityInterface.pfnKeyValue(ent, &data);
		return data.fHandled != 0;
	};
	return set("customv", View) && set("customw", World) && set("customscript", Script);
}

// Dropping a syringe creates a new entity for one dose. Preserve the original
// owner and launch position, but apply the source kit's map keys before Spawn.
static CBaseEntity *Drop(CBasePlayerItem *source, const Vector *pos, const Vector *angles, edict_t *owner)
{
	if (!IsKit(source))
	{
		using Create = CBaseEntity *(*)(const char *, const Vector *, const Vector *, edict_t *);
		return reinterpret_cast<Create>(P::CBaseEntity_Create)("weapon_syringe", pos, angles, owner);
	}

	auto ent = G::Server.pfnCreateNamedEntity(source->pev->classname);
	if (!ent || !ent->pvPrivateData)
		return nullptr;

	ent->v.origin = *pos;
	ent->v.angles = *angles;
	ent->v.owner = owner;
	if (!Configure(ent))
	{
		G::Server.pfnRemoveEntity(ent);
		return nullptr;
	}
	if (G::EntityInterface.pfnSpawn(ent) < 0 || ent->free)
		return nullptr;
	return static_cast<CBaseEntity *>(ent->pvPrivateData);
}

// Both +use and direct grants enter DefaultTouch. The ammo notification
// happens inside it, before the picked-up weapon is necessarily equipped.
static void (__fastcall *originalTouch)(CBasePlayerItem *, int, CBaseEntity *);
static bool pickingUpKit;

static void __fastcall Touch(CBasePlayerItem *item, int, CBaseEntity *other)
{
	const bool previous = pickingUpKit;
	pickingUpKit = IsKit(item);
	originalTouch(item, 0, other);
	pickingUpKit = previous;
}

using Notify = void (*)(CBaseEntity *, const char *, int, int);
static Notify notify;

static void PickupMessage(CBaseEntity *player, const char *text, int type, int flags)
{
	if (pickingUpKit && !strcmp(text, "Picked up a syringe"))
		text = "Picked up a medkit";
	notify(player, text, type, flags);
}

static void FirstUse(CBaseEntity *player, const char *text, int type, int flags)
{
	if (IsKit(Chaos::ActiveItem()))
		text = "A medkit. I can use this to patch myself up.";
	notify(player, text, type, flags);
}

void Install()
{
	// Only the supported hl.dll build reaches this point. Check the call
	// targets as well so we leave another mod's changes alone.
	auto base = reinterpret_cast<BYTE *>(M::GetModLib().Handle);
	auto drop = base + 0xDE5D6;
	auto message = base + 0xE06E2;
	auto firstUse = base + 0x7A6B4;
	notify = reinterpret_cast<Notify>(base + 0x119810);
	if (firstUse[0] == 0xE8 && firstUse + 5 + *reinterpret_cast<int *>(firstUse + 1) == base + 0x119810 &&
		U::Memory::CreateMemoryBackup(firstUse, 5))
		U::Memory::WriteU32(firstUse + 1, reinterpret_cast<BYTE *>(FirstUse) - (firstUse + 5));
	if (drop[0] == 0x68 && *reinterpret_cast<BYTE **>(drop + 1) == base + 0x1AC2BC && drop[5] == 0xE8 &&
		drop + 10 + *reinterpret_cast<int *>(drop + 6) == base + 0x17950 &&
		U::Memory::CreateMemoryBackup(drop, 10))
	{
		// Pass the source item (ESI) in place of the hard-coded class name.
		BYTE code[] = { 0x56, 0x90, 0x90, 0x90, 0x90, 0xE8, 0, 0, 0, 0 };
		const int delta = reinterpret_cast<BYTE *>(Drop) - (drop + 10);
		memcpy(code + 6, &delta, sizeof(delta));
		U::Memory::WriteMemory(drop, code, sizeof(code));
	}

	if (message[0] == 0xE8 && message + 5 + *reinterpret_cast<int *>(message + 1) == base + 0x119810 &&
		U::Memory::CreateMemoryBackup(message, 5) &&
		U::Memory::Splice(base + 0x11C7D0, Touch, &originalTouch, false))
		U::Memory::WriteU32(message + 1, reinterpret_cast<BYTE *>(PickupMessage) - (message + 5));
}

void Remove()
{
	if (originalTouch)
		U::Memory::Unsplice(originalTouch);
}

static HSPRITE kitIcon;
static int iconIndex = -1;

void ResetHud()
{
	kitIcon = 0;
	iconIndex = -1;
}

static pfnEngSrc_pfnSPR_Set_t setSprite;
static pfnEngSrc_pfnSPR_DrawHoles_t drawSprite;
static bool drawingKit;

static void SelectIcon(HSPRITE sprite, int r, int g, int b)
{
	drawingKit = sprite == kitIcon;
	setSprite(sprite, r, g, b);
}

static void DrawIcon(int frame, int x, int y, const rect_s *rect)
{
	// Center the 32px case on the shorter count glyphs.
	drawSprite(frame, x, y - (drawingKit ? 8 : 0), rect);
}

int DrawHud(float time, int intermission)
{
	auto hands = G::Engine.GetViewModel();
	if (!hands || !hands->model || _stricmp(hands->model->name, View))
		return G::Client.pHudRedrawFunc(time, intermission);

	auto client = reinterpret_cast<BYTE *>(M::GetClient().Handle);
	auto sprites = *reinterpret_cast<HSPRITE **>(client + 0x18D2E0);
	auto names = *reinterpret_cast<const char **>(client + 0x18D2E8);
	const int count = *reinterpret_cast<int *>(client + 0x18A0CC);
	if (sprites && names && iconIndex == -1)
	{
		for (int i = 0; i < count; i++)
		{
			if (strncmp(names + i * 24, "cof_syringe_icon", 24))
				continue;

			constexpr char icon[] = "sprites/cof_medkit_icon.spr";
			iconIndex = i;
			if (U::File::FileExists(icon))
				kitIcon = G::Engine.pfnSPR_Load(icon);
			break;
		}
	}
	if (!sprites || !kitIcon || iconIndex < 0 || iconIndex >= count)
		return G::Client.pHudRedrawFunc(time, intermission);

	// The supported client keeps its own engine callbacks. Limit the offset
	// to the medkit during this redraw, leaving the digits and other HUD alone.
	auto &set = *reinterpret_cast<pfnEngSrc_pfnSPR_Set_t *>(client + 0x1B2618);
	auto &draw = *reinterpret_cast<pfnEngSrc_pfnSPR_DrawHoles_t *>(client + 0x1B2620);
	setSprite = set;
	drawSprite = draw;
	drawingKit = false;
	set = SelectIcon;
	draw = DrawIcon;
	const auto saved = sprites[iconIndex];
	sprites[iconIndex] = kitIcon;
	const int result = G::Client.pHudRedrawFunc(time, intermission);
	sprites[iconIndex] = saved;
	set = setSprite;
	draw = drawSprite;
	return result;
}
}
