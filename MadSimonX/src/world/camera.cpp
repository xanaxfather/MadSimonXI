#include "world_internal.hpp"
#include "utils/rendering.hpp"

#include <algorithm>

#include <gl/GL.h>

#include "chaos/chaos.hpp"
#include "chaos/events.hpp"
#include "common/simon.h"
#include "common/ui.hpp"
#include "npc/npc.hpp"
#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

using namespace World;

static Option_t gThird, gThirdDistance, gThirdSide, gThirdHeight;
static Option_t gFree, gPhoto, gFreeSpeed;
static Option_t gFov, gWeaponFov, gGunX, gGunY, gGunZ, gHideGun;
static Option_t gHideHud, gNoGrain, gNoDistortion, gNoBob, gNoDamage;
static Option_t gCross, gCrossSize, gCrossGap, gCrossWidth, gCrossRed, gCrossGreen, gCrossBlue, gCrossAlpha, gCrossEdge;

static int gViewEntity = 1;

int Camera::ViewEntity()
{
	return gViewEntity;
}

//
// The free camera. The keys and the mouse move it instead of Simon, whose own
// view is put back when it is over.
//

struct Flight_t
{
	bool active = false, started = false;
	Vector origin, simon_angles;
	float roll = 0.0f, fov = 0.0f;
	float forward = 0.0f, right = 0.0f, up = 0.0f;
	bool fast = false, shoots = false;
	bool shows_help = true;

	int snap = 0; // Counts the pictures until the photo is taken
	float told_until = 0.0f;
};

static Flight_t gFlight;

bool Camera::IsPhoto() { return gFlight.active && gPhoto.On(); }
bool Camera::IsFree() { return gFlight.active; }

static bool CanFly()
{
	auto me = U::Ent::Get(1);
	return *P::cstate == ca_active && me && me->v.health > 0.0f && gViewEntity == 1 && !Npc::IsPossessing();
}

// The engine clears to red, which only shows outside of the map.
static void SetVoid(bool is_black)
{
	static const auto lib = GetModuleHandleA("opengl32.dll");
	static const auto clear = reinterpret_cast<decltype(&::glClearColor)>(GetProcAddress(lib, "glClearColor"));
	static const auto get = reinterpret_cast<decltype(&::glGetFloatv)>(GetProcAddress(lib, "glGetFloatv"));
	static float s_before[4];
	if (!clear || !get)
		return;

	if (is_black)
	{
		get(GL_COLOR_CLEAR_VALUE, s_before);
		clear(0.0f, 0.0f, 0.0f, 1.0f);
	}
	else
		clear(s_before[0], s_before[1], s_before[2], s_before[3]);
}

static void UpdateFlight()
{
	const bool wanted = gFree.On() || gPhoto.On();

	if (wanted && !CanFly())
	{
		gFree.Set(0.0f);
		gPhoto.Set(0.0f);
	}

	if (const bool flies = wanted && CanFly(); flies != gFlight.active)
	{
		if (flies)
		{
			gFlight = {};
			G::Engine.GetViewAngles(gFlight.simon_angles);
			gFlight.fov = std::clamp(gFov.Value(), 60.0f, 140.0f);
		}
		else if (*P::cstate == ca_active)
			G::Engine.SetViewAngles(gFlight.simon_angles);

		gFlight.active = flies;
		SetVoid(flies);
	}

	// The photo mode holds its breath: it stops the time, and lets go of it only
	// if it was the one that did.
	static bool s_stopped;
	static const Option_t s_freeze{ G::Engine.pfnGetCvarPointer(const_cast<char *>("smn_freeze_time")) };
	if (Camera::IsPhoto() && !s_stopped && !s_freeze.On())
	{
		s_freeze.Set(1.0f);
		s_stopped = true;
	}
	else if (!Camera::IsPhoto() && s_stopped)
	{
		s_freeze.Set(0.0f);
		s_stopped = false;
	}
}

