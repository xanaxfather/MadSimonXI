#pragma once

#include <string>

#include <Windows.h>
#include <d2d1.h>

// Drawing with the graphics card. All sizes are the ones of a window of 1120 x 640.
namespace Draw
{
	enum Weight { NORMAL, BOLD, HEADING }; // The last one is Arial, as in the game

	struct Text_t
	{
		float size = 14.0f;
		Weight weight = NORMAL;
		unsigned color = 0xFFFFFFFF; // Alpha, red, green, blue
		float width = 900.0f;
		float line = 0.0f; // Height of a line, 0 for the one of the font
		bool is_centered = false, is_right = false;
		bool is_exact = false; // The ink of the first letter begins at x, not the room around it
		bool is_smeared = false; // Sideways, as the game does it with its headings
		bool is_one_line = false;
	};

	extern bool Create();
	extern void Resize(int width, int height);

	// Begin is false when nothing can be drawn now.
	extern bool Begin(HWND window, float scale);
	extern void End();
	extern bool SavePicture(const std::wstring &path, int width, int height, void (*paint)());
	extern bool IsHardware();

	extern void Fade(float alpha); // For all that follows
	extern void Move(float scale, float x, float y, float dx, float dy); // Around a point. 1, 0, 0, 0, 0 ends it

	extern void Fill(const D2D1_RECT_F &rect, unsigned color);
	extern void Frame(const D2D1_RECT_F &rect, unsigned color, float width = 1.0f);
	extern void Shade(const D2D1_RECT_F &rect, D2D1_POINT_2F from, D2D1_POINT_2F to, std::initializer_list<D2D1_GRADIENT_STOP> stops);
	extern void Arrow(float x, float y, unsigned color); // Up, for the lists that open upwards
	extern void Grain(const D2D1_RECT_F &rect);

	// Fills the rect and cuts off what is too much. Zoom 1 shows all that fits.
	extern bool Picture(const std::wstring &path, const D2D1_RECT_F &rect, float alpha = 1.0f, float zoom = 1.0f, float dx = 0.0f, float dy = 0.0f);
	// The logo of the game. Its first letter begins at x.
	extern bool Logo(float x, float y, float width);

	extern D2D1_SIZE_F Measure(const std::wstring &text, const Text_t &how);
	extern D2D1_SIZE_F Text(const std::wstring &text, float x, float y, const Text_t &how);
}
