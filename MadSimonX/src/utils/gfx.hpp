#pragma once

#include <type_traits>

#include <Windows.h>
#include <gl/GL.h>

#include "core/global.hpp"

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
	extern void MedkitArt(float x, float y, float height, bool preview);
	extern void Cursor(float x, float y);

	extern float TextWidth(const char *text, int size);
	extern void Text(float x, float y, const char *text, int size, const Color &c);
	extern void SmearText(float x, float y, const char *text, int size, const Color &c);
}
