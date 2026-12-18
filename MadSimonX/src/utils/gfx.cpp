#include "gfx.hpp"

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

static const Color Black(0, 0, 0);
static const Color Edge(150, 146, 138);

static bool gIsReady;
static float gOpacity = 1.0f;

// Textures

//
// The engine hands out texture names by itself, without glGenTextures, so the
// driver would give us names that the engine is going to overwrite. These are
// far above of anything it can reach.
//
constexpr GLuint FirstTexture = 0x4D530000;

struct Texture_t
{
	GLuint id = 0;
	int w = 0, h = 0;
};

static void Upload(Texture_t &tex, int w, int h, const void *rgba)
{
	static GLuint s_next = FirstTexture;

	if (!tex.id)
		tex.id = s_next++;

	tex.w = w;
	tex.h = h;

	gl.BindTexture(GL_TEXTURE_2D, tex.id);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F); // GL_CLAMP_TO_EDGE
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
	gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
}

static void SetColor(const Color &c, float a)
{
	gl.Color4ub(c.r, c.g, c.b, static_cast<BYTE>(std::clamp(a * gOpacity, 0.0f, 1.0f) * 255.0f));
}

// In real pixels.
static void DrawTexture(const Texture_t &tex, float x, float y, float w, float h, float u0 = 0.0f, float v0 = 0.0f, float u1 = 1.0f, float v1 = 1.0f)
{
	gl.Enable(GL_TEXTURE_2D);
	gl.BindTexture(GL_TEXTURE_2D, tex.id);

	gl.Begin(GL_QUADS);
	gl.TexCoord2f(u0, v0); gl.Vertex2f(x, y);
	gl.TexCoord2f(u1, v0); gl.Vertex2f(x + w, y);
	gl.TexCoord2f(u1, v1); gl.Vertex2f(x + w, y + h);
	gl.TexCoord2f(u0, v1); gl.Vertex2f(x, y + h);
	gl.End();

	gl.Disable(GL_TEXTURE_2D);
}

// Reads a part of an uncompressed 24 or 32 bit TGA, which is what the game uses.
// The whole image is read if the width is 0.
static bool LoadArt(Texture_t &tex, const char *name, int left = 0, int top = 0, int w = 0, int h = 0)
{
	const std::string path = std::string(G::Engine.pfnGetGameDirectory()) + "\\gfx\\vgui\\" + name;

	FILE *f = fopen(path.c_str(), "rb");
	if (!f)
		return false;

	BYTE header[18];
	std::vector<BYTE> data;
	bool ok = fread(header, sizeof(header), 1, f) == 1;

	const int full_w = header[12] | header[13] << 8;
	const int full_h = header[14] | header[15] << 8;
	const int bytes = header[16] / 8;

	if (!w)
	{
		w = full_w;
		h = full_h;
	}

	ok = ok && header[2] == 2 && (bytes == 3 || bytes == 4) && left + w <= full_w && top + h <= full_h;

	if (ok)
	{
		data.resize(full_w * full_h * bytes);
		ok = fseek(f, header[0], SEEK_CUR) == 0 && fread(data.data(), data.size(), 1, f) == 1;
	}

	fclose(f);

	if (!ok)
		return false;

	const bool top_down = (header[17] & 0x20) != 0;
	std::vector<BYTE> rgba(w * h * 4);

	for (int y = 0; y < h; y++)
	{
		const int row = top_down ? top + y : full_h - 1 - (top + y);

		for (int x = 0; x < w; x++)
		{
			const BYTE *src = &data[(row * full_w + left + x) * bytes];
			BYTE *dst = &rgba[(y * w + x) * 4];

			dst[0] = src[2];
			dst[1] = src[1];
			dst[2] = src[0];
			dst[3] = bytes == 4 ? src[3] : 255;
		}
	}

	Upload(tex, w, h, rgba.data());
	return true;
}

static Texture_t gPanelArt, gHintArt;
static Texture_t gMedkitSlot, gMedkitPreview;

// Fonts

constexpr int FirstChar = 32;
constexpr int CharCount = 256 - FirstChar;
constexpr int AtlasColumns = 16;

struct Font_t
{
	HFONT handle;
	int cell_w, cell_h;
	int baseline;
	ABC widths[CharCount];
	Texture_t atlas;
};

