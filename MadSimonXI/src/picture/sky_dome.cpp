#include "sky_dome.hpp"
#include "picture_internal.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "common/settings.hpp"

//
// The sky of most maps is no sky box but a ball around everything, models/props/sky_sphere*.mdl.
// Its picture is laid around it like a map of the world, so the whole width of it comes together
// in one point straight above. The 16 triangles there each show a slanted piece of it that does
// not go on in the next one: a star of hard wedges when looking up.
//
// Here the rows near the two poles are calculated again. Close to a pole each row is smoothed as
// far as it is squeezed, and each triangle gets the piece that fits to its neighbours. The clouds
// further down and the files stay as they are.
//
// Lightning is a second ball, sky_blixt.mdl, with a picture for each step of a flash. Its left and
// right end do not fit, which was a hard line down the sky, so the ends of all of them are blended.
//

namespace
{
	using Pixels_t = std::vector<BYTE>; // Red, green, blue and alpha

	struct Corner_t { float u, v; };
	struct Wedge_t { Corner_t pole, left, right; }; // Parts of the width and the height

	struct Fixed_t
	{
		Pixels_t original, better;
		int w, h;
		bool is_better;
	};

	cvar_t *gOn;
	std::unordered_map<GLuint, Fixed_t> gFixed;
	std::unordered_set<const model_s *> gSeen; // Of this map
	std::unordered_map<GLuint, float> gBright; // The pictures of the lightning
	float gFlash, gFlashTime;
	bool gWasOn;

	std::map<int, std::vector<Wedge_t>> FindWedges(const studiohdr_t *header)
	{
		std::map<int, std::vector<Wedge_t>> found;
		const auto data = reinterpret_cast<const BYTE *>(header);
		const auto textures = reinterpret_cast<const mstudiotexture_t *>(data + header->textureindex);
		const auto skins = reinterpret_cast<const short *>(data + header->skinindex);
		const auto parts = reinterpret_cast<const mstudiobodyparts_t *>(data + header->bodypartindex);

		for (int i = 0; i < header->numbodyparts; i++)
		{
			const auto version = reinterpret_cast<const mstudiomodel_t *>(data + parts[i].modelindex);
			const auto meshes = reinterpret_cast<const mstudiomesh_t *>(data + version->meshindex);
			for (int k = 0; k < version->nummesh; k++)
			{
				for (int family = 0; family < header->numskinfamilies; family++)
				{
					const int number = skins[family * header->numskinref + meshes[k].skinref];
					if (number < 0 || number >= header->numtextures)
						continue;
					const float w = static_cast<float>(max(textures[number].width, 1)), h = static_cast<float>(max(textures[number].height, 1));

					const auto add = [&](const short *a, const short *b, const short *c)
					{
						const short *all[] = { a, b, c };
						for (int n = 0; n < 3; n++)
						{
							const auto pole = all[n], one = all[(n + 1) % 3], two = all[(n + 2) % 3];
							if (one[3] != two[3] || one[2] == two[2] || pole[3] == one[3] || (pole[3] > 1 && pole[3] < h - 2))
								continue;
							const auto left = one[2] < two[2] ? one : two, right = left == one ? two : one;
							const auto at = [&](const short *corner) { return Corner_t { corner[2] / w, corner[3] / h }; };
							found[number].push_back({ at(pole), at(left), at(right) });
						}
					};

					// Strips and fans, four numbers for each corner
					auto command = reinterpret_cast<const short *>(data + meshes[k].triindex);
					while (const int count = *command++)
					{
						const int corners = abs(count);
						for (int n = 2; n < corners; n++)
							add(command + (count < 0 ? 0 : (n - 2) * 4), command + (n - 1) * 4, command + n * 4);
						command += corners * 4;
					}
				}
			}
		}
		return found;
	}

	// The mean of a part of a row, which goes on at the other end
	struct Row_t
	{
		std::vector<float> sums; // Four for each pixel
		int w;

		Row_t(const BYTE *row, int width) : sums((width + 1) * 4), w(width)
		{
			for (int x = 0; x < w * 4; x++)
				sums[x + 4] = sums[x] + row[x];
		}

		float SumTo(float x, int k) const
		{
			const float rounds = std::floor(x / w);
			x -= rounds * w;
			const int whole = min(static_cast<int>(x), w - 1);
			const float a = sums[whole * 4 + k], b = sums[whole * 4 + 4 + k];
			return rounds * sums[w * 4 + k] + a + (b - a) * (x - whole);
		}

		void Mean(float middle, float half, BYTE *to) const
		{
			half = std::clamp(half, 0.5f, w * 0.5f);
			for (int k = 0; k < 4; k++)
				to[k] = static_cast<BYTE>(std::clamp((SumTo(middle + half, k) - SumTo(middle - half, k)) / (2.0f * half) + 0.5f, 0.0f, 255.0f));
		}
	};

