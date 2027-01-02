#include "problems.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>

#include "black_box.hpp"
#include "bots/bots.hpp"
#include "chaos/chaos.hpp"
#include "common/comfort.hpp"
#include "common/hud_size.hpp"
#include "details.hpp"
#include "npc/npc.hpp"
#include "picture/picture.hpp"
#include "session_log.hpp"
#include "stutter_log.hpp"
#include "utils/ent_utils.hpp"
#include "utils/file_utils.hpp"
#include "utils/text_utils.hpp"
#include "world/world.hpp"

using U::Text::Format;

static std::set<std::string> gTold; // On this map

void Problems::Report(const char *what, const std::string &text, bool has_box)
{
	if (gTold.size() > 100 || !gTold.insert(what).second)
		return;
	const auto box = has_box ? BlackBox::Request(text.c_str()) : "";
	Session::Note(Session::WARN, "%s. %s%s%s", text.c_str(), Session::Place().c_str(), box.empty() ? "" : ". The last minute: blackbox\\", box.c_str());
}

//
// Warnings of the game that are thrown away as long as "developer" is 0
//

static void(*orgAlertMessage)(int, const char *, ...);
static void(*orgConDPrintf)(const char *, ...);
static cvar_t *gDeveloper;
static DWORD gThread;

// Some are said many times in each frame. So it is decided by the place in memory of their text
// whether one is worth reading, and a few times in all are enough for each.
static bool IsWanted(const char *format, bool is_bad)
{
	struct Known_t
	{
		const char *format;
		short left;
	};
	static Known_t s_known[512];
	if (!format || GetCurrentThreadId() != gThread)
		return false;
	auto &known = s_known[(reinterpret_cast<uintptr_t>(format) * 2654435761u) >> 23];
	if (known.format != format)
		known = { format, static_cast<short>(is_bad || !strncmp(format, "%s", 2) || Session::SoundsBad(format) ? 40 : 0) };
	return known.left > 0 && known.left-- > 0;
}

static bool IsDeveloper()
{
	if (!gDeveloper && G::Engine.pfnGetCvarPointer)
		gDeveloper = G::Engine.pfnGetCvarPointer("developer");
	return !gDeveloper || gDeveloper->value != 0.0f;
}

static void Hidden(const char *format, va_list args, bool is_bad)
{
	char text[512];
	_vsnprintf_s(text, _TRUNCATE, format, args);
	if (is_bad || Session::SoundsBad(text))
		Session::OnHidden(text);
}

static void hkAlertMessage(int type, const char *format, ...)
{
	enum { CONSOLE = 1, FOR_MONSTERS = 2, LOGGED = 5 };
	va_list args;
	va_start(args, format);
	if (IsDeveloper() || type == LOGGED)
	{
		// The console has it then, and Session::OnConsole reads that.
		char text[1024];
		_vsnprintf_s(text, _TRUNCATE, format, args);
		orgAlertMessage(type, "%s", text);
	}
	else if (const bool is_bad = type > FOR_MONSTERS; type != FOR_MONSTERS && IsWanted(format, is_bad))
		Hidden(format, args, is_bad);
	va_end(args);
}

static void hkConDPrintf(const char *format, ...)
{
	va_list args;
	va_start(args, format);
	if (IsDeveloper())
	{
		char text[4096];
		_vsnprintf_s(text, _TRUNCATE, format, args);
		orgConDPrintf("%s", text);
	}
	else if (IsWanted(format, false))
		Hidden(format, args, false);
	va_end(args);
}

bool Problems::Install(const Fixes::Module &engine)
{
	gThread = GetCurrentThreadId();
	return !memcmp(engine.At(0x4ABD8), "\x55\x8B\xEC\xB8\x04\x10\x00\x00", 8) && !memcmp(engine.At(0xF3ACA), "\x55\x8B\xEC\x83\xEC\x0C\xC7\x45\xFC", 9)
		&& engine.Hook(0x4ABD8, hkConDPrintf, &orgConDPrintf) && engine.Hook(0xF3ACA, hkAlertMessage, &orgAlertMessage);
}

//
// Simon
//

static const char *NameOf(const edict_t *ent) { return U::Ent::Str(ent->v.classname); }

static bool HasControl(const edict_t *simon)
{
	return simon->v.health > 0.0f && !HudSize::HasBars() && !Comfort::IsScreenOpen() && *P::key_dest != 1 && !P::gameui->IsGameUIActive();
}

