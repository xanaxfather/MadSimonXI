#include "session_log.hpp"

#include <algorithm>
#include <cstdarg>
#include <ctime>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <Windows.h>
#include <shlwapi.h>

#include "black_box.hpp"
#include "bots/bots.hpp"
#include "chaos/chaos.hpp"
#include "common/comfort.hpp"
#include "crash.hpp"
#include "details.hpp"
#include "outside.hpp"
#include "problems.hpp"
#include "report.hpp"
#include "core/global.hpp"
#include "core/sync.hpp"
#include "text_log.hpp"
#include "fixes/fixes.hpp"
#include "common/hud_size.hpp"
#include "inventory/inventory.hpp"
#include "menu/menu_internal.hpp"
#include "picture/picture.hpp"
#include "common/settings.hpp"
#include "common/simon.h"
#include "speed/frame_pacing.hpp"
#include "speed/speed.hpp"
#include "stutter_log.hpp"
#include "utils/file_utils.hpp"
#include "utils/gfx.hpp"
#include "utils/rendering.hpp"
#include "utils/text_utils.hpp"

using U::Text::Format;

#pragma comment(lib, "shlwapi.lib")
extern "C" IMAGE_DOS_HEADER __ImageBase;

static constexpr const char *FILE_NAME = "madsimon_session.txt";

static cvar_t *gLog;
static bool gHasMarked, gHasPicture;
static FILETIME gMarkTime;
static ULONGLONG gMarkedAt;

// Every line is "time  kind  text", so that one kind can be searched for. tools/log.py reads this.
static constexpr const char *c_kinds[] = { "MAP", "EVENT", "SCENE", "SCREEN", "HAND", "HURT", "DEATH", "OPTION", "MINUTE", "HITCH", "GAME", "WARN", "MARK", "PICTURE", "END", "BOT", "TRIGGER", "SAVE" };
static constexpr const char *INDENT = "                   "; // Below the text of a line

static std::deque<std::string> gRecent; // For smn_log
static std::string gEarly; // From before the first map, when the head can't be written yet
static bool gHasBegun;
static int gCounts[_countof(c_kinds)];
static ULONGLONG gStartedAt;
static DWORD gThread;
static bool gIsPrinting;

static std::string Changed(const char *indent)
{
	struct Text_t
	{
		std::string all;
		size_t line = 0;
		const char *indent;
	} text { {}, 0, indent };
	Settings::Each([](const char *name, float value, float normal, void *param)
		{
			// Which parts of the menu are open says nothing.
			if (value == normal || !strncmp(name, "smn_menu_", 9) || !strncmp(name, "smn_presence_", 13))
				return;
			auto &t = *static_cast<Text_t *>(param);
			const auto next = Format("%s %g (%g)", name, value, normal);
			if (!t.all.empty())
				t.all += ',';
			if (t.all.size() - t.line + next.size() > 110)
				t.all += std::string("\n") + t.indent, t.line = t.all.size();
			else if (!t.all.empty())
				t.all += ' ';
			t.all += next;
		}, &text);
	return text.all.empty() ? "none" : text.all;
}

static std::string Clock(const char *format, std::time_t at)
{
	std::tm local {};
	char text[32] = "";
	if (!localtime_s(&local, &at))
		std::strftime(text, sizeof(text), format, &local);
	return text;
}

static void Write(Session::Kind_t kind, const std::string &text)
{
	const auto line = Format("%s  %-7s  ", Clock("%H:%M:%S", std::time(nullptr)).c_str(), c_kinds[kind]) + text + "\n";
	gCounts[kind]++;
	if (kind != Session::HURT && kind != Session::MINUTE && kind != Session::TRIGGER && kind != Session::BOT) // It has those itself
		BlackBox::Event("%s: %s", c_kinds[kind], text.c_str());
	gRecent.push_back(line);
	if (gRecent.size() > 40)
		gRecent.pop_front();

	// A gap before each map and around marks
	const auto spaced = (kind == Session::MAP || kind == Session::MARK ? "\n" : "") + line + (kind == Session::MARK ? "\n" : "");
	if (gHasBegun)
		TextLog::Append(FILE_NAME, spaced);
	else if (gEarly.size() < 16384)
		gEarly += spaced;
}

