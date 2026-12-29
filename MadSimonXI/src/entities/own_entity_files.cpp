#include "own_entities.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "npc/npc_internal.hpp"
#include "skins/packs.hpp"

#include "utils/ent_utils.hpp"
#include "utils/file_utils.hpp"
#include "utils/text_utils.hpp"

namespace fs = std::filesystem;
using namespace OwnEntities;

static bool HasFile(const std::string &name)
{
	std::error_code error;
	return fs::is_regular_file(U::File::InMod(name), error);
}

// A model can lie next to the text file, in the folder models, or be named with its whole path.
static std::string FindModel(const std::string &name)
{
	for (const char *folder : { "madsimon/entities/", "", "models/" })
		if (const auto path = folder + name; path.ends_with(".mdl") && HasFile(path))
			return path;
	return {};
}

// Returns what is wrong with the line, or nothing.
static const char *ReadLine(Own_t &own, const std::vector<std::string> &words)
{
	static const std::pair<const char *, std::string Own_t::*> c_texts[] = { { "name", &Own_t::name }, { "help", &Own_t::help }, { "base", &Own_t::base }, { "kind", &Own_t::kind }, { "animation", &Own_t::animation } };

	struct Number_t { const char *name; float Own_t::*member; float low, high; };
	static const Number_t c_numbers[] =
	{
		{ "health", &Own_t::health, 1.0f, 100000.0f }, { "speed", &Own_t::speed, 0.1f, 4.0f }, { "damage", &Own_t::damage, 0.0f, 100.0f },
		{ "size", &Own_t::size, 0.1f, 5.0f }, { "opacity", &Own_t::opacity, 0.0f, 1.0f },
	};

	const auto key = U::Text::Lower(words[0]);
	const size_t count = words.size() - 1;
	const auto number = [&](size_t i) { return static_cast<float>(atof(words[i].c_str())); };

	for (const auto &[name, member] : c_texts)
	{
		if (key != name)
			continue;
		if (count != 1)
			return "needs one value. Put it in quotes if it has spaces";
		own.*member = words[1];
		return nullptr;
	}

	for (const auto &value : c_numbers)
	{
		if (key != value.name)
			continue;
		if (count != 1)
			return "needs one number";
		own.*value.member = std::clamp(number(1), value.low, value.high);
		return nullptr;
	}

	if (key == "model")
	{
		own.model = count == 1 ? FindModel(words[1]) : "";
		return own.model.empty() ? "needs a file that ends with .mdl, in madsimon/entities or in models" : nullptr;
	}
	if (key == "body" || key == "skin")
	{
		if (count != 1)
			return "needs one number";
		(key == "body" ? own.body : own.skin) = std::clamp(atoi(words[1].c_str()), 0, 255);
		return nullptr;
	}
	if (key == "texture")
	{
		if (count != 2 || !words[2].ends_with(".bmp") || words[2].find_first_of("/\\:") != std::string::npos)
			return "needs a model texture name and an indexed .bmp next to the entity";
		own.textures.emplace_back(words[1], words[2]);
		return nullptr;
	}
	if (key == "pose")
	{
		if (count != 6 || words[1].empty() || words[1].size() > 32)
			return "needs a bone name, scale, lift, angle, swing and cycles per second";
		float values[5];
		for (int i = 0; i < 5; i++)
		{
			char *end;
			values[i] = std::strtof(words[i + 2].c_str(), &end);
			if (end == words[i + 2].c_str() || *end || !std::isfinite(values[i]))
				return "needs five finite numbers after the bone name";
		}
		const auto &[scale, lift, angle, swing, hz] = values;
		if (scale < .1f || scale > 4 || std::abs(lift) > 48 || std::abs(angle) > 360 || std::abs(swing) > 180 || hz < 0 || hz > 10)
			return "pose values out of range (see docs/custom-entities.md)";
		own.poses.push_back({ words[1], scale, lift, angle, swing, hz });
		return nullptr;
	}
	if (key == "eyes")
	{
		if (count != 3 && count != 6)
			return "needs three numbers for each of one or two eyes: seen from the bone of the head";
		std::vector<Vector> eyes;
		for (int i = 1; i <= count; i += 3)
		{
			eyes.emplace_back(number(i), number(i + 1), number(i + 2));
			if (!(eyes.back().Length() <= 64.0f)) // Also what is no number
				return "eyes are too far from the head";
		}
		own.eyes = eyes;
		return nullptr;
	}
	if (key == "glow")
	{
		if (count != 3)
			return "needs three numbers from 0 to 255: red, green and blue";
		own.glows = true;
		own.glow = Vector(std::clamp(number(1), 0.0f, 255.0f), std::clamp(number(2), 0.0f, 255.0f), std::clamp(number(3), 0.0f, 255.0f));
		return nullptr;
	}
	if (key == "side")
	{
		const auto side = count == 1 ? U::Text::Lower(words[1]) : "";
		if (side != "normal" && side != "passive" && side != "ally")
			return "has to be normal, passive or ally";
		own.side = side == "passive" ? Npc::SIDE_PASSIVE : side == "ally" ? Npc::SIDE_ALLY : Npc::SIDE_NORMAL;
		return nullptr;
	}
	if (key == "set")
	{
		if (count != 2)
			return "needs the name of a key and its value";
		own.keys.emplace_back(words[1], words[2]);
		return nullptr;
	}
	if (key == "sound")
	{
		if (count != 2)
			return "needs a sound of the game and the one to hear instead";
		own.sounds.emplace_back(words[1], words[2]);
		return nullptr;
	}
	if (key == "drop")
	{
		if (count < 1)
			return "needs the name of something from the spawn menu";
		own.drops.insert(own.drops.end(), words.begin() + 1, words.end());
		return nullptr;
	}
	if (key == "place")
	{
		if (count != 4 && count != 5)
			return "needs a map, three numbers for the place, and maybe a direction";
		own.places.push_back({ U::Text::Lower(words[1]), Vector(number(2), number(3), number(4)), count == 5 ? number(5) : 0.0f });
		return nullptr;
	}
	return "is not known";
}

