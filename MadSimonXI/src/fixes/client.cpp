#include "fixes.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <algorithm>
#include <unordered_map>

#include "core/global.hpp"

#include "utils/gfx.hpp"

#include "patch.hpp"
#include "speed/speed.hpp"
#include "picture/picture.hpp"

using Fixes::Check;
using Fixes::Member;

//
// Everything that is drawn, in client.dll.
//

static BYTE *gClient;

template <typename T = void>
static T *ClientAt(uintptr_t offset)
{
	return reinterpret_cast<T *>(gClient + offset);
}

// A function that client.dll gets from another library.
template <typename T>
static T Import(uintptr_t offset)
{
	return *ClientAt<T>(offset);
}

static bool(*gIsViewEntityActive)();

//
// B301: Steam was started without a crash handler, and then loaded one from 2004
// that waits for servers which are gone. The game froze for about 18 seconds
// after the intro videos.
//

static bool hkSteamInit()
{
	using UseCrashHandler_t = void(*)(const char *, const char *, const char *, bool, void *, void *);

	// The first moment at which this DLL can do more than wait.
	if (const auto game = *Fixes::Module(M::GetEngine()).At<IGame *>(0x1D08CC))
		Speed::ShowStart(game->GetMainWindow());

	const auto steam = GetModuleHandleA("steam_api.dll");

	if (steam)
	{
		const auto use_crash_handler = reinterpret_cast<UseCrashHandler_t>(GetProcAddress(steam, "SteamAPI_UseBreakpadCrashHandler"));

		if (use_crash_handler)
			use_crash_handler("1.0", __DATE__, __TIME__, false, nullptr, nullptr);
	}

	return Import<bool(*)()>(0x13A310)();
}

//
// B573: between two maps the engine has no list of entities, and answers with an
// address that cannot be read.
//

static cl_entity_t *(*orgGetLocalPlayer)();

static cl_entity_t *hkGetLocalPlayer()
{
	cl_entity_t *player = orgGetLocalPlayer();

	return reinterpret_cast<uintptr_t>(player) < 0x10000 ? nullptr : player;
}

static cl_entity_t *(*orgGetEntityByIndex)(int);

static cl_entity_t *GetEntityByIndex(int index)
{
	return orgGetEntityByIndex(0) ? orgGetEntityByIndex(index) : nullptr;
}

//
// B177: the list of doors and other moving parts of a map was kept for the next
// map, where the first picture could draw entities that are gone.
//

static void(*orgRendererVidInit)();

static void hkRendererVidInit()
{
	orgRendererVidInit();

	*ClientAt<int>(0x4CDD40) = 0;
}

//
// B180: a name of the intro that came before the last one was gone made that one stay on the
// screen for good. The game forgets the old picture when it makes a new one.
//

static int(*orgShowLogo)(const char *, int, void *);

static int hkShowLogo(const char *name, int size, void *buffer)
{
	constexpr uintptr_t VIEWPORT = 0x1B2600, HUD = 0x142C, LOGO = 0xFD4;
	constexpr int SET_VISIBLE = 9;

	const auto viewport = *ClientAt<BYTE *>(VIEWPORT);
	const auto hud = viewport ? *reinterpret_cast<BYTE **>(viewport + HUD) : nullptr;
	if (const auto logo = hud ? *reinterpret_cast<void **>(hud + LOGO) : nullptr)
		Fixes::Virtual<void>(logo, SET_VISIBLE, false);
	return orgShowLogo(name, size, buffer);
}

//
// B142: the game has room for 15 documents, but it counts to 16, and the server sends all of them
// with each map and each loaded game. The last one was written over Simon's clothes, the fade and
// the place of the iron sights. What the game reads of it again lies in memory that nothing uses.
//

static int(__cdecl *orgTakeDocument)(void *, const char *, int, void *);

static int __cdecl hkTakeDocument(void *hud, const char *name, int size, void *buffer)
{
	constexpr int LAST = 16;
	constexpr uintptr_t AFTER_DOCUMENTS = 0x18C9DC;
	constexpr size_t FIRST_SIZE = 100, SECOND = 356, SECOND_SIZE = 60;

	if (!buffer || size < 1 || *static_cast<const BYTE *>(buffer) != LAST)
		return orgTakeDocument(hud, name, size, buffer);

	const auto after = ClientAt<BYTE>(AFTER_DOCUMENTS);
	BYTE first[FIRST_SIZE], second[SECOND_SIZE];
	memcpy(first, after, FIRST_SIZE);
	memcpy(second, after + SECOND, SECOND_SIZE);
	const int result = orgTakeDocument(hud, name, size, buffer);
	memcpy(after, first, FIRST_SIZE);
	memcpy(after + SECOND, second, SECOND_SIZE);
	return result;
}

//
// B586: one map without its sky turned off the skies of all later maps. The name
// is kept instead, so that the game only does not try that one again.
//

