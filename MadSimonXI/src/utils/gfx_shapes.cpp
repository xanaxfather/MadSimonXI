#include "gfx_internal.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#include "picture/picture.hpp"
#include "utils/rendering.hpp"

using namespace U::Gfx;

//
// Round corners. One quarter is made as a small texture for each size, so the
// edges are as smooth as letters. The middle is made of plain rectangles.
//

enum Corner_t { CORNER_FULL, CORNER_RING, CORNER_SHADOW };

static const Texture_t &GetCorner(Corner_t kind, int radius)
{
	static std::map<int, Texture_t> s_corners;

	auto [it, is_new] = s_corners.try_emplace(radius * 4 + kind);
	if (is_new)
	{
		const float line = max(1.0f, roundf(Scale()));
		std::vector<BYTE> pixels(radius * radius);
		for (int y = 0; y < radius; y++)
		{
			for (int x = 0; x < radius; x++)
			{
				// The middle of the circle is at the top left.
				const float far_away = sqrtf((x + 0.5f) * (x + 0.5f) + (y + 0.5f) * (y + 0.5f));
				float a = std::clamp(radius - far_away + 0.5f, 0.0f, 1.0f);
				if (kind == CORNER_RING)
					a = min(a, std::clamp(far_away - (radius - line) + 0.5f, 0.0f, 1.0f));
				else if (kind == CORNER_SHADOW)
				{
					a = std::clamp(1.0f - far_away / radius, 0.0f, 1.0f);
					a *= a * (3.0f - 2.0f * a);
				}
				pixels[y * radius + x] = static_cast<BYTE>(a * 255.0f + 0.5f);
			}
		}
		Upload(it->second, radius, radius, pixels.data(), GL_ALPHA);
	}
	return it->second;
}

struct Box_t
{
	float x0, y0, x1, y1;

	Box_t(float x, float y, float w, float h) : x0(ToPixels(x)), y0(ToPixels(y)), x1(ToPixels(x + w)), y1(ToPixels(y + h)) {}
	int Radius(float r) const { return static_cast<int>(std::clamp(min(ToPixels(r), floorf(min(x1 - x0, y1 - y0) / 2.0f)), 1.0f, 256.0f)); }
};

static void Fill(float x0, float y0, float x1, float y1)
{
	if (x1 <= x0 || y1 <= y0)
		return;
	gl.Begin(GL_QUADS);
	gl.Vertex2f(x0, y0);
	gl.Vertex2f(x1, y0);
	gl.Vertex2f(x1, y1);
	gl.Vertex2f(x0, y1);
	gl.End();
}

static void Corners(const Texture_t &tex, const Box_t &b, float r)
{
	DrawTexture(tex, b.x0, b.y0, r, r, 1, 1, 0, 0);
	DrawTexture(tex, b.x1 - r, b.y0, r, r, 0, 1, 1, 0);
	DrawTexture(tex, b.x0, b.y1 - r, r, r, 1, 0, 0, 1);
	DrawTexture(tex, b.x1 - r, b.y1 - r, r, r, 0, 0, 1, 1);
}

void U::Gfx::RoundRect(float x, float y, float w, float h, float radius, const Color &c, float a)
{
	const Box_t b(x, y, w, h);
	const int r = b.Radius(radius);
	SetColor(c, a);
	Corners(GetCorner(CORNER_FULL, r), b, static_cast<float>(r));
	Fill(b.x0 + r, b.y0, b.x1 - r, b.y0 + r);
	Fill(b.x0, b.y0 + r, b.x1, b.y1 - r);
	Fill(b.x0 + r, b.y1 - r, b.x1 - r, b.y1);
}

void U::Gfx::RoundOutline(float x, float y, float w, float h, float radius, const Color &c, float a)
{
	const Box_t b(x, y, w, h);
	const int r = b.Radius(radius);
	const float line = max(1.0f, roundf(Scale()));
	SetColor(c, a);
	Corners(GetCorner(CORNER_RING, r), b, static_cast<float>(r));
	Fill(b.x0 + r, b.y0, b.x1 - r, b.y0 + line);
	Fill(b.x0 + r, b.y1 - line, b.x1 - r, b.y1);
	Fill(b.x0, b.y0 + r, b.x0 + line, b.y1 - r);
	Fill(b.x1 - line, b.y0 + r, b.x1, b.y1 - r);
}

