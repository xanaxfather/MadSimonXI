#pragma once

#include "gfx.hpp"

// What the files of the drawing code share with each other.
namespace U::Gfx
{
	inline const Color Black(0, 0, 0);

	struct Texture_t
	{
		GLuint id = 0;
		int w = 0, h = 0;
	};

	// The format is GL_RGBA, or GL_ALPHA for one byte per pixel.
	extern void Upload(Texture_t &tex, int w, int h, const void *pixels, GLenum format = GL_RGBA, bool is_shrunk = false);

	// In real pixels.
	extern void DrawTexture(const Texture_t &tex, float x, float y, float w, float h, float u0 = 0.0f, float v0 = 0.0f, float u1 = 1.0f, float v1 = 1.0f);

	// Reads a part of an uncompressed 24 or 32 bit TGA, which is what the game uses.
	// The whole image is read if the width is 0.
	extern bool LoadArt(Texture_t &tex, const char *path, int left = 0, int top = 0, int w = 0, int h = 0);

	// A picture by its file, without an id if there is none
	extern const Texture_t &FindPicture(const std::string &path);

	extern void SetColor(const Color &c, float a);
	extern float ToPixels(float v);
}
