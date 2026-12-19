#include "gfx_internal.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

#include "utils/rendering.hpp"

using namespace U::Gfx;

GL_t U::Gfx::gl;

const Color U::Gfx::White(232, 230, 226);
const Color U::Gfx::Normal(198, 195, 190);
const Color U::Gfx::Dim(128, 125, 120);
const Color U::Gfx::Red(205, 14, 10);

static const Color Edge(150, 146, 138);

static bool gIsReady;
static float gOpacity = 1.0f;

static Texture_t gPanelArt, gHintArt;

// Interface

static bool LoadGL()
{
	auto lib = GetModuleHandleA("opengl32.dll");
	if (!lib)
		return false;

	bool ok = true;
	auto load = [&](auto &func, const char *name)
		{
			func = reinterpret_cast<std::remove_reference_t<decltype(func)>>(GetProcAddress(lib, name));
			ok = ok && func;
		};

	load(gl.PushAttrib, "glPushAttrib");
	load(gl.PopAttrib, "glPopAttrib");
	load(gl.MatrixMode, "glMatrixMode");
	load(gl.Enable, "glEnable");
	load(gl.Disable, "glDisable");
	load(gl.BlendFunc, "glBlendFunc");
	load(gl.DepthMask, "glDepthMask");
	load(gl.DepthFunc, "glDepthFunc");
	load(gl.LineWidth, "glLineWidth");
	load(gl.ShadeModel, "glShadeModel");
	load(gl.Color4ub, "glColor4ub");
	load(gl.Begin, "glBegin");
	load(gl.End, "glEnd");
	load(gl.Vertex2f, "glVertex2f");
	load(gl.Vertex3f, "glVertex3f");
	load(gl.Vertex3fv, "glVertex3fv");
	load(gl.TexCoord2f, "glTexCoord2f");
	load(gl.BindTexture, "glBindTexture");
	load(gl.TexImage2D, "glTexImage2D");
	load(gl.PixelStorei, "glPixelStorei");
	load(gl.TexParameteri, "glTexParameteri");
	load(gl.TexEnvi, "glTexEnvi");

	decltype(&::wglGetProcAddress) get_proc;
	load(get_proc, "wglGetProcAddress");

	if (ok)
		gl.ActiveTexture = reinterpret_cast<decltype(gl.ActiveTexture)>(get_proc("glActiveTextureARB"));

	return ok;
}

bool U::Gfx::Init()
{
	gIsReady = LoadGL();

	if (gIsReady)
	{
		gl.PushAttrib(GL_TEXTURE_BIT);

		// The empty part of the inventory's background.
		LoadArt(gPanelArt, "gfx/vgui/640_inventory_three.tga", 10, 180, 356, 153);
		LoadArt(gHintArt, "gfx/vgui/640_hint_bar.tga");

		gl.PopAttrib();
	}

	return gIsReady;
}

bool U::Gfx::IsReady()
{
	return gIsReady;
}

void U::Gfx::Begin()
{
	gl.PushAttrib(GL_ALL_ATTRIB_BITS);

	if (gl.ActiveTexture)
	{
		constexpr GLenum TEXTURE0 = 0x84C0;

		for (int i = 3; i >= 0; i--)
		{
			gl.ActiveTexture(TEXTURE0 + i);
			gl.Disable(GL_TEXTURE_2D);
		}
	}

	gl.Disable(GL_TEXTURE_2D);
	gl.Disable(GL_FOG);
	gl.Disable(GL_LIGHTING);
	gl.Disable(GL_CULL_FACE);
	gl.Disable(GL_ALPHA_TEST);
	gl.Disable(GL_DEPTH_TEST);
	gl.DepthMask(GL_FALSE);
	gl.ShadeModel(GL_SMOOTH); // The engine uses flat, which has no gradients
	gl.Enable(GL_BLEND);
	gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	gl.TexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
}

void U::Gfx::End()
{
	gl.PopAttrib();
}

float U::Gfx::Scale()
{
	return U::Draw::ScreenHeight() / Height;
}

float U::Gfx::Width()
{
	return U::Draw::ScreenWidth() / Scale();
}

void U::Gfx::SetOpacity(float opacity)
{
	gOpacity = opacity;
}

void U::Gfx::SetColor(const Color &c, float a)
{
	gl.Color4ub(c.r, c.g, c.b, static_cast<BYTE>(std::clamp(a * gOpacity, 0.0f, 1.0f) * 255.0f));
}

float U::Gfx::ToPixels(float v)
{
	return roundf(v * Scale());
}