std::string OwnEntities::PathOf(const std::string &id) { return U::File::InMod("madsimon/entities/") + id + ".txt"; }

// The engine shares textures between instances. Give this model its own cache entry
// so ordinary enemies, the menu and restored games all see the right material.
static std::string MaterialModel(const Own_t &own, const std::string &folder)
{
	std::ifstream file(U::File::InMod(own.model), std::ios::binary | std::ios::ate);
	const std::streamoff length = file.tellg();
	if (length < static_cast<std::streamoff>(sizeof(studiohdr_t)) || length > 32 * 1024 * 1024)
		return {};
	std::string data(static_cast<size_t>(length), '\0');
	if (!file.seekg(0).read(data.data(), length))
		return {};
	auto bytes = reinterpret_cast<byte *>(data.data());
	const auto header = reinterpret_cast<const studiohdr_t *>(bytes);
	if (memcmp(bytes, "IDST", 4) || header->version != 10 || header->numseqgroups != 1 ||
		header->numtextures < 1 || header->numtextures > 512 || header->textureindex < static_cast<int>(sizeof(studiohdr_t)) ||
		header->texturedataindex < header->textureindex + header->numtextures * static_cast<int>(sizeof(mstudiotexture_t)) ||
		header->textureindex + header->numtextures * sizeof(mstudiotexture_t) > data.size())
		return {};
	const auto textures = reinterpret_cast<const mstudiotexture_t *>(bytes + header->textureindex);
	for (const auto &[name, path] : own.textures)
	{
		const auto end = textures + header->numtextures;
		const auto tex = std::find_if(textures, end, [&](const auto &t) { return !_strnicmp(t.name, name.c_str(), sizeof(t.name)); });
		if (tex == end || tex->width < 1 || tex->height < 1 || tex->width > 4096 || tex->height > 4096 ||
			tex->index < header->texturedataindex || tex->index < 0 || size_t(tex->index) + tex->width * tex->height + 768 > data.size())
			return {};

		std::ifstream image(U::File::InMod(folder + path), std::ios::binary);
		BITMAPFILEHEADER bmp{};
		BITMAPINFOHEADER info{};
		RGBQUAD colors[256];
		image.read(reinterpret_cast<char *>(&bmp), sizeof(bmp));
		image.read(reinterpret_cast<char *>(&info), sizeof(info));
		if (!image.read(reinterpret_cast<char *>(colors), sizeof(colors)) || bmp.bfType != 0x4d42 ||
			info.biSize != sizeof(info) || info.biCompression != BI_RGB || info.biBitCount != 8 ||
			bmp.bfOffBits < sizeof(bmp) + sizeof(info) + sizeof(colors) ||
			info.biWidth != tex->width || info.biHeight != tex->height)
			return {};
		const int stride = (info.biWidth + 3) & ~3;
		image.seekg(bmp.bfOffBits);
		std::vector<byte> row(stride);
		auto dest = bytes + tex->index;
		auto palette = dest + tex->width * tex->height;
		// BMP rows are bottom up and padded to four bytes. Studio rows are packed.
		for (int y = tex->height - 1; y >= 0; y--)
		{
			if (!image.read(reinterpret_cast<char *>(row.data()), stride))
				return {};
			memcpy(dest + y * tex->width, row.data(), tex->width);
		}
		for (int i = 0; i < 256; i++)
		{
			palette[i*3] = colors[i].rgbRed;
			palette[i*3+1] = colors[i].rgbGreen;
			palette[i*3+2] = colors[i].rgbBlue;
		}
	}
	const auto path = "madsimon/cache/paint_" + std::to_string(Skins::Hash(data)) + ".mdl";
	const auto full = U::File::InMod(path);
	std::error_code error;
	if (fs::file_size(full, error) != data.size())
	{
		fs::create_directories(fs::path(full).parent_path(), error);
		std::ofstream output(full, std::ios::binary);
		output.write(data.data(), data.size());
		output.close();
		if (!output)
			return {};
	}
	return path;
}

