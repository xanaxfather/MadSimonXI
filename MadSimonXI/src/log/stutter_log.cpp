#include "stutter_log.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <cstdarg>
#include <functional>
#include <string>
#include <vector>

#include <Windows.h>

#include "bots/bots.hpp"
#include "common/settings.hpp"
#include "core/quality.hpp"
#include "core/sync.hpp"
#include "session_log.hpp"
#include "text_log.hpp"
#include "picture/materials.hpp"
#include "picture/picture.hpp"
#include "picture/auto_quality.hpp"
#include "speed/frame_pacing.hpp"
#include "utils/clock.hpp"
#include "utils/ent_utils.hpp"
#include "utils/file_utils.hpp"
#include "utils/gfx.hpp"
#include "utils/rendering.hpp"
#include "utils/text_utils.hpp"

using U::Text::Format;

using namespace Stutter;

static cvar_t *gLog;

static LONGLONG gTicks[COUNT]; // Of this frame
static float gMean[COUNT];
static int gDepth[COUNT];
static bool gIsOn;

struct Loaded_t
{
	std::string name;
	float ms;
};
static std::vector<Loaded_t> gLoaded;

constexpr const char *c_names[COUNT] = { "commands", "server", "messages", "things", "tool", "world", "walls", "props and monsters", "HUD", "sound",
	"files", "textures", "models", "sounds", "shaders", "waiting for the screen", "waiting for the right moment", "a pause of a chaos event", "logs" };

// All of it is on the thread of the game. Others may load files, too, and are none of our business.
static bool IsGameThread()
{
	static const DWORD s_thread = GetCurrentThreadId();
	return GetCurrentThreadId() == s_thread;
}

Span::Span(Part_t part, const char *what)
	: mPart(part), mWhat(what), mStart(0)
{
	if (!gIsOn || !IsGameThread() || gDepth[part]++)
		return;
	if (what)
		strncpy_s(mName, what, _TRUNCATE); // The game may reuse the text
	mStart = U::Clock::Ticks();
}

Span::~Span()
{
	if (!gIsOn || !IsGameThread())
		return;
	gDepth[mPart] = max(gDepth[mPart] - 1, 0);
	if (!mStart)
		return;

	const LONGLONG passed = U::Clock::Ticks() - mStart;
	gTicks[mPart] += passed;
	if (const float ms = U::Clock::Milliseconds(passed); mWhat && ms > 0.3f && gLoaded.size() < 64)
		gLoaded.push_back({ mName, ms });
}

// What the engine does

static void(__cdecl *orgServer)();
static void(__cdecl *orgMessages)();
static void(__cdecl *orgThings)();
static void(__cdecl *orgCommands)();
static void(__cdecl *orgSound)(float *, float *, float *, float *);
static void *(__cdecl *orgLoadModel)(model_t *, int, int);
static int(__cdecl *orgLoadTexture)(char *, int, int, int, BYTE *, int, int, BYTE *, int);
static void *(__cdecl *orgLoadSound)(char *sound, void *);
static BYTE *(__cdecl *orgLoadFile)(char *, int, int *);

static void __cdecl hkServer() { const Span span(SERVER); orgServer(); }
static void __cdecl hkMessages() { const Span span(MESSAGES); orgMessages(); }
static void __cdecl hkThings() { const Span span(THINGS); orgThings(); }
static void __cdecl hkCommands() { const Span span(COMMANDS); orgCommands(); }
static void __cdecl hkSound(float *at, float *forward, float *right, float *up) { const Span span(SOUND); orgSound(at, forward, right, up); }
static void *__cdecl hkLoadModel(model_t *model, int crash, int crc) { const Span span(MODELS, model->name); return orgLoadModel(model, crash, crc); }
static void *__cdecl hkLoadSound(char *sound, void *channel) { const Span span(SOUNDS, sound); return orgLoadSound(sound, channel); }
static BYTE *__cdecl hkLoadFile(char *path, int hunk, int *length) { const Span span(FILES, path); return orgLoadFile(path, hunk, length); }