// The last session has a line END, if it was not a crash.
static bool HasEndedWell()
{
	FILE *file = nullptr;
	if (fopen_s(&file, U::File::InMod(FILE_NAME).c_str(), "rb") || !file)
		return true;
	char tail[1025] = "";
	fseek(file, 0, SEEK_END);
	const long size = ftell(file);
	fseek(file, max(0L, size - 1024), SEEK_SET);
	tail[fread(tail, 1, 1024, file)] = 0;
	fclose(file);
	return size < 1 || strstr(tail, "  END ") || strstr(tail, "  CRASH "); // The process outside has written down the crash
}

// As soon as there is a picture, also in the main menu: a crash there is a crash, too.
static void Begin()
{
	const bool is_well = HasEndedWell();
	const auto when = TextLog::Begin(FILE_NAME, 512 * 1024);

	std::string head = "\n\n" + std::string(100, '=') + "\nSESSION " + when + "\n" + std::string(100, '=') + "\n" + Session::Head();
	if (!is_well)
		head += "Attention: the session before this one has no end. The game crashed, hung or was stopped by force.\n";
	TextLog::Append(FILE_NAME, head + gEarly);
	gEarly.clear();
	gHasBegun = true;
	gStartedAt = GetTickCount64();
}

std::string Session::Head()
{
	const auto base = reinterpret_cast<const BYTE *>(&__ImageBase);
	const auto pe = reinterpret_cast<const IMAGE_NT_HEADERS *>(base + reinterpret_cast<const IMAGE_DOS_HEADER *>(base)->e_lfanew);
	const auto problems = Fixes::Problems();
	std::string head = "Build:     " + Clock("%Y-%m-%d %H:%M", pe->FileHeader.TimeDateStamp) + ", version " + Outside::Version() + "\n";
	head += Format("Picture:   %d x %d, a frame may take %.1f ms. %s\n", U::Draw::ScreenWidth(), U::Draw::ScreenHeight(), Pace::Goal() * 1000.0, Sync::Describe());
	head += Format("Computer:  %s\n", Crash::Computer().c_str());
	head += "Fixes off: " + (problems.empty() ? std::string("none") : problems) + "\n";
	return head + "Options:   " + Changed("           ") + "\n";
}

static bool IsOn()
{
	return gLog && gLog->value > 0.0f;
}

void Session::Note(Kind_t kind, const char *format, ...)
{
	// The lists have no lock, and other threads print to the console too.
	if (!IsOn() || GetCurrentThreadId() != gThread)
		return;
	va_list args;
	va_start(args, format);
	Write(kind, U::Text::FormatList(format, args));
	va_end(args);
}

// "error" is one, "hotelterror" is not.
bool Session::SoundsBad(const char *text)
{
	static constexpr const char *c_words[] = { "error", "warning", "couldn't", "could not", "can't", "can not", "cannot", "missing", "not found", "failed", "unknown", "overflow", "bad ", "no free", "unable",
		"does not", "did not", "not allowed", "not available", "too old", "invalid", "no such", "exceeded", "stuck" };
	return std::any_of(std::begin(c_words), std::end(c_words), [text](const char *word)
		{
			for (const char *at = text; (at = StrStrIA(at, word)) != nullptr; at++)
				if (at == text || !isalpha(static_cast<unsigned char>(at[-1])))
					return true;
			return false;
		});
}

