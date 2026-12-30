#pragma once

#include <string>
#include <vector>

#include "core/global.hpp"

// Changes of the world, of the camera and of the picture that the player makes
// in the menu. Everything is off at first, and then the game is as it was.
namespace World
{
	extern void Register();
	extern bool Install();

	extern void Update();	// Every frame
	extern void AddFrame();	// Fills Chaos::gFrame, it is mixed with the events
	extern void Reset();	// The map is gone

	extern void ResetAll();	// Back to how the game is

	// Time is only stopped for what is not the player.
	extern bool IsTimeFrozen();
	extern bool IsFullbright();

	extern int LightCount();
	void Place(edict_t *base, int count, int clients);
	void MarkRestored();
	extern bool IsRestored(); // Until everything has its place
	int Moved(bool enemies);
	int Route();
	int Choices();
	unsigned Unlocks();

	// maps.cpp

	struct Map_t
	{
		std::string name;	// Of the file
		std::string title;	// Where it is, if it belongs to the game
		std::string picture;
	};

	struct Chapter_t
	{
		const char *campaign, *name, *map;
	};

	extern const std::vector<Map_t> &Maps();
	extern const std::vector<Chapter_t> &Chapters(); // Only the ones that are installed
	extern std::string PictureOf(const std::string &map);
	extern void TakePicture(); // Before the HUD is drawn

	// campaigns.cpp

	struct Story_t
	{
		std::string campaign;	// Empty in the one of the game
		std::string chapter;	// As the map or one before it shows it
		bool begins_chapter = false;
		bool is_known = false;	// Part of the game or of a campaign
		std::vector<std::string> leads_to;
	};

	struct Custom_t
	{
		std::string first, name, author; // The map it begins with
	};

	extern const std::vector<Custom_t> &Customs(); // The installed ones, sorted by name
	extern const Story_t *StoryOf(const std::string &map); // Null until all maps are read
}

namespace Camera
{
	extern void Register();
	extern bool Install();

	extern void Update();
	extern void Draw();
	extern void Reset();

	extern void AddFrame();
	extern void AfterCreateMove(usercmd_t *cmd);
	extern void OnCalcRefdef(ref_params_t *params);
	extern void OnUpdateClientData(client_data_t *data);

	// Screens wider than 16:9 see more at the sides. Says whether something changed.
	extern bool WidenView(client_data_t *data);
	extern bool ProcessInput(UINT msg, WPARAM wParam);

	extern bool IsFree();	// Simon stands still, only the camera moves
	extern bool IsPhoto();
	extern bool HidesHud();
	extern bool HidesWeapon();
	extern float WeaponScale(); // Of the picture of the weapon, 1 is normal

	// The entity that the player sees through. 1 is Simon.
	extern int ViewEntity();
}

// Skipping the cutscenes of co-op, see coop_scenes.cpp
namespace CoopScenes
{
	extern bool IsOn();
	extern bool Skip(); // The one that is running
	extern void Hush(edict_t *camera); // Nothing that belongs to this scene is said any more
	extern float Fade(); // How black the game has made the screen, from 0 to 1
	extern void Update();
	extern void Reset();
	extern void Draw();
	extern bool ProcessInput(UINT msg, WPARAM wParam);
}

namespace SmoothMonsters
{
	extern void Register();
	extern bool Install();
	extern void PlaceDoors(); // Before the picture is drawn
	extern void Reset(); // The map is gone
	extern void GlideView(ref_params_t *view); // At the top of a ladder
}

namespace Highlight
{
	extern void Register();

	// The bones are still the ones that have just been drawn.
	extern void OnModelDrawn(const cl_entity_t *ent, const studiohdr_t *hdr, const float (*bones)[3][4]);
	extern void DrawWorld();
	extern void DrawLabels();
	extern void Reset();
}
