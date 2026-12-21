#include "skins_internal.hpp"
#include "common/comfort.hpp"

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
		float lowered, speed, room, delay, nextProbe;
		bool crouched;
		unsigned step;
		std::string last, reflection, magazine;
		float echoAt, echoVolume, dropAt;
		int echoPitch;
		unsigned drops, reflected;
	} scene;
}

void Skins::ResetEffects()
{
	scene = {};
}

// Keep the material, timing and left/right pairs picked by player movement.
static Sfx_t *Step(Sfx_t *sound, float &volume, int &pitch)
{
	if (_strnicmp(sound->name, "player/footsteps/", 17))
		return sound;
	auto name = Tidy(sound->name);
	if (!name.ends_with(".wav") || name.size() < 23)
		return sound;
	auto &take = name[name.size() - 5];
	if (take < '1' || take > '4' || name.find("twig_snap") != std::string::npos)
		return sound;

	if (Comfort::IsOn(Comfort::FOOTSTEPS))
	{
		if (name == scene.last)
		{
			take = '1' + ((take - '1') ^ 1);
			if (auto other = static_cast<Sfx_t *>(P::PrecacheSound(name.c_str())))
				sound = other;
		}
		scene.last = name;
		// Never consume a random number from the game's prediction stream.
		static constexpr int offsets[] = { -1, 2, 0, -2, 1, 0, 2, -1, 1, -2, 0 };
		pitch += offsets[scene.step++ % std::size(offsets)] + (scene.speed > 185 ? 1 : 0);
		volume *= scene.crouched ? 0.78f : scene.speed < 115 ? 0.91f : 1.0f;
	}

	if (Comfort::IsOn(Comfort::STEP_REFLECTIONS) && scene.room > 0.05f)
	{
		scene.reflection = sound->name;
		scene.echoAt = G::Engine.GetClientTime() + scene.delay;
		const bool soft = name.find("carpet") != std::string::npos || name.find("snow") != std::string::npos;
		scene.echoVolume = volume * scene.room * (soft ? 0.035f : 0.095f);
		scene.echoPitch = pitch - 3;
	}
	return sound;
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
		scene.reflection.clear();
		return;
	}

	const float now = view->time;
	Vector eyes(view->vieworg), forward(view->forward), right(view->right);
	scene.speed = Vector(view->simvel).Length2D();
	scene.crouched = view->viewheight[2] < 20;
	if (Comfort::IsOn(Comfort::STEP_REFLECTIONS) && (now >= scene.nextProbe || now < scene.nextProbe - 0.25f))
	{
		// A roof and nearby side walls give a single quiet early reflection.
		const float roof = Clearance(eyes, Vector(0, 0, 256));
		const float sides = (Clearance(eyes, right * 256) + Clearance(eyes, right * -256)) * 0.5f;
		scene.room = (1 - roof) * (1 - sides);
		scene.delay = 0.025f + sides * 0.045f;
		scene.nextProbe = now + 0.2f;
	}
	if (!scene.reflection.empty() && now >= scene.echoAt)
	{
		if (Comfort::IsOn(Comfort::STEP_REFLECTIONS) && now - scene.echoAt < 0.08f)
		{
			if (auto echo = static_cast<Sfx_t *>(P::PrecacheSound(scene.reflection.c_str())))
			{
				++scene.reflected;
				orgDynamicSound(1, CHAN_AUTO, echo, eyes, scene.echoVolume, 0, 0, scene.echoPitch);
			}
		}
		scene.reflection.clear();
	}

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
	if (sound && !flags && entity == 1 && pitch == 100 && (Comfort::IsOn(Comfort::FOOTSTEPS) || Comfort::IsOn(Comfort::STEP_REFLECTIONS)))
		sound = Step(sound, volume, pitch);
	orgDynamicSound(entity, channel, Choose(entity, sound), origin, volume, attenuation, flags, pitch);
}

static void __cdecl hkStaticSound(int entity, int channel, Sfx_t *sound, float *origin, float volume, float attenuation, int flags, int pitch)
{
	orgStaticSound(entity, channel, Choose(entity, sound), origin, volume, attenuation, flags, pitch);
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

static void *__fastcall hkPlay2D(void *self, int, const char *file, bool loop, bool paused, bool track, int mode, bool effects)
{
	const auto path = Tidy(file);
	const auto tail = [&](const char *folder) { const size_t at = path.find(folder); return at == std::string::npos ? std::string() : path.substr(at + 1); };

	const auto music = tail("/mp3/"), sound = tail("/sound/");

	std::string name;
	if (!music.empty() && gMusic->value > 0.0f)
		name = music;
	else if (!sound.empty() && PlaysCustom(0, sound.substr(6)))
		name = sound;

	auto &heard = music.empty() ? gHeardWeapon : gHeardMusic;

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
};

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
	G::Engine.Con_Printf("Footsteps varied: %u, reflections: %u, magazines dropped: %u, wall lowering: %.2f, enclosure: %.2f\n", scene.step, scene.reflected, scene.drops, scene.lowered, scene.room);
	G::Engine.Con_Printf("Last music: %s\nLast weapon sound: %s\nLast enemy sound: %s\n", gHeardMusic.c_str(), gHeardWeapon.c_str(), gHeardEnemy.c_str());
}

bool Skins::InstallSounds()
{
	const Fixes::Module engine(M::GetEngine()), client(M::GetClient());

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
