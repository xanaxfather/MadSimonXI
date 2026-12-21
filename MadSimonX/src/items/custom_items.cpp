#include "items/custom_items.hpp"

#include "items/item_files.hpp"

#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"
#include "utils/mem_utils.hpp"

#include <algorithm>
#include <gl/GL.h>

using namespace Items;

const std::vector<Item_t> &Items::All()
{
	static const std::vector<Item_t> s_items = ReadFiles();
	return s_items;
}

// The weapon with the script of an item is that item, null for the normal ones.
static const Item_t *ItemOf(CBasePlayerItem *weapon)
{
	static_assert(offsetof(CBasePlayerItem, script) == 0x110);

	if (!weapon || !weapon->pev || !weapon->script)
		return nullptr;

	const char *classname = U::Ent::Str(weapon->pev->classname), *script = U::Ent::Str(weapon->script);

	for (auto &&item : All())
	{
		if (item.script == script && item.base == classname)
			return &item;
	}

	return nullptr;
}

// All weapons of the game read these keys, they are meant for the makers of maps.
bool Items::Configure(edict_t *ent, const Item_t &item)
{
	auto set = [&](const char *key, const std::string &value)
	{
		if (value.empty())
			return true;
		KeyValueData data{ const_cast<char *>(item.base.c_str()), const_cast<char *>(key), const_cast<char *>(value.c_str()), 0 };
		G::EntityInterface.pfnKeyValue(ent, &data);
		return data.fHandled != 0;
	};

	return set("customv", item.view_model) && set("customw", item.world_model) && set("customscript", item.script);
}

// Dropping

//
// Weapons keep their entity when they are dropped. Syringes and flares are
// stacked, the game makes a new entity for the one that is dropped and forgets
// what it was made from.
//
struct DropSite_t
{
	uintptr_t code;      // push classname, call CBaseEntity::Create
	uintptr_t classname;
};

static constexpr DropSite_t c_drops[] = { { 0xDE5D6, 0x1AC2BC }, { 0xDE7ED, 0x1A8AB8 } };

static BYTE *ServerAt(uintptr_t offset)
{
	return reinterpret_cast<BYTE *>(M::GetModLib().Handle) + offset;
}

static BYTE *CallTarget(const BYTE *call)
{
	return const_cast<BYTE *>(call) + 5 + *reinterpret_cast<const int *>(call + 1);
}

template <size_t Site>
static CBaseEntity *Drop(CBasePlayerItem *source, const Vector *pos, const Vector *angles, edict_t *owner)
{
	const Item_t *item = ItemOf(source);

	if (!item)
	{
		using Create_t = CBaseEntity *(*)(const char *, const Vector *, const Vector *, edict_t *);
		return reinterpret_cast<Create_t>(P::CBaseEntity_Create)(reinterpret_cast<const char *>(ServerAt(c_drops[Site].classname)), pos, angles, owner);
	}

	auto ent = G::Server.pfnCreateNamedEntity(source->pev->classname);
	if (!ent || !ent->pvPrivateData)
		return nullptr;

	ent->v.origin = *pos;
	ent->v.angles = *angles;
	ent->v.owner = owner;

	if (!Configure(ent, *item))
	{
		G::Server.pfnRemoveEntity(ent);
		return nullptr;
	}

	if (G::EntityInterface.pfnSpawn(ent) < 0 || ent->free)
		return nullptr;

	return static_cast<CBaseEntity *>(ent->pvPrivateData);
}

template <size_t Site>
static void InstallDrop()
{
	auto code = ServerAt(c_drops[Site].code);

	// Leave the changes of another mod alone.
	if (code[0] != 0x68 || *reinterpret_cast<BYTE **>(code + 1) != ServerAt(c_drops[Site].classname) ||
		code[5] != 0xE8 || CallTarget(code + 5) != ServerAt(0x17950) || !U::Memory::CreateMemoryBackup(code, 10))
		return;

	// push esi: the weapon it comes from, in place of the name of the class
	BYTE patch[] = { 0x56, 0x90, 0x90, 0x90, 0x90, 0xE8, 0, 0, 0, 0 };
	const int delta = reinterpret_cast<BYTE *>(Drop<Site>) - (code + 10);
	memcpy(patch + 6, &delta, sizeof(delta));
	U::Memory::WriteMemory(code, patch, sizeof(patch));
}

// Messages

