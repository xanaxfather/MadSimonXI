#include "picture_file.hpp"

#include <algorithm>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <vector>

#include <Windows.h>
#include <wincodec.h>

#include "utils/text_utils.hpp"

namespace
{
	struct Header_t
	{
		int type = 0, width = 0, height = 0, bits = 0, skip = 0;
		bool is_upside_down = false, is_mirrored = false; // Compared to a normal picture
	};

	struct Picture_t
	{
		UINT width = 0, height = 0;
		std::vector<BYTE> pixels; // Blue, green, red and one that is not used
	};

	constexpr int c_header = 18;

	bool IsTga(const std::string &path) { return U::Text::Lower(path).ends_with(".tga"); }

	bool ReadHeader(const std::string &path, Header_t &header)
	{
		std::ifstream file(path, std::ios::binary);
		BYTE bytes[c_header];
		if (!file.read(reinterpret_cast<char *>(bytes), sizeof(bytes)))
			return false;

		header.type = bytes[2];
		header.width = bytes[12] | bytes[13] << 8;
		header.height = bytes[14] | bytes[15] << 8;
		header.bits = bytes[16];
		header.skip = c_header + bytes[0] + (bytes[1] ? (bytes[5] | bytes[6] << 8) * ((bytes[7] + 7) / 8) : 0);
		header.is_upside_down = !(bytes[17] & 0x20);
		header.is_mirrored = (bytes[17] & 0x10) != 0;
		return header.width && header.height;
	}

	// Colors or shades of grey, plain or with repeated pixels put together
	bool IsKnown(const Header_t &header)
	{
		const bool is_color = header.type == 2 || header.type == 10, is_grey = header.type == 3 || header.type == 11;
		return (is_color && (header.bits == 24 || header.bits == 32)) || (is_grey && header.bits == 8);
	}

	bool ReadTga(const std::string &path, Picture_t &picture)
	{
		Header_t header;
		if (!ReadHeader(path, header) || !IsKnown(header) || header.width > 8192 || header.height > 8192)
			return false;

		std::ifstream file(path, std::ios::binary);
		const std::vector<BYTE> data { std::istreambuf_iterator<char>(file), {} };
		const size_t size = header.bits / 8, count = static_cast<size_t>(header.width) * header.height;

		picture.width = header.width;
		picture.height = header.height;
		picture.pixels.resize(count * 4);

		size_t at = header.skip, i = 0;
		const auto put = [&](size_t from)
		{
			const size_t x = header.is_mirrored ? header.width - 1 - i % header.width : i % header.width;
			const size_t y = header.is_upside_down ? header.height - 1 - i / header.width : i / header.width;
			BYTE *to = &picture.pixels[(y * header.width + x) * 4];
			for (int k = 0; k < 3; k++)
				to[k] = data[from + (size >= 3 ? k : 0)];
			i++;
		};

		while (i < count)
		{
			if (header.type < 9)
			{
				if (at + size > data.size())
					return false;
				put(at);
				at += size;
				continue;
			}

			if (at >= data.size())
				return false;
			const BYTE packet = data[at++];
			const bool repeats = (packet & 0x80) != 0;
			for (int left = (packet & 0x7F) + 1; left-- > 0 && i < count;)
			{
				if (at + size > data.size())
					return false;
				put(at);
				if (!repeats || !left)
					at += size;
			}
		}
		return true;
	}

	// Windows knows PNG, JPG, BMP and more. It is only there while this object is.
	class Imaging
	{
	public:
		Imaging()
			: mIsStarted(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
		{
			CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
		}

		~Imaging()
		{
			if (factory)
				factory->Release();
			if (mIsStarted)
				CoUninitialize();
		}

		Imaging(const Imaging &) = delete;
		Imaging &operator=(const Imaging &) = delete;

		// The first picture of the file. Belongs to the caller.
		IWICBitmapFrameDecode *Open(const std::string &path) const
		{
			wchar_t wide[MAX_PATH * 2] = L"";
			MultiByteToWideChar(CP_ACP, 0, path.c_str(), -1, wide, static_cast<int>(std::size(wide)));

			IWICBitmapDecoder *decoder = nullptr;
			IWICBitmapFrameDecode *frame = nullptr;
			if (factory && SUCCEEDED(factory->CreateDecoderFromFilename(wide, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)))
				decoder->GetFrame(0, &frame);
			if (decoder)
				decoder->Release();
			return frame;
		}

		IWICImagingFactory *factory = nullptr;

	private:
		const bool mIsStarted;
	};