static int __cdecl hkLoadTexture(char *name, int type, int width, int height, BYTE *data, int mipmap, int kind, BYTE *palette, int filter)
{
	const Span span(TEXTURES, name);
	return orgLoadTexture(name, type, width, height, data, mipmap, kind, palette, filter);
}

bool Stutter::Install(const Fixes::Module &engine)
{
	for (const uintptr_t at : { 0xE35D5, 0x30874, 0x2DC5D, 0x442C6, 0xC9FBF, 0x626F7, 0x60CA5, 0xCB0B0, 0x49303 })
		if (memcmp(engine.At(at), "\x55\x8B\xEC", 3))
			return false;

	return engine.Hook(0xE35D5, hkServer, &orgServer) && engine.Hook(0x30874, hkMessages, &orgMessages) && engine.Hook(0x2DC5D, hkThings, &orgThings)
		&& engine.Hook(0x442C6, hkCommands, &orgCommands) && engine.Hook(0xC9FBF, hkSound, &orgSound) && engine.Hook(0x626F7, hkLoadModel, &orgLoadModel)
		&& engine.Hook(0x60CA5, hkLoadTexture, &orgLoadTexture) && engine.Hook(0xCB0B0, hkLoadSound, &orgLoadSound) && engine.Hook(0x49303, hkLoadFile, &orgLoadFile);
}

// The notes

struct Note_t
{
	std::string where;
	float ms, usual, goal, parts[COUNT], more[COUNT], awake, gpu; // More than on average
	std::vector<Loaded_t> loaded;
	std::string load, effects;
	int wait; // Frames until the times of the graphics card are there
};
static std::vector<Note_t> gNotes;
static int gCount, gReasons[6];
static float gWorst, gWorstLogs;
static ULONGLONG gMapStart;

static void Write(const std::string &text)
{
	constexpr const char *FILE_NAME = "madsimon_stutters.txt";
	static bool has_begun;
	if (!std::exchange(has_begun, true))
		TextLog::Append(FILE_NAME, Format("\n==== %s. %d x %d, a frame may take %.1f ms. %s ====\n", TextLog::Begin(FILE_NAME, 256 * 1024).c_str(),
			U::Draw::ScreenWidth(), U::Draw::ScreenHeight(), Pace::Goal() * 1000.0, Sync::Describe()));
	TextLog::Append(FILE_NAME, text);
}

// The ones that take the graphics card the longest, and how much more that is than it was before
static std::string Effects()
{
	auto parts = Picture::Costs().parts;
	std::ranges::sort(parts, std::greater(), &Picture::Costs_t::Part_t::ms);
	std::string text;
	for (size_t i = 0, shown = 0; i < parts.size() && shown < 4; i++)
		if (parts[i].ms >= 0.1f && parts[i].name != "wait")
			text += Format("%s %s %.1f ms", shown++ ? "," : "", parts[i].name.c_str(), parts[i].ms);
	return text;
}

// Counted at most once in a second, there can be many stutters in a row.
static std::string Things()
{
	static ULONGLONG s_next;
	static std::string s_text;
	if (!*P::sv_edicts)
		return "A guest";
	if (GetTickCount64() < s_next)
		return s_text;
	s_next = GetTickCount64() + 1000;
	int monsters = 0, bodies = 0, sprites = 0;
	const auto simon = *P::sv_edicts + 1;
	const int most = min(G::Server.pfnNumberOfEntities() + 64, (*P::gGlobals)->maxEntities);
	for (int i = 2; i < most; i++)
	{
		const auto ent = *P::sv_edicts + i;
		if (ent->free || (ent->v.origin - simon->v.origin).Length() > 2000.0f)
			continue;
		if (ent->v.flags & FL_MONSTER)
			(ent->v.deadflag ? bodies : monsters)++;
		else if (const auto model = U::Ent::Str(ent->v.model); ent->v.modelindex && strstr(model, ".spr"))
			sprites++;
	}
	return s_text = Format("Nearby %d monsters, %d bodies, %d sprites, %d bots, wet blood on %d places", monsters, bodies, sprites, static_cast<int>(Bots::List().size()), Shine::CountBlood());
}

std::string Stutter::Load()
{
	const auto effects = Effects();
	return Things() + (effects.empty() ? "" : ". Effects:" + effects);
}

