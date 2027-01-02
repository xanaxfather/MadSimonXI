#include "blood_paint.hpp"

#include "core/global.hpp"
#include "entities/own_entities.hpp"
#include "utils/text_utils.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#undef min
#undef max


using namespace Blood;

// Vectors

static Vec3 operator-(const Vec3 &a, const Vec3 &b) { return { a[0] - b[0], a[1] - b[1], a[2] - b[2] }; }
static Vec3 operator+(const Vec3 &a, const Vec3 &b) { return { a[0] + b[0], a[1] + b[1], a[2] + b[2] }; }
static Vec3 operator*(const Vec3 &a, float k) { return { a[0] * k, a[1] * k, a[2] * k }; }
static float Dot(const Vec3 &a, const Vec3 &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float Length(const Vec3 &a) { return std::sqrt(Dot(a, a)); }
static Vec3 Cross(const Vec3 &a, const Vec3 &b) { return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] }; }
static float Mix(float a, float b, float t) { return a + (b - a) * t; }

static float Step(float from, float to, float x)
{
	const float t = std::clamp((x - from) / (to - from), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

//
// The model. Its bones are put into the first frame of its idle animation, in which
// the weapon is in the hand.
//

using Matrix_t = std::array<std::array<float, 4>, 3>;

static Matrix_t Multiply(const Matrix_t &a, const Matrix_t &b)
{
	Matrix_t out;
	for (int r = 0; r < 3; r++)
	{
		for (int c = 0; c < 4; c++)
			out[r][c] = a[r][0] * b[0][c] + a[r][1] * b[1][c] + a[r][2] * b[2][c] + (c == 3 ? a[r][3] : 0.0f);
	}
	return out;
}

static Matrix_t MatrixOf(const float(&v)[6])
{
	const float sr = std::sin(v[3] * 0.5f), cr = std::cos(v[3] * 0.5f);
	const float sp = std::sin(v[4] * 0.5f), cp = std::cos(v[4] * 0.5f);
	const float sy = std::sin(v[5] * 0.5f), cy = std::cos(v[5] * 0.5f);

	const float x = sr * cp * cy - cr * sp * sy, y = cr * sp * cy + sr * cp * sy;
	const float z = cr * cp * sy - sr * sp * cy, w = cr * cp * cy + sr * sp * sy;

	return { {
		{ 1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y), v[0] },
		{ 2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x), v[1] },
		{ 2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y), v[2] },
	} };
}

static Vec3 Transform(const Matrix_t &m, const float *v)
{
	Vec3 out;
	for (int i = 0; i < 3; i++)
		out[i] = m[i][0] * v[0] + m[i][1] * v[1] + m[i][2] * v[2] + m[i][3];
	return out;
}

static bool Has(const std::string &text, std::initializer_list<const char *> parts)
{
	return std::any_of(parts.begin(), parts.end(), [&](const char *part) { return text.find(part) != text.npos; });
}

TextureKind_t Blood::KindOf(const char *texture)
{
	const std::string name = U::Text::Lower(texture);

	if (Has(name, { "handle" }))
		return TEXTURE_WEAPON;
	if (Has(name, { "sleeve" }))
		return TEXTURE_SLEEVE;

	return Has(name, { "finger", "glove", "hand", "diffuse" }) ? TEXTURE_HAND : TEXTURE_WEAPON;
}

// Whether the triangles lie on the picture as in the game's own nightstick.
// Its ready-made blood would land anywhere on the model of someone else.
static bool IsStockNightstick(const Shape_t &shape, int texture)
{
	uint32_t sum = 0;
	for (const auto &triangle : shape.triangles)
	{
		if (triangle.texture != texture)
			continue;

		std::array<uint32_t, 3> points;
		for (int i = 0; i < 3; i++)
			points[i] = uint32_t(std::lround(triangle.uv[i][0] * 512)) * 521 + uint32_t(std::lround(triangle.uv[i][1] * 512));
		std::sort(points.begin(), points.end());

		uint32_t hash = 1;
		for (auto point : points)
			hash = hash * 31 + point;
		sum += hash;
	}
	return sum == 3972173144u || sum == 2018454029u // In the hand, and lying on the ground
		|| sum == 375627817u || sum == 3952378956u; // The repaired ones, see fixes/files.cpp
}

