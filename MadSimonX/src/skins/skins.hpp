#pragma once

#include "core/global.hpp"

//
// A mod that replaces files of the game, next to the files of the game. It lies in
// madsimon/custom with its folders models, sound and mp3, and nothing is overwritten.
// So both can be there at once: enemies of either kind, with the sounds they belong to.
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

	// For the menu: how many files there are, so it can say what is missing
	extern int ModelCount();
	extern int MusicCount();
	extern int WeaponSoundCount();
}
