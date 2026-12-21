#include "speed_internal.hpp"

#include <array>
#include <vector>

//
// Two loops of the engine that take a good part of every loading time: it turns each
// picture with a palette into colors through a chain of table lookups per pixel, and
// reads each file one byte at a time for its checksum. The results are the same here.
//

using CRC_t = void(unsigned *, const BYTE *, int);
using Upload16_t = void(BYTE *, int, int, int, int, BYTE *, int);
using Upload32_t = void(unsigned *, int, int, int, int, int);

static CRC_t *orgCRC;
static Upload16_t *orgUpload16;
static Upload32_t *gUpload32;
static const BYTE *gGamma;
static const float *gDither;

static std::array<std::array<unsigned, 256>, 8> gTables;

static void MakeTables()
{
	for (unsigned i = 0; i < 256; i++)
	{
		unsigned value = i;
		for (int bit = 0; bit < 8; bit++)
			value = value & 1 ? value >> 1 ^ 0xEDB88320 : value >> 1;
		gTables[0][i] = value;
	}

	for (size_t t = 1; t < gTables.size(); t++)
		for (unsigned i = 0; i < 256; i++)
			gTables[t][i] = gTables[t - 1][i] >> 8 ^ gTables[0][gTables[t - 1][i] & 0xFF];
}

// Eight bytes at a time.
static void hkCRC(unsigned *crc, const BYTE *data, int size)
{
	const auto &t = gTables;
	unsigned value = *crc;

	for (; size >= 8; size -= 8, data += 8)
	{
		unsigned a, b;
		memcpy(&a, data, 4);
		memcpy(&b, data + 4, 4);
		a ^= value;

		value = t[7][a & 0xFF] ^ t[6][a >> 8 & 0xFF] ^ t[5][a >> 16 & 0xFF] ^ t[4][a >> 24]
			^ t[3][b & 0xFF] ^ t[2][b >> 8 & 0xFF] ^ t[1][b >> 16 & 0xFF] ^ t[0][b >> 24];
	}

	for (; size > 0; size--)
		value = t[0][(value ^ *data++) & 0xFF] ^ value >> 8;

	*crc = value;
}

static void hkUpload16(BYTE *data, int width, int height, int mipmap, int type, BYTE *palette, int filter)
{
	const int count = width * height;

	// Not the usual kinds, or an error that the engine reports.
	if (!palette || count <= 0 || count > 0x12C000 || type < 0 || type > 4 || type == 2 || (type == 0 && count & 3))
	{
		orgUpload16(data, width, height, mipmap, type, palette, filter);
		return;
	}

	// The engine's own has room for 640x480 only, but lets bigger ones through. (B221)
	static std::vector<unsigned> pixels;
	if (pixels.size() < static_cast<size_t>(count))
		pixels.resize(max(count, 640 * 480));

	for (int i = 0; i < 768; i++)
		palette[i] = gGamma[palette[i]];

	unsigned colors[256];
	const auto fill = [&]
	{
		for (int i = 0; i < 256; i++)
			colors[i] = palette[i * 3] | palette[i * 3 + 1] << 8 | palette[i * 3 + 2] << 16;
	};

	unsigned *out = pixels.data();

	if (type == 0)
	{
		if (*gDither != 0.0f)
		{
			// The engine changes the colors that it uses in the palette, too.
			bool is_used[256] = {};
			for (int i = 0; i < count; i++)
				is_used[data[i]] = true;

			for (int i = 0; i < 768; i++)
				if (is_used[i / 3])
					palette[i] |= palette[i] >> 6;
		}

		fill();
		for (auto &color : colors)
			color |= 0xFF000000;
		for (int i = 0; i < count; i++)
			out[i] = colors[data[i]];
	}
	else if (type == 1)
	{
		fill();
		for (auto &color : colors)
			color |= 0xFF000000;
		colors[255] = 0;

		bool has_holes = false;
		for (int i = 0; i < count; i++)
		{
			has_holes |= data[i] == 255;
			out[i] = colors[data[i]];
		}

		if (!has_holes)
			type = 0;
	}
	else
	{
		// The index is how solid it is. Decals have one color, the last.
		fill();
		const unsigned last = colors[255];
		for (int i = 0; i < 256; i++)
			colors[i] = (type == 3 ? last : colors[i]) | i << 24;
		for (int i = 0; i < count; i++)
			out[i] = colors[data[i]];
	}

	gUpload32(out, width, height, mipmap, type, filter);
}

bool Speed::InstallLoading(const Fixes::Module &engine)
{
	// Checksums. Tried on something first.
	const auto crc = engine.At<CRC_t>(0x4B1FD);
	const auto crc_code = engine.At<BYTE>(0x4B1FD);
	constexpr BYTE CRC_CODE[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x18, 0x8B, 0x45, 0x08, 0x8B, 0x08 };
	bool ok = !memcmp(crc_code, CRC_CODE, sizeof(CRC_CODE));

	if (ok)
	{
		MakeTables();

		BYTE sample[77];
		for (size_t i = 0; i < sizeof(sample); i++)
			sample[i] = static_cast<BYTE>(i * 37 + 11);

		unsigned a = 0xFFFFFFFF, b = a;
		crc(&a, sample, sizeof(sample));
		hkCRC(&b, sample, sizeof(sample));
		ok = a == b && engine.Hook(0x4B1FD, hkCRC, &orgCRC);
	}

	// Pictures
	const auto code = engine.At<BYTE>(0x603B4);
	constexpr BYTE CODE[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x24, 0x8B, 0x45, 0x0C, 0x0F, 0xAF, 0x45, 0x10 };
	const auto gamma = code + 0x75, dither = code + 0x1E3;

	if (memcmp(code, CODE, sizeof(CODE)) || gamma[0] != 0x8A || gamma[1] != 0x90 || dither[0] != 0xD9 || dither[1] != 0x05)
		return false;

	memcpy(&gGamma, gamma + 2, sizeof(gGamma));
	memcpy(&gDither, dither + 2, sizeof(gDither));
	gUpload32 = engine.At<Upload32_t>(0x5FFA2);

	return engine.Hook(0x603B4, hkUpload16, &orgUpload16) && ok;
}