	// Half of what a row is smoothed by: always the same piece of the sky, and nothing far from a pole
	float WidthOf(float v, int w)
	{
		constexpr float Piece = 14.0f; // Degrees
		const float degrees = min(v, 1.0f - v) * 180.0f;
		float part = std::clamp((degrees - 7.6f) / 42.0f, 0.0f, 1.0f);
		part = 1.0f - part * part * (3.0f - 2.0f * part);
		return Piece * 0.5f * part / max(std::sin(degrees * 0.017453293f), 0.001f) * w / 360.0f;
	}

	// Both ends of a row meet half way, over a part of the sky that is too wide to see it
	void JoinEnds(Pixels_t &pixels, int w, int h)
	{
		const int wide = w / 8, edge = max(w / 96, 1);
		std::vector<float> steps(h * 3);
		for (int y = 0; y < h; y++)
			for (int x = 0; x < edge; x++)
				for (int k = 0; k < 3; k++)
					steps[y * 3 + k] += (pixels[(y * w + w - 1 - x) * 4 + k] - pixels[(y * w + x) * 4 + k]) / static_cast<float>(edge);
		for (int y = 0; y < h; y++)
			for (int k = 0; k < 3; k++)
			{
				float step = 0.0f;
				int rows = 0;
				for (int n = max(y - 4, 0); n <= min(y + 4, h - 1); n++, rows++)
					step += steps[n * 3 + k];
				step *= 0.5f / rows;
				for (int x = 0; x < wide; x++)
				{
					const float part = 1.0f - static_cast<float>(x) / wide, add = step * part * part * (3.0f - 2.0f * part);
					auto &left = pixels[(y * w + x) * 4 + k], &right = pixels[(y * w + w - 1 - x) * 4 + k];
					left = static_cast<BYTE>(std::clamp(left + add + 0.5f, 0.0f, 255.0f));
					right = static_cast<BYTE>(std::clamp(right - add + 0.5f, 0.0f, 255.0f));
				}
			}
	}

	Pixels_t Improve(const Pixels_t &source, int w, int h, const std::vector<Wedge_t> &wedges)
	{
		Pixels_t from = source;
		JoinEnds(from, w, h);
		Pixels_t to = from;
		for (int y = 0; y < h; y++)
		{
			const float v = (y + 0.5f) / h;
			const Row_t row(&from[y * w * 4], w);
			const float half = WidthOf(v, w);
			if (half > 0.5f)
				for (int x = 0; x < w; x++)
					row.Mean(x + 0.5f, half, &to[(y * w + x) * 4]);

			for (const auto &wedge : wedges)
			{
				const float part = (v - wedge.pole.v) / (wedge.left.v - wedge.pole.v);
				if (part > 1.0f || part < -0.1f)
					continue;
				const float s = max(part, 0.0f);
				const float left = wedge.pole.u + (wedge.left.u - wedge.pole.u) * s, right = wedge.pole.u + (wedge.right.u - wedge.pole.u) * s;

				// What is left and right of the triangle is only seen in the soft edge of it
				const int first = max(static_cast<int>(wedge.left.u * w), 0), last = min(static_cast<int>(wedge.right.u * w), w - 1);
				for (int x = first; x <= last; x++)
				{
					const float across = std::clamp(((x + 0.5f) / w - left) / max(right - left, 0.0001f), 0.0f, 1.0f);
					row.Mean((wedge.left.u + (wedge.right.u - wedge.left.u) * across) * w, half, &to[(y * w + x) * 4]);
				}
			}
		}
		return to;
	}

	// The names of the pictures are the same after most map changes, and then they are done already
	void Use(GLuint name, const std::vector<Wedge_t> *wedges, bool wanted)
	{
		using Picture::gl;
		static const auto s_opengl = GetModuleHandleA("opengl32.dll");
		static const auto SubImage = reinterpret_cast<decltype(&::glTexSubImage2D)>(GetProcAddress(s_opengl, "glTexSubImage2D"));
		static const auto Store = reinterpret_cast<decltype(&::glPixelStorei)>(GetProcAddress(s_opengl, "glPixelStorei"));
		static const auto Push = reinterpret_cast<decltype(&::glPushClientAttrib)>(GetProcAddress(s_opengl, "glPushClientAttrib"));
		static const auto Pop = reinterpret_cast<decltype(&::glPopClientAttrib)>(GetProcAddress(s_opengl, "glPopClientAttrib"));
		static const auto Bind = reinterpret_cast<decltype(&::glBindTexture)>(GetProcAddress(s_opengl, "glBindTexture"));
		static const auto IsTexture = reinterpret_cast<decltype(&::glIsTexture)>(GetProcAddress(s_opengl, "glIsTexture"));
		if (!SubImage || !Store || !Push || !Pop || !Bind || !IsTexture || !IsTexture(name))
			return;

		GLint before = 0, w = 0, h = 0, filter = 0;
		gl.GetIntegerv(GL_TEXTURE_BINDING_2D, &before);
		Bind(GL_TEXTURE_2D, name);
		gl.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
		gl.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
		gl.GetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &filter);

