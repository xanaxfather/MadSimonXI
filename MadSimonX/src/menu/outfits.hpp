#pragma once

#include "core/global.hpp"

//
// The screen where Simon changes his clothes, in place of the one of the game.
// Besides the outfits of the game it lists every picture in the folder
// "models\costumes\custom".
//
namespace Outfits
{
	extern void Install();
	extern void Remove();

	extern bool IsOpen();
	extern bool ProcessInput(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
	extern void Draw();

	// Without telling the game, for when the map ends.
	extern void Reset();

	// The Pickaxe comes with the arms of the doctor's campaign. Elsewhere it gets
	// Simon's, which wear his outfit, if the asset files have them. Every frame.
	extern void DressViewModel();

	// Whether the model that is drawn is the one the game gave, or Simon's version of it.
	extern bool IsSameViewModel(const char *given, const char *drawn);
}
