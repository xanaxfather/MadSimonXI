#pragma once

#include <string>
#include <vector>

#include "core/global.hpp"
#include "utils/catalog.hpp"

#include "chaos.hpp"

//
// What the events are made of.
//
// An event is one function that runs on every frame while the event is active.
// Nearly everything it does is a request for this frame only: a held variable,
// a changed camera, a screen effect. Once the event is over there is nobody to
// repeat the request, so the game goes back to normal by itself.
//
namespace Chaos
{
	enum
	{
		CAT_SCREEN,
		CAT_CAMERA,
		CAT_LIGHT,
		CAT_MOVE,
		CAT_MONSTER,
		CAT_WEAPON,
		CAT_HEALTH,
		CAT_WORLD,
		CAT_ENTITY,
		CAT_SCARE,
		CAT_SOUND,
		CAT_BROKEN,
		CAT_META,
	};

	enum : unsigned
	{
		//
		// What an event takes over. Several events can share a kind as long as
		// similar ones are allowed to mix: their requests are blended. Each kind
		// has a limit, see c_kindLimits.
		//
		USES_SCREEN = 1 << 0,
		USES_VIEW = 1 << 1,
		USES_FOV = 1 << 2,
		USES_LIGHT = 1 << 3,
		USES_TINT = 1 << 4,
		USES_GRAVITY = 1 << 5,
		USES_SPEED = 1 << 6,
		USES_TIME = 1 << 7,
		USES_KEYS = 1 << 8,
		USES_AIM = 1 << 9,
		USES_MODELS = 1 << 10,
		USES_AI = 1 << 11,
		USES_WEAPON = 1 << 12,
		USES_HEALTH = 1 << 13,
		USES_SOUND = 1 << 14,
		USES_HUD = 1 << 15,
		USES_STAMINA = 1 << 16,
		USES_ALL = (1 << 17) - 1,

		// What an event needs.
		NEEDS_MONSTER = 1 << 20, // A living one nearby
		NEEDS_GUN = 1 << 21,     // One with bullets in hand

		// What it is like.
		IS_FLASHING = 1 << 24,
		IS_NICE = 1 << 25,
		IS_NASTY = 1 << 26,
		IS_PRANK = 1 << 27, // Its name comes later, see TellTime()
		IS_ALONE = 1 << 28, // Never shares what it takes over
		IS_SOLO = 1 << 29,  // Everything else waits until it is over
		IS_BREAK = 1 << 30, // Nothing else starts until it is over
	};

	// An edict slot is reused after its entity is removed, the serial number
	// tells the two apart.
	struct Ref_t
	{
		int index = 0, serial = 0;

		Ref_t() = default;
		Ref_t(const edict_t *ent);
		edict_t *Get() const;
	};

	struct Event_t;

	// An event that is happening right now.
	struct Run_t
	{
		const Event_t *event = nullptr;
		int v = 0;             // Variation
		float t = 0.0f;        // Seconds since the start
		float dt = 0.0f;       // Seconds since the last frame
		float duration = 0.0f; // 0 if it is over at once
		bool first = true;     // The first frame
		bool last = false;     // One more call to clean up, 'first' may be still set
		int seed = 0;
		float gone = 0.0f;     // Seconds that it ran before the last level door
		bool is_told = false;  // The player has been told its name

		// Free to use by the event.
		float f[4] = {};
		int i[4] = {};
		Vector p[2] = { Vector(0.0f, 0.0f, 0.0f), Vector(0.0f, 0.0f, 0.0f) };
		std::vector<Ref_t> refs;

		float Left() const { return max(duration - t, 0.0f); }

		// 'true' once in every 'seconds', for the first time at the start.
		bool Every(float seconds);
		float next = 0.0f;
	};

	struct Event_t
	{
		const char *id;
		const char *name;
		int category;
		float duration;
		unsigned flags;
		std::vector<const char *> variants;
		void (*run)(Run_t &r);
	};