static void(__fastcall *orgTouch)(CBasePlayerItem *, int, CBaseEntity *);
static void(*orgMessage)(CBaseEntity *, const char *, int, int);

static CBasePlayerItem *gTouched;

// The game talks about what is picked up from in here.
static void __fastcall hkTouch(CBasePlayerItem *weapon, int, CBaseEntity *other)
{
	const auto before = gTouched;

	gTouched = weapon;
	orgTouch(weapon, 0, other);
	gTouched = before;
}

static void hkMessage(CBaseEntity *player, const char *text, int type, int flags)
{
	if (const Item_t *item = text ? ItemOf(gTouched ? gTouched : U::Ent::HeldItem()) : nullptr)
	{
		for (auto &&[from, to] : item->texts)
		{
			if (from == text)
			{
				text = to.c_str();
				break;
			}
		}
	}

	orgMessage(player, text, type, flags);
}

const char *Items::TouchedScript()
{
	const Item_t *item = gTouched ? ItemOf(gTouched) : nullptr;
	return item && !item->script.empty() ? item->script.c_str() : nullptr;
}

void Items::Install()
{
	if (All().empty())
		return;

	InstallDrop<0>();
	InstallDrop<1>();
	static_assert(std::size(c_drops) == 2);

	if (U::Memory::Splice(ServerAt(0x11C7D0), hkTouch, &orgTouch, false))
		U::Memory::Splice(ServerAt(0x119810), hkMessage, &orgMessage, false);
}

void Items::Remove()
{
	if (orgMessage)
		U::Memory::Unsplice(orgMessage);
	if (orgTouch)
		U::Memory::Unsplice(orgTouch);

	orgMessage = nullptr;
	orgTouch = nullptr;
}

// HUD

// The place of an icon in the sprites of the client, and our sprite for it.
struct Swap_t
{
	const Item_t *item;
	int index;
	HSPRITE sprite;
	int offset;
};

static std::vector<Swap_t> gSwaps;
static bool gHasLooked;
static int gNoise = -1;
static int gSyringe = -1, gCross = -1, gNumber = -1;
static HSPRITE gSyringeSprite, gCrossSprite;
static HSPRITE *gHudSprites;
static int gHudSpriteCount;
static bool gWideIcon, gIsSyringe;
static const Item_t *gShown;

void Items::ResetHud()
{
	gSwaps.clear();
	gHasLooked = false;
	gNoise = gSyringe = gCross = gNumber = -1;
	gShown = nullptr;
}

// Once on every map, as the engine forgets its sprites in between.
static void FindIcons(const char *names, int count)
{
	constexpr int NameSize = 24;

	gHasLooked = true;
	for (int i = 0; i < count; ++i)
	{
		if (!strncmp(names + i * NameSize, "cof_syringe_icon", NameSize))
			gSyringe = i;
		if (!strncmp(names + i * NameSize, "cof_mag_cross", NameSize))
			gCross = i;
		if (!strncmp(names + i * NameSize, "snoise", NameSize))
			gNoise = i;
		if (!strncmp(names + i * NameSize, "number_0", NameSize))
			gNumber = i;
	}

	for (auto &&item : All())
	{
		for (auto &&icon : item.icons)
		{
			for (int i = 0; i < count; i++)
			{
				if (strncmp(names + i * NameSize, icon.sprite.c_str(), NameSize))
					continue;

				gSwaps.push_back({ &item, i, G::Engine.pfnSPR_Load(icon.file.c_str()), icon.offset });
				break;
			}
		}
	}
}

//
// The last one of a stack leaves the hand before the HUD stops showing its icon,
// so an empty hand does not change anything yet.
//
static const Item_t *ShownItem()
{
	auto hand = G::Engine.GetViewModel();

	if (hand && hand->model && hand->model->name[0])
	{
		auto &&items = All();
		auto it = std::find_if(items.begin(), items.end(), [=](auto &&item) { return !_stricmp(item.view_model.c_str(), hand->model->name); });
		gShown = it != items.end() ? &*it : nullptr;
	}

	return gShown;
}

static pfnEngSrc_pfnSPR_Set_t orgSetSprite;
static pfnEngSrc_pfnSPR_DrawHoles_t orgDrawSprite;
static pfnEngSrc_pfnSPR_DrawAdditive_t orgDrawDigit;
static int gOffset;
static struct { HSPRITE sprite; int r, g, b; } gCurrent;

