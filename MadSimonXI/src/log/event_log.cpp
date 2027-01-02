#include "event_log.hpp"

#include "common/settings.hpp"

#include <cstdarg>
#include <deque>
#include <string>
#include <vector>

#include "common/ui.hpp"
#include "session_log.hpp"

#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

constexpr size_t MaxLines = 14;
constexpr float LineLifetime = 12.0f;

// Effects such as sparks and water drops live for a frame or two, and there are
// enough of them to flood the log.
constexpr float MinEntityAge = 0.1f;

struct Line_t
{
	std::string text;
	Color color;
	float time;  // Game time, shown to the user
	float shown; // Client time of the last repeat
	int count;
};

// What an entity looked like on the previous frame.
struct Track_t
{
	bool used = false;
	int serial = 0;
	string_t classname = 0;
	float health = 0.0f;
	float touched = -1.0f;
	float born = 0.0f;
	bool announced = false;
};

static cvar_t *gEnabled;
static cvar_t *gFilter;

static std::deque<Line_t> gLines;
static std::vector<Track_t> gTracks;
static bool gHasBaseline;

static const Color ColorFire(200, 170, 95);
static const Color ColorTouch(130, 150, 170);
static const Color ColorSpawn(140, 170, 125);
static const Color ColorRemove(128, 125, 120);
static const Color ColorHurt(200, 110, 70);
static const Color ColorDeath(215, 40, 30);

static bool IsEnabled()
{
	return gEnabled->value > 0.0f;
}

static void Add(const Color &color, const char *fmt, ...)
{
	char buf[256];

	va_list va;
	va_start(va, fmt);
	vsnprintf(buf, sizeof(buf), fmt, va);
	va_end(va);

	if (*gFilter->string && !strstr(buf, gFilter->string))
		return;

	const float now = G::Engine.GetClientTime();

	// Some things are fired on every frame, they should not push out the rest.
	for (auto &&line : gLines)
	{
		if (line.text == buf && now - line.shown < 2.0f)
		{
			line.count++;
			line.shown = now;
			return;
		}
	}

	const float time = (*P::gGlobals)->time;

	gLines.push_back({ buf, color, time, now, 1 });
	if (gLines.size() > MaxLines)
		gLines.pop_front();

	if (gEnabled->value >= 2.0f)
		G::Engine.Con_Printf("[%.2f] %s\n", time, buf);
}

void EventLog::AddLine(const Color &color, const char *text)
{
	if (IsEnabled())
		Add(color, "%s", text);
}

static const char *NameOf(CBaseEntity *ent)
{
	return (ent && ent->pev) ? U::Ent::Str(ent->pev->classname) : "nothing";
}

void EventLog::OnFire(const char *target, CBaseEntity *activator, CBaseEntity *caller, int useType)
{
	constexpr int USE_NOT = 6; // The game ignores such calls

	if (!target || !*target || useType == USE_NOT)
		return;

	static const char *c_types[] = { "off", "on", "set", "toggle" };
	const char *type = (useType >= 0 && useType < ARRAYSIZE(c_types)) ? c_types[useType] : "other";

	Session::OnTrigger("fires", target, type, NameOf(caller), NameOf(activator));
	if (!IsEnabled())
		return;
	Add(ColorFire, "fire %s (%s) by %s, activator %s", target, type, NameOf(caller), NameOf(activator));
}

void EventLog::OnTouch(const edict_t *touched, const edict_t *other)
{
	if (!touched || !other || touched->v.solid != SOLID_TRIGGER || !(other->v.flags & FL_CLIENT))
		return;

	const int number = U::Ent::IndexOf(touched);
	if (static int s_last; number != std::exchange(s_last, number)) // The same one in each frame
	{
		char name[96];
		sprintf_s(name, "%.48s #%d%s%.32s", U::Ent::Str(touched->v.classname), number, *U::Ent::Str(touched->v.target) ? " -> " : "", U::Ent::Str(touched->v.target));
		Session::OnTrigger("touched", name, "", "", "");
	}
	if (!IsEnabled() || !gHasBaseline)
		return;

	const size_t index = U::Ent::IndexOf(touched);
	if (index >= gTracks.size())
		return;

	// It is called on every frame while the player is inside.
	const float now = (*P::gGlobals)->time;
	const float last = gTracks[index].touched;
	gTracks[index].touched = now;

	if (last >= 0.0f && now - last < 0.5f)
		return;

	const char *target = U::Ent::Str(touched->v.target);

	Add(ColorTouch, "touch %s #%d%s%s", U::Ent::Str(touched->v.classname), static_cast<int>(index),
		*target ? " -> " : "", target);
}