	// The closest side that the game knows
	UINT SideFor(UINT size)
	{
		UINT side = 16;
		while (side < 512 && size * 2 >= side * 3)
			side *= 2;
		return side;
	}

	bool IsSide(int size) { return size >= 16 && size <= 512 && !(size & (size - 1)); }
}

bool U::PictureFile::IsPicture(const std::string &name)
{
	const auto small_name = Text::Lower(name);
	static const char *const c_types[] = { ".tga", ".png", ".jpg", ".jpeg", ".bmp", ".gif", ".tif", ".tiff", ".webp" };
	return std::any_of(std::begin(c_types), std::end(c_types), [&](const char *type) { return small_name.ends_with(type); });
}

bool U::PictureFile::IsReady(const std::string &path)
{
	Header_t header;
	return IsTga(path) && ReadHeader(path, header) && header.type == 2 && header.bits == 24 && !header.is_mirrored && IsSide(header.width) && IsSide(header.height);
}

std::string U::PictureFile::FindProblem(const std::string &path)
{
	if (GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES)
		return "The picture is not there.";

	if (IsTga(path))
	{
		Header_t header;
		return ReadHeader(path, header) && IsKnown(header) ? "" : "This TGA is damaged or of a rare kind. Save it as a PNG.";
	}

	const Imaging imaging;
	const auto frame = imaging.Open(path);
	if (!frame)
		return "Windows cannot read this picture. Save it as a PNG.";
	frame->Release();
	return {};
}

bool U::PictureFile::Convert(const std::string &from, const std::string &to)
{
	const Imaging imaging;
	if (!imaging.factory)
		return false;

	IWICBitmapSource *source = nullptr;
	Picture_t picture;
	if (IsTga(from))
	{
		IWICBitmap *bitmap = nullptr;
		if (ReadTga(from, picture))
			imaging.factory->CreateBitmapFromMemory(picture.width, picture.height, GUID_WICPixelFormat32bppBGR, picture.width * 4,
				static_cast<UINT>(picture.pixels.size()), picture.pixels.data(), &bitmap);
		source = bitmap;
	}
	else
		source = imaging.Open(from);

	IWICFormatConverter *converter = nullptr;
	IWICBitmapScaler *scaler = nullptr;
	UINT w = 0, h = 0;
	bool is_done = false;

	if (source && SUCCEEDED(source->GetSize(&w, &h)) && w && h
		&& SUCCEEDED(imaging.factory->CreateFormatConverter(&converter))
		&& SUCCEEDED(converter->Initialize(source, GUID_WICPixelFormat24bppBGR, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))
		&& SUCCEEDED(imaging.factory->CreateBitmapScaler(&scaler)))
	{
		w = SideFor(w);
		h = SideFor(h);
		std::vector<BYTE> pixels(w * h * 3);
		if (SUCCEEDED(scaler->Initialize(converter, w, h, WICBitmapInterpolationModeFant)) && SUCCEEDED(scaler->CopyPixels(nullptr, w * 3, static_cast<UINT>(pixels.size()), pixels.data())))
		{
			// From the bottom to the top, like the ones of the game.
			BYTE header[c_header] = {};
			header[2] = 2;
			header[12] = static_cast<BYTE>(w); header[13] = static_cast<BYTE>(w >> 8);
			header[14] = static_cast<BYTE>(h); header[15] = static_cast<BYTE>(h >> 8);
			header[16] = 24;

			std::ofstream file(to, std::ios::binary);
			file.write(reinterpret_cast<const char *>(header), sizeof(header));
			for (UINT y = h; y-- > 0;)
				file.write(reinterpret_cast<const char *>(&pixels[y * w * 3]), w * 3);
			file.flush();
			is_done = file.good();
		}
	}

	for (IUnknown *object : std::initializer_list<IUnknown *>{ scaler, converter, source })
		if (object)
			object->Release();
	return is_done;
}