// What somebody says or does is no problem of the game, even if he says "I can't get up".
static bool IsAboutPlayers(const std::string &line)
{
	const auto is_by = [&line](const std::string &name)
	{
		if (name.empty() || !line.starts_with(name))
			return false;
		const auto rest = line.substr(name.size());
		return rest.starts_with(":") || rest.starts_with(" :") || rest.starts_with(" has joined") || rest.starts_with(" has left") || rest.starts_with(" left") || rest.starts_with(" died") || rest.starts_with(" connected")
			|| rest.starts_with(" dropped") || rest.starts_with(" is down") || rest.starts_with(" disconnected");
	};
	for (int i = 1; i <= G::Engine.GetMaxClients(); i++)
	{
		hud_player_info_t info {};
		G::Engine.pfnGetPlayerInfo(i, &info);
		if (info.name && is_by(info.name))
			return true;
	}
	// One may have left just now.
	return std::ranges::any_of(Bots::List(), [&](const Bots::Info_t &bot) { return is_by(bot.name); }) || is_by("Unknown");
}

static std::map<std::string, int> gKnown; // And how often

// Each only once, the rest is counted
static bool IsNew(const std::string &line)
{
	if (const auto it = gKnown.find(line); it != gKnown.end())
		return it->second++, false;
	if (gKnown.size() >= 300)
		return false;
	gKnown.emplace(line, 1);
	return true;
}

static std::string Clean(const char *text)
{
	std::string line(text, strnlen(text, 200));
	std::replace_if(line.begin(), line.end(), [](char c) { return static_cast<unsigned char>(c) < ' '; }, ' ');
	line.erase(0, line.find_first_not_of(' '));
	line.erase(line.find_last_not_of(' ') + 1);
	return line;
}

static bool IsHarmless(const std::string &line)
{
	static constexpr const char *c_harmless[] = { "overviews/", "unknown command", "bitmap font for scheme", "loadspreadtable", "can't suicide", "parsing custom campaign", "detail textures file", "locate sequence file" };
	return std::ranges::any_of(c_harmless, [&line](const char *word) { return StrStrIA(line.c_str(), word) != nullptr; });
}

static void OnLine(const std::string &line)
{
	static std::string s_before; // "ERROR: couldn't open." says nothing without the line before it.
	const auto before = std::exchange(s_before, line);
	if (!Session::SoundsBad(line.c_str()))
		return;

	if (IsHarmless(line) || IsAboutPlayers(line))
		return;
	// A map that is entered for the first time has nothing to load.
	const bool is_short = line.size() < 32;
	if (is_short && StrStrIA(before.c_str(), "loading game from") && StrStrIA(before.c_str(), ".hl"))
		return;

	const bool is_ours = line.starts_with("Mad Simon XI:");
	const auto text = is_short && !before.empty() ? line + " (just before: " + before + ")" : line;
	if (IsNew(text))
		Write(is_ours ? Session::WARN : Session::GAME, text);
}

// The engine prints some lines in several pieces.
void Session::OnConsole(const char *text)
{
	if (gIsPrinting || !IsOn() || GetCurrentThreadId() != gThread)
		return;
	static char s_line[400];
	static size_t s_length;
	for (const char *c = text; *c; c++)
	{
		if (*c != '\n')
		{
			if (s_length + 1 < sizeof(s_line))
				s_line[s_length++] = *c;
			continue;
		}
		s_line[std::exchange(s_length, 0)] = 0;
		if (const auto line = Clean(s_line); !line.empty())
			OnLine(line);
	}
}

void Session::OnHidden(const char *text)
{
	if (gIsPrinting || !IsOn() || GetCurrentThreadId() != gThread)
		return;
	if (const auto line = Clean(text); !line.empty() && !IsHarmless(line) && IsNew(line))
		Write(GAME, "(hidden) " + line);
}

//
// madsimon_details.txt: what each bot does, and everything that the map fires
//

