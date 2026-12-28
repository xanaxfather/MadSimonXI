#include "speed_internal.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

#include "common/settings.hpp"

using namespace Speed;

//
// The game loads the pictures of models in one size only. A tree far away takes a few points out
// of a big picture, always others: that flickers with every step, and the graphics card has to
// read all over its memory. So trees and other props get smaller versions of their pictures,
// as walls always had them.
//

static cvar_t *gSmooth;

struct Picture_t
{
	GLint filter; // What the game had set
	bool is_ours;
};
static std::unordered_map<GLuint, Picture_t> gPictures;
static bool gIsOn;

// A few milliseconds for each. Many at once are fine while a map starts, later they wait for each other.
static ULONGLONG gMapStart;
static bool gHasMadeOne;

static struct
{
	decltype(&::glGetTexImage) GetTexImage;
	decltype(&::glGetTexLevelParameteriv) GetTexLevelParameteriv;
	decltype(&::glGetTexParameteriv) GetTexParameteriv;
	decltype(&::glTexImage2D) TexImage2D;
	decltype(&::glTexParameteri) TexParameteri;
	decltype(&::glTexParameterf) TexParameterf;
	decltype(&::glBindTexture) BindTexture;
	decltype(&::glPushClientAttrib) PushClientAttrib;
	decltype(&::glPopClientAttrib) PopClientAttrib;
	decltype(&::glPixelStorei) PixelStorei;
	decltype(&::glIsTexture) IsTexture;
} more;

static bool HasMore()
{
	static int state;
	if (!state)
	{
		const auto lib = GetModuleHandleA("opengl32.dll");
		bool ok = true;
		const auto get = [&](auto &to, const char *name)
		{
			to = reinterpret_cast<std::decay_t<decltype(to)>>(GetProcAddress(lib, name));
			ok &= to != nullptr;
		};
#define GET(name) get(more.name, "gl" #name)
		GET(GetTexImage);
		GET(GetTexLevelParameteriv);
		GET(GetTexParameteriv);
		GET(TexImage2D);
		GET(TexParameteri);
		GET(TexParameterf);
		GET(BindTexture);
		GET(PushClientAttrib);
		GET(PopClientAttrib);
		GET(PixelStorei);
		GET(IsTexture);
#undef GET
		state = ok ? 1 : -1;
	}
	return state > 0;
}

struct Pixel_t { float color[3], alpha; };

// Half the size. What can't be seen does not give its color to the leaves around it.
static std::vector<Pixel_t> Halve(const std::vector<Pixel_t> &from, int w, int h, int to_w, int to_h)
{
	std::vector<Pixel_t> to(static_cast<size_t>(to_w) * to_h);
	for (int y = 0; y < to_h; y++)
	{
		const int y0 = min(y * 2, h - 1), y1 = min(y * 2 + 1, h - 1);
		for (int x = 0; x < to_w; x++)
		{
			const int x0 = min(x * 2, w - 1), x1 = min(x * 2 + 1, w - 1);
			const Pixel_t *all[] = { &from[y0 * w + x0], &from[y0 * w + x1], &from[y1 * w + x0], &from[y1 * w + x1] };
			auto &out = to[y * to_w + x];
			float weights = 0.0f;
			for (const auto *in : all)
			{
				const float weight = in->alpha + 0.001f;
				for (int k = 0; k < 3; k++)
					out.color[k] += in->color[k] * weight;
				weights += weight;
				out.alpha += in->alpha * 0.25f;
			}
			for (float &c : out.color)
				c /= weights;
		}
	}
	return to;
}

// The game only draws what is more than half there. The mean of a leaf and the air around it is
// less than that, and far trees would lose their leaves. So each size gets as much more as it
// needs for the same part of it to be drawn.
static float KeepLeaves(const std::vector<Pixel_t> &pixels, float wanted)
{
	std::vector<float> all;
	all.reserve(pixels.size());
	for (const auto &pixel : pixels)
		all.push_back(pixel.alpha);
	const size_t drawn = static_cast<size_t>(wanted * all.size() + 0.5f);
	if (!drawn || drawn >= all.size())
		return 1.0f;
	std::nth_element(all.begin(), all.begin() + (drawn - 1), all.end(), std::greater());
	return std::clamp(0.505f / max(all[drawn - 1], 0.05f), 1.0f, 8.0f);
}