static void(*orgCheckSky)();

static void hkCheckSky()
{
	const char *sky = G::Engine.pfnGetCvarString("sv_skyname");

	if (G::Engine.GetMaxClients() <= 1 && (!sky || !*sky))
	{
		*ClientAt<int>(0x4CE020) = 0;
		return;
	}

	orgCheckSky();
}

static void hkSkyFailed(const char *, float)
{
	constexpr size_t SIZE = 64;

	const char *sky = G::Engine.GetMaxClients() > 1 ? "black" : G::Engine.pfnGetCvarString("sv_skyname");

	if (sky && std::strlen(sky) < SIZE)
		std::strcpy(ClientAt<char>(0x4CE028), sky);

	*ClientAt<int>(0x4CE020) = 0;
}

//
// B542: some settings of smoke, sparks and the like had random values, unless
// their file set them. An effect could be missing for a whole map.
//

static void *hkNewParticles(size_t size)
{
	void *memory = reinterpret_cast<void *(*)(size_t)>(ClientAt(0xB44CB))(size);

	if (memory)
		std::memset(memory, 0, size);

	return memory;
}

//
// B189: every shot and every hit made a system of particles that stayed until the next map,
// long after the last puff of it. Each one took time in every frame.
//

static bool(__fastcall *orgUpdateParticles)(void *, int, float, int);
static std::unordered_map<void *, std::pair<int, int>> gParticleOwners; // The entity and its serial number

static bool __fastcall hkUpdateParticles(void *system, int, float time, int message)
{
	constexpr int FADING = 1;
	const bool has_particles = Member<void *>(system, 0x04) != nullptr, is_weapon = Member<int>(system, 0x10) != 0;
	const int entity = Member<int>(system, 0x0C);
	const bool has_faded = Member<int>(system, 0x98) == FADING && G::Engine.GetClientTime() > Member<float>(system, 0x9C) + 0.5f;

	bool is_over = false;

	// The server is only here when the player is alone or the host. What it has removed never
	// comes back, while smoke that is only out of sight does.
	if (!is_weapon && entity > 0 && *P::sv_edicts && entity < *P::sv_numedicts)
	{
		const auto &source = (*P::sv_edicts)[entity];
		const auto [it, is_new] = gParticleOwners.try_emplace(system, entity, source.serialnumber);
		if (!is_new && it->second.first != entity) // Another one at the same place in memory
			it->second = { entity, source.serialnumber };
		is_over = !has_particles && (source.free || source.serialnumber != it->second.second);
	}

	if (is_over || has_faded)
	{
		gParticleOwners.erase(system);
		return false; // The game deletes it then.
	}
	return orgUpdateParticles(system, 0, time, message);
}

void Fixes::ForgetParticle(void *system)
{
	gParticleOwners.erase(system);
}

int Fixes::ParticleSystems()
{
	int count = 0;
	for (auto system = *ClientAt<void *>(0x5448C8); system && count < 100000; system = *static_cast<void **>(system))
		count++;
	return count;
}

//
// B543: in scenes with a camera, smoke and sparks did not turn to the camera.
//

static void hkParticleAngles(const float *angles, float *forward, float *right, float *up)
{
	if (gIsViewEntityActive())
		angles = ClientAt<float>(0x5595F0);

	G::Engine.pfnAngleVectors(angles, forward, right, up);
}

//
// B342: every effect searched all entities for its own with every picture.
//

static cl_entity_t *(*orgFindEntity)(int);

static cl_entity_t *hkFindEntity(int index)
{
	if (index > 0)
	{
		cl_entity_t *entity = G::Engine.GetEntityByIndex(index);

		if (entity && entity->model && entity->curstate.colormap == index)
			return entity;
	}

	return orgFindEntity(index);
}

//
// B182, B568: every map made three new textures of the size of the screen for the
// water, and never freed the old ones. At 2560x1440 that is about 100 MB a map.
//