void Session::Detail(Kind_t kind, const char *format, ...)
{
	if (!IsOn() || GetCurrentThreadId() != gThread)
		return;
	const Stutter::Span span(Stutter::LOGS);
	constexpr const char *DETAILS = "madsimon_details.txt";
	static bool s_has_begun;
	if (!std::exchange(s_has_begun, true))
		TextLog::Append(DETAILS, Format("\n==== %s ====\n", TextLog::Begin(DETAILS, 1024 * 1024).c_str()));
	static std::string s_map;
	if (const auto map = U::File::MapName(); map != s_map)
		TextLog::Append(DETAILS, Format("---- %s ----\n", (s_map = map).c_str()));

	va_list args;
	va_start(args, format);
	const auto text = U::Text::FormatList(format, args);
	va_end(args);
	BlackBox::Event("%s", text.c_str());
	SYSTEMTIME now;
	GetLocalTime(&now);
	TextLog::Append(DETAILS, Format("%02d:%02d:%02d  %-7s  %s\n", now.wHour, now.wMinute, now.wSecond, c_kinds[kind], text.c_str()));
}

// Some maps fire the same thing many times in a second. That is one line, and how often it was.
void Session::OnTrigger(const char *what, const char *target, const char *how, const char *by, const char *who)
{
	if (!IsOn() || GetCurrentThreadId() != gThread)
		return;
	const Stutter::Span span(Stutter::LOGS);
	static struct { unsigned hash; DWORD time; int more; bool is_often; } s_last[256];
	unsigned hash = 2166136261u;
	for (const char *part : { what, target, how })
		for (const char *c = part; *c; c++)
			hash = (hash ^ static_cast<BYTE>(*c)) * 16777619u;
	auto &last = s_last[hash >> 24];
	const DWORD now = GetTickCount();
	if (last.hash == hash && now - last.time < (last.is_often ? 60000u : 10000u))
	{
		last.more++;
		return;
	}
	const int more = last.hash == hash ? last.more : 0;
	last = { hash, now, 0, more > 0 }; // Lightning and blinking lamps never end

	// At most 20 in a second, whatever a map does
	static DWORD s_second;
	static int s_count;
	if (now - s_second > 1000)
		s_second = now, s_count = 0;
	if (++s_count > 20)
		return;
	Detail(TRIGGER, "%s %s%s%s%s%s%s%s", what, target, *how ? ", " : "", how, *by ? ", by " : "", by, *who ? ", because of " : "", who);
	if (more)
		Detail(TRIGGER, "  %s was that %d times more before", target, more);
}

//
// Maps and saved games
//

static std::string gHow, gLastMap;
static bool gIsSaving, gIsLeaving;

void Session::OnMap(const char *name, int count)
{
	if (gHow.empty())
		gHow = gIsLeaving && gLastMap != name ? ", coming from " + gLastMap : ", from its start";
	gIsLeaving = false;
	Crash::Note("%s loaded, %d objects%s", name, count, gHow.c_str());
	gHow.clear();
	gLastMap = name;
}

void Session::BeforeSave() { gIsSaving = true; }

// The game does the same for a save, and after one is loaded. Only the next map tells which one it was.
void Session::OnLeave()
{
	if (gIsSaving)
		return;
	gIsLeaving = true;
	BlackBox::Event("the state of the map is saved, perhaps for another one");
}

void Session::OnSave(const char *name, bool is_done)
{
	gIsSaving = false;
	WIN32_FILE_ATTRIBUTE_DATA file {};
	const bool is_there = name && GetFileAttributesExA(U::File::InMod("..\\SAVE\\" + std::string(name) + ".sav").c_str(), GetFileExInfoStandard, &file);
	if (is_done)
		Crash::Note("Saved as \"%s\"%s, %s", name ? name : "", is_there ? Format(", %lu KB", file.nFileSizeLow >> 10).c_str() : "", Place().c_str());
	else
		Crash::Note("NOT saved as \"%s\", %s", name ? name : "", Place().c_str());
}

void Session::OnLoad(const char *name)
{
	gHow = Format(", from the saved game \"%s\"", name ? name : "");
	Crash::Note("Loads \"%s\"", name ? name : "");
}

