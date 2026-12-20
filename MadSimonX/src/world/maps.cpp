#include "world_internal.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <thread>

#include <gl/GL.h>

#include "common/ui.hpp"
#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

using namespace World;

//
// The list of all maps with a picture of each, and the chapters of the story.
//

static const Chapter_t c_chapters[] =
{
	{ "Cry of Fear", "Intro", "c_intro" },
	{ "Cry of Fear", "1. Lost in a city", "c_start" },
	{ "Cry of Fear", "2. Who is that doctor?", "c_basement" },
	{ "Cry of Fear", "3. The city is not safe", "c_sewer3" },
	{ "Cry of Fear", "4. Drowned in sorrow", "c_park3" },
	{ "Cry of Fear", "5. Leaving this for good", "c_subway2st1" },
	{ "Cry of Fear", "6. It's not over yet", "c_bridge" },
	{ "Cry of Fear", "7. Only safe at home", "c_attic" },
	{ "Cry of Fear", "Ending 1", "c_ending1" },
	{ "Cry of Fear", "Ending 2", "c_ending2" },
	{ "Cry of Fear", "Ending 3", "c_ending3" },
	{ "Cry of Fear", "Ending 4", "c_ending4" },
	{ "Cry of Fear", "Ending 5", "c_ending5" },
	{ "Cry of Fear", "Doctor mode", "c_doc_city" },

	{ "Out Of It", "1. A bad trip", "c_outofit1" },
	{ "The Stairway", "1. Where am I?", "c_the_stairway1" },
	{ "The Stairway", "2. Night descent", "c_the_stairway2" },
	{ "The Stairway", "3. Time to end this", "c_the_stairway3" },
	{ "The Stairway", "4. It's not over yet", "c_the_stairway4" },
	{ "The Stairway", "5. You will die", "c_the_stairway5" },
	{ "Relapse", "1. Relapse", "c_genpat" },
	{ "Relapse", "2. Escape", "c_esewer" },
	{ "Relapse", "3. Closure", "c_ec11" },
	{ "Temple of Shaimoon", "1. The temple", "c_egypt1" },
	{ "Temple of Shaimoon", "2. Deeper inside", "c_egypt3" },
	{ "The Hole", "1. The hole", "c_hole1" },
	{ "iSolation", "1. Forest", "c_is_farm1" },
	{ "iSolation", "2. Parking lot", "c_is_park1" },
	{ "Lost in a SDK", "1. Lost in a SDK", "c_sdkmap1" },

	{ "Community collaboration", "1. ruMpel", "c_rumpel1" },
	{ "Community collaboration", "2. Arvuti", "c_arvooti" },
	{ "Community collaboration", "3. A tricky carnie", "c_tricky" },
	{ "Community collaboration", "4. SebMarsh", "c_sebcollab_1" },
	{ "Community collaboration", "5. IamBulletProof", "c_iambulletproof" },
	{ "Community collaboration", "6. Theevina", "c_theevinas" },
	{ "Community collaboration", "7. Nalopex", "c_vr_nalopex1" },
	{ "Community collaboration", "8. Volcomator", "c_volcomator1" },
	{ "Community collaboration", "9. ZikShadow", "c_zikshadow" },

	{ "Halloween collaboration", "1. IamBulletProof", "c_hallo_iambulletproof" },
	{ "Halloween collaboration", "2. Nalopex", "c_hallo_nalopex" },
	{ "Halloween collaboration", "3. Darkydude", "c_hallo_darkydude" },
	{ "Halloween collaboration", "4. A tricky carnie", "c_hallo_carnc" },
	{ "Halloween collaboration", "5. ZikShadow", "c_hallo_zikshadow" },
	{ "Halloween collaboration", "6. JonSplitz", "c_hallo_cofbrony" },
	{ "Halloween collaboration", "7. Theevina", "c_hallo_theevina" },
	{ "Halloween collaboration", "8. E3Pointman", "c_doc_hallo_e3" },
	{ "Halloween collaboration", "Hidden: Heaven", "c_doc_hallo_aom_1" },

	{ "Second collaboration", "1. Arvuti", "c_arvuti" },
	{ "Second collaboration", "2. Recbhunk", "c_drean" },
	{ "Second collaboration", "3. A tricky carnie", "c_carnie1" },
	{ "Second collaboration", "4. Tazo", "c_tazo" },
	{ "Second collaboration", "5. Aresaka", "c_aresaka" },
	{ "Second collaboration", "6. Nalopex", "c_nalopex" },
	{ "Second collaboration", "7. Theevina", "c_theevina" },
	{ "Second collaboration", "8. E3Pointman", "c_doc_swift" },
};