static void __fastcall hkCreateWaterTexture(void *, int, int width, int height, GLuint *id, GLenum target, GLenum format)
{
	struct Texture_t
	{
		GLuint *Owner;
		GLuint Id;
		int Width;
		int Height;
	};

	static Texture_t textures[4];

	for (auto &texture : textures)
	{
		if (texture.Owner && texture.Owner != id)
			continue;

		if (!texture.Owner)
		{
			texture.Owner = id;
			texture.Id = (*ClientAt<GLuint>(0x18FE8C))++;
		}

		*id = texture.Id;
		Import<decltype(&::glBindTexture)>(0x13A1D0)(target, texture.Id);

		if (texture.Width == width && texture.Height == height)
			return;

		const auto set_parameter = Import<decltype(&::glTexParameteri)>(0x13A23C);

		set_parameter(target, GL_TEXTURE_WRAP_S, GL_REPEAT);
		set_parameter(target, GL_TEXTURE_WRAP_T, GL_REPEAT);
		set_parameter(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		set_parameter(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

		Import<decltype(&::glCopyTexImage2D)>(0x13A1E0)(target, 0, format, 0, 0, width, height, 0);

		texture.Width = width;
		texture.Height = height;
		return;
	}
}

//
// B192: the shaders of the water were thrown away and built again for every map,
// and some memory was lost each time.
//

static void __fastcall hkShaderShutdown(void *)
{
}

static bool __fastcall hkShaderStartup(void *context)
{
	const bool is_ready = Member<bool>(context, 0x10);

	return is_ready || reinterpret_cast<bool(__fastcall *)(void *)>(ClientAt(0x86670))(context);
}

// The caller only reads the copy, and never freed it.
static const char *hkCopyExtensions(const char *text)
{
	return text;
}

//
// B194: the whole screen was copied three times for the water, even on maps that
// have none.
//

static void(__fastcall *orgRenderWater)(void *);

static bool IsWaterInSight()
{
	for (int i = 0; i < 1024; i++)
	{
		const cl_entity_t *entity = G::Engine.GetEntityByIndex(i);

		if (entity && entity->curstate.skin == CONTENTS_WATER)
			return true;
	}

	return false;
}

static void __fastcall hkRenderWater(void *water)
{
	constexpr GLenum TEXTURE0 = 0x84C0;

	const auto &gl = U::Gfx::gl;
	const bool is_enabled = Member<bool>(water, 0x9);

	const bool has_water = IsWaterInSight();
	if (!is_enabled || !gl.ActiveTexture || !gl.Enable || (has_water && !Picture::DrawWater()))
	{
		orgRenderWater(water);
		// The stock water mask writes depth. Fog must see that surface, not the
		// sky behind the boat from the earlier copy used by ambient occlusion.
		if (has_water && Member<bool>(water, 0x9))
			Picture::KeepDepth(true);
		return;
	}

	Member<bool>(water, 0xA) = true;

	// What comes next expects the settings that the water leaves.
	gl.ActiveTexture(TEXTURE0);
	gl.Enable(GL_TEXTURE_2D);
	gl.Color4ub(255, 255, 255, 255);
	gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	gl.Disable(GL_BLEND);
	gl.DepthMask(GL_FALSE);
	gl.Enable(GL_DEPTH_TEST);
	gl.Enable(GL_CULL_FACE);
	gl.MatrixMode(GL_MODELVIEW);
}

//
// B196: the blur made its texture anew with every picture.
//

static void APIENTRY hkCopyBlur(GLenum target, GLint level, GLenum format, GLint x, GLint y, GLsizei width, GLsizei height, GLint border)
{
	// The size that the game gives it at first.
	static GLsizei last_width = 256;
	static GLsizei last_height = 256;

	if (width == last_width && height == last_height)
	{
		Import<decltype(&::glCopyTexSubImage2D)>(0x13A228)(target, level, 0, 0, x, y, width, height);
		return;
	}

	Import<decltype(&::glCopyTexImage2D)>(0x13A1E0)(target, level, format, x, y, width, height, border);

	last_width = width;
	last_height = height;
}

//
// Graffiti, posters and blood lie in the same plane as their wall. The offset that keeps them
// in front of it was one step of the depth, less than what rounding does, so whole pictures
// went in and out while walking. Now they are a little closer to the eyes, which changes
// nothing about where they are on the screen.
//

static void(__cdecl *orgDrawDecals)();

static void __cdecl hkDrawDecals()
{
	static const auto lib = GetModuleHandleA("opengl32.dll");
	static const auto mode = reinterpret_cast<decltype(&::glMatrixMode)>(GetProcAddress(lib, "glMatrixMode"));
	static const auto push = reinterpret_cast<decltype(&::glPushMatrix)>(GetProcAddress(lib, "glPushMatrix"));
	static const auto pop = reinterpret_cast<decltype(&::glPopMatrix)>(GetProcAddress(lib, "glPopMatrix"));
	static const auto scale = reinterpret_cast<decltype(&::glScalef)>(GetProcAddress(lib, "glScalef"));
	constexpr float CLOSER = 0.999f;

	if (!mode || !push || !pop || !scale)
		return orgDrawDecals();

	mode(GL_PROJECTION);
	push();
	scale(CLOSER, CLOSER, CLOSER);
	mode(GL_MODELVIEW);
	orgDrawDecals();
	mode(GL_PROJECTION);
	pop();
	mode(GL_MODELVIEW);
}

//
// B291: one lamp anywhere on the map, even far out of sight, made the game draw
// nearly every wall twice.
//

static int hkHasDynamicLights()
{
	constexpr int COUNT = 32;
	constexpr size_t SIZE = 0x7C;

	const auto is_hidden = reinterpret_cast<int(__thiscall *)(void *, Vector, Vector)>(ClientAt(0x84B30));
	const float time = G::Engine.GetClientTime();

	for (int i = 0; i < COUNT; i++)
	{
		BYTE *light = ClientAt<BYTE>(0x4CC550) + i * SIZE;

		const Vector &origin = Member<Vector>(light, 0x0);
		const float radius = Member<float>(light, 0xC);
		const float end = Member<float>(light, 0x1C);

		if (end < time || radius == 0.0f)
			continue;

		const Vector size(radius, radius, radius);

		if (!is_hidden(ClientAt(0x4CDDD8), origin - size, origin + size))
			return 1;
	}

	return 0;
}

//
// B334: while the mouse was on an item of the inventory, its picture was loaded
// again and again, and each copy was kept.
//

static char *__fastcall hkHoverItem(void *hud, int, const char *what, const char *item)
{
	static char last_item[128];
	static char last_path[256];

	if (!*last_path || std::strcmp(last_item, item) != 0)
	{
		const auto check_item = reinterpret_cast<const char *(__fastcall *)(void *, int, const char *, const char *)>(ClientAt(0x6EE90));

		strncpy_s(last_path, check_item(hud, 0, what, item), _TRUNCATE);
		strncpy_s(last_item, item, _TRUNCATE);
	}

	return last_path;
}

static void *hkHoverPicture(const char *path)
{
	static char last_path[256];
	static void *last_picture;

	if (!last_picture || std::strcmp(last_path, path) != 0)
	{
		last_picture = reinterpret_cast<void *(*)(const char *)>(ClientAt(0x8640))(path);
		strncpy_s(last_path, path, _TRUNCATE);
	}

	return last_picture;
}

// B151: after two items had been combined, the next click tried to combine again.
static __declspec(naked) void hkEndCombining()
{
	__asm
	{
		mov dword ptr [edi + 0E8h], 0
		mov dword ptr [edi + 0ECh], 0
		ret
	}
}

//
// B579: the menus' and notes' fonts looked up the width of a letter with its
// number as a signed byte, so a letter above 127 (an accent, as in translations)
// read in front of the table: a wrong width, or a crash.
//

static void(__fastcall *orgCharWidths)(void *, int, int, int *, int *, int *);

static void __fastcall hkCharWidths(void *font, int, int letter, int *a, int *b, int *c)
{
	orgCharWidths(font, 0, letter & 0xFF, a, b, c);
}

//
// B133: the HUD kept 16 documents, but numbered them 1 to 16, so the 16th one was
// written over what follows: the iron sights, the fade of the screen and Simon's
// clothes. The list moves one place forward, into 3000 bytes in front of it that
// no code uses, and so has room for all 16. Everything after it stays where it was.
//

static bool MoveDocuments(const Fixes::Module &client)
{
	constexpr uintptr_t c_move = 0x1A0; // One document
	constexpr uintptr_t c_hud = 0x18A0C0;

	// Where the documents are written: the offsets in the code that adds one.
	constexpr uintptr_t c_add[] = { 0x6F23C, 0x6F258, 0x6F278, 0x6F298, 0x6F2B8, 0x6F2D8, 0x6F2F8, 0x6F318, 0x6F338, 0x6F358 };
	constexpr uintptr_t c_add_from[] = { 0xF9B, 0xFBB, 0xFDB, 0xFFB, 0xF1B, 0xF3B, 0xF5B, 0xF7B, 0x101B, 0x104B };
	// Where the list of documents reads them.
	constexpr uintptr_t c_read[] = { 0x2B019, 0x2B156, 0x2B18B };
	constexpr uintptr_t c_read_from[] = { 0xF9C, 0x113C, 0x299C };

	auto value = [&](uintptr_t offset) { return *client.At<uintptr_t>(offset); };

	// Check everything first, so that no half is changed.
	for (size_t i = 0; i < std::size(c_add); i++)
		if (value(c_add[i]) != c_add_from[i])
			return false;
	if (value(0x6F367) != 0x108C)
		return false;
	for (size_t i = 0; i < std::size(c_read); i++)
		if (value(c_read[i]) != client.At<BYTE>(c_hud + c_read_from[i]) - static_cast<BYTE *>(nullptr))
			return false;

	bool ok = true;
	for (size_t i = 0; i < std::size(c_add); i++)
		ok &= client.Value(c_add[i], reinterpret_cast<void *>(c_add_from[i]), reinterpret_cast<void *>(c_add_from[i] - c_move));
	ok &= client.Value(0x6F367, reinterpret_cast<void *>(0x108C), reinterpret_cast<void *>(0x108C - c_move));
	for (size_t i = 0; i < std::size(c_read); i++)
		ok &= client.Address(c_read[i], c_hud + c_read_from[i], client.At(c_hud + c_read_from[i] - c_move));
	return ok;
}

//
// B191: menus, the inventory, hints and messages loaded their pictures from disk again
// each time they were shown or a level started, and never freed the old ones: about
// 3 MB more memory for every level loaded. These places now load each picture once.
// Places that keep their picture and delete it later still get their own copy.
//

static void *(__cdecl *gLoadTGA)(const char *path);

static void *__cdecl CachedLoadTGA(const char *path)
{
	static std::unordered_map<std::string, void *> s_images;
	if (!path)
		return gLoadTGA(path);

	std::string key = path;
	std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return c == '\\' ? '/' : static_cast<char>(tolower(c)); });

	if (auto it = s_images.find(key); it != s_images.end())
		return it->second;

	auto image = gLoadTGA(path);
	if (image)
		s_images.emplace(std::move(key), image);
	return image;
}