std::shared_ptr<const Shape_t> Blood::ReadShape(const std::vector<uint8_t> &model, const std::string &name, int body,
	const OwnEntities::Own_t *own, float time)
{
	const bool is_preview = body >= 0;
	if (model.size() < sizeof(studiohdr_t))
		return nullptr;
	const auto base = model.data();
	const auto header = reinterpret_cast<const studiohdr_t *>(base);

	if (header->numbones <= 0 || header->numbones > MAXSTUDIOBONES || header->numseq <= 0 || header->numtextures <= 0)
		return nullptr;

	// Previews read the installed model from disk before the engine loads it.
	auto fits = [&](int offset, int count, size_t stride) {
		return offset >= 0 && size_t(offset) <= model.size() && count >= 0 &&
			size_t(count) <= (model.size() - offset) / stride;
	};
	if (!fits(header->seqindex, header->numseq, sizeof(mstudioseqdesc_t)) ||
		!fits(header->boneindex, header->numbones, sizeof(mstudiobone_t)) ||
		!fits(header->textureindex, header->numtextures, sizeof(mstudiotexture_t)) ||
		!fits(header->skinindex, header->numskinref, sizeof(short)) ||
		!fits(header->bodypartindex, header->numbodyparts, sizeof(mstudiobodyparts_t)))
		return nullptr;

	// The pose
	const auto sequences = reinterpret_cast<const mstudioseqdesc_t *>(base + header->seqindex);
	const mstudioanim_t *anims = nullptr;

	for (int i = 0; i < header->numseq && !anims; i++)
	{
		if (!sequences[i].seqgroup && memchr(sequences[i].label, 0, sizeof(sequences[i].label)) &&
			fits(sequences[i].animindex, header->numbones, sizeof(mstudioanim_t)) && Has(U::Text::Lower(sequences[i].label), { "idle" }))
			anims = reinterpret_cast<const mstudioanim_t *>(base + sequences[i].animindex);
	}

	const auto bones = reinterpret_cast<const mstudiobone_t *>(base + header->boneindex);
	std::vector<Matrix_t> pose(header->numbones);

	for (int i = 0; i < header->numbones; i++)
	{
		float value[6];
		for (int k = 0; k < 6; k++)
		{
			value[k] = bones[i].value[k];

			if (anims && anims[i].offset[k])
			{
				const size_t offset = (reinterpret_cast<const uint8_t *>(&anims[i]) - base) + anims[i].offset[k];
				if (offset > model.size() - 2 * sizeof(mstudioanimvalue_t))
					return nullptr;
				const auto first = reinterpret_cast<const mstudioanimvalue_t *>(base + offset);
				value[k] += first[1].value * bones[i].scale[k];
			}
		}

		pose[i] = MatrixOf(value);
		if (bones[i].parent >= 0 && bones[i].parent < i)
			pose[i] = Multiply(pose[bones[i].parent], pose[i]);
	}

	if (own)
		for (int i = 0; i < header->numbones; i++)
			OwnEntities::PoseBone(*own, bones[i].name, pose[i], time);

	// The triangles
	auto shape = std::make_shared<Shape_t>();
	const std::string lower = U::Text::Lower(name);
	shape->pickup = !is_preview && Has(lower, { "/w_" });
	shape->pickaxe = Has(lower, { "pickaxe" });
	shape->has_two_ends = Has(lower, { "nightstick" });
	using Layout = Shape_t::Layout;

	const auto textures = reinterpret_cast<const mstudiotexture_t *>(base + header->textureindex);
	const auto skins = reinterpret_cast<const short *>(base + header->skinindex);

	for (int i = 0; i < header->numtextures; i++)
	{
		if (!memchr(textures[i].name, 0, sizeof(textures[i].name)) || textures[i].width <= 0 || textures[i].height <= 0)
			return nullptr;
		shape->kinds.push_back(KindOf(textures[i].name));
		auto layout = Layout::Projected;
		if (!is_preview && Has(lower, { "sledgeshovel" }) && U::Text::Lower(textures[i].name) == "shovel.bmp")
			layout = Layout::Shovel;
		if (!shape->pickup && !is_preview)
		{
			const auto file = U::Text::Lower(textures[i].name);
			// "pickaxe" contains "axe", but it has no axe texture
			if (file == "skin.bmp" && Has(lower, { "axe" }) && !shape->pickaxe) layout = Layout::Axe;
			if (file == "tex1.bmp" && Has(lower, { "branch" })) layout = Layout::Branch;
			// The pickaxe has the hammer's handle, so it gets the same stains
			if (file == "sledgehammer_handle.bmp") shape->hammerGrip = i;
		}
		shape->layouts.push_back(layout);
	}

	std::vector<Shape_t::Triangle_t> weapon, hands;
	const auto parts = reinterpret_cast<const mstudiobodyparts_t *>(base + header->bodypartindex);

	for (int p = 0; p < header->numbodyparts; p++)
	{
		if (!fits(parts[p].modelindex, parts[p].nummodels, sizeof(mstudiomodel_t)))
			return nullptr;
		const auto models = reinterpret_cast<const mstudiomodel_t *>(base + parts[p].modelindex);

		// Versions of the same part, like another shirt or no head. Only one is there at a time.
		const int shown = is_preview ? body / std::max(parts[p].base, 1) % std::max(parts[p].nummodels, 1) : -1;

		for (int m = 0; m < parts[p].nummodels; m++)
		{
			if (is_preview && m != shown)
				continue;

			const auto &sub = models[m];
			if (!fits(sub.vertindex, sub.numverts, sizeof(Vec3)) || !fits(sub.vertinfoindex, sub.numverts, 1) ||
				!fits(sub.meshindex, sub.nummesh, sizeof(mstudiomesh_t)))
				return nullptr;
			const auto vertices = reinterpret_cast<const float(*)[3]>(base + sub.vertindex);
			const auto owners = base + sub.vertinfoindex;

			std::vector<Vec3> placed(sub.numverts);
			for (int v = 0; v < sub.numverts; v++)
				placed[v] = shape->pickup ? Vec3{ vertices[v][0], vertices[v][1], vertices[v][2] } :
					Transform(pose[std::min<int>(owners[v], header->numbones - 1)], vertices[v]);

			const auto meshes = reinterpret_cast<const mstudiomesh_t *>(base + sub.meshindex);
			for (int n = 0; n < sub.nummesh; n++)
			{
				if (unsigned(meshes[n].skinref) >= unsigned(header->numskinref) || !fits(meshes[n].triindex, 1, sizeof(short)))
					return nullptr;
				const int texture = skins[meshes[n].skinref];
				if (unsigned(texture) >= unsigned(header->numtextures))
					return nullptr;
				const float s = 1.0f / textures[texture].width, t = 1.0f / textures[texture].height;

				// A strip, or a fan if the number is negative: vertex, normal, s, t
				auto commands = reinterpret_cast<const short *>(base + meshes[n].triindex);
				while (const int count = *commands++)
				{
					const size_t offset = reinterpret_cast<const uint8_t *>(commands) - base;
					if (offset + (4 * abs(count) + 1) * sizeof(short) > model.size())
						return nullptr;
					for (int j = 0; j < abs(count); j++)
						if (unsigned(commands[4 * j]) >= unsigned(sub.numverts))
							return nullptr;

					auto corner = [&](Shape_t::Triangle_t &triangle, int to, int from)
					{
						const short *c = commands + from * 4;
						triangle.pos[to] = placed[c[0]];
						triangle.uv[to] = { c[2] * s, c[3] * t };
					};

					for (int i = 2; i < abs(count); i++)
					{
						Shape_t::Triangle_t triangle;
						triangle.texture = texture;
						corner(triangle, 0, count < 0 ? 0 : i - 2);
						corner(triangle, 1, i - 1);
						corner(triangle, 2, i);
						shape->triangles.push_back(triangle);

						if (m == 0 && shape->kinds[texture] != TEXTURE_SLEEVE)
							(shape->kinds[texture] == TEXTURE_HAND ? hands : weapon).push_back(triangle);
					}

					commands += abs(count) * 4;
				}
			}
		}
	}

	if (is_preview)
		return shape;

	if (shape->has_two_ends)
		for (int i = 0; i < header->numtextures; i++)
			if (U::Text::Lower(textures[i].name) == "nightstick.bmp" && IsStockNightstick(*shape, i))
				shape->layouts[i] = Layout::Nightstick;

	// Pickup models have no hands. Measure the shaft in the rigid model's
	// local coordinates and use the striking end of each stock mesh.
	if (shape->pickup && !weapon.empty())
	{
		Vec3 lo = weapon.front().pos[0], hi = lo;
		for (const auto &triangle : weapon)
			for (const auto &v : triangle.pos)
				for (int i = 0; i < 3; ++i)
				{
					lo[i] = std::min(lo[i], v[i]);
					hi[i] = std::max(hi[i], v[i]);
				}
		const Vec3 span = hi - lo;
		const int axis = int(std::max_element(span.begin(), span.end()) - span.begin());
		if (!(span[axis] > 0))
			return nullptr;
		shape->end = (lo + hi) * .5f;
		shape->end[axis] = Has(lower, { "axe", "shovel", "branch" }) ? lo[axis] : hi[axis];
		const float fraction = shape->has_two_ends ? .70f : .85f;
		shape->grip = shape->end;
		shape->grip[axis] += fraction * (lo[axis] + hi[axis] - 2 * shape->end[axis]);
		shape->length = span[axis] * fraction;
		shape->other_length = span[axis] - shape->length;
		shape->size = span[axis] / 23.f;
		float farthest = 0.0f;
		if (shape->pickaxe)
			for (const auto &triangle : weapon)
				for (const auto &v : triangle.pos)
					if (const float d = Length(v - shape->grip); d > farthest)
					{
						farthest = d;
						shape->tip = v;
					}
		return shape;
	}

	if (weapon.empty() || hands.empty())
		return nullptr;

	// The size of the hands
	float area = 0.0f;
	std::vector<Vec3> hand_centers;

	for (auto &&t : hands)
	{
		area += Length(Cross(t.pos[1] - t.pos[0], t.pos[2] - t.pos[0]));
		hand_centers.push_back((t.pos[0] + t.pos[1] + t.pos[2]) * (1.0f / 3.0f));
	}

	shape->size = std::sqrt(area / hands.size());
	if (!(shape->size > 0.0f))
		return nullptr;

	// Held where the weapon touches them
	const float touch = shape->size * 4.0f;
	float nearest = 1e30f;
	Vec3 nearest_pos{}, sum{};
	int touching = 0;

	for (auto &&t : weapon)
	{
		const Vec3 center = (t.pos[0] + t.pos[1] + t.pos[2]) * (1.0f / 3.0f);
		float best = 1e30f;

		for (auto &&hand : hand_centers)
		{
			const Vec3 d = center - hand;
			best = std::min(best, Dot(d, d));
		}

		if (best < nearest)
		{
			nearest = best;
			nearest_pos = center;
		}

		if (best < touch * touch)
		{
			sum = sum + center;
			touching++;
		}
	}

	shape->grip = touching ? sum * (1.0f / touching) : nearest_pos;

	auto farthest = [&](const Vec3 &from)
	{
		Vec3 result = from;
		float best = 0.0f;

		for (auto &&t : weapon)
		{
			for (auto &&pos : t.pos)
			{
				if (const float d = Length(pos - from); d > best)
				{
					best = d;
					result = pos;
				}
			}
		}

		return result;
	};

	// The longer side hits. Those that are held in the middle are the exceptions.
	shape->end = farthest(shape->grip);
	Vec3 other = farthest(shape->end);

	if (Has(lower, { "branch", "shovel" }))
		std::swap(shape->end, other);

	// The tip of the pick sticks out sideways, so the farthest point would tilt the
	// axis across the handle and streak it. Follow the handle up to the head instead.
	// Its hands are meshed finer than the hammer's, so take their size from the
	// handle, which is the hammer's: 1/29.3 of it, as on the hammer.
	if (shape->pickaxe && shape->hammerGrip >= 0)
	{
		float top_distance = 0.0f;
		for (auto &&t : weapon)
			if (t.texture == shape->hammerGrip)
				for (auto &&pos : t.pos)
					top_distance = std::max(top_distance, Length(pos - shape->grip));

		Vec3 top{};
		int count = 0;
		for (auto &&t : weapon)
			if (t.texture == shape->hammerGrip)
				for (auto &&pos : t.pos)
					if (Length(pos - shape->grip) > top_distance - 1.5f)
					{
						top = top + pos;
						count++;
					}

		const Vec3 up = count ? top * (1.0f / count) - shape->grip : Vec3{};
		if (const float up_length = Length(up); up_length > 0.0f)
		{
			const Vec3 axis = up * (1.0f / up_length);
			float low = 0.0f, high = 0.0f, head = 0.0f;
			for (auto &&t : weapon)
				for (auto &&pos : t.pos)
				{
					const float along = Dot(pos - shape->grip, axis);
					head = std::max(head, along);
					if (t.texture == shape->hammerGrip)
					{
						low = std::min(low, along);
						high = std::max(high, along);
					}
				}
			shape->tip = shape->end;
			shape->end = shape->grip + axis * head;
			other = shape->grip + axis * low;
			if (high > low)
				shape->size = (high - low) / 29.3f;
		}
	}

	shape->switchblade = Has(lower, { "switchblade" });
	shape->reach = Has(lower, { "shovel" }) ? 1.6f : Has(lower, { "branch" }) ? 1.35f : 1.0f;
	shape->length = std::max(Length(shape->grip - shape->end), shape->size);
	shape->other_length = std::max(Length(shape->grip - other), shape->size);

	return shape;
}