static void hkSetSprite(HSPRITE sprite, int r, int g, int b)
{
	// The 32-pixel icon and 16-pixel multiplication sign originally
	// start on the bottom edge of the HUD with different baselines.
	gOffset = sprite && sprite == gSyringeSprite ? -8 : sprite && sprite == gCrossSprite ? 1 : 0;
	gWideIcon = false;
	gIsSyringe = sprite && sprite == gSyringeSprite;
	gCurrent = { sprite, r, g, b };
	// During redraw swap.sprite holds the original handle.
	for (auto &&swap : gSwaps)
	{
		if (swap.item == gShown && swap.index < gHudSpriteCount && gHudSprites[swap.index] == sprite)
		{
			gOffset = swap.offset;
			gWideIcon = swap.index == gSyringe && swap.item->id == "weapon_medkit";
			gIsSyringe = swap.index == gSyringe;
		}
	}

	orgSetSprite(sprite, r, g, b);
}

static void DrawIcon(int frame, int x, int y, const rect_s *rect)
{
	if (!gWideIcon)
		return orgDrawSprite(frame, x, y + gOffset, rect);

	// Widen only the medkit around its center, preserving the sprite file.
	static auto gl = GetModuleHandleA("opengl32.dll");
	static auto push = reinterpret_cast<decltype(&glPushMatrix)>(GetProcAddress(gl, "glPushMatrix"));
	static auto pop = reinterpret_cast<decltype(&glPopMatrix)>(GetProcAddress(gl, "glPopMatrix"));
	static auto move = reinterpret_cast<decltype(&glTranslatef)>(GetProcAddress(gl, "glTranslatef"));
	static auto scale = reinterpret_cast<decltype(&glScalef)>(GetProcAddress(gl, "glScalef"));
	if (!push || !pop || !move || !scale)
		return orgDrawSprite(frame, x, y + gOffset, rect);

	push();
	move((x + 16.f) * -0.125f, 0, 0);
	scale(1.125f, 1, 1);
	orgDrawSprite(frame, x, y + gOffset, rect);
	pop();
}

//
// The counter of syringes and medkits. The game puts the number into a box for three
// digits: far from the sign with one, right at it with two, and over it with three.
// So wait until all of its parts are there, and place them by what can be seen of them.
// The game draws the number first, then the icon and the sign.
//

struct Part_t
{
	decltype(gCurrent) look;
	int frame, x, y;
	rect_s rect;
	bool is_icon;
};

static std::vector<Part_t> gParts;

// Where each digit starts and ends in its 20 pixels
static constexpr struct { int left, right; } DigitEdges[] = {
	{ 5, 18 }, { 10, 17 }, { 6, 18 }, { 4, 17 }, { 5, 18 }, { 5, 18 }, { 5, 17 }, { 6, 18 }, { 5, 17 }, { 4, 17 }
};

constexpr int DigitSlot = 24, DigitMiddle = 12, DigitGap = 4;
constexpr int CrossLeft = 4, CrossRight = 12, CrossMiddle = 7, PartGap = 9;
constexpr int SyringeRight = 31, IconRight = 28; // The dark tip of the syringe is wider than it looks

static void SetLook(const Part_t &part)
{
	hkSetSprite(part.look.sprite, part.look.r, part.look.g, part.look.b);
}

// Not the counter after all: as the game wanted it
static void DrawParts()
{
	if (gParts.empty())
		return;

	const auto current = gCurrent;

	for (auto &&part : gParts)
	{
		SetLook(part);
		if (part.is_icon)
			DrawIcon(part.frame, part.x, part.y, &part.rect);
		else
			orgDrawDigit(part.frame, part.x, part.y, &part.rect);
	}

	gParts.clear();
	hkSetSprite(current.sprite, current.r, current.g, current.b);
}

static void hkDrawDigit(int frame, int x, int y, const rect_s *rect)
{
	// The grain. The game draws a tile of 256 pixels many times, and the first one
	// is enough for us to cover the whole screen.
	if (gNoise >= 0 && gNoise < gHudSpriteCount && gCurrent.sprite && gCurrent.sprite == gHudSprites[gNoise] && U::Gfx::IsReady())
	{
		if (!x && !y)
		{
			DrawParts();
			U::Gfx::Grain(gCurrent.r, gCurrent.g, gCurrent.b);
		}
		return;
	}

	const bool is_digit = rect && gNumber >= 0 && gNumber < gHudSpriteCount && gCurrent.sprite == gHudSprites[gNumber]
		&& rect->left % DigitSlot == 0 && rect->left / DigitSlot < static_cast<int>(std::size(DigitEdges));

	if (is_digit)
	{
		gParts.push_back({ gCurrent, frame, x, y, *rect, false });
		return;
	}

	DrawParts();
	orgDrawDigit(frame, x, y, rect);
}

