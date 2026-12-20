#include "pickup.hpp"
#include <algorithm>
#include <cmath>
#include "core/global.hpp"

#undef min
#undef max

using namespace Blood;

Image_t U::Gfx::PickupPicture(const std::vector<uint8_t> &file, float yaw, float elevation, const Shape_t *cached)
{
	if (file.size() < sizeof(studiohdr_t))
		return {};
	auto header = reinterpret_cast<const studiohdr_t *>(file.data());
	if (memcmp(file.data(), "IDST", 4) || header->version != 10 ||
		header->length != file.size() || header->textureindex <= 0 || header->numtextures <= 0 ||
		header->textureindex + size_t(header->numtextures) * sizeof(mstudiotexture_t) > file.size())
		return {};
	auto textures = reinterpret_cast<const mstudiotexture_t *>(file.data() + header->textureindex);
	auto owned = cached ? nullptr : ReadShape(file, "", true);
	const auto shape = cached ? cached : owned.get();
	if (!shape || shape->triangles.empty())
		return {};

	const float c = std::cos(yaw), s = std::sin(yaw), h = std::cos(elevation), v = std::sin(elevation);
	auto project = [&](const Vec3 &p) -> Vec3 {
		const float side = c * p[0] + s * p[1];
		return { -s * p[0] + c * p[1], v * side - h * p[2], h * side + v * p[2] };
	};
	const int size = cached ? 256 : 128;
	float left = 1e8f, top = left, right = -left, bottom = right, extent;
	if (!cached)
	{
		for (auto &face : shape->triangles)
			for (auto &vertex : face.pos)
			{
				auto p = project(vertex);
				left = std::min(left, p[0]);
				top = std::min(top, p[1]);
				right = std::max(right, p[0]);
				bottom = std::max(bottom, p[1]);
			}
		extent = std::max({right - left, bottom - top, 0.01f});
	}
	else
	{
		// A fixed bounding sphere keeps the model from pulsing as it turns.
		Vec3 lo = shape->triangles.front().pos[0], hi = lo;
		for (const auto &face : shape->triangles)
			for (const auto &p : face.pos)
				for (int k = 0; k < 3; ++k)
				{
					lo[k] = std::min(lo[k], p[k]);
					hi[k] = std::max(hi[k], p[k]);
				}
		Vec3 center{};
		float radius = 0;
		for (int k = 0; k < 3; ++k)
		{
			center[k] = (lo[k] + hi[k]) * .5f;
			radius += (hi[k]-lo[k]) * (hi[k]-lo[k]);
		}
		const auto p = project(center);
		left = right = p[0];
		top = bottom = p[1];
		extent = std::max(.01f, sqrtf(radius));
	}
	const float scale = (size - 8) / extent;
	auto screen = [&](const Vec3 &p) {
		auto q = project(p);
		q[0] = (q[0] - (left + right) * 0.5f) * scale + size / 2;
		q[1] = (q[1] - (top + bottom) * 0.5f) * scale + size / 2;
		return q;
	};

	Image_t image{ size, size, std::vector<uint32_t>(size * size) };
	std::vector<float> depth(size * size, -1e8f);
	for (auto &face : shape->triangles)
	{
		if (face.texture < 0 || face.texture >= header->numtextures)
			return {};
		auto &tex = textures[face.texture];
		if (tex.index < 0 || tex.width <= 0 || tex.height <= 0 || tex.width > 4096 || tex.height > 4096 ||
			size_t(tex.index) + tex.width * tex.height + 768 > file.size())
			return {};
		const auto indices = file.data() + tex.index, palette = indices + tex.width * tex.height;
		auto a = screen(face.pos[0]), b = screen(face.pos[1]), d = screen(face.pos[2]);
		const float bx = b[0]-a[0], by = b[1]-a[1], dx = d[0]-a[0], dy = d[1]-a[1];
		const float det = bx * dy - by * dx;
		if (std::abs(det) < 0.00001f)
			continue;

		// How much each corner counts changes evenly along a line, so every line starts
		// and ends at the edges of the triangle and only adds up in between.
		constexpr float Edge = -0.0001f;
		const float du = dy / det, dw = -by / det, dt = -du - dw;
		const float dz = du * (b[2] - a[2]) + dw * (d[2] - a[2]);
		const float to_s = float(tex.width), to_t = float(tex.height);
		const float s0 = face.uv[0][0] * to_s, su = face.uv[1][0] * to_s - s0, sw = face.uv[2][0] * to_s - s0;
		const float t0 = face.uv[0][1] * to_t, tu = face.uv[1][1] * to_t - t0, tw = face.uv[2][1] * to_t - t0;
		const float ds = du * su + dw * sw, dv = du * tu + dw * tw;
		const bool is_masked = tex.flags & STUDIO_NF_MASKED;

		const int last = std::min(int(std::max({a[1], b[1], d[1]})), size - 1);
		for (int y = std::max(int(std::min({a[1], b[1], d[1]})), 0); y <= last; y++)
		{
			const float u0 = (-a[0] * dy - (y - a[1]) * dx) / det, w0 = ((y - a[1]) * bx + a[0] * by) / det;
			float from = std::max(std::min({a[0], b[0], d[0]}), 0.0f), to = std::min(std::max({a[0], b[0], d[0]}), size - 1.0f);
			auto clip = [&](float at_zero, float step)
			{
				if (step > 0)
					from = std::max(from, (Edge - at_zero) / step);
				else if (step < 0)
					to = std::min(to, (Edge - at_zero) / step);
				else if (at_zero < Edge)
					to = -1;
			};
			clip(u0, du);
			clip(w0, dw);
			clip(1 - u0 - w0, dt);

			int x = int(std::ceil(from));
			const int end = to < 0 ? -1 : int(to);
			if (x > end)
				continue;

			const float u = u0 + x * du, w = w0 + x * dw;
			float z = a[2] + u * (b[2] - a[2]) + w * (d[2] - a[2]);
			float across = s0 + u * su + w * sw, down = t0 + u * tu + w * tw;
			for (int at = y * size + x; x <= end; x++, at++, z += dz, across += ds, down += dv)
			{
				if (z < depth[at])
					continue;
				const int index = indices[std::clamp(int(down), 0, tex.height - 1) * tex.width + std::clamp(int(across), 0, tex.width - 1)];
				if (index == 255 && is_masked)
					continue;
				auto rgb = palette + 3 * index;
				image.pixels[at] = 0xff000000u | rgb[0] | rgb[1] << 8 | rgb[2] << 16;
				depth[at] = z;
			}
		}
	}
	return image;
}
