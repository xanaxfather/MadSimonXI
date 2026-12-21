#include "inventory_internal.hpp"

#include "common/comfort.hpp"
#include "items/custom_items.hpp"
#include "utils/ent_utils.hpp"

#include <algorithm>

//
// How much the player can carry. The game asks for the limit of a weapon each time
// that it gives ammunition, so there is nothing to remember. Syringes and flares are
// ammunition as well. Tapes are not counted by the game at all, this does it for them.
//

using namespace Inventory;

static int(__fastcall *orgGiveAmmo)(void *, int, int, char *, int, bool);
static int(__fastcall *orgCanHaveAmmo)(void *, int, void *, const char *, int);
static int(__fastcall *orgAddCheck)(void *, int, void *);
static int(__fastcall *orgDrawNumber)(void *, int, int x, int y, int flags, int number, int r, int g, int b);
static int(__fastcall *orgNumWidth)(void *, int, int number, int flags);

// What is left in a battery is not a stack, and this machine gun belongs to a wheelchair.
static bool IsStack(const char *name)
{
	return name && strcmp(name, "flashlight") && strcmp(name, "browningwheelchair");
}

static int __fastcall hkGiveAmmo(void *player, int, int count, char *name, int limit, bool is_silent)
{
	if (IsStackingOn() && IsPlayer(player) && IsStack(name))
		limit = max(limit, MaxAmount);

	const int index = name && !is_silent && IsPlayer(player) ? AmmoIndex(name) : -1;
	const int before = index > 0 ? AmmoOf(player, index) : 0;
	const int result = orgGiveAmmo(player, 0, count, name, limit, is_silent);

	if (index > 0)
		Comfort::NoteAmmo(name, AmmoOf(player, index) - before, Items::TouchedScript());

	return result;
}

static int __fastcall hkCanHaveAmmo(void *rules, int, void *player, const char *name, int limit)
{
	if (IsStackingOn() && IsPlayer(player) && IsStack(name))
		limit = max(limit, MaxAmount);

	return orgCanHaveAmmo(rules, 0, player, name, limit);
}

// Tapes

// An entity variable that is saved, and that the game has no use for on an item.
static float &SavesIn(edict_t *tape)
{
	return tape->v.dmg_take;
}

static int __fastcall hkAddCheck(void *player, int, void *item)
{
	auto ent = item && IsPlayer(player) ? EdictOf(item) : nullptr;

	if (!ent || strcmp(U::Ent::Str(ent->v.classname), "item_key") || strcmp(U::Ent::Str(ent->v.message), c_tape))
		return orgAddCheck(player, 0, item);

	const int left = static_cast<int>(SavesIn(ent));
	const auto place = IsStackingOn() ? Find(player, c_tape) : Place_t{};

	if (!place)
	{
		const int result = orgAddCheck(player, 0, item);
		if (result && left > 0 && IsHardest())
			gState.tape_saves = left;
		return result;
	}

	// The game goes back to five saves after this, however many there were.
	if (IsHardest())
		gState.tape_saves = min(Member<int>(player, PlayerTapes) + (left > 0 ? left : (ent->v.spawnflags & 1) ? SavesPerTape : 0), MaxAmount);

	gState.tapes = min(gState.tapes + 1, MaxAmount);

	Open(player, place.page);
	SendSlot(player, place.slot, false);
	PlaySound(player, "weapons/item_get.wav");

	return 1;
}

static edict_t *FindDropped(void *player, const std::vector<int> &before)
{
	for (int i = 2; i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);
		if (ent && !ent->free && ent->v.armorvalue == 666.0f && !strcmp(U::Ent::Str(ent->v.classname), "item_key")
			&& !strcmp(U::Ent::Str(ent->v.message), c_tape) && std::find(before.begin(), before.end(), i) == before.end())
			return ent;
	}

	return nullptr;
}

// The one that is dropped is the one that is in use, so the others stay full.
void Inventory::DropItem(void *player, int slot, edict_t *ent, void (*drop)(edict_t *))
{
	if (slot < 1 || slot > PageSize || ItemAt(player, slot) != c_tape || (gState.tapes < 2 && !IsStackingOn()))
		return drop(ent);

	std::vector<int> before;
	for (int i = 2; i < U::Ent::Count(); i++)
	{
		if (auto other = U::Ent::Get(i); other && !other->free && !strcmp(U::Ent::Str(other->v.classname), "item_key"))
			before.push_back(i);
	}

	drop(ent);

	if (!ItemAt(player, slot).empty())
		return; // The game did not want to.

	auto tape = FindDropped(player, before);
	const int left = gState.tapes - 1;

	if (tape && IsHardest())
	{
		auto &saves = Member<int>(player, PlayerTapes);
		const int share = std::clamp(saves - left * SavesPerTape, left ? 1 : 0, saves);

		SavesIn(tape) = static_cast<float>(share);
		saves -= share;
	}

	if (left > 0)
	{
		gState.tapes = left;
		Set(player, { gState.open, slot }, c_tape);
	}
}

// Numbers

//
// The HUD has three places for a number and takes its hundreds from a list of ten
// digits. From a thousand on it would read past the end of the list. And the game
// draws the "x" of the spare magazines on the first of the places, as there were never
// a hundred of them.
//
static int DigitWidth(void *hud)
{
	struct Rect_t { int left, right, top, bottom; };

	const auto &zero = Member<Rect_t *>(hud, 0x3224)[Member<int>(hud, 0x558C)];
	return zero.right - zero.left;
}

static int __fastcall hkDrawNumber(void *hud, int, int x, int y, int flags, int number, int r, int g, int b)
{
	constexpr int DrawZero = 1, ThreeDigits = 4;

	if (number >= 100 && (flags & ThreeDigits))
		x += DigitWidth(hud);

	if (number < 1000)
		return orgDrawNumber(hud, 0, x, y, flags, number, r, g, b);

	char digits[12];
	sprintf_s(digits, "%i", number);

	for (const char *digit = digits; *digit; digit++)
		x = orgDrawNumber(hud, 0, x, y, DrawZero, *digit - '0', r, g, b);

	return x;
}

static int __fastcall hkNumWidth(void *hud, int, int number, int flags)
{
	return number < 1000 ? orgNumWidth(hud, 0, number, flags) : number < 10000 ? 4 : 5;
}

bool Inventory::InstallStacks()
{
	const Fixes::Module server(M::GetModLib()), client(M::GetClient());

	return server.Hook(0xE04D0, hkGiveAmmo, &orgGiveAmmo)
		&& server.Hook(0xAF520, hkCanHaveAmmo, &orgCanHaveAmmo)
		&& server.Hook(0xE2F80, hkAddCheck, &orgAddCheck)
		&& client.Hook(0x72160, hkDrawNumber, &orgDrawNumber)
		&& client.Hook(0x726C0, hkNumWidth, &orgNumWidth);
}