// Draws text with GDI and gives back its coverage, one byte per pixel.
class Canvas
{
	HDC _dc = CreateCompatibleDC(nullptr);
	HBITMAP _bitmap;
	BYTE *_bits = nullptr;

public:
	const int w, h;

	Canvas(int w, int h, HFONT font) : w(w), h(h)
	{
		BITMAPINFO info{};
		info.bmiHeader = { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB };

		_bitmap = CreateDIBSection(_dc, &info, DIB_RGB_COLORS, reinterpret_cast<void **>(&_bits), nullptr, 0);

		SelectObject(_dc, _bitmap);
		SelectObject(_dc, font);
		SetTextColor(_dc, RGB(255, 255, 255));
		SetBkMode(_dc, TRANSPARENT);
		SetTextAlign(_dc, TA_LEFT | TA_BASELINE);
	}

	~Canvas()
	{
		DeleteDC(_dc);
		DeleteObject(_bitmap);
	}

	void Write(int x, int y, const char *text, int length) { TextOutA(_dc, x, y, text, length); }
	BYTE Get(int x, int y) const { return _bits[(y * w + x) * 4 + 1]; }
	HDC GetDC() const { return _dc; }
};

static Font_t &GetFont(int size)
{
	static std::map<int, Font_t> s_fonts;

	auto [it, is_new] = s_fonts.try_emplace(size);
	auto &&font = it->second;

	if (!is_new)
		return font;

	const int px = static_cast<int>(roundf(size * Scale()));

	font.handle = CreateFontA(-px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, ANSI_CHARSET, OUT_TT_PRECIS,
		CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, "Arial");

	font.baseline = static_cast<int>(roundf(px * 0.905f));
	font.cell_w = px * 3 / 2 + 2;
	font.cell_h = px * 5 / 4 + 2;

	const int rows = (CharCount + AtlasColumns - 1) / AtlasColumns;
	Canvas canvas(font.cell_w * AtlasColumns, font.cell_h * rows, font.handle);

	GetCharABCWidthsA(canvas.GetDC(), FirstChar, 255, font.widths);

	for (int i = 0; i < CharCount; i++)
	{
		const char c = static_cast<char>(FirstChar + i);

		// Some letters start to the left of their origin.
		canvas.Write(font.cell_w * (i % AtlasColumns) + 1 - min(font.widths[i].abcA, 0),
			font.cell_h * (i / AtlasColumns) + font.baseline, &c, 1);
	}

	std::vector<BYTE> rgba(canvas.w * canvas.h * 4, 255);
	for (int y = 0; y < canvas.h; y++)
		for (int x = 0; x < canvas.w; x++)
			rgba[(y * canvas.w + x) * 4 + 3] = canvas.Get(x, y);

	Upload(font.atlas, canvas.w, canvas.h, rgba.data());
	return font;
}

static int GetCharIndex(char c)
{
	const int code = static_cast<BYTE>(c);
	return (code >= FirstChar ? code : '?') - FirstChar;
}

static int GetPixelWidth(const Font_t &font, const char *text)
{
	int width = 0;
	for (; *text; text++)
	{
		auto &&abc = font.widths[GetCharIndex(*text)];
		width += abc.abcA + static_cast<int>(abc.abcB) + abc.abcC;
	}

	return width;
}

static void DrawGlyphs(const Font_t &font, float x, float y, const char *text)
{
	const float tw = static_cast<float>(font.atlas.w), th = static_cast<float>(font.atlas.h);
	const float w = static_cast<float>(font.cell_w), h = static_cast<float>(font.cell_h);

	gl.Enable(GL_TEXTURE_2D);
	gl.BindTexture(GL_TEXTURE_2D, font.atlas.id);
	gl.Begin(GL_QUADS);

	for (; *text; text++)
	{
		const int i = GetCharIndex(*text);
		auto &&abc = font.widths[i];

		const float left = x - 1.0f + min(abc.abcA, 0);
		const float u = font.cell_w * (i % AtlasColumns) / tw, v = font.cell_h * (i / AtlasColumns) / th;

		gl.TexCoord2f(u, v); gl.Vertex2f(left, y);
		gl.TexCoord2f(u + w / tw, v); gl.Vertex2f(left + w, y);
		gl.TexCoord2f(u + w / tw, v + h / th); gl.Vertex2f(left + w, y + h);
		gl.TexCoord2f(u, v + h / th); gl.Vertex2f(left, y + h);

		x += abc.abcA + static_cast<int>(abc.abcB) + abc.abcC;
	}

	gl.End();
	gl.Disable(GL_TEXTURE_2D);
}