static bool CachePictures(const Fixes::Module &client)
{
	// Each passes the new picture on, or only checks that it exists.
	static constexpr uintptr_t c_sites[] =
	{
		0x1E775, 0x1E7C1, 0x1E80D, 0x1E859, 0x1E8A1, 0x1EB52, 0x2BE8F, 0x2BED4, 0x2BF1B, 0x2BF60, 0x2BFA7, 0x2BFEC,
		0x2C033, 0x2C078, 0x2C0BF, 0x2C104, 0x2C14B, 0x2C190, 0x2C1D7, 0x2C223, 0x2E0E6, 0x2E11E, 0x2E156, 0x2E18E,
		0x2E1C6, 0x2E1FE, 0x2E236, 0x2E26E, 0x2E2A6, 0x2E2DE, 0x2EF3B, 0x2EFBD, 0x2F00F, 0x2F091, 0x2F0E3, 0x2F165,
		0x2F1B7, 0x2F239, 0x2F28B, 0x2F30D, 0x2F35F, 0x2F3E1, 0x2F433, 0x2F4B5, 0x2F507, 0x2F589, 0x2F5DB, 0x2F65D,
		0x2F6AF, 0x2F731, 0x32C4F, 0x39ACC, 0x39B04, 0x39B46, 0x39B7E, 0x39BBD, 0x39BF5, 0x39C2D, 0x3A078, 0x3A205,
		0x3DAB9, 0x3DAE4, 0x3E11C, 0x3E143, 0x3E6B2, 0x3E6EC, 0x3E726, 0x3F195, 0x3F258, 0x405FF, 0x40EB3, 0x40ED5,
		0x4102F, 0x41084, 0x410CB, 0x41117, 0x43595, 0x436BE, 0x437E2, 0x43B84, 0x43C36, 0x43DE4, 0x43F1B, 0x43F8B,
		0x43FFB, 0x4425E, 0x442FA, 0x44396, 0x4448F, 0x44542, 0x445F5, 0x44952, 0x44A6A, 0x44C87, 0x45422, 0x454A6,
		0x45515, 0x45585, 0x46751, 0x467B3, 0x467E2, 0x4AD11, 0x4AD77, 0x4B4E9, 0x4B510, 0x6BED4, 0x6F3E5, 0x6F593,
		0x6F5CF, 0x6F60B, 0x6F647, 0x6F81F, 0x700BC, 0x7019B, 0x7023C, 0x70489, 0x70560, 0x70624, 0x70755, 0x70812,
		0x708BA, 0x7095E, 0x71AA6
	};
	constexpr uintptr_t c_load = 0x8640;

	gLoadTGA = reinterpret_cast<decltype(gLoadTGA)>(client.At(c_load));

	// Each place is checked on its own. Most must fit, or this is another game.
	int done = 0;
	for (auto site : c_sites)
		done += client.Call(site, c_load, reinterpret_cast<const void *>(CachedLoadTGA));
	return done * 10 >= static_cast<int>(std::size(c_sites)) * 9;
}

