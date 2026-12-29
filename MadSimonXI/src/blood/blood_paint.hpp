#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace OwnEntities { struct Own_t; }

//
// Puts blood on the pictures of a weapon. Where it goes is decided by the shape of
// the model: it starts at the end that hits and comes down to the hands, so it works
// for every weapon, also for ones that other people made. Nothing here uses the
// game, so it can run in the background.
//
namespace Blood
{
	using Vec3 = std::array<float, 3>;

	enum TextureKind_t : uint8_t
	{
		TEXTURE_WEAPON,
		TEXTURE_HAND,
		TEXTURE_SLEEVE,
	};

	struct Shape_t
	{
		struct Triangle_t
		{
			std::array<Vec3, 3> pos;
			std::array<std::array<float, 2>, 3> uv; // 0..1
			int texture;
		};

		std::vector<Triangle_t> triangles;
		std::vector<TextureKind_t> kinds; // One for each texture

		Vec3 grip{}, end{}; // Where it is held, and the end that hits
		Vec3 tip{}; // The point of the pickaxe, which hits first
		float length = 0.0f, other_length = 0.0f; // From the grip to both ends
		float size = 0.0f; // How large a hand is in this model, as they are made in different sizes
		float reach = 1.0f;
		bool has_two_ends = false;
		bool switchblade = false;
		bool pickaxe = false;
		bool pickup = false;
		int hammerGrip = -1;
		enum class Layout { Projected, Axe, Branch, Shovel, Nightstick };
		std::vector<Layout> layouts;
	};

	struct Image_t
	{
		int w = 0, h = 0;
		std::vector<uint32_t> pixels; // RGBA
	};

	extern TextureKind_t KindOf(const char *texture);

	// The model as it is in memory, without its pictures. Null if there is nothing to paint.
	// With a body it is for a preview, and has only the parts that the game shows with it.
	extern std::shared_ptr<const Shape_t> ReadShape(const std::vector<uint8_t> &model, const std::string &name, int body = -1,
		const OwnEntities::Own_t *own = nullptr, float time = 0);

	// The picture and all of its smaller copies.
	extern std::vector<Image_t> Paint(const Shape_t &shape, int texture, int stage, const Image_t &source);
}
