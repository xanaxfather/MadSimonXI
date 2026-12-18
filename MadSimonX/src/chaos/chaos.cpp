#include "events.hpp"

#include <algorithm>
#include <deque>
#include <format>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <utility>

#include "common/eventlog.hpp"
#include "common/menu.hpp"
#include "common/simon.h"

#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

using namespace Chaos;

namespace Chaos
{
	// toolbox.cpp
	void BeginFrame();
	void EndFrame();
	void ForgetHeld();
	void CountShots();
	void UpdateSpawned();
	void ForgetSpawned();
	void PrecacheSpawnable();
	std::string HeldNames();

	// events_move.cpp
	void RememberPosition();
}

// Settings

static cvar_t *gEnabled;
static cvar_t *gGrace;
static cvar_t *gGraceTime;
static cvar_t *gInterval;
static cvar_t *gLength;
static cvar_t *gMaxActive;
static cvar_t *gJitter;
static cvar_t *gBurst;
static cvar_t *gRamp;
static cvar_t *gMix;
static cvar_t *gFlashing;
static cvar_t *gCue;
static cvar_t *gBanner;
static cvar_t *gList;
cvar_t *gChaosLethal;
cvar_t *gChaosLeave;
cvar_t *gChaosMonsters;

static std::set<std::string> gDisabled; // Events that were turned off

// Saved between the games. Chaos itself always starts turned off.
static const std::vector<cvar_t **> c_saved = { &gGrace, &gGraceTime, &gInterval, &gLength, &gMaxActive, &gJitter, &gBurst, &gRamp, &gMix,
	&gFlashing, &gCue, &gBanner, &gList, &gChaosLethal, &gChaosLeave, &gChaosMonsters };

// How often the events of a category are picked.
constexpr int MaxCategories = 16;
static int gOften[MaxCategories]; // -1 is rarely, 1 is often

static std::string SettingsPath()
{
	return std::string(G::Engine.pfnGetGameDirectory()) + "\\madsimon_chaos.txt";
}

static std::string DescribeSettings()
{
	std::ostringstream out;

	for (auto var : c_saved)
		out << (*var)->name << ' ' << (*var)->value << '\n';
	for (auto &&id : gDisabled)
		out << "off " << id << '\n';
	for (int i = 0; i < MaxCategories; i++)
	{
		if (gOften[i])
			out << "often_" << i << ' ' << gOften[i] << '\n';
	}

	return out.str();
}

static std::string gSavedSettings;

static void LoadSettings()
{
	std::ifstream file(SettingsPath());
	std::string key, value;

	while (file >> key >> value)
	{
		if (key == "off")
			gDisabled.insert(value);
		if (key.starts_with("often_"))
			gOften[std::clamp(atoi(key.c_str() + 6), 0, MaxCategories - 1)] = std::clamp(atoi(value.c_str()), -1, 1);

		for (auto var : c_saved)
		{
			if (key == (*var)->name)
				G::Engine.Cvar_SetValue((*var)->name, static_cast<float>(atof(value.c_str())));
		}
	}

	gSavedSettings = DescribeSettings();
}

static void SaveSettings()
{
	const std::string now = DescribeSettings();
	if (now == gSavedSettings)
		return;

	gSavedSettings = now;
	std::ofstream(SettingsPath()) << now;
}

// Events

std::vector<Event_t> &Chaos::Events()
{
	static std::vector<Event_t> s_events;
	return s_events;
}

const std::vector<Category_t> &Chaos::Categories()
{
	static const std::vector<Category_t> c_categories =
	{
		{ "Screen effects", "Changes the picture: mirrors, old film, drawings and more." },
		{ "Camera", "Turns, moves and zooms the camera." },
		{ "Lighting", "Blackouts, colors, fog, disco lights and storms." },
		{ "Movement and time", "Controls, gravity, speed and the flow of time." },
		{ "Monsters", "Ambushes, and strange things that happen to monsters." },
		{ "Weapons", "Odd bullets, recoil and ammo." },
		{ "Health", "Helps or hurts you." },
		{ "World", "Earthquakes, explosions and weather." },
		{ "Visitors and things", "Objects, strangers and crowds that should not be here." },
		{ "Scares and tricks", "Visions, messages and bad jokes." },
		{ "Sounds", "Noises from nowhere, and sounds that went wrong." },
		{ "Broken game", "Looks like something broke for good. All of it comes back." },
		{ "Chaos itself", "Votes, double events and a faster timer." },
	};

	return c_categories;
}

const std::vector<Entry_t> &Chaos::Entries()
{
	static std::vector<Entry_t> s_entries;

	if (s_entries.empty())
	{
		for (auto &&e : Events())
		{
			std::string help;
			for (auto name : e.variants)
				help += (help.empty() ? "" : ", ") + std::string(name);

			s_entries.push_back({ e.id, e.name, e.category, true, help.empty() ? "Always the same." : help + "." });
		}
	}

	for (auto &&entry : s_entries)
		entry.is_on = !gDisabled.contains(entry.id);

	return s_entries;
}

void Chaos::SetEntry(size_t index, bool is_on)
{
	const std::string id = Events()[index].id;

	if (is_on)
		gDisabled.erase(id);
	else
		gDisabled.insert(id);
}

void Chaos::SetCategory(int category, bool is_on)
{
	for (size_t i = 0; i < Events().size(); i++)
	{
		if (category < 0 || Events()[i].category == category)
			SetEntry(i, is_on);
	}
}

int Chaos::HowOften(int category)
{
	return gOften[category];
}

void Chaos::SetHowOften(int category, int often)
{
	gOften[category] = std::clamp(often, -1, 1);
}

// Events that share something

struct KindLimit_t
{
	unsigned kind;
	int limit;
};