void Fixes::InstallClientEarly()
{
	// Too early for M::GetClient().
	const auto handle = GetModuleHandleA("client.dll");

	if (!handle)
	{
		Check("B301", false);
		return;
	}

	const Module client(handle);
	gClient = client.At<BYTE>(0);

	Check("B301", client.Call(0x7A272, 0x13A310, hkSteamInit));
}

//
// B357: the game asks for the size of the sprite "bucket1", which Cry of Fear doesn't have,
// and read the memory in front of the list of sizes. Where nothing was there, it crashed
// while the map loaded.
//

struct Rect4_t { int left, right, top, bottom; };

static Rect4_t gNoRects[2];
static Rect4_t *gRects = gNoRects + 1; // What the size is read from

static int __fastcall hkBucketIndex(void *hud, int, const char *name)
{
	const int index = reinterpret_cast<int(__fastcall *)(void *, int, const char *)>(ClientAt(0x6CE40))(hud, 0, name);
	gRects = index < 0 ? gNoRects + 1 : *ClientAt<Rect4_t *>(0x18D2E4);
	return index;
}

//
// B590: hints, notes and other texts are given to the label as a format. A % in one crashed
// the game, and so did a text of more than 4095 letters.
//

static void(*orgSetText)(void *, const char *, ...);

