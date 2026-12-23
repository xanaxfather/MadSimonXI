#include "skins_internal.hpp"
#include "common/comfort.hpp"
#include "steps.hpp"
#include "acoustics.hpp"
#include "fixes/fixes.hpp"

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <unordered_map>

#include "utils/ent_utils.hpp"

using namespace Skins;

//
// The sounds of the engine. The server only says "this enemy plays sound number 12",
// so the one that plays it can still take another file, and nothing new has to be
// announced or fits into a list.
//
struct Sfx_t
{
	char name[64];
};

static void(__cdecl *orgDynamicSound)(int, int, Sfx_t *, float *, float, float, int, int);
static void(__cdecl *orgStaticSound)(int, int, Sfx_t *, float *, float, float, int, int);
static void(__cdecl *orgStudioEvent)(const void *, const cl_entity_t *);

static std::string gHeardMusic, gHeardEnemy, gHeardWeapon; // For the command, to see what was chosen
static int gEventEntity; // Steps and the like come from the animation, without saying whose

static bool IsWeapon(const std::string &name) { return name.starts_with("weapons/") || name.starts_with("weapons_new/"); }

static bool PlaysCustom(int entity, const std::string &name)
{
	if (IsWeapon(name))
		return gWeapons->value > 0.0f;

	const int mode = static_cast<int>(gEnemies->value);
	return mode == MODE_CUSTOM || (mode == MODE_MIXED && IsCustom(gEventEntity ? gEventEntity : entity));
}

//
// The engine has room for 63 letters, and "weapons/revolver/revolver_cylinder_close.wav"
// together with our folder is longer. Such a file gets a second, short name. It is a
// link, so it takes no space, and a copy only where the disk does not know links.
//
static std::string ShortName(const std::string &file)
{
	static std::unordered_map<std::string, std::string> s_names;

	const auto [it, is_new] = s_names.try_emplace(file);
	if (!is_new)
		return it->second;

	unsigned hash = 2166136261u; // FNV-1a, the same in every build
	for (const char c : file)
		hash = (hash ^ static_cast<BYTE>(c)) * 16777619u;

	char name[32];
	snprintf(name, sizeof(name), "short/%08x.wav", hash);

	const std::string root = std::string(G::Engine.pfnGetGameDirectory()) + "/";
	const std::string from = root + PathTo(file), to = root + PathTo(name);

	CreateDirectoryA((root + PathTo("short")).c_str(), nullptr);
	DeleteFileA(to.c_str()); // It can be of a file that has been replaced since
	if (CreateHardLinkA(to.c_str(), from.c_str(), nullptr) || CopyFileA(from.c_str(), to.c_str(), FALSE))
		it->second = "../" + PathTo(name);

	return it->second;
}

static Sfx_t *Choose(int entity, Sfx_t *sound)
{
	if (!sound || (gEnemies->value <= 0.0f && gWeapons->value <= 0.0f))
		return sound;

	// The signs in front are for the engine: "*" is read from the disk while it plays.
	const char *name = sound->name;
	std::string sign;
	if (*name == '*')
		sign = *name++;

	const auto tidy = Tidy(name);
	auto &heard = IsWeapon(tidy) ? gHeardWeapon : gHeardEnemy;
	if (!Has("sound/" + tidy))
		return sound;

	heard = sound->name;
	if (!PlaysCustom(entity, tidy))
		return sound;

	// "name~2.wav" next to a sound is a second one. Each enemy stays with one of them.
	std::string file = "sound/" + tidy;
	if (VoiceOf(gEventEntity ? gEventEntity : entity))
	{
		const auto second = file.substr(0, file.rfind('.')) + "~2.wav";
		if (Has(second))
			file = second;
	}

	auto path = sign + "../" + PathTo(file);
	if (path.size() >= sizeof(sound->name))
	{
		path = ShortName(file);
		if (path.empty())
			return sound;
		path = sign + path;
	}

	const auto custom = static_cast<Sfx_t *>(P::PrecacheSound(path.c_str()));
	if (!custom)
		return sound;

	heard = path;
	return custom;
}

namespace
{
	struct Scene
	{
		float lowered;
		std::string magazine;
		float dropAt;
		unsigned drops;
	} scene;
}

void Skins::ResetEffects()
{
	scene = {};
	Steps::Reset();
}