void Camera::AfterCreateMove(usercmd_t *cmd)
{
	if (!gFlight.active)
		return;

	gFlight.forward = std::clamp(cmd->forwardmove / 100.0f, -1.0f, 1.0f);
	gFlight.right = std::clamp(cmd->sidemove / 100.0f, -1.0f, 1.0f);
	gFlight.up = (cmd->buttons & IN_JUMP ? 1.0f : 0.0f) - (cmd->buttons & IN_DUCK ? 1.0f : 0.0f);
	gFlight.fast = cmd->buttons & IN_RUN;

	const bool shoots = cmd->buttons & IN_ATTACK;
	if (shoots && !gFlight.shoots && IsPhoto() && !gFlight.snap)
		gFlight.snap = 1;
	gFlight.shoots = shoots;

	for (int i = 0; i < 3; i++)
		cmd->viewangles[i] = gFlight.simon_angles[i];
	cmd->forwardmove = cmd->sidemove = cmd->upmove = 0.0f;
	cmd->buttons = 0;
	cmd->impulse = 0;
	cmd->weaponselect = 0;
}

static void Fly(ref_params_t *params)
{
	static LARGE_INTEGER s_frequency, s_last;
	if (!s_frequency.QuadPart)
		QueryPerformanceFrequency(&s_frequency);

	// Real time, or slow motion would make the camera slow as well.
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	const float dt = min(static_cast<float>(now.QuadPart - s_last.QuadPart) / s_frequency.QuadPart, 0.1f);
	s_last = now;

	Vector angles;
	G::Engine.GetViewAngles(angles);

	if (!gFlight.started)
	{
		gFlight.started = true;
		gFlight.origin = Vector(params->vieworg[0], params->vieworg[1], params->vieworg[2]);
	}
	else if (!Ui::IsOpen() && !params->paused)
	{
		Vector forward, right;
		G::Engine.pfnAngleVectors(angles, forward, right, nullptr);

		const float speed = gFreeSpeed.Value() * (gFlight.fast ? 3.0f : 1.0f);
		gFlight.origin = gFlight.origin + (forward * gFlight.forward + right * gFlight.right + Vector(0.0f, 0.0f, gFlight.up)) * (speed * dt);
	}

	for (int i = 0; i < 3; i++)
	{
		params->vieworg[i] = gFlight.origin[i];
		params->viewangles[i] = angles[i];
	}
	params->viewangles[2] = gFlight.roll;
}

// Only what is close to the camera is sent to the player.
static void hkSetupVisibility(edict_t *view, edict_t *client, unsigned char **pvs, unsigned char **pas)
{
	G::EntityInterface.pfnSetupVisibility(view, client, pvs, pas);

	if (gFlight.active && gFlight.started && U::Ent::IndexOf(client) == 1)
	{
		*pvs = G::Server.pfnSetFatPVS(gFlight.origin);
		*pas = G::Server.pfnSetFatPAS(gFlight.origin);
	}
}

// The wheel, and a few keys that have nothing to do meanwhile
bool Camera::ProcessInput(UINT msg, WPARAM wParam)
{
	if (!gFlight.active || Ui::IsOpen())
		return false;

	if (msg == WM_MOUSEWHEEL)
	{
		gFlight.fov = std::clamp(gFlight.fov - GET_WHEEL_DELTA_WPARAM(wParam) / 24.0f, 10.0f, 140.0f);
		return true;
	}

	if (msg == WM_KEYDOWN)
	{
		switch (wParam)
		{
		case 'Q': gFlight.roll = max(gFlight.roll - 3.0f, -90.0f); return true;
		case 'E': gFlight.roll = min(gFlight.roll + 3.0f, 90.0f); return true;
		case 'R':
			gFlight.roll = 0.0f;
			gFlight.fov = std::clamp(gFov.Value(), 60.0f, 140.0f);
			return true;
		case 'H': gFlight.shows_help = !gFlight.shows_help; return true;
		case VK_BACK:
			gFree.Set(0.0f);
			gPhoto.Set(0.0f);
			return true;
		}
	}

	return false;
}