static bool Format(char (&to)[4096], const char *format, va_list args)
{
	__try
	{
		return _vsnprintf_s(to, _TRUNCATE, format, args) >= 0 || strlen(to) == sizeof(to) - 1;
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		return false;
	}
}

static void hkSetText(void *label, const char *format, ...)
{
	char text[4096];
	if (!strchr(format, '%'))
		strncpy_s(text, format, _TRUNCATE);
	else
	{
		// The runtime would end the game for a format that it doesn't know
		const auto old = _set_thread_local_invalid_parameter_handler([](const wchar_t *, const wchar_t *, const wchar_t *, unsigned, uintptr_t) {});
		va_list args;
		va_start(args, format);
		if (!Format(text, format, args))
			strncpy_s(text, format, _TRUNCATE);
		va_end(args);
		_set_thread_local_invalid_parameter_handler(old);
	}

	const auto table = *static_cast<BYTE **>(label);
	(*reinterpret_cast<void(__thiscall **)(void *, int, const char *)>(table + 0x204))(label, int(strlen(text)) + 1, text);
}

static const int *gMaskState, *gMaskKind;

bool Fixes::IsMaskOn()
{
	return gMaskState && *gMaskState == 0 && *gMaskKind == 10;
}

// B154: the name of what was unlocked stood at half of the width of the screen, counted
// from the top. That is at two thirds of a 4:3 screen, near the edge of a wide one and
// below an ultrawide one.
static void __declspec(naked) hkUnlockHeight()
{
	__asm
	{
		push ecx
		add eax, eax
		cdq
		mov ecx, 3
		idiv ecx
		pop ecx
		ret
	}
}

// B175: with two weapons and no magazines for the left one, the number of the right one
// had the brightness of whatever was in the memory.
static const float gFaintest = 100.0f;

static void __declspec(naked) hkAmmoBrightness()
{
	__asm
	{
		mov esi, [ebp - 0x20]
		movss xmm0, [edi + 0x84]
		maxss xmm0, gFaintest
		cvttss2si eax, xmm0
		mov [ebp - 0x2C], eax
		ret
	}
}

// B181: the pictures of the water and the rain got the names from 2000 on, which the
// engine reaches after a few maps. Then walls and floors showed something else. The
// library that reads the pictures has names of its own and can't take high ones.
constexpr BYTE NAMES = 2; // Times 0x10000
static void(__stdcall *orgBindImage)(unsigned int);

static void __stdcall hkBindImage(unsigned int name)
{
	orgBindImage(name >= NAMES * 0x10000u ? name - NAMES * 0x10000u + 2000 : name);
}

static bool FixTextureNames(const Fixes::Module &client)
{
	orgBindImage = Import<decltype(orgBindImage)>(0x13A01C);
	return client.Bytes(0x89859, { 0xC7, 0x46, 0x04, 0xD0, 0x07, 0x00, 0x00 }, { 0xC7, 0x46, 0x04, 0x00, 0x00, NAMES, 0x00 })
		&& client.Value(0x13A01C, reinterpret_cast<const void *>(orgBindImage), reinterpret_cast<const void *>(hkBindImage));
}

// B309: a click while the statistics at the end of the game were still fading in
// skipped them.
static void(__fastcall *orgCreditsSolve)(void *, int);

static void __fastcall hkCreditsSolve(void *credits, int)
{
	auto &is_pressed = Member<bool>(credits, 0xBE);
	if (is_pressed && G::Engine.GetClientTime() < Member<float>(credits, 0x2BC) + 1.5f)
		is_pressed = false;
	orgCreditsSolve(credits, 0);
}

// B150: with another language chosen, the notes looked for "languages/german/..." in a place that holds only 16
// letters. Each page ran over the next one, so translated notes were empty or crashed. The place keeps
// the short name now, and the folder is put in front when the file is opened. ECX is the end of the path so far.
static void __fastcall hkNotesFolder(char *end)
{
	strcpy_s(end, 8, "/notes/");

	static constexpr const char *LANGUAGES[] = { "dutch", "french", "german", "norwegian", "spanish", "swedish" };
	const int language = static_cast<int>(G::Engine.pfnGetCvarFloat(const_cast<char *>("cof_subtitlelanguage"))) - 2;
	const auto viewport = *ClientAt<void *>(0x1B2600);
	const auto document = viewport ? Member<void *>(viewport, 0x1434) : nullptr;
	if (!document || language < 0 || language >= static_cast<int>(std::size(LANGUAGES)))
		return;

	const int page = Member<int>(document, 0xE8);
	if (page < 1 || page > 4)
		return;

	char name[17] = {};
	memcpy(name, &Member<char>(document, 0x15C + (page - 1) * 16), 16);
	const auto folder = "notes/languages/" + std::string(LANGUAGES[language]) + "/";

	// A note without a translation stays in English.
	int size = 0;
	if (const auto file = *name ? G::Engine.COM_LoadFile(const_cast<char *>((folder + name).c_str()), 5, &size) : nullptr)
	{
		G::Engine.COM_FreeFile(file);
		strcpy_s(end, 64, ("/" + folder).c_str());
	}
}

