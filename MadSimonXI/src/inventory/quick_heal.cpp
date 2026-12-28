#include "inventory_internal.hpp"
#include "inventory.hpp"

#include "utils/ent_utils.hpp"

#include <cmath>

//
// Quick heal: Simon takes out the weakest healing item, uses it and goes back to what
// he held. The game does each step itself: its own switching of weapons, and the
// attack button for the injection, so every animation and sound is the usual one.
//

using namespace Inventory;

constexpr char c_syringe[] = "inventoryitems/weapons/weapon_syringe.txt";

namespace
{
	enum Step
	{
		STEP_NONE,
		STEP_DRAW,   // Waiting for the syringe in the hand
		STEP_INJECT, // The button is pressed, waiting for the dose
		STEP_BACK,   // Waiting for the end of the injection
	};
}

static Step gStep = STEP_NONE;
static std::string gHeal, gBack;            // Scripts of the healing item and of what was held
static std::string gHealClass, gBackClass;  // And their classes, for scripts that are empty
static float gStart;
static int gBefore; // Doses before the injection
static bool gIsPressed;

static int Doses(void *player)
{
	const int index = AmmoIndex("syringe");
	return index > 0 ? AmmoOf(player, index) : 0;
}

static void *FindHeld(void *player, const std::string &classname, const std::string &script)
{
	for (auto weapon : Weapons(player))
	{
		if (classname == ClassOf(weapon) && script == ScriptOf(weapon))
			return weapon;
	}
	return nullptr;
}

static bool Switch(void *player, void *weapon)
{
	return reinterpret_cast<int(__thiscall *)(void *, void *)>(gServer + 0xF5E50)(player, weapon) != 0;
}

static void Release()
{
	if (std::exchange(gIsPressed, false))
		G::Engine.pfnClientCmd(const_cast<char *>("-attack\n"));
}

static void Stop()
{
	Release();
	gStep = STEP_NONE;
}

// All healing items heal the same as the syringe of the game, so its own come first
// and the Medkits are kept for later.
static void *Weakest(void *player)
{
	void *best = nullptr;

	for (auto weapon : Weapons(player))
	{
		if (StackOf(ClassOf(weapon)) != STACK_SYRINGE || CountOf(player, ScriptOf(weapon)) < 1)
			continue;

		const std::string script = ScriptOf(weapon);
		if (!best || script.empty() || script == c_syringe)
			best = weapon;
	}

	return best;
}

void Inventory::QuickHeal(void *player)
{
	auto ent = EdictOf(player);
	if (gStep != STEP_NONE || !ent || ent->v.health <= 0.0f || ent->v.deadflag)
		return;

	auto weapon = Weakest(player);
	const auto no = [player](const char *text)
	{
		Say(player, text);
		PlaySound(player, "inventory/inventory_no.wav");
	};

	if (!weapon || Doses(player) < 1)
		return no("I don't have anything to heal with.");
	if (ent->v.health >= ent->v.max_health)
		return no("I don't need that right now.");

	auto active = Member<void *>(player, PlayerActive);
	gHeal = ScriptOf(weapon);
	gHealClass = ClassOf(weapon);
	gBack = active && active != weapon ? ScriptOf(active) : "";
	gBackClass = active && active != weapon ? ClassOf(active) : "";
	gBefore = Doses(player);
	gStart = G::Engine.GetClientTime();

	if (active != weapon && !Switch(player, weapon))
		return no("I can't do that right now.");

	gStep = STEP_DRAW;
}

void Inventory::UpdateQuickHeal()
{
	if (gStep == STEP_NONE)
		return;

	auto player = Player();
	auto ent = player ? EdictOf(player) : nullptr;
	const float elapsed = G::Engine.GetClientTime() - gStart;

	// A load, a new map or death ends it.
	if (!ent || ent->v.health <= 0.0f || elapsed < 0.0f || elapsed > 8.0f)
		return Stop();

	auto active = Member<void *>(player, PlayerActive);
	const bool is_holding = active && gHealClass == ClassOf(active) && gHeal == ScriptOf(active);

	switch (gStep)
	{
	case STEP_DRAW:
		if (is_holding && elapsed > 0.3f)
		{
			gStep = STEP_INJECT;
			gStart = G::Engine.GetClientTime();
		}
		else if (elapsed > 4.0f)
			Stop();
		break;

	case STEP_INJECT:
		// The syringe takes a press only once it is ready, so it is pressed again
		// until the dose is taken. A second dose needs five seconds, the first two.
		if (fmodf(elapsed, 0.3f) < 0.12f)
		{
			if (!gIsPressed)
				G::Engine.pfnClientCmd(const_cast<char *>("+attack\n"));
			gIsPressed = true;
		}
		else
			Release();

		if (Doses(player) < gBefore)
		{
			Release();
			gStep = STEP_BACK;
			gStart = G::Engine.GetClientTime();
		}
		else if (elapsed > 4.0f || !is_holding)
			Stop();
		break;

	case STEP_BACK:
		if (elapsed > 1.6f)
		{
			if (auto back = gBackClass.empty() ? nullptr : FindHeld(player, gBackClass, gBack); back && back != active)
				Switch(player, back);
			Stop();
		}
		break;

	default:
		Stop();
	}
}