static void DrawQuad(float x, float y, float w, float h, const Color &c, float left_alpha, float right_alpha)
{
	// Both edges are rounded, so neighbours never leave a gap.
	const float x0 = ToPixels(x), x1 = ToPixels(x + w), y0 = ToPixels(y), y1 = ToPixels(y + h);

	gl.Begin(GL_QUADS);
	SetColor(c, left_alpha);
	gl.Vertex2f(x0, y1);
	gl.Vertex2f(x0, y0);
	SetColor(c, right_alpha);
	gl.Vertex2f(x1, y0);
	gl.Vertex2f(x1, y1);
	gl.End();
}

void U::Gfx::Rect(float x, float y, float w, float h, const Color &c, float a)
{
	DrawQuad(x, y, w, h, c, a, a);
}

void U::Gfx::Fade(float x, float y, float w, float h, const Color &c, float a)
{
	DrawQuad(x, y, w, h, c, a, 0.0f);
}

void U::Gfx::FadeIn(float x, float y, float w, float h, const Color &c, float a)
{
	DrawQuad(x, y, w, h, c, 0.0f, a);
}

void U::Gfx::Outline(float x, float y, float w, float h, const Color &c, float a)
{
	const float t = max(1.0f, roundf(Scale())) / Scale();

	Rect(x, y, w, t, c, a);
	Rect(x, y + h - t, w, t, c, a);
	Rect(x, y + t, t, h - 2 * t, c, a);
	Rect(x + w - t, y + t, t, h - 2 * t, c, a);
}

void U::Gfx::Panel(float x, float y, float w, float h)
{
	for (float i = 3.0f; i > 0.0f; i--)
		Rect(x - i, y - i, w + 2 * i, h + 2 * i, Black, 0.16f);

	Rect(x, y, w, h, Color(22, 21, 19), 0.80f);

	if (gPanelArt.id)
	{
		const float iw = static_cast<float>(gPanelArt.w), ih = static_cast<float>(gPanelArt.h);

		SetColor(Color(255, 255, 255), 1.0f);

		// Every other copy is mirrored to hide the seams.
		for (int j = 0; j * ih < h; j++)
		{
			for (int i = 0; i * iw < w; i++)
			{
				const float part_w = min(iw, w - i * iw), part_h = min(ih, h - j * ih);
				const float u = part_w / iw, v = part_h / ih;

				const float x0 = ToPixels(x + i * iw), x1 = ToPixels(x + i * iw + part_w);
				const float y0 = ToPixels(y + j * ih), y1 = ToPixels(y + j * ih + part_h);

				DrawTexture(gPanelArt, x0, y0, x1 - x0, y1 - y0,
					(i & 1) ? 1.0f : 0.0f, (j & 1) ? 1.0f : 0.0f, (i & 1) ? 1.0f - u : u, (j & 1) ? 1.0f - v : v);
			}
		}
	}

	Outline(x, y, w, h, Edge, 0.42f);
}

void U::Gfx::Slot(float x, float y, float w, float h)
{
	Rect(x, y, w, h, Color(3, 3, 3), 0.62f);
	Outline(x, y, w, h, Edge, 0.38f);
}

void U::Gfx::HintBar(float x, float y, float w, float h)
{
	if (gHintArt.id)
	{
		SetColor(Color(255, 255, 255), 1.0f);
		DrawTexture(gHintArt, ToPixels(x), ToPixels(y), ToPixels(w), ToPixels(h));
	}

	Rect(x, y, w, h, Black, gHintArt.id ? 0.45f : 0.8f);
}

void U::Gfx::Cursor(float x, float y)
{
	static const float c_arrow[][2] = { {0, 0}, {0, 17}, {4, 13.2f}, {7, 20}, {9.6f, 18.9f}, {6.7f, 12.2f}, {12, 12} };

	// The head and the tail, as polygons have to be convex.
	static const int c_parts[][4] = { {0, 1, 2, 2}, {0, 2, 5, 6}, {2, 3, 4, 5} };

	auto vertex = [=](int i) { gl.Vertex2f((x + c_arrow[i][0]) * Scale(), (y + c_arrow[i][1]) * Scale()); };

	SetColor(Color(255, 255, 255), 1.0f);
	gl.Begin(GL_QUADS);
	for (auto &&part : c_parts)
		for (int i : part)
			vertex(i);
	gl.End();

	SetColor(Black, 1.0f);
	gl.LineWidth(max(1.0f, Scale()));
	gl.Begin(GL_LINE_LOOP);
	for (int i = 0; i < ARRAYSIZE(c_arrow); i++)
		vertex(i);
	gl.End();
}
