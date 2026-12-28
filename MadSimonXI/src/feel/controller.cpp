#include "controller.hpp"

#include "common/settings.hpp"
#include "common/simon.h"
#include "common/ui.hpp"
#include "fixes/patch.hpp"
#include "utils/ent_utils.hpp"

#include <Xinput.h>

#include <algorithm>
#include <cmath>
#include <iterator>

namespace
{
	cvar_t *gOn, *gSpeed, *gInvert, *gHelp, *gRumble;

	DWORD(WINAPI *gGetState)(DWORD, XINPUT_STATE *);
	DWORD(WINAPI *gSetState)(DWORD, XINPUT_VIBRATION *);

	//
	// For the test tools, on a computer without a controller. The buttons come from a piece
	// of shared memory then, and what would go to the mouse is only written down there.
	//
	struct Test_t
	{
		LONG is_plugged;
		XINPUT_GAMEPAD pad;
		LONG slow, quick;
		LONG moved_x, moved_y, clicks, wheel;
	};

	Test_t *gTest;

	int gSlot = -1;
	float gNextLook; // For a controller, in seconds of the real clock
	int gLooksLeft;
	bool gIsKnown; // Has said that there is one

	XINPUT_GAMEPAD gPad;
	int gDown; // One bit for each of c_buttons
	int gStale; // Still held from before a screen opened or closed
	bool gWasScreen;

	struct Button_t
	{
		int key; // Of the engine
		WORD mask; // 0 for the triggers
		const char *normal; // What it does until the player changes it
	};

	enum { A, B, X, Y, LB, RB, LT, RT, BACK, LS, RS, UP, RIGHT, DOWN, LEFT, START };

	constexpr Button_t c_buttons[] = {
		{ 203, XINPUT_GAMEPAD_A, "bind JOY1 +jump\n" },
		{ 204, XINPUT_GAMEPAD_B, "bind JOY2 smn_crouch\n" },
		{ 205, XINPUT_GAMEPAD_X, "bind JOY3 +reload\n" },
		{ 206, XINPUT_GAMEPAD_Y, "bind JOY4 +use\n" },
		{ 207, XINPUT_GAMEPAD_LEFT_SHOULDER, "bind AUX1 +attack2\n" },
		{ 208, XINPUT_GAMEPAD_RIGHT_SHOULDER, "bind AUX2 +dodge\n" },
		{ 209, 0, "bind AUX3 +attack3\n" },
		{ 210, 0, "bind AUX4 +attack\n" },
		{ 211, XINPUT_GAMEPAD_BACK, "bind AUX5 +inventory\n" },
		{ 212, XINPUT_GAMEPAD_LEFT_THUMB, "bind AUX6 smn_sprint\n" },
		{ 213, XINPUT_GAMEPAD_RIGHT_THUMB, "bind AUX7 smn_quickturn\n" },
		{ 235, XINPUT_GAMEPAD_DPAD_UP, "bind AUX29 \"quicksel 1\"\n" },
		{ 236, XINPUT_GAMEPAD_DPAD_RIGHT, "bind AUX30 \"quicksel 3\"\n" },
		{ 237, XINPUT_GAMEPAD_DPAD_DOWN, "bind AUX31 weapontoggle\n" },
		{ 238, XINPUT_GAMEPAD_DPAD_LEFT, "bind AUX32 \"quicksel 2\"\n" },
		{ 0, XINPUT_GAMEPAD_START, nullptr }, // Always Escape
	};

	void(__cdecl *gKeyEvent)(int key, qboolean down);
	char **gBindings = nullptr;

	kbutton_t *gForward, *gBack, *gLeft, *gRight, *gDuck, *gMouseLook;
	bool gHoldsLook;
	const int *gHasPointer; // The inventory or another panel of the game shows the mouse
	const int *gMouseInUse;

	float gMoveX, gMoveY, gLookX, gLookY; // The sticks, -1 to 1
	int gPressed; // Movement keys that are only down because of the stick

	float gZoom = 1.0f, gRestX, gRestY, gTurnLeft;
	float gMouseX, gMouseY, gWheel;
	bool gIsSprinting;

	float gSlow, gQuick, gRumbleStart, gRumbleTime;
	WORD gSentSlow, gSentQuick;

	float gShot;
	float gHealth, gBeat;

