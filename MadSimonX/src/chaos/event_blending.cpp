#include "events.hpp"

#include <algorithm>

using namespace Chaos;

// Requests of several events

void Chaos::Blend(Frame_t &to, const Frame_t &f)
{
	// Camera

	to.roll += f.roll;
	to.yaw += f.yaw;
	to.pitch += f.pitch;
	to.height = std::clamp(to.height + f.height, -56.0f, 120.0f);
	to.shift = to.shift + f.shift;
	to.through_walls |= f.through_walls;

	if (f.thirdperson)
	{
		to.thirdperson = true;
		to.distance = f.distance;
		to.orbit = f.orbit;
		to.tilt = f.tilt;
	}

	if (f.placed)
	{
		to.placed = true;
		to.place = f.place;
		to.look_pitch = f.look_pitch;
		to.look_yaw = f.look_yaw;
	}

	if (f.fov > 0.0f)
		to.fov = to.fov > 0.0f ? std::clamp(to.fov * f.fov / 90.0f, 18.0f, 150.0f) : f.fov;

	to.gun_down = max(to.gun_down, f.gun_down);
	to.gun_roll += f.gun_roll;

	// Input

	to.forward_scale *= f.forward_scale;
	to.side_scale *= f.side_scale;
	to.swap_move ^= f.swap_move;
	to.add_forward += f.add_forward;
	to.add_side += f.add_side;
	to.force_move |= f.force_move;
	to.yaw_scale *= f.yaw_scale;
	to.pitch_scale *= f.pitch_scale;
	to.add_yaw += f.add_yaw;
	to.add_pitch += f.add_pitch;
	to.release |= f.release;
	to.press = (to.press | f.press) & ~to.release;

	if (f.timescale != 1.0f)
		to.timescale = to.timescale != 1.0f ? std::clamp(to.timescale * f.timescale, 0.1f, 2.2f) : f.timescale;

	// Lighting

	if (f.has_tint)
	{
		for (int i = 0; i < 3; i++)
		{
			to.mul[i] *= f.mul[i];
			to.add[i] = min(to.add[i] + f.add[i], 0.6f);
		}

		// Red light on green paint is black, but nobody could play like that.
		if (const float brightest = max(to.mul[0], max(to.mul[1], to.mul[2])); to.has_tint && brightest > 0.0f && brightest < 0.5f)
		{
			for (float &m : to.mul)
				m *= 0.5f / brightest;
		}

		to.has_tint = true;

		if (f.spot_r > 0.0f && (to.spot_r <= 0.0f || f.spot_r < to.spot_r))
		{
			to.spot_x = f.spot_x;
			to.spot_y = f.spot_y;
			to.spot_r = f.spot_r;
			to.spot_dark = f.spot_dark;
		}
	}

	to.gamma = std::clamp(to.gamma * f.gamma, 0.45f, 2.2f);
	to.saturation = std::clamp(to.saturation * f.saturation, 0.0f, 3.0f);
	to.ambient *= f.ambient;

	if (f.fog > 0.0f)
	{
		const bool is_first = to.fog <= 0.0f;
		to.fog = is_first ? f.fog : min(to.fog, f.fog);
		for (int i = 0; i < 3; i++)
			to.fog_color[i] = is_first ? f.fog_color[i] : (to.fog_color[i] + f.fog_color[i]) * 0.5f;
	}

	if (f.ring > 0.0f)
	{
		to.ring = f.ring;
		to.ring_width = f.ring_width;
		std::copy_n(f.ring_color, 3, to.ring_color);
	}

	to.wireframe |= f.wireframe;

	if (f.shader && to.shader_count < Frame_t::MaxShaders)
	{
		auto &&s = to.shaders[to.shader_count++];
		s.name = f.shader;
		s.strength = f.strength;
		std::copy_n(f.sp, 4, s.sp);
	}

	// Monsters

	if (f.has_models)
	{
		auto &&m = to.models;
		auto &&with = f.models;
		to.has_models = true;

		m.x = std::clamp(m.x * with.x, 0.05f, 6.0f);
		m.y = std::clamp(m.y * with.y, 0.05f, 6.0f);
		m.z = std::clamp(m.z * with.z, 0.05f, 6.0f);
		m.head = std::clamp(m.head * with.head, 0.1f, 7.0f);
		m.spin += with.spin;
		m.tip += with.tip;
		m.lift += with.lift;

		if (with.rendermode >= 0 || with.renderfx >= 0)
		{
			m.rendermode = with.rendermode;
			m.renderfx = with.renderfx;
			m.renderamt = with.renderamt;
			m.color = with.color;
		}

		m.hidden |= with.hidden;
		m.through_walls |= with.through_walls;
		if (with.model)
			m.model = with.model;
		if (with.anim)
			m.anim = with.anim;
	}

	// Other

	to.hide_hud |= f.hide_hud;

	to.sound_pitch = std::clamp(to.sound_pitch * f.sound_pitch, 0.4f, 2.2f);
	to.sound_wobble = max(to.sound_wobble, f.sound_wobble);
	if (f.sound_mode)
		to.sound_mode = f.sound_mode;

	auto &&mix = f.mix;
	if (mix.bits > 0.0f)
		to.mix.bits = to.mix.bits > 0.0f ? min(to.mix.bits, mix.bits) : mix.bits;
	to.mix.muffle = max(to.mix.muffle, mix.muffle);
	to.mix.radio = max(to.mix.radio, mix.radio);
	to.mix.ticks = max(to.mix.ticks, mix.ticks);
	if (mix.robot > 0.0f)
		to.mix.robot = mix.robot;
	if (mix.reverse > 0.0f)
		to.mix.reverse = mix.reverse;
	if (mix.around != 0.0f)
		to.mix.around = mix.around;
	if (mix.stuck)
		to.mix.stuck = mix.stuck;

	if (f.weather)
	{
		to.weather = f.weather;
		to.weather_strength = f.weather_strength;
	}
}