// So many events of a kind still make sense together, and look good.
static const KindLimit_t c_kindLimits[] =
{
	{ USES_SCREEN, 3 }, { USES_VIEW, 3 }, { USES_FOV, 2 }, { USES_LIGHT, 2 }, { USES_TINT, 3 }, { USES_GRAVITY, 2 },
	{ USES_SPEED, 2 }, { USES_TIME, 2 }, { USES_KEYS, 2 }, { USES_AIM, 2 }, { USES_MODELS, 3 }, { USES_AI, 1 },
	{ USES_WEAPON, 3 }, { USES_HEALTH, 2 }, { USES_SOUND, 3 }, { USES_HUD, 1 }, { USES_STAMINA, 1 },
};

// Two events that happen to make something new.
struct Combo_t
{
	const char *a, *b;
	const char *name;
};

static const Combo_t c_combos[] =
{
	{ "lowgravity", "superjump", "Moon Walk" },
	{ "lowgravity", "explosive", "Space Cowboy" },
	{ "lowgravity", "recoil", "Rocket Science" },
	{ "lowgravity", "slowmotion", "Astronaut Training" },
	{ "disco", "thirdperson", "Music Video" },
	{ "disco", "spinning", "Breakdance" },
	{ "disco", "fog", "Night Club" },
	{ "disco", "hopping", "Pogo" },
	{ "disco", "conga", "Party of the Year" },
	{ "oldfilm", "slowmotion", "Film Noir" },
	{ "oldfilm", "fastforward", "Slapstick" },
	{ "oldfilm", "letterbox", "Cinema Night" },
	{ "blackout", "stalker", "Do Not Look Back" },
	{ "blackout", "footsteps", "You Are Not Alone" },
	{ "blackout", "chainsaw", "Worst Night Ever" },
	{ "fog", "watcher", "Silent Town" },
	{ "fog", "crowd", "Funeral" },
	{ "flip", "lowgravity", "Wrong Way Up" },
	{ "flip", "mouse", "Australian Mode" },
	{ "flip", "backwards", "Opposite Day" },
	{ "drunk", "ice", "Last Orders" },
	{ "drunk", "backwards", "Walking Home From the Pub" },
	{ "tiny", "bighead", "Bobbleheads" },
	{ "tiny", "hyper", "Cockroaches" },
	{ "giant", "earthquake", "Giants Are Coming" },
	{ "giant", "weaker", "Paper Giants" },
	{ "superhot", "onehit", "Action Hero" },
	{ "slowmotion", "bottomless", "The Chosen One" },
	{ "coderain", "slowmotion", "There Is No Spoon" },
	{ "bloodprice", "vampire", "A Fair Deal" },
	{ "vampire", "moon", "Night Hunter" },
	{ "thunder", "weather", "The Perfect Storm" },
	{ "weather", "lightningbullets", "Wrath of the Gods" },
	{ "backeyes", "chainsaw", "Rear View Mirror" },
	{ "pixels", "superjump", "Platform Game" },
	{ "pixels", "wrongsounds", "Arcade Machine" },
	{ "nohud", "thirdperson", "Walking Simulator" },
	{ "helium", "bighead", "Balloon Animals" },
	{ "deepvoices", "slowmotion", "Everything Melts" },
	{ "phone", "messages", "Popular Tonight" },
	{ "frost", "ice", "Ice Age" },
	{ "lava", "redalert", "The Core Is Melting" },
	{ "invisible", "footsteps", "It Is Right There" },
	{ "cctv", "stalker", "Security Was Watching" },
	{ "junkrain", "weather", "Raining Cats and Dogs" },
	{ "airstrike", "redalert", "War Zone" },
	{ "butterfingers", "jam", "Bad Gun Day" },
	{ "regen", "bleeding", "Half Full, Half Empty" },
	{ "wind", "junkrain", "Yard Sale in a Storm" },
	{ "mimic", "mirror", "Which One Is You?" },
};

// State

static std::vector<std::unique_ptr<Run_t>> gRuns;
static std::vector<std::pair<int, int>> gPending; // Asked for by other events: event, variation

static bool IsMixing()
{
	return gMix->value > 0.0f;
}

static int RunsOfKind(unsigned kind)
{
	return static_cast<int>(std::count_if(gRuns.begin(), gRuns.end(), [=](auto &&run) { return run->duration > 0.0f && (run->event->flags & kind); }));
}

static bool CanNotMeet(const Event_t &a, const Event_t &b)
{
	if (&a == &b || ((a.flags | b.flags) & IS_SOLO))
		return &a == &b || (a.flags & b.flags & IS_SOLO);

	const unsigned shared = a.flags & b.flags & USES_ALL;
	return shared && (!IsMixing() || ((a.flags | b.flags) & IS_ALONE));
}

static float gGraceLeft;
static float gNext;      // Seconds until the next event
static float gNextTotal;
static float gRush = 1.0f;
static float gExtend = 1.0f;
static bool gWasEnabled;
static bool gIsPlaying;
static int gQueued;

static std::deque<int> gHistory;
static std::vector<int> gLastVariant;
static int gLastEvent = -1, gLastEventVariant;

struct Banner_t
{
	std::string name;
	std::string variant;
	int category;
	bool is_nice;
	bool is_combo = false;
	float age = 0.0f;
};

static std::deque<Banner_t> gBanners;
constexpr float BannerTime = 4.5f;

struct Caption_t
{
	std::string text;
	float left;
	int size;
	float x, y;
};

static std::vector<Caption_t> gCaptions;

static std::vector<std::pair<void (*)(const Run_t &), const Run_t *>> gDraws;

struct
{
	bool active = false;
	float left = 0.0f;
	int events[3] = {};
	int variants[3] = {};
} static gVote;