	float Now()
	{
		static const ULONGLONG s_start = GetTickCount64();
		return static_cast<float>((GetTickCount64() - s_start) * 0.001);
	}

	bool Read(int slot, XINPUT_GAMEPAD &pad)
	{
		if (gTest)
		{
			pad = gTest->pad;
			return slot == 0 && gTest->is_plugged;
		}

		XINPUT_STATE state;
		if (!gGetState || gGetState(slot, &state) != ERROR_SUCCESS)
			return false;
		pad = state.Gamepad;
		return true;
	}

	void Send(float slow, float quick)
	{
		const float strength = gRumble ? std::clamp(gRumble->value, 0.0f, 2.0f) : 0.0f;
		const auto scale = [&](float v) { return static_cast<WORD>(std::clamp(v * strength, 0.0f, 1.0f) * 65535.0f) & 0xFC00; };
		const WORD a = scale(slow), b = scale(quick);
		if (gSlot < 0 || (a == gSentSlow && b == gSentQuick))
			return;

		gSentSlow = a;
		gSentQuick = b;
		if (gTest)
		{
			gTest->slow = max(gTest->slow, a);
			gTest->quick = max(gTest->quick, b);
		}
		else if (gSetState)
		{
			XINPUT_VIBRATION motors = { a, b };
			gSetState(gSlot, &motors);
		}
	}

	bool IsInFront()
	{
		return gTest || GetForegroundWindow() == P::game->GetMainWindow();
	}

	// The game's screens and ours take the mouse of Windows, so that is what the stick moves there.
	void Mouse(DWORD flags, int x = 0, int y = 0, int data = 0)
	{
		if (gTest)
		{
			gTest->moved_x += x;
			gTest->moved_y += y;
			gTest->wheel += data;
			gTest->clicks += (flags & (MOUSEEVENTF_LEFTDOWN | MOUSEEVENTF_RIGHTDOWN)) != 0;
			return;
		}

		INPUT input = {};
		input.type = INPUT_MOUSE;
		input.mi.dwFlags = flags;
		input.mi.dx = x;
		input.mi.dy = y;
		input.mi.mouseData = data;
		SendInput(1, &input, sizeof(input));
	}

	void Key(int code, bool is_down)
	{
		const LPARAM bits = 1 | (MapVirtualKeyA(code, MAPVK_VK_TO_VSC) << 16) | (code >= VK_PRIOR && code <= VK_DOWN ? 1 << 24 : 0);
		PostMessageA(P::game->GetMainWindow(), is_down ? WM_KEYDOWN : WM_KEYUP, code, is_down ? bits : bits | 0xC0000000);
	}

	void Command(const char *text)
	{
		G::Engine.pfnClientCmd(const_cast<char *>(text));
	}
	// The usual buttons, as long as none has a use: at first, and after "Use defaults" in the options cleared all keys
	void BindNormal()
	{
		if (!gBindings)
			return;
		for (const auto &button : c_buttons)
			if (const char *const use = gBindings[button.key]; use && *use)
				return;
		for (const auto &button : c_buttons)
			if (button.normal)
				Command(button.normal);
	}


	bool IsScreen()
	{
		return P::gameui->IsGameUIActive() || Ui::IsOpen() || (*P::cstate == ca_active && gHasPointer && *gHasPointer);
	}

	void Press(int button, bool is_down, bool is_screen)
	{
		if (button == START)
			return Key(VK_ESCAPE, is_down);

		if (is_screen)
		{
			switch (button)
			{
			case A: case RT: return Mouse(is_down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP);
			case X: case LT: return Mouse(is_down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP);
			case B: return Key(VK_ESCAPE, is_down);
			case Y: return Key(VK_RETURN, is_down);
			case UP: return Key(VK_UP, is_down);
			case DOWN: return Key(VK_DOWN, is_down);
			case LEFT: return Key(VK_LEFT, is_down);
			case RIGHT: return Key(VK_RIGHT, is_down);
			case LB: return Key(VK_PRIOR, is_down);
			case RB: return Key(VK_NEXT, is_down);
			case BACK: break; // Closes the inventory like it has opened it
			default: return;
			}
		}

		if (is_down)
			BindNormal();
		if (gKeyEvent && *P::cstate == ca_active && !P::gameui->IsGameUIActive() && !Ui::IsOpen())
			gKeyEvent(c_buttons[button].key, is_down);
	}