// A pack can dress an installed model without redistributing its mesh or animations.
std::shared_ptr<const Own_t> OwnEntities::ReadSkin(const std::string &path, const std::string &model)
{
	std::ifstream file(U::File::InMod(path));
	if (!file)
		return {};
	auto skin = std::make_shared<Own_t>();
	skin->model = model;
	for (std::string line; std::getline(file, line);)
	{
		const auto words = U::Text::Split(line);
		if (words.empty())
			continue;
		const auto key = U::Text::Lower(words[0]);
		if ((key != "name" && key != "texture" && key != "pose" && key != "eyes") || ReadLine(*skin, words))
			return {};
	}
	if (!skin->textures.empty())
		skin->model = MaterialModel(*skin, path.substr(0, path.rfind('/') + 1));
	if (skin->model.empty())
		return {};
	return skin;
}

std::vector<std::shared_ptr<const Own_t>> OwnEntities::ReadFiles(std::vector<std::string> &problems)
{
	std::vector<std::shared_ptr<const Own_t>> result;

	std::error_code error;
	for (fs::directory_iterator it(U::File::InMod("madsimon/entities"), error), end; !error && it != end; it.increment(error))
	{
		if (it->path().extension() != ".txt")
			continue;

		auto own = std::make_shared<Own_t>();
		try { own->id = U::Text::Lower(it->path().stem().string()); }
		catch (const std::exception &) { own->id = "?"; }

		const auto complain = [&](const std::string &text) { problems.push_back("entities/" + own->id + ".txt: " + text + "."); };

		if (own->id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos)
		{
			complain("the name of the file can only have letters, digits and _");
			continue;
		}
		if (U::Ent::Exists(own->id.c_str()))
		{
			complain("the game has something with this name, call the file differently");
			continue;
		}

		// A line that is wrong is left out, so a mistake does not take everything away.
		std::ifstream file(it->path());
		int number = 0;
		for (std::string line; std::getline(file, line);)
		{
			number++;
			std::erase(line, '\r');
			const auto words = U::Text::Split(line);
			if (words.empty())
				continue;
			if (const char *problem = ReadLine(*own, words))
				complain("line " + std::to_string(number) + ": \"" + words[0] + "\" " + problem);
		}

		if (own->base.empty())
		{
			complain("it needs a base, like monster_slower");
			continue;
		}
		// The game forgets one of its sounds in saved games, and then stops while it loads them.
		if (!_stricmp(own->base.c_str(), "monster_custom"))
		{
			complain("monster_custom breaks saved games, take monster_slower as the base");
			continue;
		}
		if (!own->textures.empty())
		{
			if (auto painted = MaterialModel(*own, "madsimon/entities/"); !painted.empty())
				own->model = painted;
			else
				complain("check the model, texture names and 8-bit BMP dimensions");
		}
		if (own->name.empty())
			own->name = own->id;
		if (own->help.empty())
			own->help = "Your own entity, made from " + own->base + ".";
		result.push_back(std::move(own));
	}

	std::sort(result.begin(), result.end(), [](const auto &a, const auto &b) { return _stricmp(a->name.c_str(), b->name.c_str()) < 0; });
	return result;
}