static void LookAtSimon(edict_t *simon, bool has_time_passed)
{
	static int s_black, s_still, s_held, s_wall;
	const bool has_control = HasControl(simon) && has_time_passed && !Chaos::IsAnyRunning();

	// The longest black pause of the story takes some seconds.
	s_black = has_time_passed && simon->v.health > 0.0f && !HudSize::HasBars() && CoopScenes::Fade() > 0.97f ? s_black + 1 : 0;
	if (s_black == 20)
		Problems::Report("black", "The screen is black for 20 seconds, and no cutscene runs");

	const bool is_held = simon->v.flags & FL_FROZEN || simon->v.maxspeed < 10.0f;
	s_held = has_control && is_held ? s_held + 1 : 0;
	if (s_held == 45)
		Problems::Report("held", "The game holds Simon still for 45 seconds, and no cutscene runs");

	s_wall = simon->v.movetype == MOVETYPE_WALK && simon->v.health > 0.0f && G::Server.pfnPointContents(simon->v.origin) == CONTENTS_SOLID ? s_wall + 1 : 0;
	if (s_wall == 3)
		Problems::Report("wall", "Simon is inside of a wall");

	// The player wants to go somewhere, there is room, and still nothing happens.
	static Vector s_at;
	const bool has_moved = (simon->v.origin - s_at).Length() > 6.0f;
	s_at = simon->v.origin;
	const int keys = simon->v.button;
	const float ahead = float(!!(keys & IN_FORWARD)) - float(!!(keys & IN_BACK)), aside = float(!!(keys & IN_MOVERIGHT)) - float(!!(keys & IN_MOVELEFT));
	bool is_still = has_control && !has_moved && (ahead != 0.0f || aside != 0.0f) && simon->v.movetype == MOVETYPE_WALK && !is_held;
	if (is_still)
	{
		Vector forward, right;
		G::Engine.pfnAngleVectors(Vector(0.0f, simon->v.v_angle.y, 0.0f), forward, right, nullptr);
		TraceResult tr {};
		const Vector from = simon->v.origin + Vector(0.0f, 0.0f, 1.0f);
		G::Server.pfnTraceHull(from, from + (forward * ahead + right * aside).Normalize() * 32.0f, dont_ignore_monsters, simon->v.flags & FL_DUCKING ? 3 /* head_hull */ : 1 /* human_hull */, simon, &tr);
		is_still = tr.fStartSolid || tr.flFraction > 0.9f;
	}
	s_still = is_still ? s_still + 1 : 0;
	if (s_still == 4)
		Problems::Report("still", Format("Simon does not move although the keys are held and there is room. Fastest %.0f, flags %d, on %s", simon->v.maxspeed, simon->v.flags,
			simon->v.groundentity ? NameOf(simon->v.groundentity) : "nothing"));
}

//
// Things around him
//

struct Body_t
{
	int index, serial, seen_dead;
	char name[32];
	Vector at;
};
static Body_t gBodies[24];

static bool IsInView(const edict_t *simon, const Vector &at)
{
	const Vector eyes = simon->v.origin + simon->v.view_ofs, way = at - eyes;
	Vector forward;
	G::Engine.pfnAngleVectors(simon->v.v_angle, forward, nullptr, nullptr);
	if (DotProduct(way.Normalize(), forward) < 0.8f)
		return false;
	TraceResult tr {};
	G::Server.pfnTraceLine(eyes, at, ignore_monsters, const_cast<edict_t *>(simon), &tr);
	return tr.flFraction >= 1.0f;
}

static void LookAtBodies(const edict_t *simon)
{
	for (auto &body : gBodies)
	{
		if (!body.index)
			continue;
		const auto ent = *P::sv_edicts + body.index;
		const bool is_there = !ent->free && ent->serialnumber == body.serial;
		const bool is_gone = !is_there || ent->v.effects & EF_NODRAW;
		if (is_there && !ent->v.deadflag)
			body = {}; // Up again
		else if (is_gone)
		{
			// Some fade on purpose, and that takes longer. Nobody looked, nobody misses it.
			if (body.seen_dead < 15 && IsInView(simon, body.at))
				Problems::Report(body.name, Format("The body of %s vanished %d seconds after its death, in front of Simon", body.name, body.seen_dead));
			body = {};
		}
		else
		{
			body.at = ent->v.origin + Vector(0.0f, 0.0f, 8.0f);
			body.seen_dead = ent->v.rendermode ? 1000 : body.seen_dead + 1; // It fades, as the game wants it in co-op after a while
		}
	}
}