	void ReleaseAll(bool is_screen)
	{
		for (int i = 0; i < static_cast<int>(std::size(c_buttons)); i++)
			if (gDown & (1 << i))
			{
				if (is_screen || i == START)
					Press(i, false, is_screen);
				else if (gKeyEvent) // Also when the menu is open by now, or the key stays down
					gKeyEvent(c_buttons[i].key, false);
			}
		gDown = 0;
	}

	void StopSprint()
	{
		if (std::exchange(gIsSprinting, false))
			Command("-sprint\n");
	}

	// A round dead zone, or the stick would snap to the axes. Behind it everything starts at zero.
	void Stick(SHORT x, SHORT y, float dead, float &out_x, float &out_y)
	{
		const float fx = x / 32767.0f, fy = y / 32767.0f, length = sqrtf(fx * fx + fy * fy);
		if (length <= dead)
		{
			out_x = out_y = 0.0f;
			return;
		}
		const float scaled = min((length - dead) / (0.96f - dead), 1.0f) / length;
		out_x = fx * scaled;
		out_y = fy * scaled;
	}

	void Lose()
	{
		ReleaseAll(gWasScreen);
		StopSprint();
		gMoveX = gMoveY = gLookX = gLookY = 0.0f;
		gSlot = -1;
		gSentSlow = gSentQuick = 0;
	}

	void Look()
	{
		XINPUT_GAMEPAD pad;
		for (int i = 0; i < XUSER_MAX_COUNT; i++)
			if (Read(i, pad))
			{
				gSlot = i;
				gLooksLeft = 0;
				if (!std::exchange(gIsKnown, true))
					G::Engine.Con_Printf("Mad Simon XI: a controller is ready.\n");

				BindNormal();
				return;
			}
	}

	// Things that happen to Simon
	void Feelings()
	{
		const auto ent = U::Ent::Get(1);
		if (!ent || !ent->pvPrivateData || (*P::gGlobals)->maxClients != 1)
			return;

		const float health = ent->v.health;
		if (health < gHealth && gHealth - health < 200.0f)
			Pad::Rumble(std::clamp(0.35f + (gHealth - health) / 40.0f, 0.0f, 1.0f), 0.5f, 0.3f);
		gHealth = health;

		// The heart, two beats close together
		if (health > 0.0f && health <= 25.0f)
		{
			const float time = Now();
			const float pause = 0.75f + health * 0.012f;
			if (time > gBeat || gBeat - time > 3.0f)
			{
				static bool s_second;
				Pad::Rumble(s_second ? 0.22f : 0.34f, 0.0f, 0.1f);
				gBeat = time + (s_second ? pause : 0.2f);
				s_second = !s_second;
			}
		}
	}

	// Slower while a monster is below the crosshair, so that it is not passed by accident
	float Help()
	{
		if (!gHelp || gHelp->value <= 0.0f || (*P::gGlobals)->maxClients != 1)
			return 1.0f;

		const CSimon &me = CSimon::Instance();
		if (!me.IsValid())
			return 1.0f;

		const Vector eyes = me.GetEyes();
		Vector ahead;
		me.GetViewVectors(&ahead);

		for (int i = 2, count = U::Ent::Count(); i < count; i++)
		{
			const auto ent = U::Ent::Get(i);
			if (!ent || !(ent->v.flags & FL_MONSTER) || ent->v.health <= 0.0f || ent->v.deadflag != DEAD_NO || (ent->v.effects & EF_NODRAW))
				continue;

			const Vector middle = (ent->v.absmin + ent->v.absmax) * 0.5f, way = middle - eyes;
			const float along = DotProduct(way, ahead);
			if (along < 24.0f || along > 1400.0f)
				continue;

			const Vector beside = way - ahead * along;
			const float wide = (ent->v.size.x + ent->v.size.y) * 0.3f + along * 0.02f, high = ent->v.size.z * 0.55f + along * 0.02f;
			if (fabsf(beside.z) > high || sqrtf(beside.x * beside.x + beside.y * beside.y) > wide)
				continue;

			TraceResult tr;
			G::Server.pfnTraceLine(eyes, middle, ignore_monsters, U::Ent::Get(1), &tr);
			if (tr.flFraction >= 1.0f)
				return 0.55f;
		}
		return 1.0f;
	}
}