static Vector gCamera; // Where the picture was last drawn from
static int gViewEntity = 1;

// Maps that are menus.
static bool IsMenuMap()
{
	const char *level = G::Engine.pfnGetLevelName();
	if (!level)
		return true;

	for (auto name : { "c_game_menu", "c_difficulty", "c_loadgame", "c_unlockables", "c_collab_credits" })
	{
		if (strstr(level, name))
			return true;
	}

	return false;
}

// Nothing happens during cutscenes, loading and death.
static bool IsPlayable()
{
	if (!Me() || !Player() || Me()->free || !Me()->pvPrivateData)
		return false;

	auto &&v = Me()->v;
	return v.health > 0.0f && v.deadflag == DEAD_NO && !(v.flags & FL_FROZEN) && gViewEntity == 1 && !IsMenuMap();
}

constexpr float ShortestInterval = 0.1f;

static float gPlayed; // Seconds since chaos mode was switched on, without the breaks

static float PickInterval()
{
	// Gets faster with the time: twice as fast after 10 minutes, or after 3.
	const float faster = gRamp->value > 0.0f ? 1.0f + gPlayed / (gRamp->value > 1.0f ? 180.0f : 600.0f) : 1.0f;
	const float jitter = std::clamp(gJitter->value, 0.0f, 100.0f) / 100.0f;

	return max(gInterval->value / faster * Random(1.0f - jitter, 1.0f + jitter), ShortestInterval);
}

static std::string NameOf(int event, int variant)
{
	auto &&e = Events()[event];
	return e.name + (e.variants.empty() ? std::string() : ": " + std::string(e.variants[variant]));
}

// What is around the player does not change while an event is picked.
struct Around_t
{
	bool has_gun = Gun() != nullptr;
	bool has_monster = !Monsters().empty();
};

// Some events stop everything else, so a fast timer must not bring one after the
// other: this is how long they stay away after one of them.
static float gBreakRest;
constexpr float BreakRest = 60.0f;

static bool IsAllowed(int index, const Around_t &around, bool with_history, bool with_conflicts, bool with_rest)
{
	auto &&e = Events()[index];

	if (with_rest && gBreakRest > 0.0f && (e.flags & (IS_SOLO | IS_BREAK)))
		return false;

	if (gDisabled.contains(e.id))
		return false;
	if ((e.flags & IS_FLASHING) && gFlashing->value <= 0.0f)
		return false;
	if ((e.flags & USES_SCREEN) && !Fx::IsReady())
		return false;
	if ((e.flags & NEEDS_GUN) && !around.has_gun)
		return false;
	if ((e.flags & NEEDS_MONSTER) && !around.has_monster)
		return false;

	if (with_history && std::find(gHistory.begin(), gHistory.end(), index) != gHistory.end())
		return false;

	for (auto &&run : gRuns)
	{
		if (run->event == &e || (with_conflicts && CanNotMeet(*run->event, e)))
			return false;
	}

	if (with_conflicts && IsMixing())
	{
		for (auto &&limit : c_kindLimits)
		{
			if ((e.flags & limit.kind) && RunsOfKind(limit.kind) >= limit.limit)
				return false;
		}
	}

	return true;
}

static int PickEvent(unsigned wanted = 0)
{
	const Around_t around;

	// The third try takes one that pushes others out, so a very fast timer never
	// runs out of events. The last one is for players who only want the tricks.
	for (int attempt = 0; attempt < 4; attempt++)
	{
		std::vector<std::pair<int, float>> choices;
		float total = 0.0f;

		for (int i = 0; i < static_cast<int>(Events().size()); i++)
		{
			auto &&e = Events()[i];
			if (wanted && !(e.flags & wanted))
				continue;

			if (IsAllowed(i, around, attempt == 0, attempt < 2, attempt < 3))
			{
				const int often = gOften[e.category];
				total += often < 0 ? 0.25f : often > 0 ? 3.0f : 1.0f;
				choices.push_back({ i, total });
			}
		}

		if (choices.empty())
			continue;

		const float at = Random(0.0f, total);
		for (auto &&[event, until] : choices)
		{
			if (at <= until)
				return event;
		}
		return choices.back().first;
	}

	return -1;
}

static int PickVariant(int event)
{
	const int count = static_cast<int>(Events()[event].variants.size());
	if (count < 2)
		return 0;

	int variant = RandomInt(0, count - 1);
	if (variant == gLastVariant[event])
		variant = (variant + RandomInt(1, count - 1)) % count;

	return variant;
}

static bool IsSoloRunning()
{
	return std::any_of(gRuns.begin(), gRuns.end(), [](auto &&run) { return (run->event->flags & IS_SOLO) && !run->last; });
}

static void PushBanner(Banner_t banner)
{
	// At a high speed the names only run through, there is no time for big ones.
	const size_t limit = !gBanners.empty() && gBanners.back().age < 1.0f ? 6 : 3;

	gBanners.push_back(std::move(banner));
	while (gBanners.size() > limit)
		gBanners.pop_front();
}

// Tells the player what has just happened to him.
static void Announce(const Event_t &e, int variant)
{
	const bool nice = (e.flags & IS_NICE) != 0;
	PushBanner({ e.name, e.variants.empty() ? "" : e.variants[variant], e.category, nice });

	// The sound tells what to expect before the name is read.
	static float s_last;
	const float now = G::Engine.GetClientTime();

	if (gCue->value > 0.0f && fabsf(now - s_last) > 0.4f)
	{
		s_last = now;

		if (nice)
			Sound("common/survival_timeplus.wav", 0.7f);
		else if (e.flags & IS_NASTY)
			Sound("ambience/asy_startle.wav", 0.8f);
		else
			Sound("ambience/ctwist7.wav", 0.6f, RandomInt(95, 110));
	}

	EventLog::AddLine(Color(205, 60, 50), ("chaos " + NameOf(static_cast<int>(&e - Events().data()), variant)).c_str());
}

