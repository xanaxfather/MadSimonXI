#include "gfx_internal.hpp"
#include "pickup.hpp"
#include "rendering.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

#include <wincodec.h>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

using namespace U::Gfx;

//
// The engine hands out texture names by itself, without glGenTextures, so the
// driver would give us names that the engine is going to overwrite. These are
// far above of anything it can reach.
//
constexpr GLuint FirstTexture = 0x4D530000;

void U::Gfx::Upload(Texture_t &tex, int w, int h, const void *pixels, GLenum format)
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
	
	// The rows have no gaps between them. The engine expects the usual value again.
	gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
	gl.TexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, format, GL_UNSIGNED_BYTE, pixels);
	gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
}

void U::Gfx::DrawTexture(const Texture_t &tex, float x, float y, float w, float h, float u0, float v0, float u1, float v1)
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

bool U::Gfx::LoadArt(Texture_t &tex, const char *path, int left, int top, int w, int h)
{
	const std::string full_path = std::string(G::Engine.pfnGetGameDirectory()) + '\\' + path;

	FILE *f = fopen(full_path.c_str(), "rb");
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

// Windows reads every other format.
static void LoadPhoto(Texture_t &tex, const std::string &path)
{
	const std::string full = std::string(G::Engine.pfnGetGameDirectory()) + '\\' + path;
	const std::wstring name(full.begin(), full.end());

	const bool is_started = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));

	IWICImagingFactory *factory = nullptr;
	IWICBitmapDecoder *decoder = nullptr;
	IWICBitmapFrameDecode *frame = nullptr;
	IWICFormatConverter *converter = nullptr;
	UINT w = 0, h = 0;

	if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))
		&& SUCCEEDED(factory->CreateDecoderFromFilename(name.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder))
		&& SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(factory->CreateFormatConverter(&converter))
		&& SUCCEEDED(converter->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))
		&& SUCCEEDED(converter->GetSize(&w, &h)) && w > 0 && h > 0 && w <= 2048 && h <= 2048)
	{
		std::vector<BYTE> pixels(w * h * 4);
		if (SUCCEEDED(converter->CopyPixels(nullptr, w * 4, static_cast<UINT>(pixels.size()), pixels.data())))
			Upload(tex, w, h, pixels.data());
	}

	for (IUnknown *object : std::initializer_list<IUnknown *>{ converter, frame, decoder, factory })
		if (object)
			object->Release();
	if (is_started)
		CoUninitialize();
}

// Pictures by their file

// Read from the disk when one is drawn for the first time.
static const Texture_t &GetPicture(const std::string &path)
{
	static std::map<std::string, Texture_t> s_pictures;

	auto [it, is_new] = s_pictures.try_emplace(path);
	if (is_new && !path.empty())
	{
		if (path.size() > 4 && path.compare(path.size() - 4, 4, ".mdl") == 0)
		{
			int size = 0;
			auto bytes = G::Engine.COM_LoadFile(const_cast<char *>(path.c_str()), 5, &size);
			if (bytes)
			{
				std::vector<uint8_t> file;
				if (size > 0)
					file.assign(bytes, bytes + size);
				G::Engine.COM_FreeFile(bytes);
				const bool side = path == "models/ammo/clip.mdl" || path == "models/ammo/vp70_clip.mdl"
					|| path == "models/ammo/p345_clip.mdl" || path == "models/ammo/ammo_g43.mdl";
				const bool back = path == "models/ammo/ammo_m16.mdl" || path == "models/ammo/ammo_tmp.mdl";
				auto image = PickupPicture(file, side ? 2.02f : back ? 5.16f : 0.45f, 0.52f);
				if (image.w)
					Upload(it->second, image.w, image.h, image.pixels.data());
			}
		}
		else if (path.ends_with(".jpg"))
			LoadPhoto(it->second, path);
		else
			LoadArt(it->second, path.c_str());
	}

	return it->second;
}

static std::vector<uint8_t> LoadFile(const std::string &path)
{
	std::vector<uint8_t> data;
	int length = 0;
	if (auto bytes = G::Engine.COM_LoadFile(const_cast<char *>(path.c_str()), 5, &length))
	{
		if (length > 0 && length < 32 * 1024 * 1024)
			data.assign(bytes, bytes + length);
		G::Engine.COM_FreeFile(bytes);
	}
	return data;
}

