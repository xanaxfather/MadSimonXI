#pragma once

#include <initializer_list>
#include <memory>
#include <vector>
#include <string>

#include <Windows.h>
#include <gl/GL.h>

#include "core/global.hpp"

namespace OwnEntities { struct Own_t; }

//
// Drawing in the style of the game's own menus: Arial over its sideways motion
// blur, and panels made of the inventory's background.
//
// Coordinates are measured for a 720 pixels high screen and scaled to the real
// one.
//
namespace U::Gfx
{
	//
	// The game ships its own opengl32.dll, so the functions are taken from the
	// library that the engine has already loaded.
	//

	struct GL_t
	{
		decltype(&::glPushAttrib) PushAttrib;
		decltype(&::glPopAttrib) PopAttrib;
		decltype(&::glMatrixMode) MatrixMode;
		decltype(&::glEnable) Enable;
		decltype(&::glDisable) Disable;
		decltype(&::glBlendFunc) BlendFunc;
		decltype(&::glDepthMask) DepthMask;
		decltype(&::glDepthFunc) DepthFunc;
		decltype(&::glLineWidth) LineWidth;
		decltype(&::glShadeModel) ShadeModel;
		decltype(&::glColor4ub) Color4ub;
		decltype(&::glBegin) Begin;
		decltype(&::glEnd) End;
		decltype(&::glVertex2f) Vertex2f;
		decltype(&::glVertex3f) Vertex3f;
		decltype(&::glVertex3fv) Vertex3fv;
		decltype(&::glTexCoord2f) TexCoord2f;
		decltype(&::glBindTexture) BindTexture;
		decltype(&::glTexImage2D) TexImage2D;
		decltype(&::glPixelStorei) PixelStorei;
		decltype(&::glTexParameteri) TexParameteri;
		decltype(&::glTexEnvi) TexEnvi;

		void(APIENTRY *ActiveTexture)(GLenum); // Optional
	};

	extern GL_t gl;

	// Returns 'false' if OpenGL is not available, nothing is drawn then.
	extern bool Init();
	extern bool IsReady();

	// Saves the engine's state and turns off everything that gets in the way of
	// plain colored drawing. Must be paired with End().
	extern void Begin();
	extern void End();

	extern float Width();
	inline constexpr float Height = 720.0f;

	// Real pixels in one unit.
	extern float Scale();

	// Applies to everything that is drawn afterwards.
	extern void SetOpacity(float opacity);

	extern const Color White, Normal, Dim, Red;

	extern void Rect(float x, float y, float w, float h, const Color &c, float a);
	extern void Outline(float x, float y, float w, float h, const Color &c, float a);
	extern void Fade(float x, float y, float w, float h, const Color &c, float a); // Solid on the left, gone on the right
	extern void FadeIn(float x, float y, float w, float h, const Color &c, float a); // The other way round

	extern void Panel(float x, float y, float w, float h);
	extern void Slot(float x, float y, float w, float h);
	extern void HintBar(float x, float y, float w, float h);
	extern void Cursor(float x, float y);

	// With round corners, for the glass menu. See gfx_shapes.cpp
	extern void RoundRect(float x, float y, float w, float h, float radius, const Color &c, float a);
	extern void RoundOutline(float x, float y, float w, float h, float radius, const Color &c, float a);
	extern void Shadow(float x, float y, float w, float h, float size, float a);
	extern void Glass(float x, float y, float w, float h, float radius, const Color &c, float a); // What is behind it gets blurry
	extern bool RoundPicture(const std::string &path, float x, float y, float w, float h, float radius, float a = 1.0f); // Fills the box
	extern bool FitPicture(const std::string &path, float x, float y, float w, float h, const Color &c, float a = 1.0f); // All of it, in the middle

	// A TGA of the game, with its path from the folder "cryoffear". As wide as its
	// shape wants, nothing is drawn if it does not exist.
	extern void Picture(const std::string &path, float x, float y, float h);

	// Soft round puffs in the world that face the camera, for DrawTransparentTriangles.
	// Glowing ones add light, the others are smoke.
	struct Puff_t
	{
		float origin[3];
		float size;
		Color color;
		float alpha;
	};
	extern void Puffs(const std::vector<Puff_t> &puffs, const float right[3], const float up[3], bool is_glowing);

	bool Turntable(const std::string &path, float x, float y, float size, bool upright, int body,
		const std::shared_ptr<const OwnEntities::Own_t> &own);
	extern float PictureWidth(const std::string &path, float h);

	// Makes fonts in the background, so the first text does not stop the game.
	extern void PrepareFonts(std::initializer_list<int> sizes);
	extern void PreparePlain(std::initializer_list<std::pair<int, int>> fonts); // Real pixels and Face_t
	extern bool AreFontsReady();
	extern void PrepareSmear(const char *text, int size);

	extern float TextWidth(const char *text, int size);
	extern void Text(float x, float y, const char *text, int size, const Color &c);

	// Without a shadow, in the letters of Windows. The size is in real pixels.
	enum Face_t { FACE_GAME, FACE_SYSTEM, FACE_SYSTEM_BOLD, FACE_SYSTEM_LIGHT, FACE_CONSOLE, FACE_MENU,
		FACE_CARD, FACE_CARD_BOLD, FACE_CARD_CLOCK }; // Close to the ones of Discord, from madsimon/fonts
	extern float PlainWidth(const char *text, int pixels, Face_t face);
	extern void PlainText(float x, float y, const char *text, int pixels, const Color &c, Face_t face);

	extern void SmearText(float x, float y, const char *text, int size, const Color &c);

	// The same as a picture of its own, 4 bytes for each pixel from the top down. The
	// size is in pixels.
	extern std::vector<BYTE> DrawSmearedText(const char *text, int size, int &w, int &h);
}
