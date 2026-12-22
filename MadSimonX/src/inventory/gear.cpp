#include "inventory_internal.hpp"

#include "utils/ent_utils.hpp"

#include <algorithm>

//
// The weapons, syringes and rounds of the player as plain text and numbers, for the next
// game of New Game+. Phones, keys, lights and other things of the story are left out.
//

using namespace Inventory;

static constexpr const char *c_rounds[] = { "buckshot", "famas", "g43", "glock", "m16", "mp5", "p345", "revolver", "rifle", "tmp", "vp70" };
static constexpr const char *c_story[] = { "weapon_flashlight", "weapon_lantern", "weapon_flare", "weapon_camera", "weapon_mobile", "weapon_radio", "weapon_dualweapon", "weapon_action" };

Gear_t Inventory::GetGear()
{
	Gear_t gear;
	const auto player = Player();
	if (!player)
		return gear;

	const auto add = [&](const std::string &script)
	{
		if (script.empty() || !IsWeapon(script))
			return;
		const auto &name = ClassOfItem(script);
		if (std::ranges::any_of(c_story, [&](const char *other) { return name == other; }))
			return;
		gear.items.push_back({ name, StackOf(name) == STACK_SYRINGE ? std::clamp(CountOf(player, script), 1, 3) : 1 });
	};

	for (int slot = 1; slot <= PageSizeOf(player); slot++)
		add(ItemAt(player, slot));
	for (int page = 0; page < static_cast<int>(gState.pages.size()); page++)
		if (page != gState.open)
			for (const auto &script : gState.pages[page].items)
				add(script);

	for (const auto name : c_rounds)
		if (const int index = AmmoIndex(name); index && AmmoOf(player, index) > 0)
			gear.rounds.push_back({ name, min(AmmoOf(player, index), 500) });
	return gear;
}

void Inventory::GiveRounds(const Gear_t &gear)
{
	const auto player = Player();
	if (!player)
		return;
	for (const auto &[name, count] : gear.rounds)
		if (const int index = std::ranges::any_of(c_rounds, [&](const char *other) { return name == other; }) ? AmmoIndex(name.c_str()) : 0)
			AmmoOf(player, index) = max(AmmoOf(player, index), std::clamp(count, 0, 500));
}

void Inventory::Tell(const char *text)
{
	if (const auto player = Player())
		Say(player, text);
}
