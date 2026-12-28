#include "chaos_internal.hpp"

#include <algorithm>
#include <deque>
#include <format>
#include <map>
#include <memory>
#include <utility>

#include "common/comfort.hpp"
#include "common/eventlog.hpp"
#include "common/hud_size.hpp"
#include "common/session_log.hpp"
#include "core/crash.hpp"

#include "world/world.hpp"
#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

using namespace Chaos;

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
	{ "flood", "highseas", "Abandon Ship" },
	{ "tiles", "disco", "Dance Floor" },
	{ "balloons", "helium", "Happy Birthday" },
	{ "groundfog", "undead", "Thriller Night" },
	{ "bitcrush", "oldpc", "Retro Console" },
	{ "firetrail", "speedrun", "Hot Feet" },
	{ "headbang", "music", "Festival" },
	{ "monstereyes", "invisible", "Who Is Looking?" },
	{ "portals", "blackhole", "Physics Exam" },
	{ "devtextures", "debugbuild", "Early Access" },
};

// State

std::vector<std::unique_ptr<Run_t>> gRuns;
// Asked for by other events
struct Pending_t
{
	int event, variant;
	float left = 0.0f; // Seconds, 0 for as long as usual
};
static std::vector<Pending_t> gPending;

// What ran when the game was saved, which it also is at every level door. It ends for the
// save and goes on right after it.
struct Kept_t
{
	int event, variant;
	float left, gone;
	bool is_told;
};
static std::vector<Kept_t> gKept;
static bool gIsSaved;     // Saved since the last frame of the game
static bool gIsQuiet;     // Nobody is told what starts and ends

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

float gGraceLeft;
float gNext;      // Seconds until the next event
float gNextTotal;
static float gRush = 1.0f;
static float gExtend = 1.0f;

// Asked for in one frame, valid in the next: events also start before the others run.
struct Rules_t
{
	int domino = 0;
	int mystery = 0;
	int only = -1; // Category
};
static Rules_t gRules, gAsked;
static std::vector<unsigned> gQueuedKinds;
static bool gWasEnabled;
bool gIsPlaying;
bool gAreNamesSeen;
static int gQueued;

static std::deque<int> gHistory;
static std::vector<int> gLastVariant;
static int gLastEvent = -1, gLastEventVariant;

std::deque<Banner_t> gBanners;
std::vector<Caption_t> gCaptions;

std::vector<std::pair<void (*)(const Run_t &), const Run_t *>> gDraws;

Vote_t gVote;

Vector gCamera; // Where the picture was last drawn from
int gViewEntity = 1;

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

