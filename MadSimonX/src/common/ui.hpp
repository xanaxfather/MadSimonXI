#pragma once

#include "core/global.hpp"

#include <string>

//
// What our screens have in common: a pointer, sounds, and fading in and out.
//
namespace Ui
{
	// One of our screens has the keyboard and the mouse.
	extern bool IsOpen();

	// The real cursor is held in the middle of the window by the game, ours is
	// moved by raw input instead. Measured in the units of U::Gfx.
	struct Pointer_t
	{
		float x = 0.0f, y = 0.0f;
		bool moved = false, clicked = false, held = false; // Since the last picture

		bool IsOver(float x, float y, float w, float h) const;
	};

	extern Pointer_t Pointer;

	enum Handled_t
	{
		NOT_HANDLED, // It is up to the screen
		PASS_ON,     // Seen, the game needs it as well
		SWALLOW,
	};

	// For the window messages of a screen that is open.
	extern Handled_t ProcessMouse(HWND hwnd, UINT msg, LPARAM lParam);

	// Takes the keyboard from the player, who may be holding some keys.
	extern void OnOpen();

	class Fade
	{
		float _opacity = 0.0f;
		float _last = 0.0f;

		static constexpr float Time = 0.14f;

	public:
		// The seconds are for closing, where the screen may have to be gone at once.
		float Update(bool is_open, float close_time = Time);
	};

	extern void Run(const std::string &command);
	extern void PlaySound(const char *name); // The inventory has fitting ones

	// Moves the list so that the row can be seen.
	extern int ScrollTo(int row, int scroll, int visible);

	//
	// The wheel and the bar on the right side of a list. The wheel moves the list and not the
	// selection, which stays below the pointer.
	//
	class Scroller
	{
		int _wheel = 0; // What is left of a step, some wheels send less than a whole one
		bool _is_dragging = false;
		float _grip = 0.0f;

		float Track() const { return visible * row_height; }
		float Thumb(int count) const;
		bool IsOnBar() const;

	public:
		float x, y, width; // Where the frame of the list is
		int visible;
		float row_height;

		Scroller(float x, float y, float width, int visible, float row_height) : x(x), y(y), width(width), visible(visible), row_height(row_height) {}

		void Reset();
		void OnWheel(WPARAM wParam, int count, int &row, int &scroll);
		bool Drag(bool is_open, int count, int &row, int &scroll); // Says if the bar has the mouse
		void Draw(int count, int scroll, const Color &accent) const;
	};
}
