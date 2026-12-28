#include "picture_internal.hpp"

#include "utils/gfx_internal.hpp"
#include "utils/rendering.hpp"

#include <vector>

using namespace Picture;

//
// The game covers the screen with tiles of 256 pixels. Each one is a little too large,
// so the grain gets softer towards its middle, and a grid shows on dark screens. This
// is one field for the whole screen, made from the points of the same sprite, and as
// soft everywhere as the tiles are on average.
//

constexpr int FIRST_FRAME = 1, LAST_FRAME = 19;
constexpr int FIELD_SIZE = 2048; // Repeats, but nobody sees that

static int(__fastcall *orgDrawGrain)(void *self, int, float time);

static unsigned Next()
{
	static unsigned seed = 0xAC37035B;
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return seed;
}

// As the graphics card has it, with the brightness of the player in it
static std::vector<BYTE> ReadSprite(HSPRITE sprite)
{
	std::vector<BYTE> points;

	for (int frame = FIRST_FRAME; frame <= LAST_FRAME; frame++)
	{
		GLint id = 0, w = 0, h = 0;
		rect_s nothing = { 0, 1, 0, 1 };

		// Drawing is the only way to get it bound.
		G::Engine.pfnSPR_Set(sprite, 0, 0, 0);
		G::Engine.pfnSPR_DrawAdditive(frame, 0, 0, &nothing);

		gl.GetIntegerv(GL_TEXTURE_BINDING_2D, &id);
		gl.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
		gl.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
		if (!id || w < 16 || h < 16 || w > 1024 || h > 1024)
			return {};

		std::vector<BYTE> pixels(w * h * 4);
		gl.GetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
		for (size_t i = 0; i < pixels.size(); i += 4)
			points.push_back(pixels[i]);
	}

	return points;
}

static int __fastcall hkDrawGrain(void *self, int edx, float time)
{
	static U::Gfx::Texture_t field;
	static float brightness[2];
	static bool has_failed;

	const auto &draw = U::Gfx::gl;
	const auto client = reinterpret_cast<BYTE *>(M::GetClient().Handle);
	static cvar_t *const effect = G::Engine.pfnGetCvarPointer("cl_noiseeffect"), *const amount = G::Engine.pfnGetCvarPointer("cl_noiseamount");

	if (has_failed || !effect || !amount || !U::Gfx::IsReady() || !HasGl())
		return orgDrawGrain(self, edx, time);
	if (effect->value == 0.0f)
		return 1;

	const float now[] = { G::Engine.pfnGetCvarFloat("brightness"), G::Engine.pfnGetCvarFloat("gamma") };
	if (!field.id || now[0] != brightness[0] || now[1] != brightness[1])
	{
		const auto sprites = *reinterpret_cast<HSPRITE **>(client + 0x18D2E0);
		const auto points = sprites ? ReadSprite(sprites[Fixes::Member<int>(self, 0x14)]) : std::vector<BYTE>();
		if (points.empty())
		{
			has_failed = true;
			return orgDrawGrain(self, edx, time);
		}

		std::vector<BYTE> pixels(FIELD_SIZE * FIELD_SIZE);
		for (auto &pixel : pixels)
			pixel = points[Next() % points.size()];

		U::Gfx::Begin();
		U::Gfx::Upload(field, FIELD_SIZE, FIELD_SIZE, pixels.data(), GL_LUMINANCE);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		U::Gfx::End();
		brightness[0] = now[0];
		brightness[1] = now[1];
	}

	// This far between two points the mix has the strength, and the likeness of
	// neighbors, that the tiles have on average: (1 - x)^2 + x^2 = 2/3
	constexpr float BETWEEN = 0.2113f;

	const int w = U::Draw::ScreenWidth(), h = U::Draw::ScreenHeight();
	const float u = (Next() % FIELD_SIZE + BETWEEN) / FIELD_SIZE, v = (Next() % FIELD_SIZE + BETWEEN) / FIELD_SIZE;
	const BYTE light = static_cast<BYTE>(static_cast<int>(amount->value * 255));

	U::Gfx::Begin();
	draw.BlendFunc(GL_ONE, GL_ONE);
	draw.Color4ub(light, light, light, 255);
	U::Gfx::DrawTexture(field, 0, 0, static_cast<float>(w), static_cast<float>(h), u, v, u + static_cast<float>(w) / FIELD_SIZE, v + static_cast<float>(h) / FIELD_SIZE);
	U::Gfx::End();
	return 1;
}

bool Picture::InstallGrain()
{
	const Fixes::Module client(M::GetClient());
	return !memcmp(client.At<BYTE>(0x30340), "\x55\x8B\xEC\xA1", 4) && client.Hook(0x30340, hkDrawGrain, &orgDrawGrain);
}