//
// What is asked for in the world's part of the frame. It stops on its own while
// there is a cutscene.
//

void Camera::AddFrame()
{
	using Chaos::gFrame;

	if (gThird.On() && !gFlight.active && !Npc::IsPossessing())
	{
		gFrame.thirdperson = true;
		gFrame.distance = std::clamp(gThirdDistance.Value(), 20.0f, 400.0f);
	}

	// Outside of the map nothing is drawn, and the last picture would stay there.
	if (gFlight.active)
		Chaos::HoldVar("gl_clear", 1.0f);

	// The game multiplies every field of view with it, aiming as well.
	if (gFov.Value() != 90.0f && !gFlight.active)
		Chaos::HoldVar("cl_fovmultiplier", Chaos::OwnValue("cl_fovmultiplier") * std::clamp(gFov.Value(), 60.0f, 140.0f) / 90.0f);

	if (gNoGrain.On())
		Chaos::HoldVar("cl_noiseeffect", 0.0f);
	if (gNoDistortion.On())
	{
		Chaos::HoldVar("gl_screenblur", 0.0f);
		Chaos::HoldVar("gl_posteffects", 0.0f);
	}
	if (gNoBob.On())
		Chaos::HoldVar("cl_bob", 0.0f);
	if (gCross.On())
		Chaos::HoldVar("cl_crosshair", 0.0f);

	gFrame.hide_hud = HidesHud();
}

bool Camera::HidesHud()
{
	return gHideHud.On() || IsPhoto();
}

bool Camera::HidesWeapon()
{
	return gHideGun.On() || gFlight.active;
}

float Camera::WeaponScale()
{
	if (gWeaponFov.Value() == 90.0f)
		return 1.0f;

	constexpr float Half = 3.14159265f / 360.0f;
	return tanf(90.0f * Half) / tanf(std::clamp(gWeaponFov.Value(), 40.0f, 140.0f) * Half);
}

void Camera::OnCalcRefdef(ref_params_t *params)
{
	gViewEntity = params->viewentity;

	if (gFlight.active)
		return Fly(params);

	if (params->viewentity != 1 || params->intermission)
		return;

	Vector forward, right, up;
	G::Engine.pfnAngleVectors(Vector(params->viewangles[0], params->viewangles[1], params->viewangles[2]), forward, right, up);

	if (const Vector shift = right * gGunX.Value() + forward * gGunY.Value() + up * gGunZ.Value(); shift.Length() > 0.01f)
	{
		if (auto hands = G::Engine.GetViewModel())
		{
			hands->origin = hands->origin + shift;
			hands->curstate.origin = hands->latched.prevorigin = hands->origin;
		}
	}

	// Over the shoulder, as far as there is no wall.
	if (gThird.On() && Chaos::IsThirdPerson() && (gThirdSide.Value() != 0.0f || gThirdHeight.Value() != 0.0f))
	{
		const Vector from(params->vieworg[0], params->vieworg[1], params->vieworg[2]);
		const Vector way = right * gThirdSide.Value() + Vector(0.0f, 0.0f, gThirdHeight.Value());
		const Vector dir = way.Normalize();
		const Vector to = Chaos::Trace(from, from + way + dir * 4.0f) - dir * 4.0f;
		for (int i = 0; i < 3; i++)
			params->vieworg[i] = to[i];
	}
}

void Camera::OnUpdateClientData(client_data_t *data)
{
	if (gFlight.active)
		data->fov = gFlight.fov;
}

