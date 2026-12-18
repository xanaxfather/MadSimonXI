#pragma once

#include "core/global.hpp"

namespace Medkit
{
	inline constexpr char View[] = "models/weapons/medkit/v_medkit.mdl";
	inline constexpr char World[] = "models/weapons/medkit/w_medkit.mdl";
	inline constexpr char Script[] = "inventoryitems/weapons/weapon_medkit.txt";

	bool Configure(edict_t *ent);
	void Install();
	void Remove();
	void ResetHud();
	int DrawHud(float time, int intermission);
}
