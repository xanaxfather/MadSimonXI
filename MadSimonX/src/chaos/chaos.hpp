#pragma once

#include <string>
#include <vector>

#include "core/global.hpp"

//
// Chaos mode: random things happen to the player every now and then.
//
// This is what the rest of the mod sees, the events themselves only use
// events.hpp.
//
namespace Chaos
{
	extern void Register();
	extern void Remove(); // Takes the hooks of its own back

	// Called by the hooks

	extern void Update();
	extern void Reset();
	extern void OnServerActivate();
	extern void PutVarsBack(bool back); // While the game writes its settings file
	extern void OnSave(); // Everything is put back first, so saved games are clean

	extern void OnCalcRefdef(ref_params_t *params);
	extern bool OnUpdateClientData(client_data_t *data);
	extern void BeforeCreateMove();
	extern void AfterCreateMove(float frametime, usercmd_t *cmd);
	extern bool IsThirdPerson();
	extern void CreateEntities();
	extern void DrawWorld();
	extern void BeforeHandPass(); // The room is done, the left hand comes next
	extern void DrawPost(); // Screen effects, goes below the HUD
	extern bool HidesHud();
	extern void DrawHud();
	extern bool OnKeyDown(WPARAM key);

	// For the logs
	extern bool IsAnyRunning();
	extern std::string Describe(); // What runs now, and for how long still

	// Used by the menu

	struct Category_t
	{
		const char *name;
		const char *help;
	};

	struct Entry_t
	{
		const char *id;
		const char *name;
		int category;
		bool is_on;
		std::string help;
	};

	extern const std::vector<Category_t> &Categories();
	extern const std::vector<Entry_t> &Entries();

	extern void SetEntry(size_t index, bool is_on);
	extern int HowOften(int category); // -1 is rarely, 0 is normal, 1 is often
	extern void SetHowOften(int category, int often);
	extern void SetCategory(int category, bool is_on); // -1 for all of them

	extern bool Fire(const std::string &id, int variant = -1);
	extern void FireRandom();
	extern void StopAll();
}