static bool FixNotes(const Fixes::Module &client)
{
	const auto text = reinterpret_cast<uintptr_t>(client.At(0x1486A4));
	const auto part = [](uintptr_t value, int i) { return static_cast<BYTE>(value >> (i * 8)); };

	// mov eax, "/not"; mov [ecx], eax; mov eax, "es/"; mov [ecx + 4], eax
	bool is_done = true;
	for (const uintptr_t place : { 0x471AE, 0x4848E, 0x4882E, 0x48CAE })
		is_done &= client.Code(place, { 0xA1, part(text, 0), part(text, 1), part(text, 2), part(text, 3), 0x89, 0x01,
			0xA1, part(text + 4, 0), part(text + 4, 1), part(text + 4, 2), part(text + 4, 3), 0x89, 0x41, 0x04 },
			reinterpret_cast<const void *>(hkNotesFolder));
	return is_done;
}

// B176: the lamps of the players were set up again for every model that is drawn, each with a long search for
// walls, and they also shone in scenes that look through a camera.
static void(*orgPlayerFlashlights)();

static void hkPlayerFlashlights()
{
	static float s_last = -1.0f;
	const float now = G::Engine.GetClientTime();
	if (now == s_last || ClientAt<bool()>(0x72710)())
		return;

	s_last = now;
	orgPlayerFlashlights();
}