// The engine keeps the width of the view on every screen, so that a wider one only lost at
// the top and the bottom. It gets the view of a 16:9 one, and more at the sides. (B557)
bool Camera::WidenView(client_data_t *data)
{
	const float shape = static_cast<float>(U::Draw::ScreenWidth()) / max(U::Draw::ScreenHeight(), 1) / (16.0f / 9.0f);
	if (shape < 1.01f || data->fov <= 0.0f || data->fov >= 120.0f)
		return false;

	// The game itself does not draw more than 120 degrees of the map.
	constexpr float HALF = 3.14159265f / 360.0f;
	data->fov = min(atanf(tanf(data->fov * HALF) * shape) / HALF, 120.0f);
	return true;
}

//
// Simon's pain. The server colours the screen for a moment, and the player's
// side of the game makes it blurry.
//

static void(__cdecl *orgScreenFade)(CBaseEntity *, const Vector &, float, float, int, int);

static void __cdecl hkScreenFade(CBaseEntity *who, const Vector &color, float time, float hold, int alpha, int flags)
{
	if (gNoDamage.On() && color == Vector(48.0f, 0.0f, 0.0f))
		return;

	orgScreenFade(who, color, time, hold, alpha, flags);
}

static void(__fastcall *orgDrawBlur)(void *hud, int, float frametime);

static void __fastcall hkDrawBlur(void *hud, int edx, float frametime)
{
	if (gNoDamage.On())
		Member<float>(hud, 0x328) = 0.0f; // Until when it hurts

	orgDrawBlur(hud, edx, frametime);
}

// The crosshair

static void DrawCrosshair()
{
	const int style = static_cast<int>(gCross.Value());
	if (style < 1 || Ui::IsOpen() || gFlight.active || Npc::IsPossessing() || gViewEntity != 1)
		return;

	const float x = U::Gfx::Width() / 2.0f, y = U::Gfx::Height / 2.0f;
	const float size = gCrossSize.Value(), gap = gCrossGap.Value(), width = max(gCrossWidth.Value(), 1.0f);
	const Color color(static_cast<BYTE>(gCrossRed.Value()), static_cast<BYTE>(gCrossGreen.Value()), static_cast<BYTE>(gCrossBlue.Value()));
	const float alpha = std::clamp(gCrossAlpha.Value() / 100.0f, 0.05f, 1.0f);

	// The dark edge of all parts goes first, or it would cut into them.
	for (int pass = gCrossEdge.On() ? 0 : 1; pass < 2; pass++)
	{
		const float edge = pass ? 0.0f : 1.0f;
		auto part = [&](float left, float top, float w, float h)
		{
			U::Gfx::Rect(left - edge, top - edge, w + edge * 2.0f, h + edge * 2.0f, pass ? color : Color(0, 0, 0), pass ? alpha : alpha * 0.7f);
		};

		if (style == 1 || style == 3)
			part(x - width / 2.0f, y - width / 2.0f, width, width);
		if (style >= 2 && style <= 4)
		{
			part(x - gap - size, y - width / 2.0f, size, width);
			part(x + gap, y - width / 2.0f, size, width);
			part(x - width / 2.0f, y + gap, width, size);
			if (style != 4)
				part(x - width / 2.0f, y - gap - size, width, size);
		}
		if (style == 5)
		{
			const int count = std::clamp(static_cast<int>((size + gap) * 5.0f), 24, 180);
			for (int i = 0; i < count; i++)
			{
				const float angle = i * 6.2831853f / count;
				part(x + cosf(angle) * (size + gap) - width / 2.0f, y + sinf(angle) * (size + gap) - width / 2.0f, width, width);
			}
		}
	}
}