static void Finish(Run_t &run)
{
	if (run.duration <= 0.0f || run.last)
		return;

	run.last = true;
	if (Me() && Player())
	{
		// What it asks for now is not a part of the frame anymore.
		const Frame_t frame = gFrame;
		gRunning = &run;
		run.event->run(run);
		gRunning = nullptr;
		gFrame = frame;

		SoundFx::StopLoops(run.event);

		if (run.event->flags & IS_PRANK)
			Announce(*run.event, run.v);
	}
}

// Ends all events that the condition is true for. Nothing may point to them after that.
template <typename Condition_t>
static void EndRuns(Condition_t condition)
{
	std::erase_if(gRuns, [&](auto &&run)
		{
			if (!condition(*run))
				return false;

			Finish(*run);
			std::erase_if(gDraws, [&](auto &&draw) { return draw.second == run.get(); });
			return true;
		});
}

static void EndOldest(unsigned kind)
{
	for (auto &&run : gRuns)
	{
		if (!kind || (run->duration > 0.0f && (run->event->flags & kind)))
		{
			EndRuns([oldest = run.get()](const Run_t &r) { return &r == oldest; });
			return;
		}
	}
}

static void CheckCombos(const Run_t &started)
{
	static std::map<const Combo_t *, float> s_last;

	for (auto &&combo : c_combos)
	{
		const bool is_a = !strcmp(started.event->id, combo.a);
		if (!is_a && strcmp(started.event->id, combo.b))
			continue;

		const char *other = is_a ? combo.b : combo.a;
		auto it = std::find_if(gRuns.begin(), gRuns.end(), [=](auto &&run) { return !strcmp(run->event->id, other) && run->duration > 0.0f; });
		if (it == gRuns.end())
			continue;

		const float now = G::Engine.GetClientTime();
		if (s_last.contains(&combo) && fabsf(now - s_last[&combo]) < 30.0f)
			continue;
		s_last[&combo] = now;

		// They stay together for a moment.
		(*it)->duration = max((*it)->duration, (*it)->t + min(started.duration, 12.0f));

		PushBanner({ combo.name, std::string(started.event->name) + " + " + (*it)->event->name, started.event->category, true, true });
		if (gCue->value > 0.0f)
			Sound("common/survival_timeplus.wav", 0.8f, 125);
		G::Engine.Con_DPrintf("Chaos combo: %s\n", combo.name);
		EventLog::AddLine(Color(230, 190, 90), (std::string("combo ") + combo.name).c_str());
		return;
	}
}

static void Start(int index, int variant)
{
	auto &&e = Events()[index];

	if (variant < 0 || variant >= static_cast<int>(max(e.variants.size(), size_t(1))))
		variant = PickVariant(index);

	// Makes room: the oldest ones leave.
	const auto limit = static_cast<size_t>(std::clamp(gMaxActive->value, 1.0f, 24.0f));
	EndRuns([&](const Run_t &run) { return CanNotMeet(*run.event, e); });

	if (e.duration > 0.0f)
	{
		if (IsMixing())
		{
			for (auto &&kind : c_kindLimits)
			{
				while ((e.flags & kind.kind) && RunsOfKind(kind.kind) >= kind.limit)
					EndOldest(kind.kind);
			}
		}

		while (gRuns.size() >= limit)
			EndOldest(0);
	}

	auto run = std::make_unique<Run_t>();
	run->event = &e;
	run->v = variant;
	run->duration = e.duration * std::clamp(gLength->value, 0.1f, 4.0f);
	run->seed = RandomInt(0, 1 << 20);

	// The tricks have their own timing.
	if (e.flags & IS_SOLO)
		run->duration = e.duration;
	if (e.flags & (IS_SOLO | IS_BREAK))
		gBreakRest = BreakRest;

	gRuns.push_back(std::move(run));

	gLastVariant[index] = variant;
	gHistory.push_back(index);
	while (gHistory.size() > min(Events().size() / 2, size_t(80)))
		gHistory.pop_front();

	if (e.category != CAT_META)
	{
		gLastEvent = index;
		gLastEventVariant = variant;
	}

	if (!(e.flags & IS_PRANK))
		Announce(e, variant);

	G::Engine.Con_DPrintf("Chaos: %s\n", NameOf(index, variant).c_str());

	if (e.duration > 0.0f && !(e.flags & IS_SOLO))
		CheckCombos(*gRuns.back());
}

void Chaos::FireRandom()
{
	if (!gIsPlaying)
		return;

	const int event = PickEvent();
	if (event >= 0)
		Start(event, -1);
}

bool Chaos::Fire(const std::string &id, int variant)
{
	for (int i = 0; i < static_cast<int>(Events().size()); i++)
	{
		if (id == Events()[i].id)
		{
			if (gIsPlaying)
				Start(i, variant);
			return gIsPlaying;
		}
	}

	return false;
}

void Chaos::StopAll()
{
	for (auto &&run : gRuns)
		Finish(*run);

	gRuns.clear();
	gPending.clear();
	gDraws.clear();
	gCaptions.clear();
	gBanners.clear();
	gVote.active = false;
	gQueued = 0;
	ForgetLights();

	BeginFrame();
	EndFrame();
}

// Requests about other events

void Chaos::Rush(float factor) { gRush *= factor; }
void Chaos::Extend(float factor) { gExtend *= factor; }
void Chaos::QueueRandom(int count) { gQueued += count; }

void Chaos::Repeat()
{
	// Not right here: an event that is running at the moment could be the one
	// that has to leave.
	if (gLastEvent >= 0)
		gPending.push_back({ gLastEvent, gLastEventVariant });
}

