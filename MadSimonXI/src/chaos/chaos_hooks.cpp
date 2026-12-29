#include "chaos_internal.hpp"

#include <algorithm>

using namespace Chaos;

// Hooks

void Chaos::OnCalcRefdef(ref_params_t *params)
{
	gViewEntity = params->viewentity;
	gCamera = Vector(params->vieworg[0], params->vieworg[1], params->vieworg[2]);

	Fx::Before3D();

	if (!gIsPlaying)
		return;

	const Frame_t &f = gFrame;

	if (f.thirdperson && f.placed)
	{
		for (int i = 0; i < 3; i++)
			params->vieworg[i] = f.place[i];
		params->viewangles[0] = f.look_pitch;
		params->viewangles[1] = f.look_yaw;
		params->viewangles[2] = 0.0f;
	}
	else if (f.thirdperson)
	{
		Vector angles(params->cl_viewangles[0] * 0.6f + f.tilt, params->cl_viewangles[1] + f.orbit, 0.0f);
		Vector forward;
		G::Engine.pfnAngleVectors(angles, forward, nullptr, nullptr);

		const Vector eyes(params->vieworg[0], params->vieworg[1], params->vieworg[2]);
		const Vector end = Trace(eyes, eyes - forward * f.distance) + forward * 6.0f;

		for (int i = 0; i < 3; i++)
		{
			params->vieworg[i] = end[i];
			params->viewangles[i] = angles[i];
		}
	}

	params->viewangles[0] += f.pitch;
	params->viewangles[1] += f.yaw;
	params->viewangles[2] += f.roll;

	Vector shift = f.shift;
	shift.z += f.height;
	float hands_up = -f.gun_down;

	if (shift.Length() > 0.1f)
	{
		// Never through a wall.
		const Vector from(params->vieworg[0], params->vieworg[1], params->vieworg[2]);
		const Vector dir = shift.Normalize();
		const Vector to = f.through_walls ? from + shift : Trace(from, from + shift + dir * 4.0f) - dir * 4.0f;

		for (int i = 0; i < 3; i++)
			params->vieworg[i] = to[i];

		// Smaller, taller or up to the knees in sand, the hands come along. They stayed where
		// they were and were gone.
		if (f.height != 0.0f && !f.thirdperson && !f.hands_stay)
			hands_up += to.z - from.z;
	}

	// The hands with the gun
	if (hands_up != 0.0f || f.gun_roll != 0.0f)
	{
		if (auto hands = G::Engine.GetViewModel())
		{
			hands->origin.z += hands_up;
			hands->angles.z += f.gun_roll;
			hands->curstate.origin = hands->latched.prevorigin = hands->origin;
			hands->curstate.angles = hands->latched.prevangles = hands->angles;
		}

		// The left one of two weapons
		const auto client = reinterpret_cast<BYTE *>(M::GetClient().Handle);
		if (*reinterpret_cast<const int *>(client + 0x5458B0) == 3)
		{
			auto &left = *reinterpret_cast<cl_entity_t *>(client + 0x550348);
			left.origin.z += hands_up;
			left.angles.z -= f.gun_roll;
			left.curstate.origin = left.origin;
			left.curstate.angles = left.angles;
		}
	}
}

bool Chaos::OnUpdateClientData(client_data_t *data)
{
	if (!gIsPlaying || gFrame.fov <= 0.0f)
		return false;

	data->fov = gFrame.fov;
	return true;
}

bool Chaos::HidesHud()
{
	return gIsPlaying && gFrame.hide_hud;
}

bool Chaos::IsThirdPerson()
{
	return gIsPlaying && gFrame.thirdperson;
}

static Vector gAnglesBefore;

void Chaos::BeforeCreateMove()
{
	G::Engine.GetViewAngles(gAnglesBefore);
}

// The part that the bots share with the player, see events.hpp

bool Chaos::IsSteering()
{
	const Frame_t &f = gFrame;
	return gIsPlaying && (f.swap_move || f.force_move || f.forward_scale != 1.0f || f.side_scale != 1.0f || f.add_forward != 0.0f || f.add_side != 0.0f
		|| f.press || f.release || f.add_yaw != 0.0f || f.add_pitch != 0.0f);
}

void Chaos::Steer(float &forward, float &side, int &buttons)
{
	const Frame_t &f = gFrame;
	if (f.swap_move)
		std::swap(forward, side);

	forward *= f.forward_scale;
	side *= f.side_scale;

	if (f.force_move)
		forward = side = 0.0f;

	forward = std::clamp(forward + f.add_forward, -900.0f, 900.0f);
	side = std::clamp(side + f.add_side, -900.0f, 900.0f);

	buttons |= f.press;
	buttons &= ~f.release;
}

void Chaos::Turn(Vector &view)
{
	view.x = std::clamp(view.x + gFrame.add_pitch, -88.0f, 88.0f);
	view.y = remainderf(view.y + gFrame.add_yaw, 360.0f);
}

void Chaos::AfterCreateMove(float frametime, usercmd_t *cmd)
{
	if (!gIsPlaying)
		return;

	const Frame_t &f = gFrame;

	// Aiming

	if (f.yaw_scale != 1.0f || f.pitch_scale != 1.0f || f.add_yaw != 0.0f || f.add_pitch != 0.0f)
	{
		Vector angles;
		G::Engine.GetViewAngles(angles);

		const float pitch = angles.x - gAnglesBefore.x;
		const float yaw = remainderf(angles.y - gAnglesBefore.y, 360.0f);

		angles.x = std::clamp(gAnglesBefore.x + pitch * f.pitch_scale + f.add_pitch, -88.0f, 88.0f);
		// Kept in one turn: spinning for long would otherwise lose precision.
		angles.y = remainderf(gAnglesBefore.y + yaw * f.yaw_scale + f.add_yaw, 360.0f);

		G::Engine.SetViewAngles(angles);
		cmd->viewangles = angles;
	}

	// Movement

	int buttons = cmd->buttons;
	Steer(cmd->forwardmove, cmd->sidemove, buttons);
	cmd->buttons = static_cast<unsigned short>(buttons);
}

void Chaos::DrawWorld()
{
	if (gIsPlaying)
	{
		DrawWeather();
		DrawShapes();
	}
	Fx::After3D();
}

void Chaos::BeforeHandPass()
{
	Fx::KeepDepth();
}

void Chaos::DrawPost()
{
	// Simon can be gone since the update, when the game breaks off in between
	if (!Me())
		gIsPlaying = false;

	if (!gIsPlaying)
	{
		gFrame = {};
		ForgetLights();
	}

	Fx::Draw();
}