static void DrawFlight()
{
	const float now = static_cast<float>(GetTickCount64() % 100000000) / 1000.0f;

	// The photo is taken when the picture before it had nothing on it.
	if (gFlight.snap)
	{
		if (++gFlight.snap == 4)
			G::Engine.pfnClientCmd(const_cast<char *>("snapshot\n"));
		if (gFlight.snap < 8)
			return;
		gFlight.snap = 0;
		gFlight.told_until = now + 2.0f;
		Ui::PlaySound("inventory/inventory_click.wav");
	}

	if (Ui::IsOpen())
		return;

	const bool is_saved = now < gFlight.told_until;
	if (!gFlight.shows_help && !is_saved)
		return;

	const char *title = is_saved ? "Photo saved" : Camera::IsPhoto() ? "Photo mode" : "Free camera";
	const char *hint = is_saved ? "It is in the folder of the game, beside cof.exe." : Camera::IsPhoto()
		? "Move and jump, crouch to fly.  Wheel zooms.  Q and E tilt.  Fire takes a photo.  H hides this.  Backspace ends it."
		: "Move and jump, crouch to fly.  Wheel zooms.  Q and E tilt.  H hides this.  Backspace ends it.";
	const float w = max(U::Gfx::TextWidth(hint, 13), U::Gfx::TextWidth(title, 20)) + 36.0f;
	const float x = (U::Gfx::Width() - w) / 2.0f, y = U::Gfx::Height - 84.0f;

	U::Gfx::Panel(x, y, w, 62.0f);
	U::Gfx::SmearText(x + 18.0f, y + 10.0f, title, 20, U::Gfx::White);
	U::Gfx::Text(x + 18.0f, y + 38.0f, hint, 13, U::Gfx::Dim);
}

void Camera::Draw()
{
	if (gFlight.active)
		DrawFlight();
	else
		DrawCrosshair();
}

void Camera::Update()
{
	UpdateFlight();
}

void Camera::Reset()
{
	gFree.Set(0.0f);
	gPhoto.Set(0.0f);
	if (gFlight.active)
		SetVoid(false);
	gFlight = {};
	gViewEntity = 1;
}

void Camera::Register()
{
	gThird = MakeOption("smn_thirdperson", "0");
	gThirdDistance = MakeOption("smn_thirdperson_distance", "90");
	gThirdSide = MakeOption("smn_thirdperson_side", "18");
	gThirdHeight = MakeOption("smn_thirdperson_height", "4");

	gFree = MakeOption("smn_freecam", "0", false);
	gPhoto = MakeOption("smn_photo", "0", false);
	gFreeSpeed = MakeOption("smn_freecam_speed", "250");

	gFov = MakeOption("smn_fov", "90");
	gWeaponFov = MakeOption("smn_weapon_fov", "90");
	gGunX = MakeOption("smn_weapon_x", "0");
	gGunY = MakeOption("smn_weapon_y", "0");
	gGunZ = MakeOption("smn_weapon_z", "0");
	gHideGun = MakeOption("smn_hide_weapon", "0");

	gHideHud = MakeOption("smn_hide_hud", "0");
	gNoGrain = MakeOption("smn_no_film_grain", "0");
	gNoDistortion = MakeOption("smn_no_distortion", "0");
	gNoBob = MakeOption("smn_no_head_bob", "0");
	gNoDamage = MakeOption("smn_no_damage_overlay", "0");

	gCross = MakeOption("smn_crosshair", "0");
	gCrossSize = MakeOption("smn_crosshair_size", "7");
	gCrossGap = MakeOption("smn_crosshair_gap", "4");
	gCrossWidth = MakeOption("smn_crosshair_width", "2");
	gCrossRed = MakeOption("smn_crosshair_red", "255");
	gCrossGreen = MakeOption("smn_crosshair_green", "255");
	gCrossBlue = MakeOption("smn_crosshair_blue", "255");
	gCrossAlpha = MakeOption("smn_crosshair_opacity", "85");
	gCrossEdge = MakeOption("smn_crosshair_edge", "1");
}

bool Camera::Install()
{
	U::Memory::WritePointer(&P::EntityInterface->pfnSetupVisibility, hkSetupVisibility);

	const Fixes::Module server(M::GetModLib()), client(M::GetClient());
	const bool ok = server.Hook(0x119C00, hkScreenFade, &orgScreenFade);
	return client.Hook(0x71DF0, hkDrawBlur, &orgDrawBlur) && ok;
}