// Noise

static uint32_t Hash(int x, int y, int z, uint32_t seed)
{
	uint32_t h = x * 374761393u + y * 668265263u + z * 2147483647u + seed * 1274126177u;
	h = (h ^ (h >> 13)) * 1274126177u;
	h = (h ^ (h >> 16)) * 2246822519u;
	return h ^ (h >> 15);
}

static float Fraction(uint32_t h)
{
	return (h & 0xFFFF) * (1.0f / 65535.0f);
}

static float Noise(const Vec3 &p, uint32_t seed)
{
	int cell[3];
	float f[3];

	for (int i = 0; i < 3; i++)
	{
		const float low = std::floor(p[i]);
		cell[i] = static_cast<int>(low);
		f[i] = p[i] - low;
		f[i] = f[i] * f[i] * (3.0f - 2.0f * f[i]);
	}

	auto at = [&](int x, int y, int z) { return Fraction(Hash(cell[0] + x, cell[1] + y, cell[2] + z, seed)); };
	auto row = [&](int y, int z) { return Mix(at(0, y, z), at(1, y, z), f[0]); };

	return Mix(Mix(row(0, 0), row(1, 0), f[1]), Mix(row(0, 1), row(1, 1), f[1]), f[2]);
}

static float RoughNoise(const Vec3 &p, uint32_t seed)
{
	return Noise(p, seed) * 0.5f + Noise(p * 2.1f, seed + 1) * 0.28f + Noise(p * 4.3f, seed + 2) * 0.22f;
}

// Round drops, at most one in each cell of the grid. 1 in the middle of a drop.
// The edge is at least as soft as a pixel, so small ones do not turn into squares.
static float Drops(const Vec3 &p, uint32_t seed, float chance, float smallest, float largest, float pixel)
{
	if (largest < pixel * 0.7f)
		return 0.0f;

	int low[3], high[3];
	for (int i = 0; i < 3; i++)
	{
		low[i] = static_cast<int>(std::floor(p[i] - largest));
		high[i] = static_cast<int>(std::floor(p[i] + largest));
	}

	float best = 0.0f;
	for (int z = low[2]; z <= high[2]; z++)
	{
		for (int y = low[1]; y <= high[1]; y++)
		{
			for (int x = low[0]; x <= high[0]; x++)
			{
				const uint32_t what = Hash(x, y, z, seed + 7);
				if (Fraction(what >> 16) >= chance)
					continue;

				const uint32_t where = Hash(x, y, z, seed);
				const float k = Fraction(what);
				const float radius = smallest + (largest - smallest) * k * k;
				const Vec3 center = { x + Fraction(where), y + Fraction(where >> 8), z + Fraction(where >> 16) };

				best = std::max(best, (radius - Length(p - center)) / std::max(radius * 0.45f, pixel));
			}
		}
	}

	return std::min(best, 1.0f);
}

//
// The blood
//