void EventLog::Update()
{
	if (!IsEnabled())
	{
		gHasBaseline = false;
		return;
	}

	const int count = U::Ent::Count();
	if (count <= 0)
		return;

	// Entities that were there before the log was started are not news.
	const bool silent = !gHasBaseline;
	if (silent)
		gTracks.clear();

	if (gTracks.size() < static_cast<size_t>(count))
		gTracks.resize(count);

	gHasBaseline = true;

	const float now = (*P::gGlobals)->time;

	for (int i = 1; i < static_cast<int>(gTracks.size()); i++)
	{
		auto &&track = gTracks[i];
		auto ent = U::Ent::Get(i);

		const bool same = ent && track.used && ent->serialnumber == track.serial;

		if (!same)
		{
			if (track.announced)
				Add(ColorRemove, "remove %s #%d", U::Ent::Str(track.classname), i);

			track = {};

			if (!ent || !ent->v.classname)
				continue;

			track.used = true;
			track.serial = ent->serialnumber;
			track.classname = ent->v.classname;
			track.health = ent->v.health;
			track.born = now;
			track.announced = silent;

			continue;
		}

		if (!track.announced && now - track.born >= MinEntityAge)
		{
			track.announced = true;
			Add(ColorSpawn, "spawn %s #%d", U::Ent::Str(ent->v.classname), i);
		}

		const float health = ent->v.health;

		if (health < track.health && (ent->v.flags & (FL_MONSTER | FL_CLIENT)))
		{
			const char *name = U::Ent::Str(ent->v.classname);

			if (health <= 0.0f && track.health > 0.0f)
				Add(ColorDeath, "death %s #%d", name, i);
			else if (health > 0.0f)
				Add(ColorHurt, "hurt %s #%d, -%.0f (%.0f left)", name, i, track.health - health, health);
		}

		track.health = health;
	}
}

void EventLog::Reset()
{
	gHasBaseline = false;
	gTracks.clear();
	gLines.clear();
}

void EventLog::Draw()
{
	// They share the left side of the screen.
	if (!IsEnabled() || Ui::IsOpen())
		return;

	const float now = G::Engine.GetClientTime();

	std::erase_if(gLines, [now](auto &&line)
		{
			// The clock starts over when a save is loaded.
			return now - line.shown > LineLifetime || line.shown > now;
		});

	constexpr int TextSize = 13;
	constexpr float LineHeight = 20.0f;

	float y = 530.0f - gLines.size() * LineHeight;

	for (auto &&line : gLines)
	{
		char time[16];
		snprintf(time, sizeof(time), "%.2f", line.time);

		std::string text = line.text;
		if (line.count > 1)
			text += "  x" + std::to_string(line.count);

		U::Gfx::Fade(20.0f, y, U::Gfx::TextWidth(text.c_str(), TextSize) + 130.0f, 18.0f, Color(0, 0, 0), 0.6f);
		U::Gfx::Text(28.0f, y + 1.0f, time, TextSize, U::Gfx::Dim);
		U::Gfx::Text(76.0f, y + 1.0f, text.c_str(), TextSize, line.color);

		y += LineHeight;
	}
}

void EventLog::Register()
{
	gEnabled = Settings::Register("smn_eventlog", "0");
	gFilter = G::Engine.pfnRegisterVariable("smn_eventlog_filter", "", 0);

	G::Engine.pfnAddCommand("smn_eventlog_clear", [] { gLines.clear(); });
}
