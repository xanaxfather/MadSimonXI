#pragma once

#include <deque>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "events.hpp"

//
// What the files of chaos mode share with each other. The events only see
// events.hpp.
//

// chaos_settings.cpp

constexpr int MaxCategories = 16;

extern cvar_t *gEnabled;
extern cvar_t *gGrace;
extern cvar_t *gGraceTime;
extern cvar_t *gInterval;
extern cvar_t *gLength;
extern cvar_t *gMaxActive;
extern cvar_t *gJitter;
extern cvar_t *gBurst;
extern cvar_t *gRamp;
extern cvar_t *gMix;
extern cvar_t *gFlashing;
extern cvar_t *gCue;
extern cvar_t *gBanner;
extern cvar_t *gList;
extern cvar_t *gChaosLethal;
extern cvar_t *gChaosLeave;
extern cvar_t *gChaosMonsters;

extern std::set<std::string> gDisabled; // Events that were turned off
extern int gOften[MaxCategories];       // -1 is rarely, 1 is often

extern void LoadSettings();
extern void SaveSettings();

// chaos.cpp

constexpr float BannerTime = 4.5f;

struct Banner_t
{
	std::string name;
	std::string variant;
	int category;
	bool is_nice;
	bool is_combo = false;
	float age = 0.0f, waited = 0.0f;
};

struct Caption_t
{
	std::string text;
	float left;
	int size;
	float x, y;
};

struct Vote_t
{
	bool active = false;
	float left = 0.0f;
	int events[3] = {};
	int variants[3] = {};
};

extern std::vector<std::unique_ptr<Chaos::Run_t>> gRuns;
extern float gGraceLeft;
extern float gNext; // Seconds until the next event
extern float gNextTotal;
extern bool gIsPlaying;
extern bool gAreNamesSeen; // They were drawn in the last frame
extern bool gIsFaking; // Something pretends to be the whole screen

extern std::deque<Banner_t> gBanners;
extern std::vector<Caption_t> gCaptions;
extern std::vector<std::pair<void (*)(const Chaos::Run_t &), const Chaos::Run_t *>> gDraws;
extern Vote_t gVote;

extern Vector gCamera; // Where the picture was last drawn from
extern int gViewEntity;

extern std::string NameOf(int event, int variant);

// toolbox.cpp

extern std::mt19937 gRandom;

extern int SlotOf(int slot);

// toolbox_player.cpp

extern Vector YawToDir(float yaw);
extern bool HasRoom(const Vector &origin, edict_t *ignore, int ignore_monsters = dont_ignore_monsters);
extern void TakeDamage(void *entity, entvars_t *by, float damage, int bits);

// phantoms.cpp

extern void ForgetPhantoms();

namespace Chaos
{
	// toolbox.cpp
	extern void BeginFrame();
	extern void EndFrame();
	extern void ForgetHeld();

	// chaos.cpp
	extern int GetMystery();
	extern std::string HeldNames();

	// toolbox_player.cpp
	extern void CountShots();

	// toolbox_monsters.cpp
	extern void UpdateSpawned();
	extern void ForgetSpawned();
	extern void PrecacheSpawnable();

	// events_move.cpp
	extern void RememberPosition();
}