struct Stage_t
{
	float reach;       // How far it gets, 1 is the hand
	float at_end;      // How much there is at the end that hits
	float at_hand;
	float drops;
};

// The stages 2 to 7
static constexpr Stage_t c_stages[] =
{
	{ 0.38f, 0.44f, 0.00f, 0.23f },
	{ 0.52f, 0.50f, 0.08f, 0.32f },
	{ 0.68f, 0.55f, 0.20f, 0.40f },
	{ 0.86f, 0.59f, 0.28f, 0.52f },
	{ 1.05f, 0.63f, 0.36f, 0.64f },
	{ 1.25f, 0.67f, 0.44f, 0.76f },
};

struct Point_t
{
	float thick = 0.0f;
	float clot = 0.0f;  // Where it has gone dark
	float cloth = 0.0f; // Cloth soaks it up: no shine, and the threads stay visible
};

extern "C" IMAGE_DOS_HEADER __ImageBase;

// Single-channel mask embedded in the DLL. Mirror the edges to avoid seams.
static float Smear(float u, float v)
{
	static constexpr int width = 512;
	static const auto mask = []() -> const uint8_t *
	{
		auto module = reinterpret_cast<HMODULE>(&__ImageBase);
		auto resource = FindResourceA(module, "BLOOD_MASK", MAKEINTRESOURCEA(10));
		if (!resource || SizeofResource(module, resource) != width * width)
			return nullptr;
		return static_cast<const uint8_t *>(LockResource(LoadResource(module, resource)));
	}();
	if (!mask)
		return 0.5f;

	auto mirror = [](int i) {
		i &= 2 * width - 1;
		return i < width ? i : 2 * width - 1 - i;
	};
	const int x = int(std::floor(u)), y = int(std::floor(v));
	const int left = mirror(x), right = mirror(x + 1);
	auto row = [&](int j) {
		const auto p = mask + mirror(j) * width;
		return Mix(p[left], p[right], u - x);
	};
	return Mix(row(y), row(y + 1), v - y) / 255.0f;
}

struct Projection_t
{
	Vec3 axis, side, up;
};

// The switchblade already has a painted blade. Layer individual impacts in
// texture space to keep the small satellite drops round on the narrow clip.
static uint32_t SwitchbladeColor(uint32_t pixel, float u, float v, int stage)
{
	if (stage <= 4)
		return pixel;

	const float x = u * 512, y = v * 512;
	const float red = float(pixel & 255), green = float((pixel >> 8) & 255);
	const float existing = Step(10, 45, red - green);
	const float tint = 1.0f - 0.12f * (stage - 4) * existing;
	float rgb[] = { red * tint, green * tint, float((pixel >> 16) & 255) * tint };

	// Retain the thin translucent edges and gaps in the splash texture.
	auto impact = [&](float s, float t, float strength) {
		const float density = Smear(s, t);
		const float opacity = density * strength;
		const float stainRed = Mix(96.0f, 43.0f, density) * (0.60f + red / 320.0f);
		rgb[0] = Mix(rgb[0], stainRed, opacity);
		rgb[1] = Mix(rgb[1], 2.0f, opacity);
		rgb[2] = Mix(rgb[2], 4.0f, opacity);
	};

	impact(146 + x, 110 + y * 1.35f, 0.96f);
	if (stage >= 6)
		impact(482 - x, 117 - y * 1.35f, 0.95f);
	if (stage >= 7)
	{
		impact(222 + x * 0.88f, 92 + y * 1.20f, 0.96f);
		impact(492 - x * 1.25f, 374 - y * 1.32f, 0.98f);
	}

	return (pixel & 0xFF000000) | uint32_t(rgb[0]) | (uint32_t(rgb[1]) << 8) | (uint32_t(rgb[2]) << 16);
}

// The nightstick has a long striking end, a short cap and a raised side grip.
// Project splashes along the shaft and keep the grip mostly clear of smears.
static Point_t OnNightstick(const Shape_t &shape, const Stage_t &stage, const Projection_t &plane, const Vec3 &rel, float texel)
{
	const Vec3 p = rel * (1.0f / shape.size);
	const float x = Dot(p, plane.side), y = Dot(p, plane.up), z = Dot(p, plane.axis);
	const float along = z * shape.size;
	const float tip = 1.0f - Step(0.04f, stage.reach, along / shape.length);
	const float cap = 1.0f - Step(0.0f, stage.reach, (shape.length + shape.other_length - along) / shape.other_length);
	const float contact = std::max(tip, 0.74f * cap);
	const float load = Mix(stage.at_hand * 0.73f, stage.at_end, contact);

	const float bend = 13.0f * (Noise(p * 0.78f, 83) - 0.5f);
	const float strike = Smear(44 + 21 * z - 6 * y, 76 + 40 * x + 21 * y + bend);
	const float splash = Smear(397 - 38 * z + 9 * x, 181 + 58 * y - 20 * x + bend);
	const float flecks = Smear(143 + 73 * z - 21 * y, 319 + 77 * x + 58 * y);
	const float pixel = texel / shape.size;
	const float beads = Drops(p * 1.65f, 47, stage.drops * (0.29f + 0.71f * contact), 0.065f, 0.22f, pixel * 1.65f);

	// Repeated contact leaves a broken film on the ends, with bare rubber between runs.
	const float grain = Noise(p * 3.5f, 81);
	const float runs = RoughNoise(p * 1.8f - plane.axis * (1.52f * z), 89);
	const float film = Step(1.02f - load, 1.22f - load, 0.72f * runs + 0.28f * grain);
	const float transfer = Smear(329 + 19 * z, 174 + 27 * y - 19 * x + bend);

	Point_t result;
	result.thick = std::max({
		film * (0.30f + 0.36f * grain),
		transfer * Step(0.42f, 0.65f, load),
		strike * Step(0.09f, 0.43f, load),
		splash * Step(0.18f, 0.59f, load),
		flecks * Step(0.02f, 0.38f, load),
		beads * 0.61f
	});
	result.clot = 0.70f * RoughNoise(p * 1.5f, 91) + 0.23f * grain;
	return result;
}