static float Clearance(Vector eye, Vector delta)
{
	pmtrace_t hit{};
	G::Engine.pEventAPI->EV_SetTraceHull(2);
	G::Engine.pEventAPI->EV_PlayerTrace(eye, eye + delta, PM_WORLD_ONLY, -1, &hit);
	return hit.fraction;
}

static const char *Magazine(const std::string &cue)
{
	if (!cue.ends_with("_magout.wav") || !IsWeapon(cue))
		return nullptr;
	if (cue.ends_with("vp70_magout.wav")) return "models/ammo/vp70_clip.mdl";
	if (cue.ends_with("p345_magout.wav")) return "models/ammo/p345_clip.mdl";
	if (cue.ends_with("g43_magout.wav")) return "models/ammo/ammo_g43.mdl";
	if (cue.ends_with("tmp_magout.wav") || cue.ends_with("mp5_magout.wav")) return "models/ammo/ammo_tmp.mdl";
	if (cue.ends_with("m16_magout.wav") || cue.ends_with("famas_magout.wav")) return "models/ammo/ammo_m16.mdl";
	if (cue.ends_with("glock_magout.wav") || cue.ends_with("browning_magout.wav")) return "models/ammo/clip.mdl";
	return nullptr;
}

static void DropMagazine(ref_params_t *view, Vector eyes, Vector forward, Vector right)
{
	auto &studio = *reinterpret_cast<engine_studio_api_t *>(reinterpret_cast<BYTE *>(M::GetClient().Handle) + 0x5457B0);
	auto model = studio.Mod_ForName(scene.magazine.data(), 0);
	if (!model)
		return;

	Vector offset = forward * 14 + right * 5 - Vector(0, 0, 7);
	Vector at = eyes + offset * (0.85f * Clearance(eyes, offset));
	if (auto mag = G::Engine.pEfxAPI->CL_TempEntAlloc(at, model))
	{
		++scene.drops;
		mag->flags = FTENT_GRAVITY | FTENT_COLLIDEWORLD | FTENT_ROTATE | FTENT_FADEOUT;
		mag->die = view->time + 14;
		mag->fadeSpeed = 1.5f;
		mag->bounceFactor = 0.24f;
		mag->hitSound = TE_BOUNCE_SHELL;
		mag->entity.angles = Vector(0, view->viewangles[1], 65);
		mag->entity.baseline.origin = Vector(view->simvel) + right * 24 + forward * 12 - Vector(0, 0, 30);
		mag->entity.baseline.angles = Vector(95, 145, -220);
	}
}

void Skins::SceneEffects(ref_params_t *view)
{
	if (view->intermission || view->spectator || view->health <= 0 || view->viewentity != 1)
	{
		scene.lowered = 0;
		scene.magazine.clear();
		Acoustics::Frame(view); // Also through a camera, as with the padlock
		return;
	}

	const float now = view->time;
	Vector eyes(view->vieworg), forward(view->forward), right(view->right);
	Steps::Frame(view);
	Acoustics::Frame(view);

	auto weapon = G::Engine.GetViewModel();
	if (!weapon || !weapon->model || (weapon->curstate.effects & EF_NODRAW))
	{
		scene.lowered = 0;
		scene.magazine.clear();
		return;
	}
	if (!scene.magazine.empty())
	{
		if (Comfort::IsOn(Comfort::MAGAZINE_DROPS) && now >= scene.dropAt && now - scene.dropAt < 0.25f)
			DropMagazine(view, eyes, forward, right);
		scene.magazine.clear();
	}

	if (!Comfort::IsOn(Comfort::WEAPON_OBSTRUCTION))
	{
		scene.lowered = 0;
		return;
	}
	const float distance = 42 * Clearance(eyes, forward * 42);
	const float target = min(1.0f, max(0.0f, (42 - distance) / 25));
	scene.lowered += (target - scene.lowered) * (1 - expf(-15 * max(0.0f, view->frametime)));
	// Only the first-person drawing moves. Aim, camera and shots stay put.
	weapon->origin = weapon->origin - forward * (3 * scene.lowered) - Vector(0, 0, 3.5f * scene.lowered);
	weapon->angles.x -= 9 * scene.lowered;
}

static void __cdecl hkDynamicSound(int entity, int channel, Sfx_t *sound, float *origin, float volume, float attenuation, int flags, int pitch)
{
	if (sound && !flags && pitch == 100 && !_strnicmp(sound->name, "player/footsteps/", 17))
	{
		const auto player = G::Engine.GetLocalPlayer();
		if (player && player->index == entity && Steps::Play(sound->name, volume))
			return;
	}

	orgDynamicSound(entity, channel, Choose(entity, sound), origin, volume, attenuation, flags, pitch);
	Acoustics::OnStart();
}