	extern std::vector<Event_t> &Events();

	// Filled by the files with the events.
	extern void AddScreenEvents();
	extern void AddLightEvents();
	extern void AddMoveEvents();
	extern void AddMonsterEvents();
	extern void AddWeaponEvents();
	extern void AddWorldEvents();
	extern void AddScareEvents();
	extern void AddEntityEvents();
	extern void AddSoundEvents();
	extern void AddBrokenEvents();
	extern void AddWindowsEvents();
	extern void AddArenaEvents();
	extern void AddFunEvents();
	extern void AddPartyEvents();
	extern void AddShowEvents();
	extern void AddGameEvents();
	extern void AddOddEvents();
	extern void AddLuckyEvents();
	extern void AddSillyEvents();
	extern void AddWeirdEvents();
	extern void AddGlitchEvents();
	extern void AddPlaceEvents();
	extern void AddCameraEvents();
	extern void AddMetaEvents();

	// Requests for this frame

	struct ModelFx_t
	{
		float x = 1.0f, y = 1.0f, z = 1.0f;
		float head = 1.0f;
		float spin = 0.0f;  // Degrees
		float tip = 0.0f;   // Degrees, around the middle
		float lift = 0.0f;  // Units
		int rendermode = -1;
		int renderfx = -1;
		int renderamt = 0;
		Color color = Color(255, 255, 255);
		bool hidden = false;
		bool through_walls = false;
		model_s *model = nullptr;
		int anim = 0; // Anim_t
	};

	enum Anim_t
	{
		ANIM_NORMAL,
		ANIM_STUCK,  // Holds one picture of it
		ANIM_TWITCH, // A random one in every moment
		ANIM_WRONG,  // Some other animation
	};

	// What happens to every sound of the game.
	enum SoundMode_t
	{
		SOUND_NORMAL,
		SOUND_MIRRORED, // Left is right
		SOUND_BEHIND,
		SOUND_FAR,
		SOUND_SHUFFLED, // Other sounds of this map
		SOUND_BABY,
		SOUND_OFFICE,
		SOUND_SCREAMS,
		SOUND_TWICE,
		SOUND_STUTTER,
		SOUND_LONG_ECHO,
		SOUND_NO_MONSTERS,
		SOUND_NO_PLAYER,
	};

	// What is done to the finished sound, on top of each other. See sound_mix.cpp.
	struct Mix_t
	{
		float bits = 0.0f;    // Left of 16, 0 for all of them
		float muffle = 0.0f;  // From 0 to 1, like under water
		float robot = 0.0f;   // Hertz of the tone it is multiplied with
		float radio = 0.0f;   // From 0 to 1, only the middle is left
		float reverse = 0.0f; // Seconds that are played backwards at a time
		float around = 0.0f;  // Turns around the head in a second
		float ticks = 0.0f;   // Clicks in a second
		int stuck = 0;        // 1 skips, 2 hangs, 3 falls apart
	};

	struct Frame_t
	{
		// Camera
		float roll = 0.0f, yaw = 0.0f, pitch = 0.0f;
		float height = 0.0f;
		Vector shift = Vector(0.0f, 0.0f, 0.0f);
		bool through_walls = false; // The shift does not stop at a wall
		bool thirdperson = false;
		float distance = 0.0f, orbit = 0.0f, tilt = 0.0f;
		// A camera of its own somewhere in the map. Needs 'thirdperson', too.
		bool placed = false;
		Vector place = Vector(0.0f, 0.0f, 0.0f);
		float look_pitch = 0.0f, look_yaw = 0.0f;
		float fov = 0.0f;
		float gun_down = 0.0f, gun_roll = 0.0f; // Where the hands are
		bool hands_stay = false; // The camera goes up or down alone