// Stock models overlap UVs on opposite faces and on parts of the grip.
// Sample one continuous stain per texture, including the padding between
// islands. Only the amount varies along the weapon, never the sample origin.
static Point_t OnAtlas(Shape_t::Layout layout, const Stage_t &stage, float u, float v)
{
	using Layout = Shape_t::Layout;
	float distance, x, y;
	switch (layout)
	{
	case Layout::Axe:
		// The horizontal strip across the top is the wooden handle.
		distance = Mix(1.46f - 1.19f*u, .31f * (1.f-v), Step(.135f, .17f, v));
		x = u * 990.f;
		y = v * 730.f;
		// The grip uses only the top 14% of the sheet. Keep flecks small
		// there without stretching the transfers on the head.
		y = v < .15f ? v * 1370.f + 126.f : y + 43.f;
		break;
	case Layout::Branch:
		distance = v * 1.42f;
		x = u * 540.f;
		y = v * 1130.f;
		break;
	case Layout::Shovel:
		// The shaft occupies the left quarter, with the socket at the bottom.
		distance = Mix(1.92f - 1.48f*v, .47f*u, Step(.22f, .27f, u));
		x = u * 1110.f;
		y = v * 1200.f;
		break;
	default:
		return {};
	}

	// Offset and rotate the transfers so repeated splashes don't line up.
	const float splash = Smear(98 + .78f*x - .32f*y, 188 + .32f*x + .78f*y);
	const float spray = Smear(367 - .43f*x + 1.27f*y, 105 + 1.27f*x + .43f*y);
	const float rub = Smear(218 + .53f*x + .18f*y, 51 - .18f*x + .53f*y);
	const float beads = Smear(71 + 1.72f*x + .34f*y, 345 - .34f*x + 1.72f*y);
	const float grain = Noise({ x*.039f, y*.039f, 0 }, 89);
	const float wash = Noise({ x*.013f, y*.013f, 0 }, 37);
	const float reach = 1.f - Step(.06f, stage.reach, distance + .17f*(wash-.5f));
	const float load = Mix(stage.at_hand, stage.at_end, reach);
	// Keep the perimeter defined by the splatter mask. Low-frequency
	// noise modulates the color inside the stain, never its outline.
	const float transfer = Smear(193 + .64f*x + .44f*y, 274 - .44f*x + .64f*y);
	const float strike = Smear(56 + .39f*x + .51f*y, 135 - .51f*x + .39f*y);
	Point_t point;
	point.thick = std::max({ splash * Step(.02f, .53f, load),
		spray * Step(.09f, .58f, load), rub * Step(.20f, .67f, load),
		transfer * Step(.24f, .65f, load), strike * Step(.37f, .68f, load),
		beads * .67f * Step(.03f, .46f, load + .12f*stage.drops) });
	if (layout == Layout::Axe)
	{
		// Tighten translucent edges without turning isolated flecks opaque.
		point.thick *= Step(.045f, .23f, point.thick);
	}
	point.clot = .47f*grain + .32f*wash + .21f*rub;
	return point;
}

static Point_t OnWeapon(const Shape_t &shape, const Stage_t &stage, const Projection_t &plane, const Vec3 &pos, float texel)
{
	const auto &axis = plane.axis;
	const Vec3 rel = pos - shape.end;
	if (shape.has_two_ends)
		return OnNightstick(shape, stage, plane, rel, texel);

	const float along = Dot(rel, axis), size = shape.size, reach = stage.reach * shape.reach;
	const Vec3 across = rel - axis * along;

	const float edge = 1.0f - Step(reach * 0.10f, reach, along / shape.length);

	// Along the weapon everything is stretched, as the blood is flung and runs that way.
	auto stretched = [&](float width, float length) { return across * (1.0f / (size * width)) + axis * (along / (size * length)); };

	Point_t point;
	point.clot = RoughNoise(stretched(1.3f, 3.5f), 91);

	if (const float amount = Mix(stage.at_hand, stage.at_end, edge); amount > 0.05f)
	{
		// Follow the long axis, bending the trails around uneven deposits.
		const float x = Dot(across, plane.side) / size, y = Dot(across, plane.up) / size, z = along / size;
		const float pools = RoughNoise(stretched(1.3f, 2.6f), 11);
		const float bend = 24.0f * (Noise(stretched(0.55f, 1.25f), 14) - 0.5f);
		const float trail = Smear(79 + 46 * z + 13 * y, 203 + 110 * x + 61 * y + bend);
		const float spray = Smear(313 - 72 * z + 23 * x, 68 + 117 * y - 57 * x + bend);
		// Anchor the first splash at the striking end. Keep separate flecks visible
		// between the larger stains even when the weapon is heavily coated.
		const float impact = Smear(64 + 31 * z - 8 * x, 74 + 27 * x - 39 * y);
		const float spread = Smear(385 - 24 * z + 5 * y, 169 - 34 * x - 12 * y + bend);
		const float grain = Noise(stretched(0.26f, 0.55f), 17);
		const float deposit = 0.50f * pools + 0.25f * point.clot + 0.25f * grain;
		// On the hammer the broad noise field used to show up as a fuzzy
		// stripe. Let the actual transfers define the edge of the wet film.
		// The dropped pickaxe has no hands to find the handle, but is the same weapon
		const bool hammer = shape.hammerGrip >= 0 || shape.pickaxe;
		const float film = hammer
			? Smear(133 + 61*z - 22*y, 241 + 71*x + 46*y) * Step(.21f, .56f, amount)
			: Step(1.02f - amount, 1.28f - amount, deposit);
		point.thick = std::max({
			film * (0.18f + 0.44f * deposit),
			impact * Step(0.08f, 0.44f, amount) * edge,
			spread * Step(0.37f, 0.61f, amount),
			trail * Step(0.04f, 0.46f, amount),
			spray * Step(0.10f, 0.55f, amount)
		});
		if (hammer)
		{
			const float scatter = Smear(346 + 83*z - 37*x, 111 + 76*y + 62*x);
			point.thick = std::max(point.thick, scatter * Step(.29f, .59f, amount));
		}
		// Vary the color inside a stain without roughening its outline.
		const float mottling = Noise(rel * (8.0f / size), 21);
		point.clot = Mix(point.clot, deposit, 0.38f) + 0.28f * (mottling - 0.5f);
	}

	// The point of the pick goes in first and comes out coated, more with each stage
	if (shape.pickaxe)
	{
		const Vec3 t = (pos - shape.tip) * (1.0f / size);
		const float more = Step(0.40f, 0.70f, stage.at_end);
		const float close = 1.0f - Step(1.0f + 3.0f * more, 3.0f + 9.0f * more, Length(t));
		const float coat = Smear(140 + 37 * t[0] - 11 * t[2], 300 + 33 * t[1] + 14 * t[0]);
		point.thick = std::max(point.thick, close * Step(0.30f, 0.62f, coat + 0.40f * close) * (0.25f + 0.40f * more));
	}

	// Long ones that were flung, round ones, and a fine spray
	const float chance = stage.drops * Mix(0.32f, 1.0f, edge), pixel = texel / size;
	const float flung = Drops(stretched(1.0f, 4.5f), 31, chance * 0.8f, 0.05f, 0.17f, pixel);
	const float round = Drops(rel * (1.0f / (size * 0.9f)), 41, chance * 0.7f, 0.06f, 0.22f, pixel / 0.9f);
	const float spray = Drops(rel * (1.0f / (size * 0.38f)), 45, chance * 0.8f, 0.07f, 0.24f, pixel / 0.38f);

	point.thick = std::max({ point.thick, flung * 0.75f, round * 0.8f, spray * 0.55f });
	return point;
}