static void __cdecl hkStaticSound(int entity, int channel, Sfx_t *sound, float *origin, float volume, float attenuation, int flags, int pitch)
{
	orgStaticSound(entity, channel, Choose(entity, sound), origin, volume, attenuation, flags, pitch);
	Acoustics::OnStart();
}

static void __cdecl hkStudioEvent(const void *event, const cl_entity_t *entity)
{
	if (event && entity && entity == G::Engine.GetViewModel() && Comfort::IsOn(Comfort::MAGAZINE_DROPS))
	{
		const auto cue = static_cast<const mstudioevent_t *>(event);
		if (cue->event == 5004 && memchr(cue->options, 0, sizeof(cue->options)))
		{
			if (auto model = Magazine(Tidy(cue->options)))
			{
				scene.magazine = model;
				scene.dropAt = G::Engine.GetClientTime();
			}
		}
	}
	gEventEntity = entity ? entity->index : 0;
	orgStudioEvent(event, entity);
	gEventEntity = 0;
}

//
// Music and shots. The game plays them with irrKlang, by the path of the file.
//
constexpr uintptr_t ClientPlayer = 0x5440A4, ClientEngine = 0x5440A8;
constexpr uintptr_t PlayMusic = 0x7FD50;

static void **gPlaySlot;
static void *(__fastcall *orgPlay2D)(void *, int, const char *, bool, bool, bool, int, bool);
static float gLastMusic;

//
// irrKlang reads a whole song in small pieces before it plays, which stopped the game for
// up to a tenth of a second at every new one. A thread does that now, and the song starts
// when it is ready. Only one thread uses irrKlang at a time. (B364)
//
constexpr uintptr_t ClientMusic = 0x5440B0;

static std::recursive_mutex gSoundLock;
static bool gIsSoundOver;

struct Song_t
{
	void *engine;
	std::string file, other; // The other one if the first cannot be played
	bool loops;
	int mode;
	bool effects;

	std::string name; // What the game calls it
	HMODULE self;
	std::atomic<bool> is_ready;
	void *sound;
};

static std::vector<std::shared_ptr<Song_t>> gSongs;

// Without the lock: a shot at this moment would have to wait for the disk. Afterwards
// irrKlang finds the song in the memory of Windows.
static void ReadAhead(const std::string &file)
{
	const HANDLE handle = CreateFileA(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
	if (handle == INVALID_HANDLE_VALUE)
		return;
	static char s_buffer[1 << 16]; // Nobody looks at it, so more than one thread may write
	for (DWORD size = 0; ReadFile(handle, s_buffer, sizeof(s_buffer), &size, nullptr) && size;) {}
	CloseHandle(handle);
}

static DWORD WINAPI LoadSong(void *param)
{
	const auto holder = static_cast<std::shared_ptr<Song_t> *>(param);
	const HMODULE self = (*holder)->self;
	{
		const auto song = *holder;
		ReadAhead(song->file);
		const std::lock_guard lock(gSoundLock);
		if (!gIsSoundOver)
		{
			song->sound = orgPlay2D(song->engine, 0, song->file.c_str(), song->loops, true, true, song->mode, song->effects);
			if (!song->sound && !song->other.empty())
				song->sound = orgPlay2D(song->engine, 0, song->other.c_str(), song->loops, true, true, song->mode, song->effects);
		}
		song->is_ready = true;
	}
	delete holder;

	// The thread keeps MadSimonX loaded until it is done.
	FreeLibraryAndExitThread(self, 0);
}

static bool LoadLater(void *engine, const std::string &file, const std::string &other, const std::string &name, bool loops, int mode, bool effects)
{
	const auto song = std::make_shared<Song_t>();
	song->engine = engine;
	song->file = file;
	song->other = other;
	song->name = name;
	song->loops = loops;
	song->mode = mode;
	song->effects = effects;

	if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&LoadSong), &song->self))
		return false;

	const auto holder = new std::shared_ptr(song);
	if (const HANDLE thread = CreateThread(nullptr, 0, LoadSong, holder, 0, nullptr))
	{
		CloseHandle(thread);
		gSongs.push_back(song);
		return true;
	}

	delete holder;
	FreeLibrary(song->self);
	return false;
}

