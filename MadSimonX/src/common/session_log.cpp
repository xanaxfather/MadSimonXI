#include "session_log.hpp"

#include <algorithm>
#include <cstdarg>
#include <ctime>
#include <map>
#include <string>

#include <Windows.h>

#include "chaos/chaos.hpp"
#include "comfort.hpp"
#include "core/global.hpp"
#include "core/sync.hpp"
#include "core/text_log.hpp"
#include "hud_size.hpp"
#include "menu_internal.hpp"
#include "picture/picture.hpp"
#include "settings.hpp"
#include "speed/pace.hpp"
#include "speed/speed.hpp"
#include "speed/stutter_log.hpp"
#include "utils/gfx.hpp"
#include "utils/rendering.hpp"

static constexpr const char *FILE_NAME = "madsimon_session.txt";

static cvar_t *gLog;
static bool gHasMarked;
static ULONGLONG gMarkedAt;

static std::string Format(const char *format, va_list args)
{
	char text[1024];
	vsnprintf(text, sizeof(text), format, args);
	return text;
}

static std::string Format(const char *format, ...)
{
	va_list args;
	va_start(args, format);
	auto text = Format(format, args);
	va_end(args);
	return text;
}

static std::string Changed()
{
	std::string text;
	Settings::Each([](const char *name, float value, float normal, void *param)
		{
			if (value != normal)
				*static_cast<std::string *>(param) += Format(" %s %g,", name, value);
		}, &text);
	if (text.empty())
		return " none.";
	text.back() = '.';
	return text;
}

static void Write(const std::string &text)
{
	static bool has_begun;
	if (!std::exchange(has_begun, true))
		TextLog::Append(FILE_NAME, Format("\n==== %s. %d x %d. %s ====\nOptions that differ:", TextLog::Begin(FILE_NAME, 512 * 1024).c_str(),
			U::Draw::ScreenWidth(), U::Draw::ScreenHeight(), Sync::Describe()) + Changed() + "\n");

	const std::time_t now = std::time(nullptr);
	std::tm local {};
	localtime_s(&local, &now);
	TextLog::Append(FILE_NAME, Format("%02d:%02d:%02d  ", local.tm_hour, local.tm_min, local.tm_sec) + text + "\n");
}

void Session::Note(const char *format, ...)
{
	if (!gLog || gLog->value <= 0.0f)
		return;
	va_list args;
	va_start(args, format);
	Write(Format(format, args));
	va_end(args);
}

static std::string Place()
{
	const char *level = G::Engine.pfnGetLevelName();
	const auto player = G::Engine.GetLocalPlayer();
	const Vector at = player ? player->origin : Vector(0, 0, 0);
	Vector angles;
	G::Engine.GetViewAngles(angles);
	return Format("%s at %.0f %.0f %.0f, looking %.0f %.0f", level ? level : "", at.x, at.y, at.z, angles.x, angles.y);
}

static unsigned FreeMegabytes()
{
	MEMORYSTATUSEX memory = { sizeof(memory) };
	GlobalMemoryStatusEx(&memory);
	return static_cast<unsigned>(memory.ullAvailVirtual >> 20);
}

void Session::Mark(const char *words)
{
	const auto simon = G::Server.pfnPEntityOfEntIndex(1);
	std::string text = Format("######## MARKED: %s\n  %s, health %.0f\n", words && *words ? words : "something is wrong here", Place().c_str(), simon && !simon->free ? simon->v.health : 0.0f);
	text += "  Chaos: " + Chaos::Describe() + "\n";
	const auto &costs = Picture::Costs();
	text += Format("  Frame %.1f ms, graphics card %.1f, processor %.1f. %d stutters so far. %s\n", Pace::FrameTime(), costs.gpu, costs.cpu, Stutter::Count(),
		HudSize::HasBars() ? "Black bars of a cutscene." : Comfort::IsScreenOpen() ? "The inventory, a note or something like that is open." : "");
	text += Format("  %u MB of memory left.\n", FreeMegabytes()) + Speed::DescribeLamps();
	text += "  Options that differ:" + Changed();
	Write(text);

	G::Engine.pfnClientCmd(const_cast<char *>("snapshot\n"));
	gHasMarked = true;
	gMarkedAt = GetTickCount64();
}

bool Session::ProcessKey(unsigned key)
{
	if (!Menu::gMarkKey || Menu::gMarkKey->value <= 0.0f || static_cast<unsigned>(Menu::gMarkKey->value) != key)
		return false;
	Mark(nullptr);
	return true;
}

void Session::Update()
{
	if (!gLog || gLog->value <= 0.0f)
		return;

	static bool had_bars, had_screen, was_dead;
	const auto simon = G::Server.pfnPEntityOfEntIndex(1);
	if (!simon || simon->free)
		return;

	if (const bool has = HudSize::HasBars(); has != had_bars)
		Note(std::exchange(had_bars, has) ? "The black bars of a cutscene are gone" : "Cutscene with black bars. %s", Place().c_str());
	if (const bool has = Comfort::IsScreenOpen(); has != had_screen)
		Note(std::exchange(had_screen, has) ? "It is closed" : "The inventory, a note or something like that is open");
	if (const bool is = simon->v.health <= 0.0f; is != was_dead)
		if (!std::exchange(was_dead, is))
			Note("Simon died. %s. Chaos: %s", Place().c_str(), Chaos::Describe().c_str());

	// Once a second is enough for these.
	static ULONGLONG next_look, next_minute;
	static int frames;
	static float sum, worst;
	const float ms = Pace::FrameTime();
	if (ms < 1000.0f)
		frames++, sum += ms, worst = max(worst, ms);

	const ULONGLONG now = GetTickCount64();
	if (now < next_look)
		return;
	next_look = now + 1000;

	// Events change some for a while, that is none of the player's doing.
	static std::map<const char *, float> last;
	if (!Chaos::IsAnyRunning())
		Settings::Each([](const char *name, float value, float, void *)
			{
				const auto [it, is_new] = last.try_emplace(name, value);
				if (!is_new && it->second != value)
				{
					Session::Note("Option %s: %g, was %g", name, value, it->second);
					it->second = value;
				}
			}, nullptr);

	if (now >= next_minute)
	{
		static int stutters;
		if (next_minute && frames)
			Note("The last minute: %.0f frames per second, the longest %.0f ms, %d stutters. %u MB of memory left. %s", frames * 1000.0f / max(sum, 1.0f), worst,
				Stutter::Count() - stutters, FreeMegabytes(), Place().c_str());
		stutters = Stutter::Count();
		next_minute = now + 60000;
		frames = 0;
		sum = worst = 0.0f;
	}
}

void Session::Draw()
{
	// Not at once, it would be on the picture.
	const ULONGLONG passed = GetTickCount64() - gMarkedAt;
	if (!gHasMarked || passed < 400)
		return;
	if (passed > 3400)
	{
		gHasMarked = false;
		return;
	}
	U::Gfx::SetOpacity(std::clamp((3400 - passed) / 500.0f, 0.0f, 1.0f));
	U::Gfx::Text(28.0f, 24.0f, "Written down, with a picture: madsimon_session.txt", 16, U::Gfx::White);
	U::Gfx::SetOpacity(1.0f);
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
}
