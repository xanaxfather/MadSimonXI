#include "gfx_internal.hpp"

#include <algorithm>
#include <chrono>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "file_utils.hpp"

using namespace U::Gfx;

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

	// All letters, one byte per pixel. Only Text needs them, and they are big.
	std::vector<BYTE> pixels;
	int atlas_w, atlas_h;
	Texture_t atlas;

	int size;
	float scale;
	std::future<std::vector<BYTE>> letters; // Being drawn by another thread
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

	void Clear()
	{
		GdiFlush();
		if (_bits)
			memset(_bits, 0, w * h * 4);
	}

	// Nothing is there if the game has run out of memory.
	BYTE Get(int x, int y) const { return _bits ? _bits[(y * w + x) * 4 + 1] : 0; }
	HDC GetDC() const { return _dc; }
};

// The fonts of PlainText have their face above the size, and that is in pixels
constexpr int FaceShift = 16;

// Only for this program, nothing is installed. Without the files it is the font of Windows.
static bool HasCardFonts()
{
	static const bool s_has = [] {
		int found = 0;
		for (const char *file : { "PublicSans-Regular.ttf", "PublicSans-SemiBold.ttf", "IBMPlexMono-Regular.ttf" })
			found += AddFontResourceExA(U::File::InMod(std::string("madsimon/fonts/") + file).c_str(), FR_PRIVATE, nullptr) > 0;
		return found == 3;
	}();
	return s_has;
}

static std::unique_ptr<Font_t> MakeFont(int size, float scale)
{
	auto font = std::make_unique<Font_t>();
	font->size = size;
	font->scale = scale;

	const int face = size >> FaceShift;
	const int px = face ? size & ((1 << FaceShift) - 1) : static_cast<int>(roundf(size * scale));
	static const char *const c_names[] = { "Arial", "Segoe UI", "Segoe UI Semibold", "Segoe UI Light", "Lucida Console", "Trebuchet MS",
		"Public Sans", "Public Sans SemiBold", "IBM Plex Mono" };
	const char *name = face < U::Gfx::FACE_CARD || HasCardFonts() ? c_names[face] : face == U::Gfx::FACE_CARD_BOLD ? "Segoe UI Semibold" : "Segoe UI";

	font->handle = CreateFontA(-px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, ANSI_CHARSET, OUT_TT_PRECIS,
		CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, name);

	font->baseline = static_cast<int>(roundf(px * 0.905f));
	font->cell_w = px * 3 / 2 + 2;
	font->cell_h = px * 5 / 4 + 2;
	font->atlas_w = font->cell_w * AtlasColumns;
	font->atlas_h = font->cell_h * ((CharCount + AtlasColumns - 1) / AtlasColumns);

	const HDC dc = CreateCompatibleDC(nullptr);
	const auto before = SelectObject(dc, font->handle);
	GetCharABCWidthsA(dc, FirstChar, 255, font->widths);
	if (TEXTMETRICA metric; face && GetTextMetricsA(dc, &metric))
	{
		font->baseline = metric.tmAscent;
		font->cell_h = metric.tmHeight + 2;
		font->atlas_h = font->cell_h * ((CharCount + AtlasColumns - 1) / AtlasColumns);
	}
	SelectObject(dc, before);
	DeleteDC(dc);

	return font;
}

//
// This takes about 25 milliseconds, and a menu needs many sizes at once. It can
// run on any thread, as it does not touch OpenGL.
//
static void DrawLetters(Font_t &font)
{
	// One row at a time, a bitmap for all of them may not fit into the memory.
	Canvas canvas(font.atlas_w, font.cell_h, font.handle);
	font.pixels.resize(font.atlas_w * font.atlas_h);

	for (int first = 0; first < CharCount; first += AtlasColumns)
	{
		canvas.Clear();

		for (int i = first; i < min(first + AtlasColumns, CharCount); i++)
		{
			const char c = static_cast<char>(FirstChar + i);

			// Some letters start to the left of their origin.
			canvas.Write(font.cell_w * (i - first) + 1 - min(font.widths[i].abcA, 0), font.baseline, &c, 1);
		}

		GdiFlush();

		BYTE *out = &font.pixels[first / AtlasColumns * font.cell_h * font.atlas_w];
		for (int y = 0; y < canvas.h; y++)
			for (int x = 0; x < canvas.w; x++)
				*out++ = canvas.Get(x, y);
	}
}