void Pad::Rumble(float slow, float quick, float seconds)
{
	if (gSlot < 0)
		return;

	// A weak one does not end a strong one
	const float left = gRumbleTime > 0.0f ? std::clamp(1.0f - (Now() - gRumbleStart) / gRumbleTime, 0.0f, 1.0f) : 0.0f;
	gSlow = max(slow, gSlow * left);
	gQuick = max(quick, gQuick * left);
	gRumbleStart = Now();
	gRumbleTime = seconds;
}

void Pad::Stop()
{
	if (gSlot >= 0)
		Send(0.0f, 0.0f);
	gRumbleTime = 0.0f;
}

void Pad::OnMessage(UINT msg, WPARAM wParam)
{
	// Windows says that there is something new before it can be used, so look a few times.
	if (msg == WM_DEVICECHANGE || (msg == WM_ACTIVATEAPP && wParam))
	{
		gLooksLeft = 4;
		gNextLook = Now() + 0.3f;
	}
}

void Pad::OnFov(float fov)
{
	gZoom = fov > 1.0f ? std::clamp(fov / 90.0f, 0.25f, 1.0f) : 1.0f;
}

void Pad::Update()
{
	if (gSlot < 0)
	{
		if (!gLooksLeft || !gOn || gOn->value <= 0.0f || Now() < gNextLook)
			return;

		gLooksLeft--;
		gNextLook = Now() + 1.2f;
		Look();
		return;
	}

	const bool is_usable = gOn->value > 0.0f && IsInFront();
	if (!Read(gSlot, gPad))
	{
		// A loose cable or an empty battery, so it may be back soon
		Lose();
		gLooksLeft = 20;
		gNextLook = Now() + 1.0f;
		return;
	}
	if (!is_usable)
	{
		Stop();
		Lose();
		gLooksLeft = 1; // Again when the window or the option is back
		return;
	}

	const bool is_screen = IsScreen();
	if (is_screen != gWasScreen)
	{
		gStale = gDown;
		ReleaseAll(gWasScreen);
		gWasScreen = is_screen;
		gRestX = gRestY = gMouseX = gMouseY = gWheel = 0.0f;
	}

	int down = 0;
	for (int i = 0; i < static_cast<int>(std::size(c_buttons)); i++)
	{
		// A trigger lets go a little later than it pulls
		const int trigger = i == LT ? gPad.bLeftTrigger : i == RT ? gPad.bRightTrigger : 0;
		if (c_buttons[i].mask ? (gPad.wButtons & c_buttons[i].mask) != 0 : trigger > ((gDown & (1 << i)) ? 50 : 75))
			down |= 1 << i;
	}
	gStale &= down;
	down &= ~gStale;

	const int changed = down ^ gDown;
	gDown = down;
	for (int i = 0; changed >> i; i++)
		if (changed & (1 << i))
			Press(i, (down & (1 << i)) != 0, is_screen);

	Stick(gPad.sThumbLX, gPad.sThumbLY, 0.22f, gMoveX, gMoveY);
	Stick(gPad.sThumbRX, gPad.sThumbRY, 0.20f, gLookX, gLookY);

	static float s_last;
	const float now = G::Engine.GetAbsoluteTime(), passed = std::clamp(now - s_last, 0.0f, 0.1f);
	s_last = now;

	if (is_screen)
	{
		// The left stick is the pointer, slow in the middle and quick at the edge, the right one is the wheel
		const float length = sqrtf(gMoveX * gMoveX + gMoveY * gMoveY), speed = (0.25f + 0.75f * length * length) * G::Engine.GetWindowCenterY() * 2.0f * 1.1f * passed;
		gMouseX += gMoveX * speed;
		gMouseY -= gMoveY * speed;
		const int x = static_cast<int>(gMouseX), y = static_cast<int>(gMouseY);
		gMouseX -= x;
		gMouseY -= y;
		if (x || y)
			Mouse(MOUSEEVENTF_MOVE, x, y);

		gWheel += gLookY * passed * 9.0f;
		if (fabsf(gWheel) >= 1.0f)
		{
			Mouse(MOUSEEVENTF_WHEEL, 0, 0, gWheel > 0.0f ? WHEEL_DELTA : -WHEEL_DELTA);
			gWheel = 0.0f;
		}
		gMoveX = gMoveY = gLookX = gLookY = 0.0f;
		Stop();
		return;
	}

	if (gIsSprinting && gMoveX * gMoveX + gMoveY * gMoveY < 0.25f)
		StopSprint();

	if (*P::cstate == ca_active)
		Feelings();

	const float left = gRumbleTime > 0.0f ? 1.0f - (Now() - gRumbleStart) / gRumbleTime : 0.0f;
	if (left > 0.0f)
		Send(gSlow * min(1.0f, left * 1.6f), gQuick * min(1.0f, left * 1.6f));
	else
		Send(0.0f, 0.0f);
}

