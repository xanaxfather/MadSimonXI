#pragma once

#include "core/global.hpp"

//
// Controllers. The game only had the remains of the old joystick code of Half-Life, so they
// are read with XInput here: every Xbox controller, and all others that Steam or a driver
// shows as one.
//
// The buttons are keys of the engine that it always had (JOY1 to 4, AUX1 to 32), so they can
// be bound like any other. The sticks press the movement keys and say how far, and turn the
// head like a mouse does. Without a controller nothing of this runs.
//
namespace Pad
{
	extern void Register();
	extern void Install();

	extern void Update(); // Every frame, also in the menu
	extern void OnMessage(UINT msg, WPARAM wParam); // Something was plugged in, or the window has changed
	extern void OnFov(float fov);

	extern void BeforeCreateMove(float frametime);
	extern void AfterCreateMove(usercmd_s *cmd);

	// How strong the slow and the quick motor go, from 0 to 1, fading out over that time
	extern void Rumble(float slow, float quick, float seconds);
	extern void OnShot(edict_t *shooter);
	extern void Stop();
}