		// Input
		float forward_scale = 1.0f, side_scale = 1.0f;
		bool swap_move = false;
		float add_forward = 0.0f, add_side = 0.0f;
		bool force_move = false;
		float yaw_scale = 1.0f, pitch_scale = 1.0f;
		float add_yaw = 0.0f, add_pitch = 0.0f; // Degrees
		int press = 0, release = 0;             // IN_*

		// Time
		float timescale = 1.0f;

		// Lighting on the whole picture
		bool has_tint = false;
		float mul[3] = { 1.0f, 1.0f, 1.0f };
		float add[3] = { 0.0f, 0.0f, 0.0f };
		float gamma = 1.0f;
		float saturation = 1.0f;
		float ambient = 1.0f; // How bright the lamps of the map are
		float spot_x = 0.5f, spot_y = 0.5f, spot_r = 0.0f, spot_dark = 1.0f;

		// Distance based: fog and rings
		float fog = 0.0f; // Distance at which it hides everything, 0 for none
		float fog_color[3] = {};
		float ring = 0.0f, ring_width = 60.0f;
		float ring_color[3] = {};

		bool wireframe = false;

		// Screen effect
		const char *shader = nullptr;
		float sp[4] = {}; // Its parameters
		float strength = 1.0f;

		// The ones of all events, in the order they are drawn.
		struct Shader_t
		{
			const char *name;
			float sp[4];
			float strength;
		};

		static constexpr int MaxShaders = 4;
		Shader_t shaders[MaxShaders] = {};
		int shader_count = 0;

		bool has_models = false;
		ModelFx_t models;

		bool hide_hud = false;

		float sound_pitch = 1.0f;
		float sound_wobble = 0.0f; // The pitch is off by up to this
		int sound_mode = 0;
		Mix_t mix;

		int weather = 0; // Weather_t
		float weather_strength = 1.0f;
	};

	enum Weather_t
	{
		WEATHER_NONE,
		WEATHER_RAIN,
		WEATHER_SNOW,
		WEATHER_BLOOD,
		WEATHER_EMBERS,
		WEATHER_ASH,
	};

	extern void DrawWeather();

	// While an event runs these are its own requests. They are blended with the
	// ones of the other events afterwards.
	extern Frame_t gFrame;
	extern bool IsSteering(); // Something is wrong with the keys or the mouse
	extern void Steer(float &forward, float &side, int &buttons);
	extern void Turn(Vector &view);
	extern void Blend(Frame_t &to, const Frame_t &with);

	// Puts the old value back as soon as it is not asked for.
	extern void HoldVar(const char *cvar, float value);
	extern float OwnValue(const char *cvar);          // Without what is held
	extern void HoldFloat(float *where, float value); // In the player's entity only
	extern void HoldLight(const char *pattern);       // 'a' is dark, 'm' is normal, 'z' is bright

	extern void UseShader(const char *name, float a = 0.0f, float b = 0.0f, float c = 0.0f, float d = 0.0f);
	extern void Tint(float r, float g, float b);
	extern void Spot(float x, float y, float radius, float darkness);

	// Player

	extern edict_t *Me();
	extern int Buttons(); // Those that are held, IN_...
	extern CBasePlayer *Player();
	extern Vector Eyes();
	extern Vector Forward();
	extern Vector Right();
	extern Vector FlatForward();
	extern float Yaw();
	extern bool OnGround();

	// One of gfx/decals/decalinfo.txt
	extern void Decal(const TraceResult &tr, const char *name);
	extern void Push(const Vector &velocity);
	extern bool Teleport(const Vector &origin); // 'false' if there is no room
	extern void Hurt(float damage);             // Leaves 1 health if chaos is not allowed to kill
	extern void Heal(float amount);
	extern void Shake(float amplitude, float duration);
	extern void Punch(float pitch, float yaw, float roll);
	extern void Run(const std::string &command);

	// Weapons