void Pad::BeforeCreateMove(float frametime)
{
	gPressed = 0;

	// Turning around works with any key
	float yaw = 0.0f, pitch = 0.0f;
	if (gTurnLeft != 0.0f)
	{
		const float step = min(gTurnLeft, 180.0f / 0.22f * frametime);
		yaw = step;
		gTurnLeft -= step;
	}

	if (gSlot >= 0 && !Ui::IsOpen())
	{
		// Keys, so the game sees a walk forward, for the dodge as well
		kbutton_t *const keys[] = { gForward, gBack, gLeft, gRight };
		const float part = 0.38f * sqrtf(gMoveX * gMoveX + gMoveY * gMoveY);
		const bool wanted[] = { gMoveY > part, gMoveY < -part, gMoveX < -part, gMoveX > part };
		for (int i = 0; i < 4; i++)
			if (keys[i] && wanted[i] && !(keys[i]->state & 1))
			{
				keys[i]->state |= 1;
				gPressed |= 1 << i;
			}

		const float length = min(sqrtf(gLookX * gLookX + gLookY * gLookY), 1.0f);
		static float s_hold; // At the edge it gets quicker after a moment
		s_hold = length > 0.95f ? min(s_hold + frametime / 0.35f, 1.0f) : 0.0f;

		if (length > 0.0f)
		{
			// Slow in the middle for aiming
			const float curve = powf(length, 1.4f), speed = gSpeed ? std::clamp(gSpeed->value, 0.1f, 5.0f) : 1.0f;
			const float turn = curve * speed * gZoom * Help() * frametime;
			yaw -= gLookX * turn * (190.0f + 110.0f * s_hold);
			pitch -= gLookY * turn * 125.0f * (gInvert && gInvert->value > 0.0f ? -1.0f : 1.0f);
		}
	}

	if (yaw == 0.0f && pitch == 0.0f)
		return;

	// Looking up and down with the mouse can be switched off, on a stick it always works
	if (gMouseLook && pitch != 0.0f && !(gMouseLook->state & 1))
	{
		gMouseLook->state |= 1;
		gHoldsLook = true;
	}

	// Into the way of the mouse: the game stops it by itself when the head may not turn.
	static cvar_t *s_sensitivity = G::Engine.pfnGetCvarPointer("sensitivity"), *s_yaw = G::Engine.pfnGetCvarPointer("m_yaw"), *s_pitch = G::Engine.pfnGetCvarPointer("m_pitch");
	if (!s_sensitivity || !s_yaw || !s_pitch || s_sensitivity->value <= 0.0f || s_yaw->value == 0.0f || s_pitch->value == 0.0f)
		return;

	gRestX -= yaw / (s_yaw->value * s_sensitivity->value);
	gRestY += pitch / (fabsf(s_pitch->value) * s_sensitivity->value);
	const int x = static_cast<int>(gRestX), y = static_cast<int>(gRestY);
	gRestX -= x;
	gRestY -= y;
	if (!(gHasPointer && *gHasPointer) && !(gMouseInUse && *gMouseInUse))
	{
		*P::mx_accum += x;
		*P::my_accum += y;
	}
}

void Pad::AfterCreateMove(usercmd_s *cmd)
{
	if (std::exchange(gHoldsLook, false))
		gMouseLook->state &= ~1;

	if (gSlot < 0)
		return;

	kbutton_t *const keys[] = { gForward, gBack, gLeft, gRight };
	for (int i = 0; i < 4; i++)
		if (gPressed & (1 << i))
			keys[i]->state &= ~1;

	if (gMoveX == 0.0f && gMoveY == 0.0f)
		return;

	// As quick as the keys would be, but only as far as the stick is moved. Where the keys do
	// nothing, like while Simon can't walk, the stick must not either.
	const float full = sqrtf(cmd->forwardmove * cmd->forwardmove + cmd->sidemove * cmd->sidemove);
	if (full > 1.0f && gPressed)
	{
		cmd->forwardmove = gMoveY * full;
		cmd->sidemove = gMoveX * full;
	}
}