std::string Session::Place()
{
	const auto player = G::Engine.GetLocalPlayer();
	const Vector at = player ? player->origin : Vector(0, 0, 0);
	Vector angles;
	G::Engine.GetViewAngles(angles);
	return Format("%s at %.0f %.0f %.0f, looking %.0f %.0f", U::File::MapName().c_str(), at.x, at.y, at.z, angles.x, angles.y);
}

unsigned Session::FreeMegabytes()
{
	MEMORYSTATUSEX memory = { sizeof(memory) };
	GlobalMemoryStatusEx(&memory);
	return static_cast<unsigned>(memory.ullAvailVirtual >> 20);
}

static std::string Hand()
{
	const auto view = G::Engine.GetViewModel();
	std::string name = view && view->model ? view->model->name : "";
	name.erase(0, name.find_last_of("/\\") + 1);
	return name.empty() ? "nothing" : name.substr(0, name.rfind('.'));
}

static std::string NameOf(edict_t *ent)
{
	std::string text = STRING(ent->v.classname);
	if (ent->v.targetname && *STRING(ent->v.targetname))
		text += Format(" \"%s\"", STRING(ent->v.targetname));
	if (ent->v.model && *STRING(ent->v.model))
		text += Format(" (%s)", STRING(ent->v.model));
	return text;
}

// What the crosshair is on, and the monsters nearby
static std::string Surroundings()
{
	const auto simon = G::Server.pfnPEntityOfEntIndex(1);
	const Vector eyes = CSimon::Instance().GetEyes();
	Vector angles, forward;
	G::Engine.GetViewAngles(angles);
	G::Engine.pfnAngleVectors(angles, forward, nullptr, nullptr);

	std::string text = Format("%sLooks at:  ", INDENT);
	const Vector end = eyes + forward * 4096.0f;
	TraceResult tr {};
	G::Server.pfnTraceLine(eyes, end, dont_ignore_monsters, simon, &tr);
	if (tr.flFraction >= 1.0f || !tr.pHit)
		text += "nothing within 4096 units";
	else
	{
		const char *texture = G::Server.pfnTraceTexture(tr.pHit, eyes, end);
		text += NameOf(tr.pHit) + Format(", number %d, %.0f away%s%s", G::Server.pfnIndexOfEdict(tr.pHit), (tr.vecEndPos - eyes).Length(), texture ? ", texture " : "", texture ? texture : "");
	}

	std::vector<std::pair<float, std::string>> found;
	for (int i = 2; i < (*P::gGlobals)->maxEntities; i++)
	{
		const auto ent = G::Server.pfnPEntityOfEntIndex(i);
		if (!ent || ent->free || !(ent->v.flags & FL_MONSTER))
			continue;
		if (const float away = (ent->v.origin - simon->v.origin).Length(); away < 1500.0f)
			found.emplace_back(away, Format("%s %.0f away with %.0f health", STRING(ent->v.classname), away, ent->v.health));
	}
	std::sort(found.begin(), found.end());
	text += Format("\n%sMonsters:  %s", INDENT, found.empty() ? "none within 1500 units" : "");
	for (size_t i = 0; i < found.size() && i < 6; i++)
		text += (i ? "; " : "") + found[i].second;
	if (found.size() > 6)
		text += Format("; and %d more", static_cast<int>(found.size()) - 6);
	return text + "\n";
}

static std::string Bag()
{
	std::string text;
	const auto gear = Inventory::GetGear();
	for (const auto &list : { gear.items, gear.rounds })
		for (const auto &[name, count] : list)
			text += (text.empty() ? "" : ", ") + name.substr(name.find_last_of("/\\") + 1) + (count > 1 ? Format(" x%d", count) : "");
	return text.empty() ? "no weapons" : text;
}