static void DrawCounter(int frame, const rect_s *rect)
{
	const auto cross = gCurrent;
	const auto icon = gParts.back();
	gParts.pop_back();

	// The right end of the number never moves. The game would shift it with a third digit.
	auto edges = [](const Part_t &digit) { return DigitEdges[digit.rect.left / DigitSlot]; };
	int right = gParts.back().x + 18 - 20 * max(static_cast<int>(gParts.size()) - 2, 0);
	const int middle = gParts.back().y + DigitMiddle;

	for (auto it = gParts.rbegin(); it != gParts.rend(); ++it)
	{
		SetLook(*it);
		orgDrawDigit(it->frame, right - edges(*it).right, it->y, &it->rect);
		right -= edges(*it).right - edges(*it).left + 1 + DigitGap;
	}

	right += DigitGap - PartGap;
	gParts.clear();

	orgSetSprite(cross.sprite, cross.r, cross.g, cross.b);
	orgDrawSprite(frame, right - CrossRight, middle - CrossMiddle, rect);
	right -= CrossRight - CrossLeft + 1 + PartGap;

	SetLook(icon);
	DrawIcon(icon.frame, right - (icon.look.sprite == gSyringeSprite ? SyringeRight : IconRight), icon.y + 1, &icon.rect);
	hkSetSprite(cross.sprite, cross.r, cross.g, cross.b);
}

static void hkDrawSprite(int frame, int x, int y, const rect_s *rect)
{
	if (gIsSyringe && rect && !gParts.empty() && !gParts.back().is_icon)
	{
		gParts.push_back({ gCurrent, frame, x, y, *rect, true });
		return;
	}

	if (gCrossSprite && gCurrent.sprite == gCrossSprite && gParts.size() > 1 && gParts.back().is_icon)
	{
		DrawCounter(frame, rect);
		return;
	}

	DrawParts();
	DrawIcon(frame, x, y, rect);
}

int Items::DrawHud(float time, int intermission)
{
	auto client = reinterpret_cast<BYTE *>(M::GetClient().Handle);
	auto sprites = *reinterpret_cast<HSPRITE **>(client + 0x18D2E0);
	auto names = *reinterpret_cast<const char **>(client + 0x18D2E8);
	const int count = *reinterpret_cast<int *>(client + 0x18A0CC);

	if (!gHasLooked && sprites && names && count > 0)
		FindIcons(names, count);

	const Item_t *item = gSwaps.empty() || !sprites ? nullptr : ShownItem();
	if (!sprites || (!item && gSyringe < 0 && gCross < 0 && gNoise < 0))
		return G::Client.pHudRedrawFunc(time, intermission);
	gHudSprites = sprites;
	gHudSpriteCount = count;
	gSyringeSprite = gSyringe >= 0 && gSyringe < count ? sprites[gSyringe] : 0;
	gCrossSprite = gCross >= 0 && gCross < count ? sprites[gCross] : 0;
	gOffset = 0;
	gWideIcon = false;

	// Only for this one call, the rest of the game keeps its own sprites and functions.
	auto exchange = [=]
	{
		for (auto &&swap : gSwaps)
		{
			if (swap.item == item && swap.sprite && swap.index < count)
				std::swap(sprites[swap.index], swap.sprite);
		}
	};

	auto &set = *reinterpret_cast<pfnEngSrc_pfnSPR_Set_t *>(client + 0x1B2618);
	auto &draw = *reinterpret_cast<pfnEngSrc_pfnSPR_DrawHoles_t *>(client + 0x1B2620);
	auto &digit = *reinterpret_cast<pfnEngSrc_pfnSPR_DrawAdditive_t *>(client + 0x1B2624);

	orgSetSprite = std::exchange(set, hkSetSprite);
	orgDrawSprite = std::exchange(draw, hkDrawSprite);
	orgDrawDigit = std::exchange(digit, hkDrawDigit);
	exchange();

	const int result = G::Client.pHudRedrawFunc(time, intermission);

	DrawParts();
	exchange();
	set = orgSetSprite;
	draw = orgDrawSprite;
	digit = orgDrawDigit;
	return result;
}