	extern CBasePlayerWeapon *Gun(); // Null if it has no bullets to count
	extern std::vector<int *> Clips(); // The bullets in the gun, or in both of two
	extern void ClipsChanged(); // Tells both of two weapons
	extern int Shots();              // Fired since the last frame
	extern bool Aim(TraceResult *tr);

	// Monsters

	extern bool IsMonster(const edict_t *ent);
	extern bool IsBoss(const edict_t *ent);
	extern bool IsMonsterName(const char *classname); // Not furniture or actors
	extern bool IsBossName(const char *classname);
	extern std::vector<edict_t *> Monsters(float range = 2500.0f); // The nearest goes first
	extern std::vector<edict_t *> KnownMonsters(float range = 2500.0f); // The same, but new ones are only looked for a few times a second
	extern void HurtMonster(edict_t *ent, float damage);
	extern void HurtMonstersAround(const Vector &at, float radius, float damage); // Less with the distance

	enum class Where { Anywhere, Behind, Front, Far };
	extern bool FindSpot(Vector &out, Where where, float near_dist = 120.0f, float far_dist = 350.0f);

	extern bool CanSpawn(const char *classname);
	extern edict_t *SpawnAt(const char *classname, const Vector &origin);
	extern edict_t *SpawnEntry(const U::Catalog::Entry_t &entry, Where where, float near_dist = 110.0f, float far_dist = 420.0f);
	extern edict_t *SpawnNear(const char *classname, Where where, float near_dist = 120.0f, float far_dist = 350.0f);
	extern edict_t *SpawnAny(std::vector<const char *> classes, Where where); // The first that works, in random order
	extern void RemoveEntity(edict_t *ent);
	extern void KeepSpawned(edict_t *ent); // It will not leave by itself

	// World

	extern float Now(); // Server time
	extern float Random(float low, float high);
	extern int RandomInt(int low, int high); // Both included
	template <size_t N>
	const char *Any(const char *const (&list)[N]) { return list[RandomInt(0, static_cast<int>(N) - 1)]; }
	extern Vector RandomDir();
	extern Vector Trace(const Vector &from, const Vector &to);
	extern float YawTo(const Vector &from, const Vector &to); // In degrees
	extern Vector Middle(const edict_t *ent);
	extern void Toss(edict_t *ent, const Vector &velocity); // Lets go of the ground first
	extern float FloorBelow(const Vector &from);
	extern Vector OnWall(float range); // A random point of the surroundings

	struct Light_t
	{
		Vector origin;
		float radius;
		Color color;
		bool dark; // Takes the light away
		float born, life;
	};

	// A lamp. The slot is used again by the next one with the same number.
	extern std::vector<Light_t> ActiveLights();
	extern void ForgetLights();
	extern void Light(int slot, const Vector &origin, float radius, const Color &color, float life = 0.05f, bool dark = false);
	extern void Beam(const Vector &from, const Vector &to, const Color &color, float width, float noise, float life, const char *sprite = "sprites/laserbeam.spr");
	extern void Spark(const Vector &at, const Vector &velocity, const Color &color, float life, bool falls = false); // One particle
	extern void Explosion(const Vector &origin, float scale, bool with_sound = true);
	extern int ClientModel(const char *name); // 0 if there is no such model
	extern model_s *ClientModelPtr(const char *name);

	// A model that only the player can see. Asked for on every frame. Every event has
	// its own slots, all of them together have 48.
	// 'sequence' is a part of the animation's name.
	extern float PhantomDrop(const cl_entity_t *ent); // How much lower it is drawn
	extern void Phantom(int slot, const char *model, const Vector &origin, const Vector &angles, const char *sequence = "idle", int alpha = 255, float speed = 1.0f);
	// Simple shapes in the world, for this frame. They need no slots and nothing of the engine.
	extern void Ring(const Vector &at, const Vector &normal, float radius, float width, const Color &color, float alpha = 1.0f);
	extern void Disc(const Vector &at, const Vector &normal, float radius, const Color &middle, const Color &edge, float alpha = 1.0f, bool is_glowing = false);
	extern void Ball(const Vector &at, float radius, const Color &color, float alpha = 1.0f, bool is_glowing = false); // Faces the camera
	extern void Strand(const Vector &from, const Vector &to, float width, const Color &color, float alpha = 1.0f);
	extern void Rock(const Vector &at, float radius, const Vector &turn, int seed); // Turns in radians
	extern void DrawShapes();
	extern void ForgetShapes();