static void *__fastcall hkPlay2D(void *self, int, const char *file, bool loop, bool paused, bool track, int mode, bool effects)
{
	const std::lock_guard lock(gSoundLock);
	const auto path = Tidy(file);
	const auto tail = [&](const char *folder) { const size_t at = path.find(folder); return at == std::string::npos ? std::string() : path.substr(at + 1); };

	const auto music = tail("/mp3/"), sound = tail("/sound/");

	std::string name;
	if (!music.empty() && gMusic->value > 0.0f)
		name = music;
	else if (!sound.empty() && PlaysCustom(0, sound.substr(6)))
		name = sound;

	auto &heard = music.empty() ? gHeardWeapon : gHeardMusic;

	if (!music.empty() && paused && track)
	{
		const auto custom = !name.empty() && Has(name) ? std::string(G::Engine.pfnGetGameDirectory()) + "/" + PathTo(name) : std::string();
		if (LoadLater(self, custom.empty() ? file : custom, custom.empty() ? std::string() : file, music.substr(4), loop, mode, effects))
		{
			heard = custom.empty() ? path : custom;
			return nullptr;
		}
	}

	if (!name.empty() && Has(name))
	{
		const auto custom = std::string(G::Engine.pfnGetGameDirectory()) + "/" + PathTo(name);
		if (const auto playing = orgPlay2D(self, 0, custom.c_str(), loop, paused, track, mode, effects))
		{
			heard = custom;
			return playing;
		}
	}

	heard = path;
	return orgPlay2D(self, 0, file, loop, paused, track, mode, effects);
}

// CMP3 in 1.6a
struct MusicPlayer_t
{
	BYTE unknown[0x36];
	char file[128];
	int is_playing;
	int is_paused;
};

template <typename T, typename... Args>
static T Virtual(void *object, int index, Args... args)
{
	return reinterpret_cast<T(__thiscall *)(void *, Args...)>((*static_cast<void ***>(object))[index])(object, args...);
}

// The songs that are ready
static void StartSongs(BYTE *client)
{
	constexpr int SET_PAUSED = 4, STOP = 6, SET_VOLUME = 8;

	if (gSongs.empty())
		return;

	const auto player = *reinterpret_cast<MusicPlayer_t **>(client + ClientPlayer);
	auto &playing = *reinterpret_cast<void **>(client + ClientMusic);

	for (size_t i = 0; i < gSongs.size(); )
	{
		if (!gSongs[i]->is_ready)
		{
			i++;
			continue;
		}

		const auto song = gSongs[i];
		const bool is_last = i + 1 == gSongs.size();
		gSongs.erase(gSongs.begin() + i);
		if (!song->sound)
			continue;

		const std::lock_guard lock(gSoundLock);

		// The game may have stopped it by now, or wants another one.
		if (!is_last || !player || !player->is_playing || playing || Tidy(player->file) != song->name)
		{
			Virtual<void>(song->sound, STOP);
			continue;
		}

		playing = song->sound;
		Virtual<void>(playing, SET_VOLUME, std::clamp(G::Engine.pfnGetCvarFloat(const_cast<char *>("MP3Volume")), 0.0f, 1.0f));

		// In a paused game it starts with everything else.
		if (!player->is_paused)
			Virtual<void>(playing, SET_PAUSED, false);
	}
}

// The other ways of the game into irrKlang

static void(__cdecl *orgMusicFrame)();

static void __cdecl hkMusicFrame()
{
	// Volumes and fading can wait for a frame, instead of the frame for a song.
	const std::unique_lock lock(gSoundLock, std::try_to_lock);
	if (lock)
		orgMusicFrame();
}

static int(__fastcall *orgPauseMusic)(void *, int, bool);

static int __fastcall hkPauseMusic(void *player, int, bool is_paused)
{
	const std::lock_guard lock(gSoundLock);
	return orgPauseMusic(player, 0, is_paused);
}

static int(__fastcall *orgStopMusic)(void *, int, float);

static int __fastcall hkStopMusic(void *player, int, float fade)
{
	const std::lock_guard lock(gSoundLock);
	return orgStopMusic(player, 0, fade);
}

static int(__fastcall *orgPlayMusic)(void *, int, const char *);

static int __fastcall hkPlayMusic(void *player, int, const char *song)
{
	const std::lock_guard lock(gSoundLock);
	return orgPlayMusic(player, 0, song);
}