static void Crouch()
{
	Command(gDuck && (gDuck->state & 1) ? "-duck\n" : "+duck\n");
}

static void Sprint()
{
	if (gIsSprinting)
		return StopSprint();
	gIsSprinting = true;
	Command("+sprint\n");
}

void Pad::OnShot(edict_t *shooter)
{
	if (gSlot < 0 || shooter != U::Ent::Get(1))
		return;

	// Every pellet comes here
	const float time = Now();
	if (time - gShot < 0.03f && time >= gShot)
		return;
	gShot = time;

	const auto gun = reinterpret_cast<const CBasePlayerWeapon *>(U::Ent::HeldItem(shooter));
	const bool is_big = gun && (gun->m_iId == 23 || gun->m_iId == 7 || gun->m_iId == 21);
	Rumble(is_big ? 0.9f : 0.45f, is_big ? 0.8f : 0.6f, is_big ? 0.22f : 0.11f);
}

void Pad::Register()
{
	gOn = Settings::Register("smn_pad", "1");
	gSpeed = Settings::Register("smn_pad_speed", "1");
	gInvert = Settings::Register("smn_pad_invert", "0");
	gHelp = Settings::Register("smn_pad_aim_help", "1");
	gRumble = Settings::Register("smn_pad_rumble", "1");

	G::Engine.pfnAddCommand("smn_crouch", Crouch);
	G::Engine.pfnAddCommand("smn_sprint", Sprint);
	G::Engine.pfnAddCommand("smn_quickturn", [] { gTurnLeft = 180.0f; });
}

void Pad::Install()
{
	const Fixes::Module engine(M::GetEngine()), client(M::GetClient());

	if (!memcmp(engine.At<BYTE>(0x8A4F7), "\x55\x8B\xEC", 3))
		gKeyEvent = engine.At<void __cdecl(int, qboolean)>(0x8A4F7);

	// cmp [keybindings + eax*4], 0
	if (const auto code = engine.At<BYTE>(0x89C5F); !memcmp(code, "\x83\x3C\x85", 3))
		gBindings = *reinterpret_cast<char ***>(code + 3);

	// push the key; call KeyDown
	const auto key = [&](uintptr_t offset) -> kbutton_t *
		{
			const auto code = client.At<BYTE>(offset);
			return code[0] == 0x68 && code[5] == 0xE8 ? *reinterpret_cast<kbutton_t **>(code + 1) : nullptr;
		};
	gForward = key(0x78F9A);
	gBack = key(0x78D7A);
	gLeft = key(0x7938A);
	gRight = key(0x7949A);
	gDuck = key(0x78F1B);

	// test [in_mlook], 1
	const auto look = client.At<BYTE>(0x7B5BB);
	if (look[0] == 0xF6 && look[1] == 0x05 && look[6] == 1)
		gMouseLook = reinterpret_cast<kbutton_t *>(*reinterpret_cast<BYTE **>(look + 2) - offsetof(kbutton_t, state));

	// cmp [iMouseInUse], 0 ... cmp [g_iVisibleMouse], 0
	const auto move = client.At<BYTE>(0x7B5C9);
	if (move[0] == 0x83 && move[1] == 0x3D && move[13] == 0x83 && move[14] == 0x3D)
	{
		gMouseInUse = *reinterpret_cast<const int **>(move + 2);
		gHasPointer = *reinterpret_cast<const int **>(move + 15);
	}

	if (GetEnvironmentVariableA("SMN_PAD_TEST", nullptr, 0))
	{
		if (const HANDLE map = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Test_t), "SmnPadTest"))
			gTest = static_cast<Test_t *>(MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Test_t)));
	}
	else
	{
		for (const char *name : { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" })
			if (const HMODULE lib = LoadLibraryExA(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32))
			{
				gGetState = reinterpret_cast<decltype(gGetState)>(GetProcAddress(lib, "XInputGetState"));
				gSetState = reinterpret_cast<decltype(gSetState)>(GetProcAddress(lib, "XInputSetState"));
				break;
			}
	}

	if (gTest || gGetState)
		gLooksLeft = 4;
}
