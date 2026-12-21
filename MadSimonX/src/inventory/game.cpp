#include "inventory_internal.hpp"

#include "utils/ent_utils.hpp"

#include <algorithm>

//
// What the rest of this folder needs to know about the game.
//

using namespace Inventory;

BYTE *Inventory::gServer;

void *Inventory::Player()
{
	if (!gServer || (*P::gGlobals)->maxClients != 1)
		return nullptr;

	auto ent = U::Ent::Get(1);
	return ent && !ent->free && (ent->v.flags & FL_CLIENT) ? ent->pvPrivateData : nullptr;
}

bool Inventory::IsPlayer(void *player)
{
	return player && player == Player();
}

edict_t *Inventory::EdictOf(void *entity)
{
	return Member<entvars_t *>(entity, 4)->pContainingEntity;
}

const char *Inventory::ClassOf(void *weapon)
{
	return U::Ent::Str(Member<entvars_t *>(weapon, 4)->classname);
}

const char *Inventory::ScriptOf(void *weapon)
{
	return U::Ent::Str(Member<string_t>(weapon, WeaponScript));
}

string_t &Inventory::Slot(void *player, int slot)
{
	return Member<string_t>(player, PlayerSlots + slot * sizeof(string_t));
}

std::string Inventory::ItemAt(void *player, int slot)
{
	const auto item = Slot(player, slot);
	return item ? U::Ent::Str(item) : "";
}

int Inventory::PageSizeOf(void *player)
{
	return Member<bool>(player, PlayerThree) ? SmallPageSize : PageSize;
}

std::string Inventory::ReadItem(const std::string &script, const char *key)
{
	auto player = Player();
	if (!player || script.empty())
		return {};

	auto value = Call<const char *>(0xDFF70, player, key, script.c_str());
	return value ? value : "";
}

const std::string &Inventory::ClassOfItem(const std::string &script)
{
	static std::map<std::string, std::string> s_classes;

	auto it = s_classes.find(script);
	if (it == s_classes.end())
		it = s_classes.emplace(script, ReadItem(script, "classname")).first;

	return it->second;
}

bool Inventory::IsWeapon(const std::string &script)
{
	return !script.empty() && !ClassOfItem(script).compare(0, 7, "weapon_");
}

static std::map<std::string, string_t> gStrings;

string_t Inventory::StringOf(const std::string &text)
{
	if (text.empty())
		return 0;

	// These are only gone when the map is, so there should not be a new one each time.
	auto &string = gStrings[text];
	if (!string)
		string = G::Server.pfnAllocString(text.c_str());

	return string;
}

void ForgetStrings()
{
	gStrings.clear();
}

std::vector<void *> Inventory::Weapons(void *player)
{
	std::vector<void *> weapons;

	for (int i = 0; i < ItemTypes; i++)
	{
		for (auto weapon = (&Member<void *>(player, PlayerItems))[i]; weapon && weapons.size() < 256; weapon = Member<void *>(weapon, WeaponNextItem))
			weapons.push_back(weapon);
	}

	return weapons;
}

std::vector<void *> Inventory::WeaponsOf(void *player, const std::string &classname)
{
	auto weapons = Weapons(player);
	std::erase_if(weapons, [&](void *weapon) { return classname != ClassOf(weapon); });
	return weapons;
}

void *Inventory::FindWeapon(void *player, const std::string &script)
{
	if (script.empty())
		return nullptr;

	for (auto weapon : Weapons(player))
	{
		if (script == ScriptOf(weapon))
			return weapon;
	}

	// Some weapons, like the melee ones and the camera, lose the name of their item in a
	// saved game. Found by their class instead, and given the name back.
	// Only when it cannot be another item of the same class.
	const auto &classname = ClassOfItem(script);
	void *found = nullptr;
	for (auto weapon : Weapons(player))
	{
		if (classname != ClassOf(weapon))
			continue;
		if (*ScriptOf(weapon) || found)
			return nullptr;
		found = weapon;
	}

	if (found)
		Member<string_t>(found, WeaponScript) = StringOf(script);
	return found;
}

int Inventory::AmmoIndex(const char *name)
{
	const int index = reinterpret_cast<int(__cdecl *)(const char *)>(gServer + 0xDFE60)(name);
	return index > 0 && index < AmmoTypes ? index : 0;
}

int &Inventory::AmmoOf(void *player, int index)
{
	return (&Member<int>(player, PlayerAmmo))[index];
}

int Inventory::StackOf(const std::string &classname)
{
	return classname == "weapon_syringe" ? STACK_SYRINGE : classname == "weapon_flare" ? STACK_FLARE : -1;
}

int &Inventory::AmmoOfStack(void *player, int stack)
{
	return AmmoOf(player, AmmoIndex(stack == STACK_SYRINGE ? "syringe" : "flares"));
}

// The game says "You got the ..." for each one that is not silent.
void Inventory::SendSlot(void *player, int slot, bool is_silent)
{
	auto &silent = Member<bool>(player, PlayerSilent);
	const bool old = silent;

	silent = is_silent;
	Call(0xE4360, player, slot, Slot(player, slot), 0);
	silent = old;
}

void Inventory::Say(void *player, const char *text)
{
	reinterpret_cast<void(__cdecl *)(void *, const char *, int, int)>(gServer + 0x119810)(player, text, 2, 0);
}

void Inventory::PlaySound(void *player, const char *name)
{
	G::Server.pfnEmitSound(EdictOf(player), CHAN_ITEM, name, 1.0f, ATTN_NORM, 0, PITCH_NORM);
}

bool Inventory::IsHardest()
{
	return G::Server.pfnCVarGetFloat("difficulty") == 4.0f;
}
