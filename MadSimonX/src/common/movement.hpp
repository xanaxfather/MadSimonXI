#pragma once

struct usercmd_s;
struct edict_s;

//
// The movement of Half-Life 1 and the speed limit of bunny hopping.
//
// The game moves the player with the same code in hl.dll and in client.dll, where
// it runs ahead of the server. Both copies are changed in the same way, and the
// server tells them what is on through the player's physics info. The keys are the
// ones of ReCoF (https://github.com/caixax/ReCoF), where the idea comes from.
//
namespace Movement
{
	extern void Register();

	// Returns 'false' if the code of the game is not what it should be.
	extern bool Install();

	extern void OnMapStart();
	extern void AfterCreateMove(usercmd_s *cmd);

	extern bool IsHalfLife();
	extern bool QuietBreathing();
	extern float PlayerScale();
	extern void ClearFall(edict_s *player);
}