static Point_t OnHand(const Shape_t &shape, bool is_sleeve, const Vec3 &pos, float texel)
{
	const Vec3 rel = pos - shape.grip;
	const float size = shape.size, close = 1.0f - Step(4.0f, 20.0f, Length(rel) / size);

	Point_t point;
	const Vec3 p = rel * (1.f / size);
	const float pixel = texel / size;
	const float contact = is_sleeve ? 0.56f * close : Mix(0.38f, 1.f, close);
	// Project broken handprints in model space so adjacent UV islands agree.
	const float warp = 9.f * Noise(p * 2.6f, 68);
	const float transfer = Smear(226 + 54*p[0] - 29*p[2], 72 + 81*p[1] + 33*p[2] + warp);
	const float mist = Smear(89 + 119*p[2] + 36*p[1], 310 + 103*p[0] - 54*p[1]);
	const float grain = RoughNoise(p * 4.8f, 57);
	const float rubbed = Smear(166 + 34*p[1] + 13*p[0], 127 + 62*p[2] - 44*p[0] + warp);
	const float film = Step(0.24f, 0.78f, std::max(transfer, rubbed * 0.87f) * 0.82f + grain * 0.37f);
	const float beads = Drops(p * 2.3f, 61, contact * 0.53f, 0.05f, 0.19f, pixel * 2.3f);
	const float spray = Drops(p * 5.4f, 71, contact * 0.38f, 0.06f, 0.18f, pixel * 5.4f);
	point.cloth = is_sleeve ? 1.f : 0.62f;
	point.clot = Mix(grain, Noise(p * 9.f, 91), 0.36f);
	point.thick = contact * std::max({ film * 0.94f, mist * 0.55f, beads * 0.91f, spray * 0.68f });
	return point;
}

static uint32_t Color(uint32_t pixel, const Point_t &point, float slope, bool nightstick)
{
	const float rgb[3] = { float(pixel & 0xFF), float(pixel >> 8 & 0xFF), float(pixel >> 16 & 0xFF) };
	const float light = (rgb[0] * 0.3f + rgb[1] * 0.59f + rgb[2] * 0.11f) / 255.0f;

	// Limit reflected light so stains on polished steel stay dark red.
	static constexpr float c_thin[3] = { 98.0f, 5.0f, 6.0f }, c_thick[3] = { 64.0f, 2.0f, 4.0f }, c_clot[3] = { 29.0f, 1.0f, 3.0f };

	const float depth = Step(0.15f, 0.8f, point.thick);
	const float clot = Step(0.42f, 0.62f, point.clot) * Step(0.35f, 0.95f, point.thick) * 0.85f;
	const float coverage = nightstick ? std::sqrt(point.thick) : Step(0.0f, 0.44f, point.thick);
	const float alpha = coverage * Mix(0.88f, 0.98f, depth) * Mix(1.0f, 0.86f, point.cloth);

	const float shade = Mix(0.48f, 0.64f, depth) + 0.48f * light
		+ 0.14f * (1.0f - Step(0.0f, 0.20f, light)) * (1.0f - point.cloth);
	const float relief = std::clamp(slope * 0.65f, -0.15f, 0.24f) * (1.0f - point.cloth);
	const float shine = nightstick ? 32.0f * light * depth + 41.0f * Step(0.05f, 0.59f, slope)
		: std::max(relief - 0.10f, 0.0f) * 55.0f;

	uint32_t result = pixel & 0xFF000000;
	for (int i = 0; i < 3; i++)
	{
		const float blood = Mix(Mix(c_thin[i], c_thick[i], depth), c_clot[i], clot) * shade * (1.0f + relief) + shine;
		result |= static_cast<uint32_t>(std::clamp(Mix(rgb[i], blood, alpha), 0.0f, 255.0f)) << (i * 8);
	}

	return result;
}

// Pictures

// Small pictures get larger, or the drops would be squares.
static Image_t Enlarge(const Image_t &source, int smallest)
{
	int k = 1;
	while (std::max(source.w, source.h) * k < smallest)
		k *= 2;

	if (k == 1)
		return source;

	Image_t out{ source.w * k, source.h * k, {} };
	out.pixels.resize(out.w * out.h);

	for (int y = 0; y < out.h; y++)
	{
		const float sy = std::max((y + 0.5f) / k - 0.5f, 0.0f);
		const int y0 = static_cast<int>(sy), y1 = std::min(y0 + 1, source.h - 1);

		for (int x = 0; x < out.w; x++)
		{
			const float sx = std::max((x + 0.5f) / k - 0.5f, 0.0f);
			const int x0 = static_cast<int>(sx), x1 = std::min(x0 + 1, source.w - 1);
			const uint32_t corners[4] = { source.pixels[y0 * source.w + x0], source.pixels[y0 * source.w + x1], source.pixels[y1 * source.w + x0], source.pixels[y1 * source.w + x1] };

			uint32_t pixel = 0;
			for (int shift = 0; shift < 32; shift += 8)
			{
				auto at = [&](int i) { return static_cast<float>(corners[i] >> shift & 0xFF); };
				const float value = Mix(Mix(at(0), at(1), sx - x0), Mix(at(2), at(3), sx - x0), sy - y0);
				pixel |= static_cast<uint32_t>(value + 0.5f) << shift;
			}

			out.pixels[y * out.w + x] = pixel;
		}
	}

	return out;
}

static Image_t Halve(const Image_t &source)
{
	Image_t out{ std::max(source.w / 2, 1), std::max(source.h / 2, 1), {} };
	out.pixels.resize(out.w * out.h);

	const int dx = source.w > 1 ? 1 : 0, dy = source.h > 1 ? source.w : 0;

	for (int y = 0; y < out.h; y++)
	{
		const uint32_t *row = &source.pixels[(source.h > 1 ? y * 2 : 0) * source.w];

		for (int x = 0; x < out.w; x++)
		{
			const uint32_t *p = row + (source.w > 1 ? x * 2 : 0);
			const uint32_t a = p[0], b = p[dx], c = p[dy], d = p[dx + dy];

			// Two colors at a time
			const uint32_t even = ((a & 0xFF00FF) + (b & 0xFF00FF) + (c & 0xFF00FF) + (d & 0xFF00FF) + 0x20002) >> 2 & 0xFF00FF;
			const uint32_t odd = ((a >> 8 & 0xFF00FF) + (b >> 8 & 0xFF00FF) + (c >> 8 & 0xFF00FF) + (d >> 8 & 0xFF00FF) + 0x20002) >> 2 & 0xFF00FF;
			out.pixels[y * out.w + x] = even | odd << 8;
		}
	}

	return out;
}

// Restore local weapon contrast lost to texture filtering. Limit the correction
// near seams so a bright neighbor cannot leave a halo around a dark stain.
static void SharpenWeapon(Image_t &image)
{
	const auto src = image.pixels;
	const int w = image.w;
	for (int y = 2; y + 2 < image.h; ++y)
		for (int x = 2; x + 2 < w; ++x)
		{
			const int i = y * w + x;
			uint32_t out = src[i] & 0xff000000;
			for (int shift = 0; shift < 24; shift += 8)
			{
				auto read = [&](int j) { return int((src[j] >> shift) & 255); };
				const int center = read(i);
				const int mean = (read(i-2) + read(i+2) + read(i-2*w) + read(i+2*w) + 2) / 4;
				const int delta = std::clamp((center - mean) * 3 / 4, -14, 14);
				out |= uint32_t(std::clamp(center + delta, 0, 255)) << shift;
			}
			image.pixels[i] = out;
		}
}