void Chaos::StopOthers(const Run_t &r)
{
	for (auto &&run : gRuns)
	{
		if (run.get() != &r)
			run->duration = min(run->duration, run->t); // Removed by the update
	}
}

void Chaos::Vote(bool nice)
{
	gVote.active = false;

	int found = 0;
	for (int i = 0; i < 40 && found < 3; i++)
	{
		const int event = PickEvent(nice ? IS_NICE : IS_NASTY);
		if (event < 0)
			return;

		bool repeated = Events()[event].category == CAT_META;
		for (int j = 0; j < found; j++)
			repeated = repeated || gVote.events[j] == event;

		if (repeated)
			continue;

		gVote.events[found] = event;
		gVote.variants[found] = PickVariant(event);
		found++;
	}

	gVote.active = found == 3;
	gVote.left = 9.0f;
}

bool Chaos::OnKeyDown(WPARAM key)
{
	if (!gVote.active || !gIsPlaying || key < '1' || key > '3')
		return false;

	const int i = static_cast<int>(key - '1');
	gVote.active = false;
	Start(gVote.events[i], gVote.variants[i]);
	return true;
}

// Frame

static bool gIsFaking; // Something pretends to be the whole screen

// Since the last time somebody asked
static int gFrameCount;
static float gFrameSum, gFrameWorst;

static float RealFrameTime()
{
	static LARGE_INTEGER s_freq, s_last;
	if (!s_freq.QuadPart)
		QueryPerformanceFrequency(&s_freq);

	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	if (!s_last.QuadPart)
		s_last = now;

	const float passed = static_cast<float>(now.QuadPart - s_last.QuadPart) / static_cast<float>(s_freq.QuadPart);
	s_last = now;

	gFrameCount++;
	gFrameSum += passed;
	gFrameWorst = max(gFrameWorst, passed);

	// Nothing runs out while the game is paused.
	static float s_time;
	const float time = Now();
	const bool is_paused = time == s_time;
	s_time = time;

	return is_paused ? 0.0f : std::clamp(passed, 0.0f, 0.1f);
}

static void UpdateTimer(float dt)
{
	const bool enabled = gEnabled->value > 0.0f;

	if (enabled != gWasEnabled)
	{
		gWasEnabled = enabled;
		gGraceLeft = enabled && gGrace->value > 0.0f ? gGraceTime->value : 0.0f;
		gNext = 0.0f;
		gPlayed = 0.0f;
		gBreakRest = 0.0f;

		if (!enabled)
			StopAll();
		else if (gCue->value > 0.0f)
			Sound("inventory/game_start.wav", 0.8f);
	}

	if (!enabled)
		return;

	if (gGraceLeft > 0.0f)
	{
		gGraceLeft -= dt;
		return;
	}

	// Nothing may spoil it.
	if (IsSoloRunning())
		return;

	gPlayed += dt;
	gBreakRest -= dt;
	gNext -= dt * gRush;

	// A slow frame may be longer than the time between two events, the limit
	// keeps that from making the next frame even slower.
	for (int i = 0; gNext <= 0.0f && i < 2; i++)
	{
		gNextTotal = PickInterval();
		gNext = max(gNext, -gNextTotal) + gNextTotal;

		const int count = static_cast<int>(std::clamp(gBurst->value, 1.0f, 5.0f));
		for (int j = 0; j < count; j++)
			FireRandom();
	}
}

// Prints what chaos mode does to the player right now, for bug reports.
static void State_f()
{
	if (!Me())
		return;

	auto &&v = Me()->v;
	Vector view;
	G::Engine.GetViewAngles(view);

	std::string running;
	for (auto &&run : gRuns)
		running += std::format(" {}:{}", run->event->id, run->v + 1);

	auto print = [](const std::string &text) { G::Engine.Con_Printf("%s\n", text.c_str()); };
	print(std::format("state time {:.2f} origin {:.0f} {:.0f} {:.0f} velocity {:.0f} {:.0f} {:.0f} view {:.0f} {:.0f} {:.0f} health {:.0f} flags {:x} move {} button {:x} stamina {:.0f}",
		Now(), v.origin.x, v.origin.y, v.origin.z, v.velocity.x, v.velocity.y, v.velocity.z, view.x, view.y, view.z, v.health, v.flags, v.movetype, v.button, Player()->m_fStamina));
	const auto monsters = Monsters(2000.0f);
	const auto item = ActiveItem();
	print(std::format("gun {} clip {} | monsters {} nearest {} health {:.0f} at {:.0f}", item && item->pev ? U::Ent::Str(item->pev->classname) : "none", Gun() ? Gun()->m_iClip : -1, monsters.size(),
		monsters.empty() ? "none" : U::Ent::Str(monsters[0]->v.classname), monsters.empty() ? 0.0f : monsters[0]->v.health, monsters.empty() ? 0.0f : (monsters[0]->v.origin - v.origin).Length()));
	const Vector eyes = Eyes();
	print(std::format("eyes {:.0f} {:.0f} {:.0f} camera {:.0f} {:.0f} {:.0f}", eyes.x, eyes.y, eyes.z, gCamera.x, gCamera.y, gCamera.z));
	print(std::format("frames {} average {:.1f} ms worst {:.0f} ms | models {} sounds {} free entities {}", gFrameCount, gFrameSum / max(gFrameCount, 1) * 1000.0f, gFrameWorst * 1000.0f,
		U::Ent::LateLoading::ModelCount(), U::Ent::LateLoading::SoundCount(), U::Ent::FreeSlots()));
	gFrameCount = 0;
	gFrameSum = gFrameWorst = 0.0f;
	print(std::format("running{} | held{}", running.empty() ? " nothing" : running, HeldNames()));
}