	extern void Glow(int slot, const char *sprite, const Vector &origin, float scale, const Color &color, int alpha = 255);
	extern void LightFrom(cl_entity_t &ent); // Where its light is taken from
	extern int FindSequence(const char *model, const char *part);
	extern Vector Lift(const char *model); // Up to where it stands on the floor with its lower edge

	extern void Sound(const char *name, float volume = 1.0f, int pitch = 100);
	extern void Loop(const char *name, float volume = 1.0f, int pitch = 100); // Until the event is over, asked for on every frame
	extern void SoundAt(const char *name, const Vector &origin, float volume = 1.0f);

	// Screen

	extern void Caption(const char *text, float seconds = 3.0f, int size = 22, float x = -1.0f, float y = -1.0f);
	extern float ScreenScale(); // Real pixels in one of 720
	extern bool ToPage(const Vector &at, float &x, float &y); // Where a place in the world is on the screen, false if behind
	extern Color Hue(float turn, float brightness = 1.0f); // A color of the rainbow, 'turn' wraps at 1
	extern void Draw2D(void (*draw)(const Run_t &r), const Run_t &r); // Called after the HUD, with U::Gfx ready

	// The event that is running at the moment, for the slots.
	extern const Run_t *gRunning;

	// Other events

	extern void Rush(float factor); // Makes the timer of the next event run faster
	extern void QueueRandom(int count);
	extern void Extend(float factor);
	extern void Repeat();
	extern void StopOthers(const Run_t &r);
	extern void Vote(bool nice);
	extern bool CanKill();
	extern void Remix();                  // Other variations of what is running
	extern void Flashback(int count);     // The last different events, but shorter
	extern void Domino(int count);        // This many follow whatever ends in this frame
	extern void TurnOver(bool is_shared); // What is left turns into what has passed, or all get the same
	extern int Exchange(int each);        // Everything makes room for new ones
	extern void Mystery(int kind);        // 1 hides the names, 2 mixes them up
	extern void OnlyFrom(int category);
	extern void QueueKind(unsigned kind); // Something with one of these flags
	extern bool PickThree(unsigned kind, int (&events)[3], int (&variants)[3]);
	extern void Queue(int event, int variant);
	extern int Running(); // Without the ones about chaos itself

	// Modules

	namespace Fx
	{
		extern bool Init();
		extern bool IsReady();
		extern void Draw();
		extern void Before3D();
		extern void After3D(); // Remembers the projection for the distance based effects
		extern void KeepDepth(); // Before the left hand is drawn, which wipes the distances of the room
		extern bool IsBusy(); // Something of it is on the screen
		extern int CompileAll(); // The number of shaders that failed
	}

	namespace Models
	{
		extern void Init();
		extern void Restore();
	}

	namespace SoundFx
	{
		extern void Init();
		extern void Remove();
		extern void Set(const Frame_t &frame); // Plays the echoes, too
		extern void Own(bool is_own, bool is_long = false); // What is played until it is called again belongs to the running event
		extern bool IsLooping(const char *name);
		extern void Mix(int *samples, int count, int rate); // Left and right of the finished sound

		// What has been heard, the newest goes last.
		struct Heard_t
		{
			std::string name;
			float at;
		};
		extern const std::vector<Heard_t> &Heard();
		extern void StopLoops(const Event_t *event); // Null for all of them
		extern void Reset();
	}
}