// An edge shared by two triangles in UV space needs no adjustment. At
// cuts in the blade sheet, break up large deposits before they hit the cut.
static std::vector<uint8_t> BladeEdges(const Shape_t &shape, int texture, int w, int h)
{
	using UV = std::array<float, 2>;
	std::map<std::pair<UV, UV>, int> edges;
	for (const auto &face : shape.triangles)
		if (face.texture == texture)
			for (int i = 0; i < 3; ++i)
				++edges[std::minmax(face.uv[i], face.uv[(i+1)%3])];

	std::vector<uint8_t> mask(w*h, 255);
	const float radius = w * .012f;
	for (const auto &[ends, count] : edges)
	{
		const auto &[a, b] = ends;
		if (count != 1 || a[1] < .42f || b[1] < .42f)
			continue;
		const float x = a[0]*w, y = a[1]*h;
		const float dx = b[0]*w-x, dy = b[1]*h-y;
		const float length2 = dx*dx + dy*dy;
		if (length2 < 1)
			continue;
		const int top = std::max(0, int(std::min(y, y+dy)-radius));
		const int bottom = std::min(h-1, int(std::max(y, y+dy)+radius));
		for (int j = top; j <= bottom; ++j)
			for (int i = std::max(0, int(x-radius)); i < w && i <= x+dx+radius; ++i)
			{
				const float u = i+.5f-x, v = j+.5f-y;
				const float t = std::clamp((u*dx + v*dy)/length2, 0.f, 1.f);
				const float distance = std::hypot(u-t*dx, v-t*dy);
				auto &value = mask[j*w+i];
				value = std::min(value, uint8_t(255*Step(0, radius, distance)));
			}
	}
	return mask;
}

// Keep the shovel's baked lighting and ridges. Add material detail only
// to the low-resolution stock sheet, leaving HD replacement packs alone.
static void DetailShovel(Image_t &image)
{
	constexpr int size = 1024;
	auto module = reinterpret_cast<HMODULE>(&__ImageBase);
	auto resource = FindResourceA(module, "SHOVEL_DETAIL", MAKEINTRESOURCEA(10));
	if (!resource || SizeofResource(module, resource) != size * size)
		return;
	auto detail = static_cast<const BYTE *>(LockResource(LoadResource(module, resource)));
	if (!detail)
		return;
	for (int y = 0; y < image.h; ++y)
		for (int x = 0; x < image.w; ++x)
		{
			const int sx = x * size / image.w, sy = y * size / image.h;
			const bool wood = sx < size / 4;
			// The visible shaft uses just 15 of the original 128 columns.
			const int column = wood ? std::min(sx*2, 250) : std::max(sx, 262);
			const int sample = detail[sy * size + column];
			const float variation = wood ? (sample - 139) * .91f : (sample - 79) * 1.15f;
			auto &pixel = image.pixels[y * image.w + x];
			uint32_t out = pixel & 0xff000000;
			for (int shift = 0; shift < 24; shift += 8)
			{
				const float base = float((pixel >> shift) & 255);
				const float tint = wood ? (shift == 0 ? 7.f : shift == 8 ? -4.f : -12.f) : 0.f;
				out |= uint32_t(std::clamp(base * .87f + variation + tint, 0.f, 255.f)) << shift;
			}
			pixel = out;
		}
}

// How thick the blood of the nightstick is at a stage, 1024 x 1024. Empty if it is missing.
static std::vector<uint8_t> NightstickBlood(int stage)
{
	constexpr size_t size = 1024 * 1024;
	auto module = reinterpret_cast<HMODULE>(&__ImageBase);
	auto resource = FindResourceA(module, "NIGHTSTICK_BLOOD", MAKEINTRESOURCEA(10));
	auto data = resource ? static_cast<const uint8_t *>(LockResource(LoadResource(module, resource))) : nullptr;
	if (!data)
		return {};

	// Stages 2 to 7 follow each other. A run of zeros is a zero and its length.
	const auto end = data + SizeofResource(module, resource);
	const size_t first = size * (stage - 2);
	std::vector<uint8_t> result(size);
	size_t at = 0;
	while (data < end && at < first + size)
	{
		if (*data)
		{
			if (at >= first)
				result[at - first] = *data;
			at++, data++;
			continue;
		}
		if (end - data < 2)
			break;
		at += data[1];
		data += 2;
	}
	return at >= first + size ? result : std::vector<uint8_t>{};
}

// Thin blood stains the rubber under it, thick blood covers it and gets nearly black.
static void PaintNightstick(Image_t &image, const std::vector<uint8_t> &blood)
{
	for (size_t i = 0; i < blood.size(); i++)
	{
		if (!blood[i])
			continue;

		const float thick = blood[i] / 255.0f;
		const uint32_t pixel = image.pixels[i];
		const float rgb[] = { float(pixel & 255), float(pixel >> 8 & 255), float(pixel >> 16 & 255) };
		const float light = 0.7f + std::min((rgb[0] + rgb[1] + rgb[2]) / 240.0f, 1.5f) * 0.5f;
		const float body = std::clamp((thick - 0.28f) / 0.38f, 0.0f, 1.0f);
		const float clot = std::clamp((thick - 0.74f) / 0.22f, 0.0f, 1.0f);
		const float alpha = std::min(thick * 2.6f, 1.0f) * 0.96f;

		uint32_t noise = uint32_t(i) * 2654435761u;
		noise = (noise ^ noise >> 15) * 2246822519u;
		const float grain = 0.95f + (noise >> 24) / 255.0f * 0.1f;

		static constexpr float c_stain[] = { 0.86f, 0.34f, 0.27f }, c_add[] = { 20.0f, 3.5f, 2.5f };
		static constexpr float c_body[] = { 74.0f, 9.0f, 8.0f }, c_clot[] = { 30.0f, 5.0f, 5.0f };

		uint32_t result = pixel & 0xFF000000;
		for (int c = 0; c < 3; c++)
		{
			const float film = rgb[c] * c_stain[c] + c_add[c];
			const float color = Mix(Mix(film, c_body[c] * light, body), c_clot[c] * light, clot) * grain;
			result |= uint32_t(std::clamp(Mix(rgb[c], color, alpha), 0.0f, 255.0f)) << (c * 8);
		}
		image.pixels[i] = result;
	}
}