static std::string Reason(const Note_t &note, int &kind)
{
	const float extra = note.ms - note.usual;
	if (note.parts[EVENT] > extra * 0.5f)
	{
		kind = 5;
		return "A chaos event did it on purpose.";
	}
	float loading = 0.0f;
	for (int i = FILES; i <= SHADERS; i++)
		loading = max(loading, note.more[i]);

	kind = 0;
	if (loading > extra * 0.4f)
		return "Something had to be loaded.";
	kind = 1;
	if (note.gpu > note.goal * 1.05f && note.gpu > note.ms * 0.6f)
		return "The graphics card had too much to draw.";

	kind = 2;
	int most = COMMANDS;
	for (const int i : { SERVER, MESSAGES, THINGS, TOOL, WORLD, HUD, SOUND })
		if (note.more[i] > note.more[most])
			most = i;
	if (note.more[most] > extra * 0.5f && note.awake > note.ms * 0.5f)
		return Format("The processor was busy, most of all with this: %s.", c_names[most]);

	kind = 3;
	if (note.parts[SCREEN] + note.parts[PACE] > note.ms * 0.6f)
		return "It waited for the screen or the graphics driver.";

	kind = 4;
	return note.awake < note.ms * 0.5f ? "The game stood still: Windows, the driver or another program had the processor, or a disk was slow." : "Many small things.";
}

static void Finish(const Note_t &note)
{
	int kind = 0;
	const auto reason = Reason(note, kind);
	gReasons[kind]++;

	std::string text = Format("\n%s\n  %.1f ms, usual are %.1f. %s\n  Graphics card %.1f. Processor at work %.1f:", note.where.c_str(), note.ms, note.usual, reason.c_str(), note.gpu, note.awake);
	for (int i = 0; i < COUNT; i++)
		if (note.parts[i] >= 0.2f)
			text += Format(" %s %.1f,", c_names[i], note.parts[i]);
	text.back() = '.';
	text += "\n  " + note.load + (note.effects.empty() ? "" : ". Effects:" + note.effects) + ".\n";
	for (size_t i = 0; i < note.loaded.size() && i < 6; i++)
		text += Format("  Loaded: %s, %.1f ms\n", note.loaded[i].name.c_str(), note.loaded[i].ms);
	Write(text);
	if (note.ms >= 100.0f)
		Session::Note(Session::HITCH, "%.0f ms. %s%s%s", note.ms, reason.c_str(), note.loaded.empty() ? "" : " ", note.loaded.empty() ? "" : note.loaded[0].name.c_str());
}

static std::string Where()
{
	const std::time_t now = std::time(nullptr);
	std::tm local {};
	localtime_s(&local, &now);
	return Format("%02d:%02d:%02d %s. Quality -%.0f%%, resolution %.0f%%.", local.tm_hour, local.tm_min, local.tm_sec,
		Session::Place().c_str(), Thrift::Saving() * 100.0f, Thrift::Part() * 100.0f);
}