void U::Gfx::Shadow(float x, float y, float w, float h, float size, float a)
{
	const Box_t b(x - size * 0.6f, y - size * 0.6f, w + size * 1.2f, h + size * 1.2f);
	const int s = b.Radius(size);
	const float r = static_cast<float>(s), edge = 0.5f / s;
	const auto &tex = GetCorner(CORNER_SHADOW, s);

	SetColor(Black, a);
	Corners(tex, b, r);
	DrawTexture(tex, b.x0 + r, b.y0, b.x1 - b.x0 - 2 * r, r, edge, 1, edge, 0);
	DrawTexture(tex, b.x0 + r, b.y1 - r, b.x1 - b.x0 - 2 * r, r, edge, 0, edge, 1);
	DrawTexture(tex, b.x0, b.y0 + r, r, b.y1 - b.y0 - 2 * r, 1, edge, 0, edge);
	DrawTexture(tex, b.x1 - r, b.y0 + r, r, b.y1 - b.y0 - 2 * r, 0, edge, 1, edge);
	Fill(b.x0 + r, b.y0 + r, b.x1 - r, b.y1 - r);
}

// The outline of a box with round corners, each point with its place in a texture
template<typename Place_t>
static void RoundShape(const Box_t &b, float radius, Place_t place)
{
	constexpr int Steps = 10;
	const float r = static_cast<float>(b.Radius(radius));
	gl.Begin(GL_POLYGON);
	for (int corner = 0; corner < 4; corner++)
	{
		const float cx = corner == 0 || corner == 3 ? b.x0 + r : b.x1 - r, cy = corner < 2 ? b.y0 + r : b.y1 - r;
		for (int i = 0; i <= Steps; i++)
		{
			const float angle = (corner + 2 + static_cast<float>(i) / Steps) * 1.5707963f;
			const float x = cx + cosf(angle) * r, y = cy + sinf(angle) * r;
			place(x, y);
			gl.Vertex2f(x, y);
		}
	}
	gl.End();
}

bool U::Gfx::RoundPicture(const std::string &path, float x, float y, float w, float h, float radius, float a)
{
	const auto &tex = FindPicture(path);
	if (!tex.id)
		return false;

	// Fills the box, what is too much at two sides is cut off.
	const Box_t b(x, y, w, h);
	const float bw = b.x1 - b.x0, bh = b.y1 - b.y0, shape = (bw / bh) / (static_cast<float>(tex.w) / tex.h);
	const float u = min(shape, 1.0f), v = min(1.0f / shape, 1.0f);

	SetColor(Color(255, 255, 255), a);
	gl.Enable(GL_TEXTURE_2D);
	gl.BindTexture(GL_TEXTURE_2D, tex.id);
	RoundShape(b, radius, [&](float px, float py) { gl.TexCoord2f(0.5f + ((px - b.x0) / bw - 0.5f) * u, 0.5f + ((py - b.y0) / bh - 0.5f) * v); });
	gl.Disable(GL_TEXTURE_2D);
	return true;
}

bool U::Gfx::FitPicture(const std::string &path, float x, float y, float w, float h, const Color &c, float a)
{
	const auto &tex = FindPicture(path);
	if (!tex.id)
		return false;
	const float scale = min(w / tex.w, h / tex.h), pw = tex.w * scale, ph = tex.h * scale;
	SetColor(c, a);
	DrawTexture(tex, ToPixels(x + (w - pw) / 2), ToPixels(y + (h - ph) / 2), ToPixels(pw), ToPixels(ph));
	return true;
}

void U::Gfx::Glass(float x, float y, float w, float h, float radius, const Color &c, float a)
{
	const Box_t b(x, y, w, h);
	const float sw = static_cast<float>(U::Draw::ScreenWidth()), sh = static_cast<float>(U::Draw::ScreenHeight());

	// Without shaders it is a plain dark window.
	const bool is_blurred = Picture::MakeFrost();
	if (is_blurred)
	{
		SetColor(Color(255, 255, 255), 1.0f);
		gl.Enable(GL_TEXTURE_2D);
		Picture::BindFrost();
		RoundShape(b, radius, [&](float px, float py) { gl.TexCoord2f(px / sw, 1.0f - py / sh); });
		gl.Disable(GL_TEXTURE_2D);
	}
	RoundRect(x, y, w, h, radius, c, is_blurred ? a : 0.96f);
}
