#pragma once

#include "fixes/patch.hpp"

#include <string>

struct ref_params_s;

//
// New Game+: the next game with the weapons of the last one, against tougher enemies in
// other places. Also has the two boxes on the difficulty screen. See new_game_plus.cpp
//
namespace NewGamePlus
{
	extern void Register();
	extern bool Install(const Fixes::Module &client);

	extern int Level(); // 0 in a normal game
	extern float Health(); // Of enemies, as a factor
	extern float Damage();
	extern float Speed();

	extern void OnMapStart(); // Before the enemies get their places
	extern bool MovesEnemies();
	extern void OnMapEnd(); // While the player is still there
	extern void OnRestore(); // A saved game or the next map: what is known no longer counts
	extern void Frame(const ref_params_s *view);

	// Lines for the block of the saved game
	extern std::string Lines();
	extern bool ReadLine(const std::string &key, int first, int second);
}