// Some models have their pictures in a second file with a T at the end of its name.
// They are put behind the model, as if it had been one file.
static std::vector<uint8_t> LoadModel(const std::string &path)
{
	auto is_model = [](const std::vector<uint8_t> &file) { return file.size() >= sizeof(studiohdr_t) && !memcmp(file.data(), "IDST", 4); };

	auto data = LoadFile(path);
	if (!is_model(data))
		return {};
	if (reinterpret_cast<const studiohdr_t *>(data.data())->numtextures)
		return data;

	const auto other = LoadFile(path.substr(0, path.size() - 4) + "T.mdl");
	if (!is_model(other))
		return data;

	const auto from = *reinterpret_cast<const studiohdr_t *>(other.data());
	if (from.numtextures <= 0 || from.textureindex <= 0 || from.textureindex + size_t(from.numtextures) * sizeof(mstudiotexture_t) > other.size())
		return data;

	data.resize((data.size() + 3) & ~3u);
	const int start = static_cast<int>(data.size());
	data.insert(data.end(), other.begin(), other.end());

	auto header = reinterpret_cast<studiohdr_t *>(data.data());
	header->length = static_cast<int>(data.size());
	header->numtextures = from.numtextures;
	header->textureindex = start + from.textureindex;
	header->numskinref = from.numskinref;
	header->numskinfamilies = from.numskinfamilies;
	header->skinindex = start + from.skinindex;
	for (int i = 0; i < from.numtextures; i++)
		reinterpret_cast<mstudiotexture_t *>(data.data() + header->textureindex)[i].index += start;
	return data;
}

// Only keep the current selection and one reusable GL texture.
bool U::Gfx::Turntable(const std::string &path, float x, float y, float size, bool upright, int body)
{
	static std::string last;
	static int last_body;
	static std::vector<uint8_t> data;
	static std::shared_ptr<const Blood::Shape_t> shape;
	static Texture_t texture;
	static DWORD start, rendered;
	const auto now = GetTickCount();
	if (last != path || last_body != body)
	{
		last = path;
		last_body = body;
		start = now;
		rendered = 0;
		data = LoadModel(path);
		shape = Blood::ReadShape(data, "", body);
	}
	if (!shape) return false;
	if (!rendered || now - rendered >= 42)
	{
		const auto image = PickupPicture(data, .45f + (now - start)*.0008f, upright ? .09f : .41f, shape.get());
		if (!image.w) { shape.reset(); return false; }
		Upload(texture, image.w, image.h, image.pixels.data());
		rendered = now;
	}
	SetColor(White, 1);
	DrawTexture(texture, ToPixels(x), ToPixels(y), ToPixels(size), ToPixels(size));
	return true;
}

float U::Gfx::PictureWidth(const std::string &path, float h)
{
	auto &&tex = GetPicture(path);
	return tex.id ? h * tex.w / tex.h : 0.0f;
}

void U::Gfx::Picture(const std::string &path, float x, float y, float h)
{
	auto &&tex = GetPicture(path);
	if (!tex.id)
		return;

	SetColor(White, 1.0f);
	DrawTexture(tex, ToPixels(x), ToPixels(y), ToPixels(h * tex.w / tex.h), ToPixels(h));
}

// Puffs in the world