void Chaos::Update()
{
	const float dt = RealFrameTime();

	static float s_save = 0.0f;
	if ((s_save += dt) > 2.0f)
	{
		s_save = 0.0f;
		SaveSettings();
	}

	gDraws.clear();

	if (!IsPlayable())
	{
		// Puts everything back for the time of a cutscene. Death ends it all.
		if (gIsPlaying)
		{
			BeginFrame();
			EndFrame();
		}
		if (Me() && Me()->v.health <= 0.0f && !gRuns.empty())
			StopAll();

		gIsPlaying = false;
		return;
	}

	gIsPlaying = true;
	RememberPosition();

	BeginFrame();
	CountShots();

	UpdateTimer(dt);

	for (auto &&[event, variant] : std::exchange(gPending, {}))
		Start(event, variant);

	const float extend = gExtend;
	gRush = gExtend = 1.0f;

	if (gQueued > 0)
	{
		gQueued--;
		FireRandom();
	}

	if (gVote.active && (gVote.left -= dt) <= 0.0f)
		OnKeyDown('1' + RandomInt(0, 2));

	// Every event has the frame for itself, they are put together at the end.
	const bool has_solo = IsSoloRunning();
	Frame_t total;
	gIsFaking = false;

	for (size_t i = 0; i < gRuns.size(); i++)
	{
		Run_t *run = gRuns[i].get();
		if (run->last || (has_solo && !(run->event->flags & IS_SOLO)))
			continue;

		gFrame = {};
		gRunning = run;
		run->dt = dt;
		run->event->run(*run);
		gRunning = nullptr;
		run->first = false;
		gIsFaking |= (run->event->flags & IS_PRANK) && gFrame.hide_hud;
		run->t += run->event->category == CAT_META || (run->event->flags & IS_SOLO) ? dt : dt / extend;
		Blend(total, gFrame);
	}

	gFrame = total;

	EndRuns([](const Run_t &run) { return run.t >= run.duration; });

	EndFrame();
	UpdateSpawned();

	for (auto &&banner : gBanners)
		banner.age += dt;
	std::erase_if(gBanners, [](auto &&b) { return b.age > BannerTime; });

	for (auto &&caption : gCaptions)
		caption.left -= dt;
	std::erase_if(gCaptions, [](auto &&c) { return c.left <= 0.0f; });
}

void Chaos::Reset()
{
	gRuns.clear();
	gPending.clear();
	gDraws.clear();
	gCaptions.clear();
	gBanners.clear();
	gVote.active = false;
	gQueued = 0;
	gIsPlaying = false;

	SoundFx::Reset();
	ForgetHeld();
	ForgetSpawned();
	BeginFrame();
	EndFrame();

	// A moment to look around on the new map.
	if (gWasEnabled && gGrace->value > 0.0f)
		gGraceLeft = min(gGraceTime->value, 8.0f);
}

void Chaos::OnServerActivate()
{
	PrecacheSpawnable();
}

void Chaos::OnSave()
{
	StopAll();
}

// Hooks

void Chaos::OnCalcRefdef(ref_params_t *params)
{
	gViewEntity = params->viewentity;
	gCamera = Vector(params->vieworg[0], params->vieworg[1], params->vieworg[2]);

	Fx::Before3D();

	if (!gIsPlaying)
		return;

	const Frame_t &f = gFrame;

	if (f.thirdperson)
	{
		Vector angles(params->cl_viewangles[0] * 0.6f + f.tilt, params->cl_viewangles[1] + f.orbit, 0.0f);
		Vector forward;
		G::Engine.pfnAngleVectors(angles, forward, nullptr, nullptr);

		const Vector eyes(params->vieworg[0], params->vieworg[1], params->vieworg[2]);
		const Vector end = Trace(eyes, eyes - forward * f.distance) + forward * 6.0f;

		for (int i = 0; i < 3; i++)
		{
			params->vieworg[i] = end[i];
			params->viewangles[i] = angles[i];
		}
	}

	params->viewangles[0] += f.pitch;
	params->viewangles[1] += f.yaw;
	params->viewangles[2] += f.roll;

	// The hands with the gun
	if (f.gun_down != 0.0f || f.gun_roll != 0.0f)
	{
		if (auto hands = G::Engine.GetViewModel())
		{
			hands->origin.z -= f.gun_down;
			hands->angles.z += f.gun_roll;
			hands->curstate.origin = hands->latched.prevorigin = hands->origin;
			hands->curstate.angles = hands->latched.prevangles = hands->angles;
		}
	}

	Vector shift = f.shift;
	shift.z += f.height;

	if (shift.Length() > 0.1f)
	{
		// Never through a wall.
		const Vector from(params->vieworg[0], params->vieworg[1], params->vieworg[2]);
		const Vector dir = shift.Normalize();
		const Vector to = f.through_walls ? from + shift : Trace(from, from + shift + dir * 4.0f) - dir * 4.0f;

		for (int i = 0; i < 3; i++)
			params->vieworg[i] = to[i];
	}
}

bool Chaos::OnUpdateClientData(client_data_t *data)
{
	if (!gIsPlaying || gFrame.fov <= 0.0f)
		return false;

	data->fov = gFrame.fov;
	return true;
}

bool Chaos::HidesHud()
{
	return gIsPlaying && gFrame.hide_hud;
}

bool Chaos::IsThirdPerson()
{
	return gIsPlaying && gFrame.thirdperson;
}

static Vector gAnglesBefore;

void Chaos::BeforeCreateMove()
{
	G::Engine.GetViewAngles(gAnglesBefore);
}