std::vector<Image_t> Blood::Paint(const Shape_t &shape, int texture, int stage, const Image_t &source)
{
	std::vector<Image_t> result;
	const bool hand = shape.kinds[texture] != TEXTURE_WEAPON;
	const auto layout = shape.layouts[texture];
	const bool highDetail = (layout == Shape_t::Layout::Axe && stage >= 6) || layout == Shape_t::Layout::Shovel;
	result.push_back(Enlarge(source, shape.pickup ? 512 : highDetail ? 2048 : 1024));

	Image_t &image = result.front();
	const int w = image.w, h = image.h;

	if (layout == Shape_t::Layout::Shovel && source.w <= 256 && source.h <= 256)
		DetailShovel(image);
	if (stage == 1)
	{
		while (result.back().w > 1 || result.back().h > 1)
			result.push_back(Halve(result.back()));
		return result;
	}

	if (layout == Shape_t::Layout::Nightstick && source.w == source.h && 1024 % source.w == 0)
	{
		const auto blood = NightstickBlood(std::clamp(stage, 2, 7));
		if (!blood.empty())
		{
			if (w != 1024)
				image = Enlarge(source, 1024);
			PaintNightstick(image, blood);
			while (image.w > w)
				image = Halve(image);
			while (result.back().w > 1 || result.back().h > 1)
				result.push_back(Halve(result.back()));
			return result;
		}
	}

	const TextureKind_t kind = shape.kinds[texture];
	Stage_t look = c_stages[std::clamp(stage, 2, 7) - 2];
	const Vec3 axis = (shape.grip - shape.end) * (1.0f / shape.length);
	const Vec3 side = Cross(axis, std::abs(axis[2]) < 0.9f ? Vec3{0, 0, 1} : Vec3{0, 1, 0});
	const Vec3 unit = side * (1.0f / std::max(Length(side), 0.0001f));
	const Projection_t plane{ axis, unit, Cross(axis, unit) };

	// Only two scanlines are needed for the diagonal highlight. Avoid
	// allocating a full 2048-square array of points per background job.
	if (layout != Shape_t::Layout::Projected && layout != Shape_t::Layout::Nightstick)
	{
		const auto edges = layout == Shape_t::Layout::Axe ? BladeEdges(shape, texture, w, h) : std::vector<uint8_t>{};
		std::vector<Point_t> row(w), below(w);
		for (int y = h - 1; y >= 0; --y)
		{
			for (int x = 0; x < w; ++x)
			{
				auto &point = row[x];
				point = OnAtlas(layout, look, (x+.5f)/w, (y+.5f)/h);
				if (!edges.empty() && edges[y*w+x] < 255)
				{
					const float edge = edges[y*w+x] / 255.f;
					point.thick *= Step(.05f, .65f, edge + .7f*(point.clot-.5f));
				}
				if (point.thick <= 0.f)
					continue;
				const float slope = y+1 < h && x+1 < w ? below[x+1].thick - point.thick : 0.f;
				auto &pixel = image.pixels[y*w+x];
				pixel = Color(pixel, point, slope, false);
			}
			row.swap(below);
		}
		SharpenWeapon(image);
		while (result.back().w > 1 || result.back().h > 1)
			result.push_back(Halve(result.back()));
		return result;
	}

	std::vector<Point_t> points(w * h);
	std::vector<uint8_t> is_done(w * h);

	// A little more than the triangle, so no clean line is left at its edges.
	// Extend the hammer's projection into the texture gutter so minification
	// doesn't sample clean pixels along the boundaries of the UV islands.
	const float Margin = !hand && shape.hammerGrip >= 0 ? 4.f : 1.5f;

	for (int pass = 0; pass < 2; pass++)
	{
		for (auto &&triangle : shape.triangles)
		{
			if (triangle.texture != texture)
				continue;

			float x[3], y[3];
			for (int i = 0; i < 3; i++)
			{
				x[i] = triangle.uv[i][0] * w;
				y[i] = triangle.uv[i][1] * h;
			}

			const float area = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2]);
			if (std::fabs(area) < 1e-6f)
				continue;

			// How large a pixel is on the weapon
			const float texel = std::sqrt(Length(Cross(triangle.pos[1] - triangle.pos[0], triangle.pos[2] - triangle.pos[0])) / std::fabs(area));

			// How much each weight changes from one pixel to the next
			const float ax = (y[1] - y[2]) / area, ay = (x[2] - x[1]) / area;
			const float bx = (y[2] - y[0]) / area, by = (x[0] - x[2]) / area;
			const float margin = pass ? Margin : 0.02f;
			const float limit[3] = { -margin * std::hypot(ax, ay), -margin * std::hypot(bx, by), -margin * std::hypot(ax + bx, ay + by) };

			const int left = std::max(static_cast<int>(std::floor(std::min({ x[0], x[1], x[2] }) - margin)), 0);
			const int right = std::min(static_cast<int>(std::ceil(std::max({ x[0], x[1], x[2] }) + margin)), w - 1);
			const int top = std::max(static_cast<int>(std::floor(std::min({ y[0], y[1], y[2] }) - margin)), 0);
			const int bottom = std::min(static_cast<int>(std::ceil(std::max({ y[0], y[1], y[2] }) + margin)), h - 1);

			for (int py = top; py <= bottom; py++)
			{
				for (int px = left; px <= right; px++)
				{
					const int at = py * w + px;
					if (is_done[at])
						continue;

					const float dx = px + 0.5f - x[2], dy = py + 0.5f - y[2];
					const float a = ax * dx + ay * dy, b = bx * dx + by * dy, c = 1.0f - a - b;
					if (a < limit[0] || b < limit[1] || c < limit[2])
						continue;

					is_done[at] = 1;

					if (shape.switchblade && kind == TEXTURE_WEAPON)
					{
						image.pixels[at] = SwitchbladeColor(image.pixels[at], (px + 0.5f) / w, (py + 0.5f) / h, stage);
						continue;
					}

					const Vec3 pos = triangle.pos[0] * a + triangle.pos[1] * b + triangle.pos[2] * c;
					points[at] = kind == TEXTURE_WEAPON ? OnWeapon(shape, look, plane, pos, texel) : OnHand(shape, kind == TEXTURE_SLEEVE, pos, texel);
					// Keep the original hammer streaks continuous around the grip,
					// but narrow the translucent fringe over the wood grain.
					if (texture == shape.hammerGrip)
					{
						auto &depth = points[at].thick;
						depth *= Step(.08f, .29f, depth);
					}
				}
			}
		}
	}

	for (int y = 0; y < h; y++)
	{
		for (int x = 0; x < w; x++)
		{
			const int at = y * w + x;
			if (points[at].thick <= 0.0f)
				continue;

			// The side that faces the light shines, the other one is darker.
			const int next = (y + 1 < h ? w : 0) + (x + 1 < w ? 1 : 0);
			const float slope = is_done[at + next] ? points[at + next].thick - points[at].thick : 0.0f;
			image.pixels[at] = Color(image.pixels[at], points[at], slope, shape.has_two_ends && kind == TEXTURE_WEAPON);
		}
	}

	if (!hand)
		SharpenWeapon(image);
	while (result.back().w > 1 || result.back().h > 1)
		result.push_back(Halve(result.back()));

	return result;
}