static void(__fastcall *orgPlayShot)(void *, int, const char *, int, bool, float, float, float);

static void __fastcall hkPlayShot(void *player, int, const char *file, int type, bool flag, float x, float y, float z)
{
	const std::lock_guard lock(gSoundLock);
	gHeardWeapon.clear();
	orgPlayShot(player, 0, file, type, flag, x, y, z);
	if (!gHeardWeapon.empty() && type != 1) // That is a saw, which goes on and on.
		Acoustics::Shot(gHeardWeapon.c_str());
}

static void(__cdecl *orgEndSound)();

static void __cdecl hkEndSound()
{
	const std::lock_guard lock(gSoundLock);
	gIsSoundOver = true;
	orgEndSound();
}

void Skins::UpdateMusic()
{
	const auto client = reinterpret_cast<BYTE *>(M::GetClient().Handle);

	if (!gPlaySlot)
	{
		// It exists since the game has started, but not before the first frame.
		const auto engine = *reinterpret_cast<void ***>(client + ClientEngine);
		if (!engine)
			return;

		gPlaySlot = reinterpret_cast<void **>(*engine) + 2;
		orgPlay2D = reinterpret_cast<decltype(orgPlay2D)>(*gPlaySlot);
		U::Memory::WritePointer(gPlaySlot, hkPlay2D);
		gLastMusic = gMusic->value;
		return;
	}

	StartSongs(client);

	if (gMusic->value == gLastMusic)
		return;
	gLastMusic = gMusic->value;

	// The one that plays right now starts again in its other version.
	const auto player = *reinterpret_cast<MusicPlayer_t **>(client + ClientPlayer);
	if (!player || !player->is_playing || !*player->file)
		return;

	const std::string song = player->file;
	if (!Has("mp3/" + Tidy(song.c_str())))
		return;

	player->file[0] = 0;
	reinterpret_cast<int(__thiscall *)(void *, const char *)>(client + PlayMusic)(player, song.c_str());
}

void Skins::PrintSounds()
{
	Steps::Print();
	G::Engine.Con_Printf("Magazines dropped: %u, wall lowering: %.2f\n", scene.drops, scene.lowered);
	G::Engine.Con_Printf("Last music: %s\nLast weapon sound: %s\nLast enemy sound: %s\n", gHeardMusic.c_str(), gHeardWeapon.c_str(), gHeardEnemy.c_str());
}

bool Skins::InstallSounds()
{
	const Fixes::Module engine(M::GetEngine()), client(M::GetClient());

	Fixes::Check("B364", !memcmp(client.At<BYTE>(0x7FA90), "\x56\x8B\x35\xA4\x40", 5) && !memcmp(client.At<BYTE>(0x7FA40), "\x8B\x0D\xA8\x40", 4)
		&& !memcmp(client.At<BYTE>(PlayMusic), "\x55\x8B\xEC\x81\xEC\x08\x01", 7) && !memcmp(client.At<BYTE>(0x80410), "\x55\x8B\xEC\x81\xEC\x0C\x02", 7)
		&& !memcmp(client.At<BYTE>(0x80710), "\x55\x8B\xEC\x8B\xC1", 5) && !memcmp(client.At<BYTE>(0x80780), "\x55\x8B\xEC\x56\x8B\xF1", 6)
		&& client.Hook(0x7FA90, hkMusicFrame, &orgMusicFrame) && client.Hook(0x7FA40, hkEndSound, &orgEndSound)
		&& client.Hook(PlayMusic, hkPlayMusic, &orgPlayMusic) && client.Hook(0x80410, hkPlayShot, &orgPlayShot)
		&& client.Hook(0x80710, hkPauseMusic, &orgPauseMusic) && client.Hook(0x80780, hkStopMusic, &orgStopMusic));

	Fixes::Check("footsteps", Steps::Install(engine));
	Fixes::Check("echo and walls", Acoustics::Install(engine));

	return engine.Hook(0xC8FE1, hkDynamicSound, &orgDynamicSound)
		&& engine.Hook(0xC9469, hkStaticSound, &orgStaticSound)
		&& client.Hook(0x4C6C0, hkStudioEvent, &orgStudioEvent);
}

void Skins::RemoveSounds()
{
	if (gPlaySlot)
		U::Memory::WritePointer(gPlaySlot, reinterpret_cast<void *>(orgPlay2D));
	gPlaySlot = nullptr;
}