void Chaos::AfterCreateMove(float frametime, usercmd_t *cmd)
{
	if (!gIsPlaying)
		return;

	const Frame_t &f = gFrame;

	// Aiming

	if (f.yaw_scale != 1.0f || f.pitch_scale != 1.0f || f.add_yaw != 0.0f || f.add_pitch != 0.0f)
	{
		Vector angles;
		G::Engine.GetViewAngles(angles);

		const float pitch = angles.x - gAnglesBefore.x;
		const float yaw = remainderf(angles.y - gAnglesBefore.y, 360.0f);

		angles.x = std::clamp(gAnglesBefore.x + pitch * f.pitch_scale + f.add_pitch, -88.0f, 88.0f);
		angles.y = gAnglesBefore.y + yaw * f.yaw_scale + f.add_yaw;

		G::Engine.SetViewAngles(angles);
		cmd->viewangles = angles;
	}

	// Movement

	float forward = cmd->forwardmove, side = cmd->sidemove;

	if (f.swap_move)
		std::swap(forward, side);

	forward *= f.forward_scale;
	side *= f.side_scale;

	if (f.force_move)
		forward = side = 0.0f;

	cmd->forwardmove = std::clamp(forward + f.add_forward, -900.0f, 900.0f);
	cmd->sidemove = std::clamp(side + f.add_side, -900.0f, 900.0f);

	cmd->buttons |= f.press;
	cmd->buttons &= ~f.release;
}

void Chaos::DrawWorld()
{
	if (gIsPlaying)
		DrawWeather();
	Fx::After3D();
}

void Chaos::DrawPost()
{
	if (!gIsPlaying)
	{
		gFrame = {};
		ForgetLights();
	}

	Fx::Draw();
}

// HUD

void Chaos::Caption(const char *text, float seconds, int size, float x, float y)
{
	gCaptions.push_back({ text, seconds, size, x, y });
}

void Chaos::Draw2D(void (*draw)(const Run_t &r), const Run_t &r)
{
	if (!r.last)
		gDraws.push_back({ draw, &r });
}

static void DrawBanners()
{
	using namespace U::Gfx;

	// The menu takes the left side.
	const float center = (Menu::IsOpen() ? Width() + 470.0f : Width()) / 2.0f;
	float y = 64.0f;

	for (auto it = gBanners.rbegin(); it != gBanners.rend(); ++it)
	{
		auto &&b = *it;
		const bool is_newest = it == gBanners.rbegin();
		const int size = is_newest ? 36 : 20;

		const float in = std::clamp(b.age / 0.18f, 0.0f, 1.0f);
		const float out = std::clamp((BannerTime - b.age) / 0.6f, 0.0f, 1.0f);
		SetOpacity(min(in, out) * (is_newest ? 1.0f : 0.6f));

		// Comes in from the side, along its own smear.
		const float shift = (1.0f - in) * (1.0f - in) * 90.0f;
		const float w = TextWidth(b.name.c_str(), size);
		const float half = max(w / 2.0f + 70.0f, 170.0f);

		Fade(center, y - 4.0f, half, size * 1.3f + 8.0f, Color(0, 0, 0), 0.55f);
		FadeIn(center - half, y - 4.0f, half, size * 1.3f + 8.0f, Color(0, 0, 0), 0.55f);

		SmearText(center - w / 2.0f + shift, y, b.name.c_str(), size, b.is_nice ? Color(190, 222, 180) : is_newest ? White : Normal);
		y += size * 1.3f;

		if (is_newest)
		{
			FadeIn(center - half, y + 3.0f, half, 1.5f, b.is_nice ? Color(90, 160, 80) : Red, 0.9f);
			Fade(center, y + 3.0f, half, 1.5f, b.is_nice ? Color(90, 160, 80) : Red, 0.9f);
			y += 8.0f;

			if (!b.variant.empty())
			{
				Text(center - TextWidth(b.variant.c_str(), 15) / 2.0f - shift * 0.5f, y, b.variant.c_str(), 15, b.is_nice ? Color(150, 190, 140) : Color(220, 120, 110));
				y += 20.0f;
			}
		}

		y += 10.0f;
	}

	SetOpacity(1.0f);
}

static void DrawList()
{
	using namespace U::Gfx;

	constexpr float Wide = 190.0f;
	const float right = Width() - 28.0f;
	float y = 24.0f;

	auto row = [&](const std::string &name, float part, const Color &text, const Color &bar)
		{
			FadeIn(right - Wide - 50.0f, y - 2.0f, Wide + 60.0f, 23.0f, Color(0, 0, 0), 0.6f);
			Text(right - TextWidth(name.c_str(), 13), y, name.c_str(), 13, text);
			Rect(right - Wide, y + 17.0f, Wide, 2.0f, Color(90, 88, 84), 0.5f);
			Rect(right - Wide * std::clamp(part, 0.0f, 1.0f), y + 17.0f, Wide * std::clamp(part, 0.0f, 1.0f), 2.0f, bar, 0.95f);
			y += 27.0f;
		};

	if (gEnabled->value > 0.0f)
	{
		if (gGraceLeft > 0.0f)
			row("Chaos begins in " + std::to_string(static_cast<int>(ceilf(gGraceLeft))), gGraceLeft / max(gGraceTime->value, 1.0f), Normal, Color(120, 150, 110));
		else
			row("Next event", gNext / max(gNextTotal, 1.0f), gNext < 3.0f ? Color(236, 34, 26) : Dim, Red);
	}

	for (auto &&run : gRuns)
	{
		if (run->duration > 0.0f && !(run->event->flags & IS_PRANK))
			row(run->event->name, run->Left() / run->duration, Normal, (run->event->flags & IS_NICE) ? Color(110, 170, 100) : Color(196, 192, 186));
	}
}

