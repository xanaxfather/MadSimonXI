#pragma once

#include <string>
#include <memory>
#include <vector>

#include "core/global.hpp"

namespace OwnEntities { struct Own_t; }
struct cl_entity_s;

//
// Enemies in the skins of a pack, see packs.hpp. Nothing of the game is overwritten, so both
// can be there at once: enemies of either kind, with the sounds they belong to.
//
namespace Skins
{
	enum Mode_t
	{
		MODE_ORIGINAL,
		MODE_CUSTOM,
		MODE_MIXED, // Every enemy is one or the other
	};

	extern void SceneEffects(ref_params_t *view);
	extern void ResetEffects();
	extern void Register();
	extern bool Install();
	extern void Remove();

	extern void Frame();	// Every frame, also in the main menu
	extern void Update();	// Every frame of a game
	extern void Reset();	// The map is gone

	// Which version of the custom model is shown, for the one that the game wants
	extern int BodyOf(int index, int body);

	extern float FloorOf(const edict_t *ent); // How far above the floor such a model has to be
	extern void Refresh(edict_t *ent); // It has another model of its own now, see OwnEntities
	extern bool IsMixed();
	struct Preview_t
	{
		std::string file, pack;
		int body;
		std::shared_ptr<const OwnEntities::Own_t> skin;
		std::string story; // What the menu tells about it, from descriptions.txt of the pack
	};
	extern std::vector<Preview_t> Previews(const std::string &file, int body);
	extern const OwnEntities::Own_t *WornSkin(int index);
	extern void PoseBones(const cl_entity_s *entity, const studiohdr_t *header, float (*bones)[3][4]); // Also of the entities of the player
	extern void ReloadPacks(); // Files have come or gone
	extern std::string WeaponFolder(); // Of the pack whose weapon sounds are heard, or empty
}