		Push(GL_CLIENT_PIXEL_STORE_BIT);
		for (const GLenum option : { GL_PACK_ROW_LENGTH, GL_PACK_SKIP_ROWS, GL_PACK_SKIP_PIXELS, GL_UNPACK_ROW_LENGTH, GL_UNPACK_SKIP_ROWS, GL_UNPACK_SKIP_PIXELS })
			Store(option, 0);
		Store(GL_PACK_ALIGNMENT, 1);
		Store(GL_UNPACK_ALIGNMENT, 1);

		if (w >= 32 && h >= 32 && w <= 4096 && h <= 4096)
		{
			Pixels_t now(static_cast<size_t>(w) * h * 4);
			gl.GetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, now.data());

			auto known = gFixed.find(name);
			if (known != gFixed.end() && (known->second.w != w || known->second.h != h || now != (known->second.is_better ? known->second.better : known->second.original)))
			{
				gFixed.erase(known); // The name has another picture now
				known = gFixed.end();
			}
			if (known == gFixed.end() && wedges)
			{
				Fixed_t fixed { now, Improve(now, w, h, *wedges), w, h, false };
				SubImage(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, fixed.better.data());
				gl.GetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, fixed.better.data()); // As the graphics card keeps it
				SubImage(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, fixed.original.data());
				known = gFixed.emplace(name, std::move(fixed)).first;
			}
			if (known != gFixed.end() && known->second.is_better != wanted)
			{
				auto &fixed = known->second;
				fixed.is_better = wanted;
				SubImage(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, (wanted ? fixed.better : fixed.original).data());
				if (filter != GL_LINEAR && filter != GL_NEAREST && gl.GenerateMipmap)
					gl.GenerateMipmap(GL_TEXTURE_2D);
			}
		}
		Pop();
		Bind(GL_TEXTURE_2D, before);
	}
}

void SkyDome::Register()
{
	gOn = Settings::Register("smn_smooth_sky", "1");
	G::Engine.pfnAddCommand("smn_smooth_sky_state", [] {
		int better = 0;
		for (const auto &[name, fixed] : gFixed)
			better += fixed.is_better;
		G::Engine.Con_Printf("Pictures of the sky: %d, smoothed: %d\n", static_cast<int>(gFixed.size()), better); });
}

void SkyDome::Reset()
{
	gSeen.clear();
	gFlash = 0.0f;
}

float SkyDome::Flash()
{
	const float now = G::Engine.GetClientTime();
	return now >= gFlashTime && now < gFlashTime + 0.2f ? gFlash : 0.0f;
}

void SkyDome::Seen(const cl_entity_s *entity, const model_s *model, const studiohdr_t *header)
{
	if (!model || !header || !gOn || _strnicmp(model->name, "models/props/sky_", 17) || header->numtextures <= 0)
		return;
	const bool is_flash = !_stricmp(model->name, "models/props/sky_blixt.mdl");
	if (!is_flash && _strnicmp(model->name + 17, "sphere", 6))
		return;

	const bool wanted = gOn->value > 0.0f;
	if (wanted != gWasOn)
	{
		gWasOn = wanted;
		gSeen.clear();
	}
	const auto textures = reinterpret_cast<const mstudiotexture_t *>(reinterpret_cast<const BYTE *>(header) + header->textureindex);
	if (is_flash && entity)
	{
		const int skin = std::clamp(static_cast<int>(entity->curstate.skin), 0, max(header->numskinfamilies - 1, 0));
		const int number = reinterpret_cast<const short *>(reinterpret_cast<const BYTE *>(header) + header->skinindex)[skin * header->numskinref];
		const auto bright = number >= 0 && number < header->numtextures ? gBright.find(textures[number].index) : gBright.end();
		gFlash = bright != gBright.end() ? bright->second : 0.0f;
		gFlashTime = G::Engine.GetClientTime();
	}
	if (!gSeen.insert(model).second || !Picture::HasGl())
		return;

	for (const auto &[number, wedges] : FindWedges(header))
		if (textures[number].index > 0)
		{
			Use(textures[number].index, wanted ? &wedges : nullptr, wanted);
			if (const auto known = gFixed.find(textures[number].index); is_flash && known != gFixed.end())
			{
				double sum = 0.0;
				for (size_t i = 0; i < known->second.original.size(); i += 4)
					sum += known->second.original[i] + known->second.original[i + 1] + known->second.original[i + 2];
				gBright[textures[number].index] = static_cast<float>(sum / (max(known->second.original.size() / 4, size_t(1)) * 765.0));
			}
		}
}