static void DrawVote()
{
	using namespace U::Gfx;

	constexpr float w = 420.0f, h = 152.0f;
	const float x = (Width() - w) / 2.0f, y = Height - h - 60.0f;

	Panel(x, y, w, h);
	SmearText(x + 18.0f, y + 12.0f, "CHOOSE ONE", 22, White);

	const std::string left = std::to_string(static_cast<int>(ceilf(gVote.left)));
	Text(x + w - 18.0f - TextWidth(left.c_str(), 20), y + 14.0f, left.c_str(), 20, Red);

	Slot(x + 14.0f, y + 48.0f, w - 28.0f, 90.0f);
	for (int i = 0; i < 3; i++)
	{
		const std::string key = std::to_string(i + 1);
		Text(x + 28.0f, y + 56.0f + i * 26.0f, key.c_str(), 15, Red);
		Text(x + 50.0f, y + 56.0f + i * 26.0f, NameOf(gVote.events[i], gVote.variants[i]).c_str(), 15, Normal);
	}
}

void Chaos::DrawHud()
{
	if (!gIsPlaying)
		return;

	for (auto &&draw : gDraws)
		draw.first(*draw.second);

	// A list of what is going on would give it away.
	if (gIsFaking)
		return;

	for (auto &&c : gCaptions)
	{
		const float w = U::Gfx::TextWidth(c.text.c_str(), c.size);
		const float x = c.x < 0.0f ? (U::Gfx::Width() - w) / 2.0f : c.x * U::Gfx::Width() - w / 2.0f;
		const float y = c.y < 0.0f ? 520.0f : c.y * U::Gfx::Height;

		U::Gfx::SetOpacity(std::clamp(c.left / 0.5f, 0.0f, 1.0f));
		U::Gfx::SmearText(x, y, c.text.c_str(), c.size, U::Gfx::White);
	}
	U::Gfx::SetOpacity(1.0f);

	if (gVote.active)
		DrawVote();
	if (gList->value > 0.0f)
		DrawList();
	if (gBanner->value > 0.0f)
		DrawBanners();
}

void Chaos::Remove()
{
	SoundFx::Remove();
}

// Commands

static void Event_f()
{
	if (G::Engine.Cmd_Argc() < 2)
	{
		G::Engine.Con_Printf("Usage: smn_chaos_event <id> [variation, from 1]. See smn_chaos_events.\n");
		return;
	}

	const int variant = G::Engine.Cmd_Argc() > 2 ? atoi(G::Engine.Cmd_Argv(2)) - 1 : -1;
	if (!Fire(G::Engine.Cmd_Argv(1), variant))
		G::Engine.Con_Printf("There is no such event, or you are not in the game.\n");
}

static void Events_f()
{
	size_t total = 0;

	for (auto &&e : Events())
	{
		total += max(e.variants.size(), size_t(1));
		G::Engine.Con_Printf("%s %d %s\n", e.id, static_cast<int>(max(e.variants.size(), size_t(1))), gDisabled.contains(e.id) ? "off" : "on");
	}

	G::Engine.Con_Printf("%d events, %d with variations.\n", static_cast<int>(Events().size()), static_cast<int>(total));
}

static void Shaders_f()
{
	G::Engine.Con_Printf("Screen effects: %s, %d failed.\n", Fx::IsReady() ? "available" : "not available", Fx::CompileAll());
}

void Chaos::Register()
{
	AddScreenEvents();
	AddLightEvents();
	AddMoveEvents();
	AddMonsterEvents();
	AddWeaponEvents();
	AddWorldEvents();
	AddScareEvents();
	AddEntityEvents();
	AddSoundEvents();
	AddBrokenEvents();
	gLastVariant.assign(Events().size(), -1);

	auto cvar = [](const char *name, const char *value) { return G::Engine.pfnRegisterVariable(const_cast<char *>(name), const_cast<char *>(value), 0); };

	gEnabled = cvar("smn_chaos", "0");
	gGrace = cvar("smn_chaos_grace", "1");
	gGraceTime = cvar("smn_chaos_grace_time", "20");
	gInterval = cvar("smn_chaos_interval", "25");
	gLength = cvar("smn_chaos_length", "1");
	gMaxActive = cvar("smn_chaos_max", "5");
	gJitter = cvar("smn_chaos_jitter", "15");
	gBurst = cvar("smn_chaos_burst", "1");
	gRamp = cvar("smn_chaos_ramp", "0");
	gMix = cvar("smn_chaos_mix", "1");
	gChaosMonsters = cvar("smn_chaos_monsters", "12");
	gFlashing = cvar("smn_chaos_flashing", "1");
	gCue = cvar("smn_chaos_sound", "1");
	gBanner = cvar("smn_chaos_banner", "1");
	gList = cvar("smn_chaos_list", "1");
	gChaosLethal = cvar("smn_chaos_lethal", "0");
	gChaosLeave = cvar("smn_chaos_leave", "1");

	G::Engine.pfnAddCommand(const_cast<char *>("smn_chaos_event"), Event_f);
	G::Engine.pfnAddCommand(const_cast<char *>("smn_chaos_events"), Events_f);
	G::Engine.pfnAddCommand(const_cast<char *>("smn_chaos_random"), FireRandom);
	G::Engine.pfnAddCommand(const_cast<char *>("smn_chaos_stop"), StopAll);
	G::Engine.pfnAddCommand(const_cast<char *>("smn_chaos_shaders"), Shaders_f);
	G::Engine.pfnAddCommand(const_cast<char *>("smn_chaos_state"), State_f);

	LoadSettings();

	SoundFx::Init();

	if (Fx::Init())
		Models::Init();
	else
		G::Engine.Con_Printf("MadSimonX: the graphics driver can not run the screen effects of chaos mode.\n");
}