void U::Gfx::Puffs(const std::vector<Puff_t> &puffs, const float right[3], const float up[3], bool is_glowing)
{
	static Texture_t s_puff;

	if (!s_puff.id)
	{
		// Round, soft, and a little uneven like smoke
		constexpr int Size = 64;
		std::vector<BYTE> pixels(Size * Size * 4);
		for (int y = 0; y < Size; y++)
		{
			for (int x = 0; x < Size; x++)
			{
				const float dx = (x + 0.5f) / Size * 2.0f - 1.0f, dy = (y + 0.5f) / Size * 2.0f - 1.0f;
				const float d = sqrtf(dx * dx + dy * dy);
				const float noise = 0.85f + 0.15f * sinf(x * 0.9f + sinf(y * 0.7f) * 2.0f) * cosf(y * 0.8f - x * 0.3f);
				const float a = max(0.0f, 1.0f - d);
				auto p = &pixels[(y * Size + x) * 4];
				p[0] = p[1] = p[2] = 255;
				p[3] = static_cast<BYTE>(min(255.0f, a * a * noise * 255.0f));
			}
		}
		Upload(s_puff, Size, Size, pixels.data());
	}

	if (puffs.empty() || !s_puff.id)
		return;

	Begin();
	gl.Enable(GL_DEPTH_TEST);
	gl.DepthFunc(GL_LEQUAL);
	gl.DepthMask(GL_FALSE);
	gl.BlendFunc(GL_SRC_ALPHA, is_glowing ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
	gl.Enable(GL_TEXTURE_2D);
	gl.BindTexture(GL_TEXTURE_2D, s_puff.id);

	gl.Begin(GL_QUADS);
	for (auto &&puff : puffs)
	{
		const float h = puff.size * 0.5f;
		float corner[4][3];
		for (int i = 0; i < 3; i++)
		{
			corner[0][i] = puff.origin[i] - right[i] * h + up[i] * h;
			corner[1][i] = puff.origin[i] + right[i] * h + up[i] * h;
			corner[2][i] = puff.origin[i] + right[i] * h - up[i] * h;
			corner[3][i] = puff.origin[i] - right[i] * h - up[i] * h;
		}

		gl.Color4ub(puff.color.r, puff.color.g, puff.color.b, static_cast<BYTE>(std::clamp(puff.alpha, 0.0f, 1.0f) * 255.0f));
		gl.TexCoord2f(0, 0); gl.Vertex3f(corner[0][0], corner[0][1], corner[0][2]);
		gl.TexCoord2f(1, 0); gl.Vertex3f(corner[1][0], corner[1][1], corner[1][2]);
		gl.TexCoord2f(1, 1); gl.Vertex3f(corner[2][0], corner[2][1], corner[2][2]);
		gl.TexCoord2f(0, 1); gl.Vertex3f(corner[3][0], corner[3][1], corner[3][2]);
	}
	gl.End();

	gl.Disable(GL_TEXTURE_2D);
	End();
}

// The game covers the screen with tiles of 256 pixels and picks a random picture for
// each, so their borders show as patches. This is one field for the whole screen that
// moves to a random place each time.
void U::Gfx::Grain(int r, int g, int b)
{
	static Texture_t s_noise;
	static unsigned s_seed = 0xAC37035B;

	const auto next = []
	{
		s_seed ^= s_seed << 13;
		s_seed ^= s_seed >> 17;
		s_seed ^= s_seed << 5;
		return s_seed;
	};
	const auto extent = [](int pixels)
	{
		int size = 512;
		while (size < pixels && size < 4096)
			size *= 2;
		return size;
	};

	const int w = U::Draw::ScreenWidth(), h = U::Draw::ScreenHeight();
	const int width = extent(w), height = extent(h);

	Begin();
	if (!s_noise.id || s_noise.w != width || s_noise.h != height)
	{
		// The difference of two random numbers, as bright and as rough on average as
		// the sprite of the game
		std::vector<BYTE> pixels(width * height);
		for (auto &pixel : pixels)
		{
			const unsigned n = next();
			pixel = static_cast<BYTE>(abs(static_cast<int>(n & 255) - static_cast<int>((n >> 8) & 255)) * 19 / 256.0f + 0.5f);
		}
		Upload(s_noise, width, height, pixels.data(), GL_LUMINANCE);
		gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
	}

	const float u = static_cast<float>(next() % width) / width, v = static_cast<float>(next() % height) / height;
	gl.BlendFunc(GL_ONE, GL_ONE);
	gl.Color4ub(static_cast<BYTE>(r), static_cast<BYTE>(g), static_cast<BYTE>(b), 255);
	DrawTexture(s_noise, 0, 0, w, h, u, v, u + static_cast<float>(w) / width, v + static_cast<float>(h) / height);
	End();
}