void Session::Mark(const char *words)
{
	const Stutter::Span span(Stutter::LOGS);
	const auto simon = Details::IsGuest() ? nullptr : G::Server.pfnPEntityOfEntIndex(1);
	if (*P::cstate != ca_active || !G::Engine.GetLocalPlayer() || (simon ? simon->free : !Details::IsGuest()))
		return;

	gThread = GetCurrentThreadId();
	const auto row = [](const char *name, const std::string &value) { return Format("%s%-10s ", INDENT, name) + value + "\n"; };
	const auto &costs = Picture::Costs();

	std::string text = Format("#%d %s\n", gCounts[MARK] + 1, words && *words ? words : "Something is wrong here");
	text += row("Place:", Place());
	if (simon)
		text += row("Simon:", Format("health %.0f, speed %.0f, %s, holds %s%s", simon->v.health, simon->v.velocity.Length(),
		simon->v.waterlevel > 1 ? "in water" : simon->v.flags & FL_ONGROUND ? "on the ground" : "in the air", Hand().c_str(),
		simon->v.movetype == MOVETYPE_NOCLIP ? ", noclip" : ""));
	if (simon)
		text += row("Bag:", Bag()) + Surroundings();
	else
		text += row("Guest:", "the game of somebody else, or a recording");
	text += row("Chaos:", Chaos::Describe());
	text += row("Screen:", HudSize::HasBars() ? "black bars of a cutscene" : Comfort::IsScreenOpen() ? "the inventory, a note or something like that is open" : "normal play");
	text += row("Frame:", Format("%.1f ms, graphics card %.1f, processor %.1f, %d stutters so far", Pace::FrameTime(), costs.gpu, costs.cpu, Stutter::Count()));
	text += row("Memory:", Format("%u MB free, %d of %d things on the map", FreeMegabytes(), simon ? G::Server.pfnNumberOfEntities() : 0, (*P::gGlobals)->maxEntities));
	text += row("Load:", Stutter::Load());
	if (const auto box = BlackBox::Request(Format("#%d %s", gCounts[MARK] + 1, words && *words ? words : "Something is wrong here").c_str(), true); !box.empty())
		text += row("Black box:", "blackbox\\" + box + ", with the last minute and everything nearby");

	auto lamps = Speed::DescribeLamps();
	while (!lamps.empty() && lamps.back() == '\n')
		lamps.pop_back();
	for (size_t at = 0; (at = lamps.find('\n', at)) != std::string::npos; at += strlen(INDENT) + 1)
		lamps.insert(at + 1, INDENT);
	lamps.erase(0, lamps.find_first_not_of(' '));
	text += row("Lamps:", lamps);
	text += row("Options:", Changed((std::string(INDENT) + "           ").c_str()));
	text.pop_back();
	Write(MARK, text);

	G::Engine.pfnClientCmd(const_cast<char *>("snapshot\n"));
	gHasMarked = true;
	gHasPicture = false;
	gMarkedAt = GetTickCount64();
	GetSystemTimeAsFileTime(&gMarkTime);
}

// The game chooses the name of the picture, so the newest one is looked for.
static std::string FindPicture()
{
	const auto folder = U::File::InMod("..\\");
	std::string newest;
	FILETIME at = gMarkTime;
	for (const char *pattern : { "*.bmp", "HalfLife*.tga" })
	{
		WIN32_FIND_DATAA data;
		const auto search = FindFirstFileA((folder + pattern).c_str(), &data);
		if (search == INVALID_HANDLE_VALUE)
			continue;
		do
			if (CompareFileTime(&data.ftLastWriteTime, &at) >= 0)
				at = data.ftLastWriteTime, newest = data.cFileName;
		while (FindNextFileA(search, &data));
		FindClose(search);
	}
	return newest;
}

bool Session::ProcessKey(unsigned key)
{
	if (!Menu::gMarkKey || Menu::gMarkKey->value <= 0.0f || static_cast<unsigned>(Menu::gMarkKey->value) != key)
		return false;
	Mark(nullptr);
	return true;
}

void Session::Frame()
{
	const Stutter::Span span(Stutter::LOGS);
	if (!gHasBegun && IsOn() && Crash::HasComputer())
		Begin();
	BlackBox::Frame();
	Report::Frame();
}