// Nothing happens during cutscenes, loading and death. Some cutscenes look through the eyes
// of Simon, like his phone call: only the black bars tell them apart.
static bool IsPlayable()
{
	if (!Me() || !Player() || Me()->free || !Me()->pvPrivateData)
		return false;

	auto &&v = Me()->v;
	return v.health > 0.0f && v.deadflag == DEAD_NO && !(v.flags & FL_FROZEN) && gViewEntity == 1 && !HudSize::HasBars() && !IsMenuMap();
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

std::string NameOf(int event, int variant)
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
			// The last try is for the case that nothing of it is possible here.
			if (!wanted && gRules.only >= 0 && e.category != gRules.only && attempt < 3)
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
	if (gIsQuiet)
		return;

	Session::Note(Session::EVENT, "Name shown: %s", NameOf(static_cast<int>(&e - Events().data()), variant).c_str());

	const bool nice = (e.flags & IS_NICE) != 0;
	if (gRules.mystery == 1 && e.category != CAT_META)
		PushBanner({ "? ? ?", "", e.category, false });
	else if (gRules.mystery == 2 && e.category != CAT_META)
	{
		auto &&other = Events()[RandomInt(0, static_cast<int>(Events().size()) - 1)];
		PushBanner({ other.name, other.variants.empty() ? "" : other.variants[RandomInt(0, static_cast<int>(other.variants.size()) - 1)], other.category, RandomInt(0, 1) == 0 });
	}
	else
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
	Session::Note(Session::EVENT, gIsQuiet ? "Chaos: %s pauses for the saved game after %.0f s" : "Chaos: %s is over after %.0f s", run.event->id, run.t + run.gone);
	if (Me() && Player())
	{
		// What it asks for now is not a part of the frame anymore.
		const Frame_t frame = gFrame;
		gRunning = &run;
		run.event->run(run);
		gRunning = nullptr;
		gFrame = frame;

		SoundFx::StopLoops(run.event);

		if (!std::exchange(run.is_told, true))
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

// When the name of a prank is told. Those that fill the screen would give themselves away, but
// a strange picture for half a minute without a word only seems to be a bug.
static float TellTime(const Run_t &run)
{
	if (run.event->flags & IS_SOLO)
		return run.duration;
	return min(run.event->flags & USES_HUD ? 12.0f : 7.0f, run.duration);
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

	Crash::Note("Chaos: %s%s", e.id, gIsQuiet ? " goes on" : e.flags & IS_PRANK ? ", tells its name later" : "");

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
	{
		gRuns.back()->is_told = true;
		Announce(e, variant);
	}

	G::Engine.Con_DPrintf("Chaos: %s\n", NameOf(index, variant).c_str());

	if (e.duration > 0.0f && !(e.flags & IS_SOLO) && !gIsQuiet)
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

static void EndAll()
{
	for (auto &&run : gRuns)
		Finish(*run);

	gRuns.clear();
	gPending.clear();
	gQueuedKinds.clear();
	gRules = gAsked = {};
	gDraws.clear();
	gCaptions.clear();
	gBanners.clear();
	gVote.active = false;
	gQueued = 0;
	ForgetLights();

	BeginFrame();
	EndFrame();
}

void Chaos::StopAll()
{
	EndAll();
	gKept.clear();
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
	gVote.active = PickThree(nice ? IS_NICE : IS_NASTY, gVote.events, gVote.variants);
	gVote.left = 9.0f;
}

bool Chaos::PickThree(unsigned kind, int (&events)[3], int (&variants)[3])
{
	int found = 0;
	for (int i = 0; i < 40 && found < 3; i++)
	{
		const int event = PickEvent(kind);
		if (event < 0)
			return false;

		bool repeated = Events()[event].category == CAT_META;
		for (int j = 0; j < found; j++)
			repeated = repeated || events[j] == event;

		if (repeated)
			continue;

		events[found] = event;
		variants[found] = PickVariant(event);
		found++;
	}

	return found == 3;
}

void Chaos::Domino(int count) { gAsked.domino = max(gAsked.domino, count); }
void Chaos::Mystery(int kind) { gAsked.mystery = kind; }
void Chaos::OnlyFrom(int category) { gAsked.only = category; }
void Chaos::QueueKind(unsigned kind) { gQueuedKinds.push_back(kind); }
void Chaos::Queue(int event, int variant) { gPending.push_back({ event, variant }); }
int Chaos::GetMystery() { return gRules.mystery; }

// The ones that other events may do something to
static bool IsLoose(const Run_t &run)
{
	return run.duration > 0.0f && !run.last && run.Left() > 0.0f && run.event->category != CAT_META && !(run.event->flags & (IS_SOLO | IS_BREAK));
}

int Chaos::Running()
{
	return static_cast<int>(std::count_if(gRuns.begin(), gRuns.end(), [](auto &&run) { return IsLoose(*run); }));
}

void Chaos::Remix()
{
	for (auto &&run : gRuns)
	{
		const int count = static_cast<int>(run->event->variants.size());
		// Started again: many of them prepare themselves in their first frame.
		if (IsLoose(*run) && count > 1 && run->Left() > 1.0f)
			gPending.push_back({ static_cast<int>(run->event - Events().data()), (run->v + RandomInt(1, count - 1)) % count, run->Left() });
	}
}

void Chaos::Flashback(int count)
{
	std::vector<int> found;
	for (auto it = gHistory.rbegin(); it != gHistory.rend() && static_cast<int>(found.size()) < count; ++it)
	{
		auto &&e = Events()[*it];
		if (e.category == CAT_META || (e.flags & (IS_SOLO | IS_BREAK)) || std::find(found.begin(), found.end(), *it) != found.end() || !IsAllowed(*it, Around_t(), false, false, false))
			continue;
		found.push_back(*it);
	}

	// In the order they came in
	for (auto it = found.rbegin(); it != found.rend(); ++it)
		gPending.push_back({ *it, max(gLastVariant[*it], 0), 9.0f });
}

void Chaos::TurnOver(bool is_shared)
{
	float sum = 0.0f;
	for (auto &&run : gRuns)
		sum += IsLoose(*run) ? run->Left() : 0.0f;

	const float each = sum / max(Running(), 1);
	for (auto &&run : gRuns)
	{
		if (IsLoose(*run))
			run->duration = run->t + std::clamp(is_shared ? each : run->t, 0.5f, 60.0f);
	}
}

int Chaos::Exchange(int each)
{
	int count = 0;
	for (auto &&run : gRuns)
	{
		if (!IsLoose(*run))
			continue;
		run->duration = min(run->duration, run->t);
		count++;
	}

	QueueRandom(min(max(count, 1) * each, 10));
	return count;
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

bool gIsFaking; // Something pretends to be the whole screen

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
		{
			StopAll();
			return;
		}

		// The sizes that the events use, drawn before the first one needs them.
		U::Gfx::PrepareFonts({ 13, 14, 15, 16, 17, 18, 20, 24, 26, 28 });

		if (gCue->value > 0.0f)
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

	// Behind the inventory, a note or a keypad nobody would see it coming.
	if (Comfort::IsScreenOpen())
		gNext = max(gNext, 0.5f);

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

bool Chaos::IsAnyRunning()
{
	return !gRuns.empty();
}

std::string Chaos::Describe()
{
	if (!gEnabled || (gEnabled->value <= 0.0f && gRuns.empty()))
		return "off";
	std::string text;
	for (auto &&run : gRuns)
		text += std::format("{}{} ({}), {:.0f} s left{}", text.empty() ? "" : "; ", NameOf(static_cast<int>(run->event - Events().data()), run->v), run->event->id, run->Left(), run->is_told ? "" : ", its name is not told yet");
	return text.empty() ? "on, nothing runs" : text;
}

// Prints what chaos mode does to the player right now, for bug reports.
static void State_f()
{
	if (!Me() || !Player())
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
	const auto item = U::Ent::HeldItem();
	const auto clips = Clips();
	print(std::format("gun {} clip {} | monsters {} nearest {} health {:.0f} at {:.0f}", item && item->pev ? U::Ent::Str(item->pev->classname) : "none", clips.empty() ? -1 : *clips.front(), monsters.size(),
		monsters.empty() ? "none" : U::Ent::Str(monsters[0]->v.classname), monsters.empty() ? 0.0f : monsters[0]->v.health, monsters.empty() ? 0.0f : (monsters[0]->v.origin - v.origin).Length()));
	const Vector eyes = Eyes();
	print(std::format("heard {} last {}", SoundFx::Heard().size(), SoundFx::Heard().empty() ? "none" : SoundFx::Heard().back().name));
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
	gRules = std::exchange(gAsked, {});
	CountShots();

	UpdateTimer(dt);

	gIsSaved = false;
	gIsQuiet = true;
	for (auto &&kept : std::exchange(gKept, {}))
	{
		Start(kept.event, kept.variant);
		gRuns.back()->duration = kept.left;
		gRuns.back()->gone = kept.gone;
		gRuns.back()->is_told = kept.is_told;
	}
	gIsQuiet = false;

	for (auto &&pending : std::exchange(gPending, {}))
	{
		Start(pending.event, pending.variant);
		if (auto &&run = *gRuns.back(); pending.left > 0.0f && run.duration > 0.0f)
			run.duration = min(run.duration, pending.left);
	}
	for (unsigned kind : std::exchange(gQueuedKinds, {}))
	{
		if (const int event = PickEvent(kind); event >= 0)
			Start(event, -1);
	}

	const float extend = gExtend;
	gRush = gExtend = 1.0f;

	if (gQueued > 0 && !Comfort::IsScreenOpen())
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
		if (!run->is_told && run->t >= TellTime(*run) && run->t < run->duration && !gIsFaking)
		{
			run->is_told = true;
			Announce(*run->event, run->v);
		}
		Blend(total, gFrame);
	}

	// What the player wants from the world and the camera
	World::AddFrame();
	Blend(total, gFrame);

	// Nobody can defend himself behind a fake screen, so everybody else nearly stands still.
	if (gIsFaking)
		total.timescale = min(total.timescale, 0.1f);

	gFrame = total;

	if (gRules.domino)
		QueueRandom(min(gRules.domino * static_cast<int>(std::count_if(gRuns.begin(), gRuns.end(), [](auto &&run) { return run->duration > 0.0f && run->t >= run->duration && run->event->category != CAT_META; })), 4));

	EndRuns([](const Run_t &run) { return run.t >= run.duration; });

	EndFrame();
	UpdateSpawned();

	// Nothing covers them or they wait. They were gone when a note was closed.
	const bool are_seen = std::exchange(gAreNamesSeen, false) && !Comfort::IsScreenOpen();
	for (auto &&banner : gBanners)
		(are_seen ? banner.age : banner.waited) += dt;
	std::erase_if(gBanners, [](auto &&b)
		{
			if (b.waited > 60.0f)
				Session::Note(Session::WARN, "Nobody ever saw the name of the event %s", b.name.c_str());
			return b.age > BannerTime || b.waited > 60.0f;
		});

	for (auto &&caption : gCaptions)
		caption.left -= dt;
	std::erase_if(gCaptions, [](auto &&c) { return c.left <= 0.0f; });
}

void Chaos::Reset()
{
	gRuns.clear();
	gPending.clear();
	gQueuedKinds.clear();
	gRules = gAsked = {};
	gDraws.clear();
	gCaptions.clear();
	std::erase_if(gBanners, [](auto &&b) { return b.age > 2.0f; });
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
	// Only a level door saves right before the next map. After a new game or a loaded one
	// nothing goes on.
	if (!std::exchange(gIsSaved, false))
		gKept.clear();

	PrecacheSpawnable();
}

void Chaos::OnSave()
{
	// The saved game must not have anything of the events in it. The game comes here twice
	// at a level door, the second time nothing runs anymore.
	for (auto &&run : gRuns)
	{
		if (run->duration > 0.0f && !run->last && run->Left() > 1.0f && !(run->event->flags & IS_SOLO))
			gKept.push_back({ static_cast<int>(run->event - Events().data()), run->v, run->Left(), run->gone + run->t, run->is_told });
	}
	gIsSaved = true;

	// A name that has just come up goes along to the next map.
	const auto banners = gBanners;
	gIsQuiet = true;
	EndAll();
	gIsQuiet = false;
	gBanners = banners;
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
	AddWindowsEvents();
	AddArenaEvents();
	AddFunEvents();
	AddPartyEvents();
	AddShowEvents();
	AddGameEvents();
	AddOddEvents();
	AddGlitchEvents();
	AddPlaceEvents();
	AddCameraEvents();
	AddMetaEvents();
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

void Chaos::Remove()
{
	SoundFx::Remove();
}