static std::filesystem::path Folder(const char *name)
{
	return std::filesystem::path(G::Engine.pfnGetGameDirectory()) / name;
}

// What the name of a map of the game says, if it says something
static const char *PlaceOf(const std::string &map)
{
	static const std::pair<const char *, const char *> c_places[] =
	{
		{ "c_cof_", "Co-op" }, { "cof_campaign", "Co-op campaign" }, { "cof_manhunt", "Manhunt" }, { "cof_suicide", "Suicide mode" },
		{ "c_doc_hallo", "Halloween" }, { "c_hallo", "Halloween" }, { "c_doc_", "Doctor mode" },
		{ "c_apartment", "Apartments" }, { "c_asylum", "Asylum" }, { "c_attic", "Attic" }, { "c_avlopp", "Sewer" }, { "c_basement", "Basement" },
		{ "c_bridge", "Bridge" }, { "c_bros", "Bridge" }, { "c_buscity", "City" }, { "c_city", "City" }, { "c_college", "College" }, { "c_down", "Nightmare" },
		{ "c_ending", "Ending" }, { "c_forest", "Forest" }, { "c_fsewer", "Forest sewer" }, { "c_hamn", "Harbor" }, { "c_intro", "Intro" }, { "c_lake", "Lake" },
		{ "c_nightmare", "Nightmare" }, { "c_park", "Park" }, { "c_roofs", "Rooftops" }, { "c_sewer", "Sewer" }, { "c_stad", "City" }, { "c_start", "Start" },
		{ "c_subtunnel", "Subway tunnel" }, { "c_subway", "Subway" }, { "c_train", "Train" }, { "c_village", "Village" },
		{ "c_outofit", "Out Of It" }, { "c_the_stairway", "The Stairway" }, { "c_egypt", "Temple of Shaimoon" }, { "c_hole", "The Hole" }, { "c_unlockables", "Extras" },
	};

	for (auto &&[start, place] : c_places)
		if (map.starts_with(start))
			return place;
	return "";
}

static std::vector<Map_t> gMaps;

const std::vector<Map_t> &World::Maps()
{
	if (!gMaps.empty())
		return gMaps;

	std::error_code error;
	for (auto &&file : std::filesystem::directory_iterator(Folder("maps"), error))
	{
		if (_wcsicmp(file.path().extension().c_str(), L".bsp"))
			continue;

		// These are the menus of the game.
		std::string name = file.path().stem().string();
		std::transform(name.begin(), name.end(), name.begin(), [](char c) { return static_cast<char>(tolower(c)); });
		if (name == "c_game_menu1" || name == "c_loadgame" || name == "c_difficulty_settings")
			continue;

		gMaps.push_back({ name, PlaceOf(name), PictureOf(name) });
	}

	std::sort(gMaps.begin(), gMaps.end(), [](auto &&a, auto &&b) { return a.name < b.name; });
	return gMaps;
}

const std::vector<Chapter_t> &World::Chapters()
{
	static std::vector<Chapter_t> s_chapters;
	if (s_chapters.empty())
	{
		auto &&maps = Maps();
		for (auto &&chapter : c_chapters)
			if (std::any_of(maps.begin(), maps.end(), [&](auto &&map) { return map.name == chapter.map; }))
				s_chapters.push_back(chapter);
	}
	return s_chapters;
}

// Pictures

std::string World::PictureOf(const std::string &map)
{
	std::error_code error;
	for (const char *extension : { ".jpg", ".tga" })
	{
		const std::string path = "madsimon/maps/" + map + extension;
		if (std::filesystem::exists(Folder(path.c_str()), error))
			return path;
	}
	return "";
}

static float gPictureAt = -1.0f; // When the map has run long enough

void World::ResetMaps()
{
	gPictureAt = -1.0f;
}

