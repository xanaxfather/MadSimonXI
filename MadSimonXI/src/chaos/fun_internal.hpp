#pragma once

#include "events.hpp"

#include "utils/gfx.hpp"

#include <algorithm>

// Drawing and input helpers of the silly events, events_fun.cpp and events_party.cpp.

namespace Chaos::Fun
{
	using namespace U::Gfx;

	inline float Clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

	inline void Centered(const char *text, float y, int size, const Color &color, bool smear = false)
	{
		const float x = (Width() - TextWidth(text, size)) / 2.0f;
		smear ? SmearText(x, y, text, size, color) : Text(x, y, text, size, color);
	}

	// The same number for the same input, to pick things in the drawing functions.
	inline unsigned Hash(int a, int b = 0) { return (static_cast<unsigned>(a) * 2654435761u) ^ (static_cast<unsigned>(b) * 40503u + 0x9E37u); }

	// Buttons that went down since the last frame. Only one event of a kind runs at once.
	inline int Pressed(int &previous)
	{
		const int now = Me()->v.button;
		const int down = now & ~previous;
		previous = now;
		return down;
	}

	inline void Freeze()
	{
		gFrame.forward_scale = gFrame.side_scale = 0.0f;
		gFrame.yaw_scale = gFrame.pitch_scale = 0.0f;
	}

	inline void Button(float x, float y, float w, const char *text, bool hot)
	{
		Rect(x, y, w, 28.0f, hot ? Color(205, 225, 247) : Color(225, 225, 225), 1.0f);
		Outline(x, y, w, 28.0f, hot ? Color(0, 120, 215) : Color(170, 170, 170), 1.0f);
		Text(x + (w - TextWidth(text, 14)) / 2.0f, y + 6.0f, text, 14, Color(20, 20, 20));
	}

	inline void SystemWindow(float x, float y, float w, float h, const char *title)
	{
		Rect(x, y, w, h, Color(240, 240, 240), 1.0f);
		Rect(x, y, w, 30.0f, Color(255, 255, 255), 1.0f);
		Outline(x, y, w, h, Color(110, 110, 110), 1.0f);
		Text(x + 12.0f, y + 7.0f, title, 14, Color(20, 20, 20));
		Text(x + w - 22.0f, y + 6.0f, "x", 15, Color(60, 60, 60));
	}

	// A point that moves smoothly from one place to the next
	inline float Toward(float from, float to, float part)
	{
		part = Clamp01(part);
		part = part * part * (3.0f - 2.0f * part);
		return from + (to - from) * part;
	}

	inline float Triangle(float t, float period)
	{
		const float u = fmodf(t / period, 2.0f);
		return u > 1.0f ? 2.0f - u : u;
	}

}