static void SetFilter(const Picture_t &picture)
{
	more.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, gIsOn && picture.is_ours ? GL_LINEAR_MIPMAP_LINEAR : picture.filter);
}

static bool Shrink(bool has_holes)
{
	constexpr GLenum TEXTURE_MAX_LEVEL = 0x813D, TEXTURE_LOD_BIAS = 0x8501;

	GLint w = 0, h = 0, format = 0;
	more.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
	more.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
	more.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
	if (w < 16 || h < 16 || w > 2048 || h > 2048)
		return false;

	std::vector<BYTE> bytes(static_cast<size_t>(w) * h * 4);
	more.PushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
	for (const GLenum name : { GL_PACK_ROW_LENGTH, GL_PACK_SKIP_ROWS, GL_PACK_SKIP_PIXELS, GL_UNPACK_ROW_LENGTH, GL_UNPACK_SKIP_ROWS, GL_UNPACK_SKIP_PIXELS })
		more.PixelStorei(name, 0);
	more.PixelStorei(GL_PACK_ALIGNMENT, 1);
	more.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
	more.GetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data());

	std::vector<Pixel_t> pixels(static_cast<size_t>(w) * h);
	size_t drawn = 0;
	for (size_t i = 0; i < pixels.size(); i++)
	{
		const BYTE *in = &bytes[i * 4];
		pixels[i] = { { float(in[0]), float(in[1]), float(in[2]) }, in[3] / 255.0f };
		drawn += in[3] > 127;
	}
	const float wanted = static_cast<float>(drawn) / pixels.size();

	int level = 0;
	while (w > 1 || h > 1)
	{
		const int to_w = max(w / 2, 1), to_h = max(h / 2, 1);
		pixels = Halve(pixels, w, h, to_w, to_h);
		w = to_w;
		h = to_h;
		const float more_alpha = has_holes ? KeepLeaves(pixels, wanted) : 1.0f;
		bytes.resize(pixels.size() * 4);
		for (size_t i = 0; i < pixels.size(); i++)
		{
			for (int k = 0; k < 3; k++)
				bytes[i * 4 + k] = static_cast<BYTE>(std::clamp(pixels[i].color[k] + 0.5f, 0.0f, 255.0f));
			bytes[i * 4 + 3] = static_cast<BYTE>(std::clamp(pixels[i].alpha * more_alpha * 255.0f + 0.5f, 0.0f, 255.0f));
		}
		more.TexImage2D(GL_TEXTURE_2D, ++level, format, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data());
	}
	more.TexParameteri(GL_TEXTURE_2D, TEXTURE_MAX_LEVEL, level);
	more.TexParameterf(GL_TEXTURE_2D, TEXTURE_LOD_BIAS, -0.35f); // The game never was soft
	more.PopClientAttrib();
	return true;
}

// Before a frame, with the switch
void Speed::StartSmallPictures()
{
	gHasMadeOne = false;
	const bool wanted = gSmooth && gSmooth->value > 0.0f && gGpuModels && gGpuModels->value > 0.0f;
	if (wanted == gIsOn || !gl.GetIntegerv || !HasMore())
		return;
	gIsOn = wanted;
	GLint before = 0;
	gl.GetIntegerv(GL_TEXTURE_BINDING_2D, &before);
	for (const auto &[name, picture] : gPictures)
	{
		if (!picture.is_ours || !more.IsTexture(name))
			continue;
		more.BindTexture(GL_TEXTURE_2D, name);
		SetFilter(picture);
	}
	more.BindTexture(GL_TEXTURE_2D, before);
}

// The picture is bound, and a prop is about to be drawn with it
void Speed::UseSmallPicture(GLuint name, bool has_holes)
{
	if (!gIsOn || !name || gPictures.contains(name))
		return;
	if (gHasMadeOne && GetTickCount64() > gMapStart + 3000)
		return;

	Picture_t picture {};
	more.GetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &picture.filter);
	if (picture.filter == GL_LINEAR || picture.filter == GL_NEAREST)
		gHasMadeOne = picture.is_ours = picture.filter == GL_LINEAR && Shrink(has_holes);
	gPictures[name] = picture;
	if (picture.is_ours)
		SetFilter(picture);
}

// The game may give their names to other pictures
void Speed::ForgetSmallPictures()
{
	gPictures.clear();
	gMapStart = GetTickCount64();
}

void Speed::RegisterSmallPictures()
{
	gSmooth = Settings::Register("smn_smooth_distance", "1");
}