void Fixes::InstallClient()
{
	const Module client(M::GetClient());
	gClient = client.At<BYTE>(0);
	gIsViewEntityActive = client.At<bool()>(0x72710);

	// Crashes
	orgGetLocalPlayer = G::Engine.GetLocalPlayer;
	orgGetEntityByIndex = G::Engine.GetEntityByIndex;
	Check("B573", client.Value(0x1B26D4, reinterpret_cast<const void *>(orgGetLocalPlayer), reinterpret_cast<const void *>(hkGetLocalPlayer)));
	// The tool asks the same questions
	G::Engine.GetLocalPlayer = hkGetLocalPlayer;
	G::Engine.GetEntityByIndex = GetEntityByIndex;
	orgRendererVidInit = client.At<void()>(0x60B10);
	Check("B177", client.Call(0x6DD4A, 0x60B10, hkRendererVidInit));

	// Things that were missing or looked wrong
	Check("B180", client.Hook(0x39560, hkShowLogo, &orgShowLogo));
	Check("B142", client.Hook(0x6F190, hkTakeDocument, &orgTakeDocument));
	Check("B586", client.Hook(0x63450, hkCheckSky, &orgCheckSky)
		&& client.Call(0x635C8, 0x1B269C, hkSkyFailed)
		&& client.Call(0x6375F, 0x1B269C, hkSkyFailed));
	Check("B542", client.Call(0x4CF64, 0xB44CB, hkNewParticles)
		&& client.Call(0x80F86, 0xB44CB, hkNewParticles)
		&& client.Call(0x8176C, 0xB44CB, hkNewParticles)
		&& client.Call(0x8230C, 0xB44CB, hkNewParticles));
	Check("B543", client.Call(0x81DBE, 0x1B2668, hkParticleAngles));

	// What piled up in a long session
	Check("B189", client.Hook(0x83C00, hkUpdateParticles, &orgUpdateParticles));

	// B198: the light of the night vision was made again with every picture, next to
	// the last one that was still there, and was too bright.
	Check("B198", client.Bytes(0xB14AE, { 0x6A, 0x00, 0xE8 }, { 0x6A, 0x91, 0xE8 }));

	// B188: the green of the night vision had another strength in each picture, by chance
	Check("B188", client.Bytes(0x3C54C, { 0x6A, 0x05, 0x6A, 0x00 }, { 0x6A, 0x00, 0x6A, 0x00 })
		&& client.Bytes(0x3C55F, { 0x05, 0xC0, 0x00, 0x00, 0x00 }, { 0x05, 0xC2, 0x00, 0x00, 0x00 }));

	// B199: while the mask is on, a second view was drawn with nothing in it
	const bool is_mask_known = *client.At<int *>(0x8BADF) == client.At<int>(0x54586C)
		&& *client.At<int *>(0x8BAC1) == client.At<int>(0x5458B0);
	if (is_mask_known)
	{
		gMaskState = client.At<int>(0x54586C);
		gMaskKind = client.At<int>(0x5458B0);
	}
	Check("B199", is_mask_known);

	Check("B151", client.Code(0x446F0, { 0xC7, 0x87, 0xE8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 }, hkEndCombining));

	// Memory that was never freed, and work for nothing
	Check("B182", client.Call(0x86A16, 0x88140, hkCreateWaterTexture)
		&& client.Call(0x86A3A, 0x88140, hkCreateWaterTexture)
		&& client.Call(0x86A5C, 0x88140, hkCreateWaterTexture)
		&& client.Call(0x86A80, 0x88140, hkCreateWaterTexture));
	Check("B192", client.Call(0x6FF23, 0x86640, hkShaderShutdown)
		&& client.Call(0x6FF2D, 0x86670, hkShaderStartup)
		&& client.Call(0x8693F, 0x10D34B, hkCopyExtensions));
	Check("B194", client.Hook(0x86D10, hkRenderWater, &orgRenderWater));
	Check("graffiti", client.Hook(0x586C0, hkDrawDecals, &orgDrawDecals));
	Check("B196", client.Call(0x64D45, 0x1BE670, hkCopyBlur));
	Check("B291", client.Call(0x6231C, 0x5BFF0, hkHasDynamicLights));
	Check("B334", client.Call(0x4541C, 0x6EE90, hkHoverItem) && client.Call(0x45422, 0x8640, hkHoverPicture));
	Check("B342", client.Hook(0x831E0, hkFindEntity, &orgFindEntity));

	// B137: each reload sound of the revolver was cut off at once by a sound of the
	// rifle, which played after it on the same channel. It ends like the others now.
	Check("B137", client.Jump(0x4F4A6, { 0x6A, 0x01, 0x8D, 0x45, 0xF4 }, 0x4F56E));
	Check("B133", MoveDocuments(client));
	Check("B154", client.Address(0x29715, 0x18F430, client.At(0x18F434)) && client.Code(0x2971F, { 0x99, 0x2B, 0xC2, 0xD1, 0xF8 }, hkUnlockHeight));
	Check("B175", client.Code(0x1803E, { 0x8B, 0x45, 0x08, 0x8B, 0x75, 0xE0, 0x89, 0x45, 0xD4 }, hkAmmoBrightness));
	Check("B309", client.Hook(0x294C0, hkCreditsSolve, &orgCreditsSolve));
	Check("B126 client", client.Address(0x15578, 0x15474, *client.At<const void *>(0x15598)));

	// B172: a fade from grey back to colors started with a random grey instead of a full one
	Check("B172", client.Bytes(0x5E2B4, { 0xF3, 0x0F, 0x10, 0x45, 0xF4 }, { 0x0F, 0x28, 0xC2, 0x90, 0x90 }));

	Check("B150", client.Bytes(0x47761, { 0xF3, 0x0F, 0x2C, 0x9D, 0xF8, 0xFB, 0xFF, 0xFF }, { 0x31, 0xDB, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90 })
		&& FixNotes(client));
	// B155: clicks on this page were ignored until a time that was never set.
	Check("B155", client.Bytes(0x35974, { 0x0F, 0x87, 0x45, 0x01, 0x00, 0x00 }, { 0x90, 0x90, 0x90, 0x90, 0x90, 0x90 }));
	Check("B176", client.Hook(0x65260, hkPlayerFlashlights, &orgPlayerFlashlights));

	Check("B181", FixTextureNames(client));
	Check("B191", CachePictures(client));

	Check("B357", client.Address(0x1BEFD, 0x18D2E4, &gRects) && client.Call(0x1BB57, 0x6CE40, hkBucketIndex));

	if (const auto vgui = GetModuleHandleA("vgui.dll"))
	{
		const Module fonts(vgui);
		Check("B590", fonts.Bytes(0xF690, { 0xB8, 0x00, 0x10, 0x00, 0x00, 0xE8 }, { 0xB8, 0x00, 0x10, 0x00, 0x00, 0xE8 })
			&& fonts.Bytes(0xF6D7, { 0xFF, 0x96, 0x04, 0x02, 0x00, 0x00 }, { 0xFF, 0x96, 0x04, 0x02, 0x00, 0x00 })
			&& fonts.Hook(0xF690, hkSetText, &orgSetText));
		Check("B579", fonts.Bytes(0x20CB0, { 0x8B, 0x44, 0x24, 0x04, 0x56, 0x8D, 0x54, 0x40, 0x12 }, { 0x8B, 0x44, 0x24, 0x04, 0x56, 0x8D, 0x54, 0x40, 0x12 })
			&& fonts.Hook(0x20CB0, hkCharWidths, &orgCharWidths));
	}
	else
		Check("B579", false);
}