static void LookAtThing(const edict_t *simon, edict_t *ent, int index)
{
	static struct { short serial; BYTE unseen; } s_state[2048];
	const auto &v = ent->v;
	const bool is_alive = v.flags & (FL_MONSTER | FL_CLIENT);
	if (!is_alive || !v.modelindex || Npc::HidesEntity(ent))
		return;

	if (v.deadflag && !v.rendermode && !Chaos::IsAnyRunning())
	{
		const auto known = std::ranges::find_if(gBodies, [&](const Body_t &body) { return body.index == index && body.serial == ent->serialnumber; });
		if (known == std::end(gBodies))
			if (const auto slot = std::ranges::find(gBodies, 0, &Body_t::index); slot != std::end(gBodies))
			{
				*slot = { index, ent->serialnumber, 0, "", v.origin + Vector(0.0f, 0.0f, 8.0f) };
				strncpy_s(slot->name, NameOf(ent), _TRUNCATE);
			}
	}

	const auto picture = G::Engine.GetEntityByIndex(index);
	const bool is_sent = Details::IsSent(index);
	if (is_sent && picture && !picture->model)
		Problems::Report(("model " + std::string(U::Ent::Str(v.model))).c_str(), Format("%s has no model in the picture: %s", NameOf(ent), U::Ent::Str(v.model)));

	// What is there, in front of him, and not in the picture is a monster that nobody can see.
	auto &state = s_state[index & 2047];
	if (state.serial != static_cast<short>(ent->serialnumber))
		state = { static_cast<short>(ent->serialnumber), 0 };
	const bool is_unseen = !is_sent && !(v.effects & EF_NODRAW) && (!v.rendermode || v.renderamt > 50.0f) && v.solid != SOLID_NOT && IsInView(simon, v.origin + Vector(0.0f, 0.0f, 8.0f));
	state.unseen = is_unseen ? static_cast<BYTE>(min(state.unseen + 1, 200)) : 0;
	if (state.unseen == 3)
		Problems::Report((std::string("unseen ") + NameOf(ent)).c_str(), Format("%s #%d is in front of Simon, but not in the picture", NameOf(ent), index));

	if (const auto header = static_cast<const studiohdr_t *>(G::Server.pfnGetModelPtr(ent)); header && header->numseq > 0 && (v.sequence < 0 || v.sequence >= header->numseq))
		Problems::Report((std::string("animation ") + NameOf(ent)).c_str(), Format("%s plays animation %d, but %s has only %d. It stands there with its arms out", NameOf(ent), v.sequence, U::Ent::Str(v.model), header->numseq));
}

// Doors and lifts have no event of their own for somebody who just presses "use".
static void LookAtDoor(const edict_t *ent, int index)
{
	static struct { int serial; float place; bool is_moving; } s_doors[2048];
	const auto name = NameOf(ent);
	if (strncmp(name, "func_door", 9) && strncmp(name, "func_plat", 9) && strncmp(name, "func_train", 10))
		return;
	const float place = ent->v.origin.x + ent->v.origin.y + ent->v.origin.z + ent->v.angles.x + ent->v.angles.y + ent->v.angles.z;
	auto &door = s_doors[index & 2047];
	if (door.serial != ent->serialnumber + 1)
		door = { ent->serialnumber + 1, place, true }; // It may be on its way when the map starts
	const bool is_moving = fabsf(place - door.place) > 0.1f;
	if (is_moving && !door.is_moving)
		Session::Detail(Session::TRIGGER, "%s #%d%s%s moves", name, index, *U::Ent::Str(ent->v.targetname) ? ", " : "", U::Ent::Str(ent->v.targetname));
	door.is_moving = is_moving;
	door.place = place;
}

static void LookAround(edict_t *simon)
{
	LookAtBodies(simon);
	const int most = min(G::Server.pfnNumberOfEntities() + 64, (*P::gGlobals)->maxEntities);
	for (int i = 2; i < most; i++)
	{
		const auto ent = *P::sv_edicts + i;
		if (ent->free || !ent->pvPrivateData)
			continue;
		if (ent->v.solid == SOLID_BSP)
			LookAtDoor(ent, i);
		else if ((ent->v.origin - simon->v.origin).Length() < 900.0f)
			LookAtThing(simon, ent, i);
	}
}

void Problems::Look(float average)
{
	static std::string s_map;
	static float s_time, s_map_since;
	const float time = G::Engine.GetClientTime();
	if (const auto map = U::File::MapName(); map != s_map || time < s_time)
	{
		s_map = map;
		s_map_since = time;
		gTold.clear();
		std::ranges::fill(gBodies, Body_t {});
	}
	const bool has_time_passed = time - std::exchange(s_time, time) > 0.3f;

	static int s_slow;
	s_slow = average > 33.4f && !Comfort::IsScreenOpen() ? s_slow + 1 : 0;
	if (static ULONGLONG s_next; s_slow >= 3 && GetTickCount64() >= s_next)
	{
		const auto &costs = Picture::Costs();
		Session::Note(Session::WARN, "Below 30 frames per second for 3 seconds: %.0f ms, graphics card %.1f, processor %.1f. %s. %s. Chaos: %s", average, costs.gpu, costs.cpu,
			Stutter::Load().c_str(), Session::Place().c_str(), Chaos::Describe().c_str());
		s_next = GetTickCount64() + 60000;
	}
	if (const unsigned left = Session::FreeMegabytes(); left < 200)
		Report("memory", Format("Only %u MB of memory left. Without any, textures turn black and the game crashes", left), false);

	const auto simon = Details::IsGuest() ? nullptr : U::Ent::Get(1);
	if (!simon || simon->free || time - s_map_since < 3.0f)
		return;
	const int things = G::Server.pfnNumberOfEntities(), most = (*P::gGlobals)->maxEntities;
	if (things > most * 9 / 10)
		Report("full", Format("The map is almost full: %d of %d things. At the limit the game ends", things, most), false);
	LookAtSimon(simon, has_time_passed);
	LookAround(simon);
	Bots::Watch();
}
