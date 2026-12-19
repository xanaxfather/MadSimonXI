#include "blood_paint.hpp"

#include "core/global.hpp"

#include <algorithm>
#include <cmath>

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

static std::string Lower(const char *text)
{
	std::string result = text;
	std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
	return result;
}

static bool Has(const std::string &text, std::initializer_list<const char *> parts)
{
	return std::any_of(parts.begin(), parts.end(), [&](const char *part) { return text.find(part) != text.npos; });
}

TextureKind_t Blood::KindOf(const char *texture)
{
	const std::string name = Lower(texture);

	if (Has(name, { "handle" }))
		return TEXTURE_WEAPON;
	if (Has(name, { "sleeve" }))
		return TEXTURE_SLEEVE;

	return Has(name, { "finger", "glove", "hand", "diffuse" }) ? TEXTURE_HAND : TEXTURE_WEAPON;
}

std::shared_ptr<const Shape_t> Blood::ReadShape(const std::vector<uint8_t> &model, const std::string &name)
{
	const auto base = model.data();
	const auto header = reinterpret_cast<const studiohdr_t *>(base);

	if (header->numbones <= 0 || header->numbones > MAXSTUDIOBONES || header->numseq <= 0 || header->numtextures <= 0)
		return nullptr;

	// The pose
	const auto sequences = reinterpret_cast<const mstudioseqdesc_t *>(base + header->seqindex);
	const mstudioanim_t *anims = nullptr;

	for (int i = 0; i < header->numseq && !anims; i++)
	{
		if (!sequences[i].seqgroup && Has(Lower(sequences[i].label), { "idle" }))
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
				const auto first = reinterpret_cast<const mstudioanimvalue_t *>(reinterpret_cast<const uint8_t *>(&anims[i]) + anims[i].offset[k]);
				value[k] += first[1].value * bones[i].scale[k];
			}
		}

		pose[i] = MatrixOf(value);
		if (bones[i].parent >= 0 && bones[i].parent < i)
			pose[i] = Multiply(pose[bones[i].parent], pose[i]);
	}

	// The triangles
	auto shape = std::make_shared<Shape_t>();

	const auto textures = reinterpret_cast<const mstudiotexture_t *>(base + header->textureindex);
	const auto skins = reinterpret_cast<const short *>(base + header->skinindex);

	for (int i = 0; i < header->numtextures; i++)
		shape->kinds.push_back(KindOf(textures[i].name));

	std::vector<Shape_t::Triangle_t> weapon, hands;
	const auto parts = reinterpret_cast<const mstudiobodyparts_t *>(base + header->bodypartindex);

	for (int p = 0; p < header->numbodyparts; p++)
	{
		const auto models = reinterpret_cast<const mstudiomodel_t *>(base + parts[p].modelindex);

		for (int m = 0; m < parts[p].nummodels; m++)
		{
			const auto &sub = models[m];
			const auto vertices = reinterpret_cast<const float(*)[3]>(base + sub.vertindex);
			const auto owners = base + sub.vertinfoindex;

			std::vector<Vec3> placed(sub.numverts);
			for (int v = 0; v < sub.numverts; v++)
				placed[v] = Transform(pose[std::min<int>(owners[v], header->numbones - 1)], vertices[v]);

			const auto meshes = reinterpret_cast<const mstudiomesh_t *>(base + sub.meshindex);
			for (int n = 0; n < sub.nummesh; n++)
			{
				const int texture = skins[meshes[n].skinref];
				const float s = 1.0f / textures[texture].width, t = 1.0f / textures[texture].height;

				// A strip, or a fan if the number is negative: vertex, normal, s, t
				auto commands = reinterpret_cast<const short *>(base + meshes[n].triindex);
				while (const int count = *commands++)
				{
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
	const std::string lower = Lower(name.c_str());

	shape->end = farthest(shape->grip);
	Vec3 other = farthest(shape->end);

	if (Has(lower, { "branch", "shovel" }))
		std::swap(shape->end, other);

	shape->has_two_ends = Has(lower, { "nightstick" });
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
static float Drops(const Vec3 &p, uint32_t seed, float chance, float smallest, float largest)
{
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

				best = std::max(best, (radius - Length(p - center)) / (radius * 0.25f));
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
	{ 0.30f, 0.50f, 0.00f, 0.10f },
	{ 0.45f, 0.57f, 0.10f, 0.22f },
	{ 0.62f, 0.63f, 0.20f, 0.36f },
	{ 0.80f, 0.68f, 0.32f, 0.50f },
	{ 1.00f, 0.73f, 0.44f, 0.65f },
	{ 1.15f, 0.78f, 0.56f, 0.80f },
};

struct Point_t
{
	float smear, drop;
	float fine; // Makes the edges rough and the color uneven
};

static float Smear(float noise, float fine, float amount)
{
	return std::clamp((amount - (1.0f - noise) + (fine - 0.5f) * 0.22f) / 0.22f, 0.0f, 1.0f);
}

static float Fine(const Vec3 &rel, float size)
{
	return Noise(rel * (1.0f / (size * 0.42f)), 21) * 0.6f + Noise(rel * (1.0f / (size * 0.2f)), 22) * 0.4f;
}

static Point_t OnWeapon(const Shape_t &shape, const Stage_t &stage, const Vec3 &axis, const Vec3 &pos)
{
	const Vec3 rel = pos - shape.end;
	const float along = Dot(rel, axis), size = shape.size, reach = stage.reach * shape.reach;

	float edge = 1.0f - Step(reach * 0.15f, reach, along / shape.length);
	if (shape.has_two_ends)
		edge = std::max(edge, 1.0f - Step(reach * 0.15f, reach, (shape.length + shape.other_length - along) / shape.other_length));

	Point_t point{ 0.0f, 0.0f, Fine(rel, size) };

	// It runs along the weapon, so it is stretched in that direction.
	if (const float amount = Mix(stage.at_hand, stage.at_end, edge); amount > 0.12f)
	{
		const Vec3 p = (rel - axis * along) * (1.0f / (size * 1.7f)) + axis * (along / (size * 6.0f));
		point.smear = Smear(RoughNoise(p, 11), point.fine, amount);
	}

	const float chance = stage.drops * Mix(0.2f, 1.0f, edge);
	point.drop = std::max(Drops(rel * (1.0f / (size * 1.3f)), 31, chance, 0.08f, 0.30f), Drops(rel * (1.0f / (size * 0.6f)), 41, chance, 0.10f, 0.32f));
	return point;
}

static Point_t OnHand(const Shape_t &shape, bool is_sleeve, const Vec3 &pos)
{
	const Vec3 rel = pos - shape.grip;
	const float size = shape.size, close = 1.0f - Step(5.0f, 24.0f, Length(rel) / size);

	Point_t point{ 0.0f, 0.0f, Fine(rel, size) };

	if (const float amount = is_sleeve ? 0.55f * close : Mix(0.30f, 0.66f, close); amount > 0.12f)
		point.smear = Smear(RoughNoise(rel * (1.0f / (size * 2.4f)), 51), point.fine, amount);

	const float chance = 0.55f * Mix(is_sleeve ? 0.1f : 0.3f, 1.0f, close);
	point.drop = std::max(Drops(rel * (1.0f / (size * 1.4f)), 61, chance, 0.08f, 0.30f), Drops(rel * (1.0f / (size * 0.7f)), 71, chance, 0.10f, 0.32f));
	return point;
}

static uint32_t Color(uint32_t pixel, const Point_t &point)
{
	const float thick = std::max(point.smear, point.drop * 0.75f);
	if (thick <= 0.0f)
		return pixel;

	float rgb[3] = { float(pixel & 0xFF), float(pixel >> 8 & 0xFF), float(pixel >> 16 & 0xFF) };
	const float light = (rgb[0] * 0.3f + rgb[1] * 0.59f + rgb[2] * 0.11f) / 255.0f;

	// Thin blood is bright and lets the picture through.
	static constexpr float c_thin[3] = { 150.0f, 8.0f, 6.0f }, c_thick[3] = { 78.0f, 2.0f, 3.0f };
	const float depth = Step(0.25f, 1.0f, thick);
	const float alpha = Step(0.0f, 0.18f, thick) * Mix(0.62f, 0.95f, thick) * Mix(0.82f, 1.0f, point.fine);
	const float shade = Mix(0.62f, 1.05f, point.fine) * (0.65f + 0.85f * light);

	uint32_t result = pixel & 0xFF000000;
	for (int i = 0; i < 3; i++)
	{
		const float value = Mix(rgb[i], Mix(c_thin[i], c_thick[i], depth) * shade, alpha);
		result |= static_cast<uint32_t>(std::clamp(value, 0.0f, 255.0f)) << (i * 8);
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

std::vector<Image_t> Blood::Paint(const Shape_t &shape, int texture, int stage, const Image_t &source)
{
	std::vector<Image_t> result;
	result.push_back(Enlarge(source, 512));

	Image_t &image = result.front();
	const int w = image.w, h = image.h;

	const TextureKind_t kind = shape.kinds[texture];
	const Stage_t &look = c_stages[std::clamp(stage, 2, 7) - 2];
	const Vec3 axis = (shape.grip - shape.end) * (1.0f / shape.length);

	std::vector<uint8_t> is_done(w * h);

	// A little more than the triangle, so no clean line is left at its edges.
	constexpr float Margin = 1.5f;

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

					const Vec3 pos = triangle.pos[0] * a + triangle.pos[1] * b + triangle.pos[2] * c;
					const Point_t point = kind == TEXTURE_WEAPON ? OnWeapon(shape, look, axis, pos) : OnHand(shape, kind == TEXTURE_SLEEVE, pos);
					image.pixels[at] = Color(image.pixels[at], point);
				}
			}
		}
	}

	while (result.back().w > 1 || result.back().h > 1)
		result.push_back(Halve(result.back()));

	return result;
}