// Smeared text

struct Smear_t
{
	std::string text;
	int size = 0;
	int pad = 0;
	Texture_t tex;
};

static void BlurRows(std::vector<float> &data, int w, int h, int radius)
{
	std::vector<float> row(w);

	for (int y = 0; y < h; y++)
	{
		float *line = &data[y * w];
		std::copy(line, line + w, row.begin());

		float sum = 0.0f;
		for (int x = -radius; x < w; x++)
		{
			if (x + radius < w) sum += row[x + radius];
			if (x - radius - 1 >= 0) sum -= row[x - radius - 1];
			if (x >= 0) line[x] = sum / (2 * radius + 1);
		}
	}
}

static const Smear_t &GetSmear(const char *text, int size)
{
	// Only headings and the highlighted row are smeared, so few are needed at once.
	static Smear_t s_cache[48];
	static int s_oldest = 0;

	for (auto &&smear : s_cache)
	{
		if (smear.size == size && smear.text == text)
			return smear;
	}

	auto &&smear = s_cache[s_oldest];
	s_oldest = (s_oldest + 1) % ARRAYSIZE(s_cache);

	auto &&font = GetFont(size);
	const int radius = static_cast<int>(roundf(size * Scale() * 0.55f));

	smear.text = text;
	smear.size = size;
	smear.pad = radius * 2 + 2;

	Canvas canvas(GetPixelWidth(font, text) + smear.pad * 2, font.cell_h, font.handle);
	canvas.Write(smear.pad, font.baseline, text, static_cast<int>(smear.text.size()));

	std::vector<float> sharp(canvas.w * canvas.h);
	for (int y = 0; y < canvas.h; y++)
		for (int x = 0; x < canvas.w; x++)
			sharp[y * canvas.w + x] = canvas.Get(x, y) / 255.0f;

	std::vector<float> blur = sharp;
	BlurRows(blur, canvas.w, canvas.h, radius);
	BlurRows(blur, canvas.w, canvas.h, radius);

	// Small letters would drown in a strong one.
	const float strength = size >= 20 ? 1.15f : 0.6f;

	std::vector<BYTE> rgba(sharp.size() * 4);
	for (size_t i = 0; i < sharp.size(); i++)
	{
		const float rest = 1.0f - sharp[i];
		const BYTE light = static_cast<BYTE>((sharp[i] + rest * 0.8f) * 255.0f);

		rgba[i * 4 + 0] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = light;
		rgba[i * 4 + 3] = static_cast<BYTE>((sharp[i] + rest * min(0.85f, blur[i] * strength)) * 255.0f);
	}

	Upload(smear.tex, canvas.w, canvas.h, rgba.data());
	return smear;
}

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
		LoadArt(gPanelArt, "640_inventory_three.tga", 10, 180, 356, 153);
		LoadArt(gHintArt, "640_hint_bar.tga");
		LoadArt(gMedkitSlot, "weapons/medkit/640_medkit_slot.tga");
		LoadArt(gMedkitPreview, "weapons/medkit/640_medkit_check.tga");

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

static float ToPixels(float v)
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

void U::Gfx::MedkitArt(float x, float y, float height, bool preview)
{
	const auto &art = preview ? gMedkitPreview : gMedkitSlot;
	if (art.id)
	{
		SetColor(White, 1.0f);
		DrawTexture(art, ToPixels(x), ToPixels(y), ToPixels(height * art.w / art.h), ToPixels(height));
	}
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

float U::Gfx::TextWidth(const char *text, int size)
{
	return GetPixelWidth(GetFont(size), text) / Scale();
}

void U::Gfx::Text(float x, float y, const char *text, int size, const Color &c)
{
	auto &&font = GetFont(size);

	SetColor(Black, 0.8f);
	DrawGlyphs(font, ToPixels(x) + 1.0f, ToPixels(y) + 1.0f, text);

	SetColor(c, 1.0f);
	DrawGlyphs(font, ToPixels(x), ToPixels(y), text);
}

void U::Gfx::SmearText(float x, float y, const char *text, int size, const Color &c)
{
	auto &&smear = GetSmear(text, size);

	SetColor(c, 1.0f);
	DrawTexture(smear.tex, ToPixels(x) - smear.pad, ToPixels(y), static_cast<float>(smear.tex.w), static_cast<float>(smear.tex.h));
}