void Session::Update()
{
	if (!IsOn())
		return;
	const Stutter::Span span(Stutter::LOGS);

	static bool had_bars, had_screen, was_dead;
	static ULONGLONG bars_since, screen_since;
	const auto simon = Details::IsGuest() ? nullptr : G::Server.pfnPEntityOfEntIndex(1);
	if (simon ? simon->free : !G::Engine.GetLocalPlayer() || !Details::IsGuest())
		return;

	// Between two maps the game has an empty Simon without health. That is no death.
	static std::string map;
	static float map_since;
	static bool has_lived;
	static float health = -1.0f;
	if (const auto here = U::File::MapName(); here != map || G::Engine.GetClientTime() < map_since)
	{
		if (!simon && here != map && !here.empty())
			Note(MAP, "%s, as a guest. Only what the host sends is known here", here.c_str());
		map = here;
		has_lived = was_dead = false;
		health = -1.0f;
	}
	map_since = G::Engine.GetClientTime();
	has_lived |= simon && simon->v.health > 0.0f && !map.empty();

	const ULONGLONG now = GetTickCount64();
	if (const bool has = HudSize::HasBars(); has != had_bars)
	{
		if (std::exchange(had_bars, has))
			Note(SCENE, "The cutscene is over after %.0f s", (now - bars_since) / 1000.0f);
		else
			Note(SCENE, "Cutscene with black bars. %s", Session::Place().c_str());
		bars_since = now;
	}
	if (const bool has = Comfort::IsScreenOpen(); has != had_screen)
	{
		// One line for each time
		if (std::exchange(had_screen, has))
			Note(SCREEN, "The inventory, a note or something like that was open for %.0f s", (now - screen_since) / 1000.0f);
		screen_since = now;
	}

	// Once a second is enough for these.
	static ULONGLONG next_look, next_minute;
	static int frames, second_frames;
	static float sum, second_sum, worst;
	const float ms = Pace::FrameTime();
	if (ms < 1000.0f)
		frames++, second_frames++, sum += ms, second_sum += ms, worst = max(worst, ms);

	const bool is_dead = has_lived && !map.empty() && simon->v.health <= 0.0f;
	if (now < next_look && is_dead == was_dead)
		return;

	// One line for a whole fight, written when it has been quiet for a moment.
	static float hurt_from;
	static ULONGLONG hurt_since, hurt_last;
	static std::string hurt_by;
	const auto tell_hurt = [&]
	{
		if (!hurt_last)
			return;
		const float seconds = (hurt_last - hurt_since) / 1000.0f;
		Note(HURT, "Health %.0f -> %.0f%s%s", hurt_from, max(health, 0.0f), seconds >= 1.0f ? Format(" within %.0f s", seconds).c_str() : "", hurt_by.c_str());
		hurt_last = 0;
	};

	if (simon && has_lived)
	{
	const float before = health;
	if (before >= 0.0f && simon->v.health - before >= 1.0f)
		tell_hurt();
	health = simon->v.health;
	const auto by = simon->v.dmg_inflictor;
	const std::string who = by && !by->free && by != simon && G::Server.pfnIndexOfEdict(by) > 0 ? " by " + NameOf(by) : "";
	if (is_dead != was_dead)
	{
		if (!std::exchange(was_dead, is_dead))
			tell_hurt(), Note(DEATH, "Simon died%s, with %.0f health before. %s. Chaos: %s", who.c_str(), before, Session::Place().c_str(), Chaos::Describe().c_str());
	}
	else if (before - health >= 1.0f)
	{
		if (!std::exchange(hurt_last, now))
			hurt_from = before, hurt_since = now;
		hurt_by = who;
	}
	else if (before >= 0.0f && health - before >= 1.0f)
		Note(HURT, "Health %.0f -> %.0f, healed", before, health);
	if (hurt_last && now - hurt_last > 4000)
		tell_hurt();
	}

	if (now < next_look)
		return;
	next_look = now + 1000;

	static std::string hand;
	if (auto held = Hand(); held != hand)
	{
		Note(HAND, "Holds %s", held.c_str());
		hand = std::move(held);
	}

	Problems::Look(second_sum / max(second_frames, 1));
	second_frames = 0;
	second_sum = 0.0f;

	// Events change some for a while, that is none of the player's doing.
	static std::map<const char *, float> last;
	if (!Chaos::IsAnyRunning())
		Settings::Each([](const char *name, float value, float, void *)
			{
				const auto [it, is_new] = last.try_emplace(name, value);
				if (!is_new && it->second != value && strncmp(name, "smn_menu_", 9) && strncmp(name, "smn_presence_", 13))
				{
					Session::Note(OPTION, "%s %g -> %g", name, it->second, value);
					it->second = value;
				}
			}, nullptr);

	if (now >= next_minute)
	{
		static int stutters;
		if (next_minute && frames)
			Note(MINUTE, "%.0f fps, longest frame %.0f ms, %d stutters, %u MB free, %d things. %s. %s", frames * 1000.0f / max(sum, 1.0f), worst,
				Stutter::Count() - stutters, FreeMegabytes(), simon ? G::Server.pfnNumberOfEntities() : 0, Session::Place().c_str(), Stutter::Load().c_str());
		stutters = Stutter::Count();
		next_minute = now + 60000;
		frames = 0;
		sum = worst = 0.0f;
	}
}