void Stutter::EndFrame(bool is_game)
{
	static float frames[128];
	static int next, known;
	static float usual;
	static ULONG64 last_cycles;
	static LONGLONG last;
	static double cycles_per_ms;
	static int last_cost;

	IsGameThread(); // This one
	const bool was_on = gIsOn;
	gIsOn = gLog && gLog->value > 0.0f;
	const LONGLONG now = U::Clock::Ticks();
	const float ms = U::Clock::Milliseconds(now - std::exchange(last, now));

	if (!gIsOn || !was_on)
	{
		std::fill_n(gTicks, COUNT, 0);
		std::fill_n(gDepth, COUNT, 0);
		gLoaded.clear();
		gNotes.clear();
		known = 0;
		return;
	}

	// How long this thread really ran
	ULONG64 cycles = 0;
	QueryThreadCycleTime(GetCurrentThread(), &cycles);
	const ULONG64 ran = cycles - std::exchange(last_cycles, cycles);
	if (cycles_per_ms <= 0.0)
	{
		static ULONG64 first_clock;
		static LONGLONG first_time;
		if (!first_clock)
			first_clock = __rdtsc(), first_time = now;
		else if (U::Clock::Milliseconds(now - first_time) > 500.0f)
			cycles_per_ms = (__rdtsc() - first_clock) / static_cast<double>(U::Clock::Milliseconds(now - first_time));
	}
	const float awake = cycles_per_ms > 0.0 ? min(static_cast<float>(ran / cycles_per_ms), ms) : ms;

	float parts[COUNT];
	for (int i = 0; i < COUNT; i++)
	{
		parts[i] = U::Clock::Milliseconds(gTicks[i]);
		gMean[i] += (parts[i] - gMean[i]) * 0.02f;
		gTicks[i] = 0;
		gDepth[i] = 0;
	}

	// The graphics card tells its times some frames later
	const auto &costs = Picture::Costs();
	const bool is_measured = std::exchange(last_cost, costs.number) != costs.number;
	for (auto it = gNotes.begin(); it != gNotes.end();)
	{
		if (is_measured)
		{
			if (costs.gpu > it->gpu)
				it->effects = Effects();
			it->gpu = max(it->gpu, costs.gpu);
		}
		if (--it->wait > 0)
		{
			++it;
			continue;
		}
		Finish(*it);
		it = gNotes.erase(it);
	}

	const bool is_front = GetForegroundWindow() == P::game->GetMainWindow();
	if (!is_game || !is_front || GetTickCount64() < gMapStart + 3000)
	{
		gLoaded.clear();
		known = 0;
		return;
	}

	frames[next] = ms;
	next = (next + 1) % int(std::size(frames));
	known++;
	if (known >= 32 && (known % 16 == 0 || usual <= 0.0f))
	{
		float sorted[std::size(frames)];
		const int count = min(known, int(std::size(frames)));
		for (int i = 0; i < count; i++)
			sorted[i] = frames[(next - 1 - i + int(std::size(frames))) % int(std::size(frames))];
		std::nth_element(sorted, sorted + count / 2, sorted + count);
		usual = sorted[count / 2];
	}

	gWorstLogs = max(gWorstLogs, parts[LOGS]);
	if (known >= 32 && ms > usual * 1.8f && ms > usual + 6.0f)
	{
		gCount++;
		gWorst = max(gWorst, ms);
		if (gNotes.size() < 8)
		{
			std::ranges::sort(gLoaded, std::greater(), &Loaded_t::ms);
			Note_t note { Where(), ms, usual, static_cast<float>(Pace::Goal() * 1000.0), {}, {}, awake, 0.0f, gLoaded, Things(), "", 10 };
			std::copy_n(parts, COUNT, note.parts);
			for (int i = 0; i < COUNT; i++)
				note.more[i] = parts[i] - gMean[i];
			gNotes.push_back(std::move(note));
		}
	}
	gLoaded.clear();
}

int Stutter::Count()
{
	return gCount;
}

void Stutter::ResetMap()
{
	gMapStart = GetTickCount64();
}

void Stutter::PrintParts()
{
	std::string text = "Processor:";
	for (int i = 0; i < COUNT; i++)
		if (gMean[i] >= 0.02f)
			text += Format(" %s %.2f,", c_names[i], gMean[i]);
	text.back() = '.';
	G::Engine.Con_Printf("%s\n", text.c_str());
}

static void Stutters_f()
{
	if (!gLog || gLog->value <= 0.0f)
		return G::Engine.Con_Printf("The stutter log is off, see smn_stutter_log.\n");
	G::Engine.Con_Printf("%d stutters since the start, the longest %.1f ms. Loading %d, graphics card %d, processor %d, screen or driver %d, others %d, chaos events on purpose %d.\n",
		gCount, gWorst, gReasons[0], gReasons[1], gReasons[2], gReasons[3], gReasons[4], gReasons[5]);
	G::Engine.Con_Printf("The logs take %.3f ms of a frame, and never took more than %.2f.\n", gMean[LOGS], gWorstLogs);
	gWorstLogs = 0.0f;
	G::Engine.Con_Printf("All of them are in %s.\n", U::File::InMod("madsimon_stutters.txt").c_str());
}

void Stutter::Register()
{
	gLog = Settings::Register("smn_stutter_log", "1");
	G::Engine.pfnAddCommand("smn_stutters", Stutters_f);
}