static void SavePicture(std::filesystem::path path, std::vector<BYTE> pixels, int w, int h)
{
	constexpr int Width = 320, Height = 180;

	// 16:9 out of the middle, and the average of what falls into each pixel
	const float scale = min(static_cast<float>(w) / Width, static_cast<float>(h) / Height);
	const float left = (w - Width * scale) / 2.0f, bottom = (h - Height * scale) / 2.0f;
	std::vector<BYTE> shrunk(Width * Height * 3);

	for (int y = 0; y < Height; y++)
		for (int x = 0; x < Width; x++)
		{
			const int x0 = static_cast<int>(left + x * scale), x1 = max(static_cast<int>(left + (x + 1) * scale), x0 + 1);
			const int y0 = static_cast<int>(bottom + y * scale), y1 = max(static_cast<int>(bottom + (y + 1) * scale), y0 + 1);
			int sum[3] = {}, count = 0;
			for (int v = y0; v < min(y1, h); v++)
				for (int u = x0; u < min(x1, w); u++, count++)
					for (int i = 0; i < 3; i++)
						sum[i] += pixels[(v * w + u) * 3 + i];
			for (int i = 0; i < 3; i++)
				shrunk[(y * Width + x) * 3 + 2 - i] = static_cast<BYTE>(sum[i] / max(count, 1));
		}

	std::error_code error;
	std::filesystem::create_directories(path.parent_path(), error);

	const BYTE header[18] = { 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, Width & 255, Width >> 8, Height & 255, Height >> 8, 24, 0 };
	std::ofstream file(path, std::ios::binary);
	file.write(reinterpret_cast<const char *>(header), sizeof(header));
	file.write(reinterpret_cast<const char *>(shrunk.data()), shrunk.size());
}

// The maps of the game come with a picture. Any other one gets its own when it is
// played for the first time.
void World::TakePicture()
{
	const float now = G::Engine.GetClientTime();
	if (gPictureAt < 0.0f || gPictureAt > now + 10.0f)
		gPictureAt = now + 6.0f;

	if (gPictureAt == 0.0f || now < gPictureAt || Ui::IsOpen() || P::gameui->IsGameUIActive() || Camera::IsFree())
		return;

	gPictureAt = 0.0f;

	std::string map = U::Ent::Str((*P::gGlobals)->mapname);
	std::transform(map.begin(), map.end(), map.begin(), [](char c) { return static_cast<char>(tolower(c)); });
	if (map.empty() || !PictureOf(map).empty())
		return;

	static const auto lib = GetModuleHandleA("opengl32.dll");
	static const auto read = reinterpret_cast<decltype(&::glReadPixels)>(GetProcAddress(lib, "glReadPixels"));
	static const auto store = reinterpret_cast<decltype(&::glPixelStorei)>(GetProcAddress(lib, "glPixelStorei"));
	static const auto get = reinterpret_cast<decltype(&::glGetIntegerv)>(GetProcAddress(lib, "glGetIntegerv"));
	if (!read || !store || !get)
		return;

	int view[4] = {}, pack = 4;
	get(GL_VIEWPORT, view);
	get(GL_PACK_ALIGNMENT, &pack);
	if (view[2] < 320 || view[3] < 180)
		return;

	std::vector<BYTE> pixels(view[2] * view[3] * 3);
	store(GL_PACK_ALIGNMENT, 1);
	read(view[0], view[1], view[2], view[3], GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
	store(GL_PACK_ALIGNMENT, pack);

	// Still the black start of a scene
	size_t sum = 0, count = 0;
	for (size_t i = 0; i < pixels.size(); i += 997, count++)
		sum += pixels[i];
	if (sum < count * 8)
	{
		gPictureAt = now + 8.0f;
		return;
	}

	std::thread(SavePicture, Folder("madsimon/maps") / (map + ".tga"), std::move(pixels), view[2], view[3]).detach();
	gMaps.clear(); // Read again, now with the picture
}

static void Map_f()
{
	const char *name = G::Engine.Cmd_Argv(1);
	auto &&maps = Maps();
	if (std::none_of(maps.begin(), maps.end(), [=](auto &&map) { return !_stricmp(map.name.c_str(), name); }))
	{
		G::Engine.Con_Printf("Syntax: %s <Map>\nThere is no map with this name.\n", G::Engine.Cmd_Argv(0));
		return;
	}

	G::Engine.pfnClientCmd(const_cast<char *>(("map " + std::string(name) + "\n").c_str()));
}

void World::RegisterMaps()
{
	G::Engine.pfnAddCommand("smn_map", Map_f);
}