static std::map<int, std::unique_ptr<Font_t>> gFonts;
static std::map<int, std::future<std::unique_ptr<Font_t>>> gComing;

void U::Gfx::PrepareFonts(std::initializer_list<int> sizes)
{
	std::vector<std::pair<int, std::promise<std::unique_ptr<Font_t>>>> work;

	for (int size : sizes)
	{
		if (gFonts.count(size) || gComing.count(size))
			continue;

		work.emplace_back(size, std::promise<std::unique_ptr<Font_t>>());
		gComing[size] = work.back().second.get_future();
	}

	if (work.empty())
		return;

	// Nobody waits for the thread itself, so leaving the game cannot get stuck on it.
	std::thread([work = std::move(work), scale = Scale()]() mutable
		{
			for (auto &&[size, promise] : work)
			{
				auto font = MakeFont(size, scale);
				DrawLetters(*font);
				promise.set_value(std::move(font));
			}
		}).detach();
}

bool U::Gfx::AreFontsReady()
{
	return std::all_of(gComing.begin(), gComing.end(),
		[](auto &&coming) { return coming.second.wait_for(std::chrono::seconds(0)) == std::future_status::ready; });
}

static Font_t &GetFont(int size)
{
	auto &&font = gFonts[size];
	if (font)
		return *font;

	if (auto coming = gComing.extract(size))
		font = coming.mapped().get();
	else
		font = MakeFont(size, Scale());

	return *font;
}

// Big letters that grow and shrink would need a new font for every picture, so
// they are scaled down from one of these.
static int DrawnSize(int size)
{
	for (int big : { 64, 100, 150 })
	{
		if (size > 48 && size <= big)
			return big;
	}

	return size > 150 ? 200 : size;
}