void Session::Draw()
{
	Report::Draw();
	if (!gHasMarked)
		return;

	// Not at once, it would be on the picture.
	const ULONGLONG passed = GetTickCount64() - gMarkedAt;
	if (passed < 400)
		return;
	if (passed > 1500 && !std::exchange(gHasPicture, true))
		if (const auto picture = FindPicture(); !picture.empty())
			Write(PICTURE, Format("Picture of #%d: %s", gCounts[MARK], picture.c_str()));
	if (passed > 3400)
	{
		gHasMarked = false;
		return;
	}
	U::Gfx::SetOpacity(std::clamp((3400 - passed) / 500.0f, 0.0f, 1.0f));
	U::Gfx::Text(28.0f, 24.0f, Format("Marked as #%d, with a picture and the last minute", gCounts[MARK]).c_str(), 16, U::Gfx::White);
	U::Gfx::SetOpacity(1.0f);
}

void Session::End()
{
	if (!gHasBegun || !IsOn())
		return;
	for (const auto &[line, count] : gKnown)
		if (count > 20)
			Note(GAME, "%d times in all: %s", count, line.c_str());
	BlackBox::Finish();
	Note(END, "Closed after %.0f minutes: %d maps, %d deaths, %d marks, %d warnings, %d hitches, %d stutters", (GetTickCount64() - gStartedAt) / 60000.0f,
		gCounts[MAP], gCounts[DEATH], gCounts[MARK], gCounts[WARN], gCounts[HITCH], Stutter::Count());
}

static void Log_f()
{
	if (!IsOn())
		G::Engine.Con_Printf("The session log is off: smn_session_log 1\n");
	gIsPrinting = true; // Or it would find its own lines
	for (const auto &line : gRecent)
		G::Engine.Con_Printf("%s", line.c_str());
	gIsPrinting = false;
	G::Engine.Con_Printf("All of it is in %s.\n", U::File::InMod(FILE_NAME).c_str());
}

static void Mark_f()
{
	std::string words;
	for (int i = 1; i < G::Engine.Cmd_Argc(); i++)
		words += std::string(i > 1 ? " " : "") + G::Engine.Cmd_Argv(i);
	Session::Mark(words.c_str());
}

void Session::Register()
{
	gLog = Settings::Register("smn_session_log", "1");
	Menu::gMarkKey = Settings::Register("smn_mark_key", "119"); // F8
	G::Engine.pfnAddCommand("smn_mark", Mark_f);
	G::Engine.pfnAddCommand("smn_log", Log_f);
	BlackBox::Register();
	Report::Register();
	gThread = GetCurrentThreadId();
}
