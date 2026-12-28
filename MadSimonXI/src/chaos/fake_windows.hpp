#pragma once

#include "events.hpp"

#include "utils/gfx.hpp"

#include <string>
#include <vector>

//
// What a broken game and a broken Windows look like, for the events that only pretend. The
// windows have the letters, the icons, the mouse pointer and the size of the real ones on
// this PC. All of it is only drawn: nothing is opened, changed or written. See fake_windows.cpp
//
namespace Chaos::Fake
{
	using U::Gfx::Face_t;

	// All sizes of Windows are in its own pixels. This is one of them in the 720 of ours.
	extern float Px();

	extern void Label(float x, float y, const char *text, int pixels, const Color &color, Face_t face = U::Gfx::FACE_SYSTEM);
	extern float LabelWidth(const char *text, int pixels, Face_t face = U::Gfx::FACE_SYSTEM);
	extern void Middle(float y, const char *text, int pixels, const Color &color, Face_t face = U::Gfx::FACE_SYSTEM);
	extern void Round(float x, float y, float w, float h, float radius, const Color &color, float alpha = 1.0f);

	enum Icon_t
	{
		ICON_ERROR, ICON_WARNING, ICON_INFO, ICON_BIN, ICON_FOLDER, ICON_PC, ICON_SHIELD, ICON_GAME, ICON_POINTER, ICON_HAND,
		ICON_BUSY, // And its other pictures after it
		ICON_BUSY_LAST = ICON_BUSY + 17,
		ICON_COUNT,
	};
	extern void Icon(Icon_t icon, float x, float y, float size);
	extern void Pointer(float x, float y, bool is_busy = false);
	extern void Spinner(float x, float y, float radius, float t, float dot); // The dots of a starting Windows

	extern const char *Exe();                  // "cof.exe"
	extern std::string Path(const char *file); // In the folder of the game
	extern bool IsNewWindows();                // With a black screen in place of the blue one
	extern bool IsLight();                     // Its colors
	extern const char *Driver();               // Of this graphics card
	extern std::string Clock(bool is_date);
	extern bool Wallpaper(); // Of the desktop. 'false' while it is loading and if there is none
	extern void LoadWallpaper();
	extern std::vector<std::string> Slots(); // The saved games as the game lists them

	// A window with an icon, some lines and buttons. Gives back where the buttons are.
	struct Box_t { Vector buttons[3]; float x, y, w, h; };
	extern Box_t Message(const char *title, Icon_t icon, const std::vector<std::string> &lines, const std::vector<const char *> &buttons, int hot = -1, float width = 0.0f, float dx = 0.0f, float dy = 0.0f);
	extern void Toast(const Run_t &r, float start, float end, Icon_t icon, const char *app, const char *title, const char *text);

	extern void WindowsSound(const char *name); // "Windows Error"
	extern void Hang(float seconds);            // The game really stands still, as in a real hitch

	extern Vector Glide(const Vector &from, const Vector &to, float part); // As a hand moves the mouse
}