// False if there is nothing to draw with yet. All letters of a big font take up to 70 ms,
// and the game stood still for that when a window or a hint was the first with its size.
static bool UploadAtlas(Font_t &font)
{
	if (font.pixels.empty())
	{
		if (!font.letters.valid())
		{
			std::promise<std::vector<BYTE>> promise;
			font.letters = promise.get_future();
			std::thread([promise = std::move(promise), size = font.size, scale = font.scale]() mutable
				{
					const auto own = MakeFont(size, scale);
					DrawLetters(*own);
					DeleteObject(own->handle);
					promise.set_value(std::move(own->pixels));
				}).detach();
			return false;
		}
		if (font.letters.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
			return false;
		font.pixels = font.letters.get();
	}

	Upload(font.atlas, font.atlas_w, font.atlas_h, font.pixels.data(), GL_ALPHA);
	std::vector<BYTE>().swap(font.pixels);
	return true;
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

static void DrawGlyphs(Font_t &font, float x, float y, const char *text, float scale)
{
	if (!font.atlas.id && !UploadAtlas(font))
		return;

	const float tw = static_cast<float>(font.atlas.w), th = static_cast<float>(font.atlas.h);
	const float w = font.cell_w * scale, h = font.cell_h * scale;
	const float cell_u = font.cell_w / tw, cell_v = font.cell_h / th;

	gl.Enable(GL_TEXTURE_2D);
	gl.BindTexture(GL_TEXTURE_2D, font.atlas.id);
	gl.Begin(GL_QUADS);

	for (; *text; text++)
	{
		const int i = GetCharIndex(*text);
		auto &&abc = font.widths[i];

		const float left = x + (min(abc.abcA, 0) - 1) * scale;
		const float u = cell_u * (i % AtlasColumns), v = cell_v * (i / AtlasColumns);

		gl.TexCoord2f(u, v); gl.Vertex2f(left, y);
		gl.TexCoord2f(u + cell_u, v); gl.Vertex2f(left + w, y);
		gl.TexCoord2f(u + cell_u, v + cell_v); gl.Vertex2f(left + w, y + h);
		gl.TexCoord2f(u, v + cell_v); gl.Vertex2f(left, y + h);

		x += (abc.abcA + static_cast<int>(abc.abcB) + abc.abcC) * scale;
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

// White letters and their smear, 4 bytes for each pixel from the top down
static std::vector<BYTE> DrawSmear(const Font_t &font, const char *text, int pad, int radius, float strength, int &w, int &h)
{
	Canvas canvas(GetPixelWidth(font, text) + pad * 2, font.cell_h, font.handle);
	canvas.Write(pad, font.baseline, text, static_cast<int>(strlen(text)));

	w = canvas.w;
	h = canvas.h;

	std::vector<float> sharp(w * h);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			sharp[y * w + x] = canvas.Get(x, y) / 255.0f;

	std::vector<float> blur = sharp;
	BlurRows(blur, w, h, radius);
	BlurRows(blur, w, h, radius);

	std::vector<BYTE> rgba(sharp.size() * 4);
	for (size_t i = 0; i < sharp.size(); i++)
	{
		const float rest = 1.0f - sharp[i];
		const BYTE light = static_cast<BYTE>((sharp[i] + rest * 0.8f) * 255.0f);

		rgba[i * 4 + 0] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = light;
		rgba[i * 4 + 3] = static_cast<BYTE>((sharp[i] + rest * min(0.85f, blur[i] * strength)) * 255.0f);
	}

	return rgba;
}

std::vector<BYTE> U::Gfx::DrawSmearedText(const char *text, int size, int &w, int &h)
{
	const auto font = MakeFont(size, 1.0f);
	const int radius = static_cast<int>(roundf(size * 0.55f));

	return DrawSmear(*font, text, radius + 2, radius, 0.9f, w, h);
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

	// Small letters would drown in a strong one.
	int w, h;
	const auto rgba = DrawSmear(font, text, smear.pad, radius, size >= 20 ? 1.15f : 0.6f, w, h);

	Upload(smear.tex, w, h, rgba.data());
	return smear;
}

void U::Gfx::PrepareSmear(const char *text, int size)
{
	GetSmear(text, DrawnSize(size));
}

float U::Gfx::TextWidth(const char *text, int size)
{
	const int drawn = DrawnSize(size);
	return GetPixelWidth(GetFont(drawn), text) * size / (drawn * Scale());
}

void U::Gfx::Text(float x, float y, const char *text, int size, const Color &c)
{
	// All letters of a bigger font would take tens of megabytes.
	const int drawn = min(DrawnSize(size), 64);
	const float scale = static_cast<float>(size) / drawn;
	auto &&font = GetFont(drawn);

	SetColor(Black, 0.8f);
	DrawGlyphs(font, ToPixels(x) + 1.0f, ToPixels(y) + 1.0f, text, scale);

	SetColor(c, 1.0f);
	DrawGlyphs(font, ToPixels(x), ToPixels(y), text, scale);
}

// Real pixels, but never a bigger font than this: all of its letters are kept
static int PlainSize(int pixels) { return min(pixels, 72); }

void U::Gfx::PreparePlain(std::initializer_list<std::pair<int, int>> fonts)
{
	for (auto &&[pixels, face] : fonts)
		PrepareFonts({ face << FaceShift | PlainSize(pixels) });
}

float U::Gfx::PlainWidth(const char *text, int pixels, Face_t face)
{
	const int drawn = PlainSize(pixels);
	return GetPixelWidth(GetFont(face << FaceShift | drawn), text) * static_cast<float>(pixels) / drawn / Scale();
}

void U::Gfx::PlainText(float x, float y, const char *text, int pixels, const Color &c, Face_t face)
{
	const int drawn = PlainSize(pixels);
	SetColor(c, 1.0f);
	DrawGlyphs(GetFont(face << FaceShift | drawn), ToPixels(x), ToPixels(y), text, static_cast<float>(pixels) / drawn);
}

void U::Gfx::SmearText(float x, float y, const char *text, int size, const Color &c)
{
	const int drawn = DrawnSize(size);
	const float scale = static_cast<float>(size) / drawn;
	auto &&smear = GetSmear(text, drawn);

	SetColor(c, 1.0f);
	DrawTexture(smear.tex, ToPixels(x) - smear.pad * scale, ToPixels(y), smear.tex.w * scale, smear.tex.h * scale);
}
