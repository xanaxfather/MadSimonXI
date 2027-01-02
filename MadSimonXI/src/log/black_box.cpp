#include "black_box.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <memory>
#include <vector>

#include "common/settings.hpp"
#include "core/global.hpp"
#include "details.hpp"
#include "outside.hpp"
#include "session_log.hpp"
#include "stutter_log.hpp"
#include "speed/frame_pacing.hpp"
#include "text_log.hpp"
#include "utils/ent_utils.hpp"
#include "utils/file_utils.hpp"
#include "utils/text_utils.hpp"
#include "world/world.hpp"

using namespace BlackBox;
using U::Text::Format;

constexpr DWORD STEP = 100;			// Milliseconds between two samples
constexpr DWORD AFTERWARDS = 3000;	// What comes next belongs to it, too
constexpr float REACH = 1500.0f;
constexpr size_t FILES = 20;		// Only the last ones are kept
constexpr const char *FOLDER = "blackbox";

enum { FLAG_GROUND = 1, FLAG_DEAD = 2, FLAG_UNSEEN = 4, FLAG_SOLID = 8 };

static cvar_t *gOn;
static unsigned gButtons;
static float gWorst;

static bool IsOn() { return gOn && gOn->value > 0.0f; }
static Box_t &Box() { return Outside::Shared().box; }

//
// Recording
//

static void Put(const char *text)
{
	auto &box = Box();
	auto &event = box.events[box.event_count++ % EVENTS];
	event.time = GetTickCount();
	strncpy_s(event.text, text, _TRUNCATE);
}

void BlackBox::Event(const char *format, ...)
{
	if (!IsOn())
		return;
	char text[sizeof(Event_t::text)];
	va_list args;
	va_start(args, format);
	_vsnprintf_s(text, _TRUNCATE, format, args);
	va_end(args);
	Put(text);
}

void BlackBox::OnSound(int entity, const char *name)
{
	// Steps would push out everything else.
	if (!IsOn() || !name || !*name || strstr(name, "pl_") || strstr(name, "step"))
		return;
	static struct { const char *name; int entity; DWORD time; } s_last[16];
	static unsigned s_next;
	const DWORD now = GetTickCount();
	for (auto &last : s_last)
		if (last.name == name && last.entity == entity && now - last.time < 1000)
			return;
	s_last[s_next++ % _countof(s_last)] = { name, entity, now };
	Event("sound %s, from #%d", name, entity);
}

void BlackBox::OnButtons(unsigned buttons) { gButtons |= buttons; }

// Each thing has its name only once. 256 of them last longer than the samples.
static short NameFor(int index, int serial, const char *first, const char *second)
{
	static short s_places[2048];
	auto &box = Box();
	auto &place = s_places[index & 2047];
	if (const auto &name = box.names[place]; box.name_count && name.index == index && name.serial == serial && !strncmp(name.text, first, strlen(first)))
		return place;

	place = static_cast<short>(box.name_count++ % NAMES);
	auto &name = box.names[place];
	name.index = index;
	name.serial = serial;
	const char *file = strrchr(second, '/');
	_snprintf_s(name.text, _TRUNCATE, "%s #%d%s%s", first, index, *second ? ", " : "", file ? file + 1 : second);
	return place;
}

static short Whole(float value) { return static_cast<short>(std::clamp(value, -32000.0f, 32000.0f)); }

static void Describe(const edict_t *ent, int index, Thing_t &thing)
{
	const auto &v = ent->v;
	thing.name = NameFor(index, ent->serialnumber, U::Ent::Str(v.classname), U::Ent::Str(v.model));
	thing.sequence = static_cast<short>(v.sequence);
	thing.health = Whole(v.health);
	for (int i = 0; i < 3; i++)
		thing.at[i] = Whole(v.origin[i]);
	thing.yaw = Whole(v.angles.y);
	thing.frame = static_cast<BYTE>(std::clamp(v.frame, 0.0f, 255.0f));
	thing.mode = static_cast<BYTE>(v.rendermode);
	thing.amount = static_cast<BYTE>(std::clamp(v.renderamt, 0.0f, 255.0f));
	thing.effects = static_cast<BYTE>(v.effects);
	thing.movetype = static_cast<BYTE>(v.movetype);
	thing.flags = (v.flags & FL_ONGROUND ? FLAG_GROUND : 0) | (v.deadflag ? FLAG_DEAD : 0) | (v.solid ? FLAG_SOLID : 0) | (Details::IsSent(index) ? 0 : FLAG_UNSEEN);
}

// A guest only knows what he sees.
static void Describe(const cl_entity_t *ent, int index, Thing_t &thing)
{
	const auto &now = ent->curstate;
	thing.name = NameFor(index, 0, ent->player ? "player" : "thing", ent->model ? ent->model->name : "");
	thing.sequence = static_cast<short>(now.sequence);
	thing.health = 0;
	for (int i = 0; i < 3; i++)
		thing.at[i] = Whole(ent->origin[i]);
	thing.yaw = Whole(ent->angles.y);
	thing.frame = static_cast<BYTE>(std::clamp(now.frame, 0.0f, 255.0f));
	thing.mode = static_cast<BYTE>(now.rendermode);
	thing.amount = static_cast<BYTE>(now.renderamt);
	thing.effects = static_cast<BYTE>(now.effects);
	thing.movetype = static_cast<BYTE>(now.movetype);
	thing.flags = now.solid ? FLAG_SOLID : 0;
}

static int gClosest[THINGS], gClosestCount;

// Going through all of them twice in a second is enough.
static void FindClosest(const Vector &eyes, bool is_guest)
{
	std::pair<float, int> found[THINGS];
	int count = 0;
	const auto add = [&](const Vector &at, int index, bool is_alive)
	{
		const Vector way = at - eyes;
		const float away = DotProduct(way, way) * (is_alive ? 1.0f : 9.0f); // The steps of an escalator would be all there is
		if (away > REACH * REACH || (count == THINGS && away >= found[count - 1].first))
			return;
		int place = count < THINGS ? count++ : count - 1;
		for (; place > 0 && found[place - 1].first > away; place--)
			found[place] = found[place - 1];
		found[place] = { away, index };
	};

	if (is_guest)
	{
		const auto me = G::Engine.GetLocalPlayer();
		for (int i = 1; i < 1024; i++)
			if (const auto ent = G::Engine.GetEntityByIndex(i); ent && ent != me && ent->model && ent->model->type == mod_studio && ent->curstate.messagenum == me->curstate.messagenum)
				add(ent->origin, i, true);
	}
	else
	{
		const int most = G::Server.pfnNumberOfEntities() + 64;
		for (int i = 2; i < min(most, (*P::gGlobals)->maxEntities); i++)
		{
			const auto ent = *P::sv_edicts + i;
			if (ent->free || !ent->v.modelindex || !ent->pvPrivateData)
				continue;
			// Props that never move say nothing.
			const bool is_alive = ent->v.flags & (FL_MONSTER | FL_CLIENT);
			if (is_alive || ent->v.movetype != MOVETYPE_NONE || ent->v.framerate != 0.0f)
				if (is_alive || *U::Ent::Str(ent->v.model) != '*')
					add(ent->v.origin, i, is_alive);
		}
	}
	gClosestCount = count;
	for (int i = 0; i < count; i++)
		gClosest[i] = found[i].second;
}

void BlackBox::Update()
{
	const Stutter::Span span(Stutter::LOGS);
	gWorst = max(gWorst, Pace::FrameTime());
	static DWORD s_last;
	const DWORD now = GetTickCount();
	if (now - s_last < STEP || !IsOn())
		return;
	s_last = now;

	const auto me = G::Engine.GetLocalPlayer();
	if (!me)
		return;
	const bool is_guest = Details::IsGuest();
	const auto simon = is_guest ? nullptr : U::Ent::Get(1);

	auto &box = Box();
	if (static int s_turn; s_turn++ % 5 == 0)
		FindClosest(me->origin, is_guest || !simon);

	auto &sample = box.samples[box.sample_count % SAMPLES];
	Vector angles;
	G::Engine.GetViewAngles(angles);
	sample.time = now;
	for (int i = 0; i < 3; i++)
		sample.at[i] = me->origin[i];
	sample.pitch = angles.x;
	sample.yaw = angles.y;
	sample.speed = simon ? simon->v.velocity.Length() : 0.0f;
	sample.health = simon ? Whole(simon->v.health) : 0;
	sample.worst = std::exchange(gWorst, 0.0f);
	sample.buttons = static_cast<WORD>(std::exchange(gButtons, 0u));
	sample.fade = static_cast<BYTE>(CoopScenes::Fade() * 100.0f);

	int count = 0;
	for (int i = 0; i < gClosestCount; i++)
	{
		const int index = gClosest[i];
		if (simon)
		{
			if (const auto ent = *P::sv_edicts + index; index < (*P::gGlobals)->maxEntities && !ent->free && ent->pvPrivateData)
				::Describe(ent, index, sample.things[count++]);
		}
		else if (const auto ent = G::Engine.GetEntityByIndex(index); ent && ent->model)
			::Describe(ent, index, sample.things[count++]);
	}
	sample.count = static_cast<BYTE>(count);
	box.sample_count++;
}

//
// Writing
//

static std::string Keys(unsigned buttons)
{
	static constexpr std::pair<unsigned, const char *> c_keys[] = { { 1 << 3, "forward" }, { 1 << 4, "back" }, { 1 << 9, "left" }, { 1 << 10, "right" }, { 1 << 1, "jump" },
		{ 1 << 2, "duck" }, { 1 << 0, "attack" }, { 1 << 11, "attack 2" }, { 1 << 5, "use" }, { 1 << 13, "reload" }, { 1 << 12, "run" } };
	std::string text;
	for (const auto &[key, name] : c_keys)
		if (buttons & key)
			text += std::string(text.empty() ? "" : "+") + name;
	return text;
}

static std::string Text(const Thing_t &thing, const Box_t &box)
{
	auto text = Format("%s at %d %d %d, turned %d, health %d, animation %d at %d", box.names[thing.name & (NAMES - 1)].text, thing.at[0], thing.at[1], thing.at[2], thing.yaw, thing.health, thing.sequence, thing.frame);
	if (thing.flags & FLAG_DEAD)
		text += ", dead";
	if (!(thing.flags & FLAG_GROUND) && thing.movetype == 4)
		text += ", in the air";
	if (!(thing.flags & FLAG_SOLID))
		text += ", not solid";
	if (thing.mode)
		text += Format(", drawn with mode %d, %d of 255", thing.mode, thing.amount);
	if (thing.effects & 128)
		text += ", hidden";
	else if (thing.flags & FLAG_UNSEEN)
		text += ", NOT SENT TO THE PICTURE";
	return text;
}

// Whether there is something new about it. Animations go on all the time, so that is not new.
static bool IsNews(const Thing_t &now, const Thing_t &before)
{
	return now.sequence != before.sequence || now.health != before.health || now.mode != before.mode || now.effects != before.effects || now.flags != before.flags
		|| now.movetype != before.movetype || abs(now.amount - before.amount) > 40 || abs(now.at[0] - before.at[0]) + abs(now.at[1] - before.at[1]) + abs(now.at[2] - before.at[2]) > 60;
}

std::string BlackBox::Describe(const Box_t &box, DWORD now)
{
	std::string text = "The last minute, the newest at the end. Times are seconds before this was written.\n\n";
	const unsigned first = box.sample_count > SAMPLES ? box.sample_count - SAMPLES : 0;
	unsigned event = box.event_count > EVENTS ? box.event_count - EVENTS : 0;
	std::vector<Thing_t> known(NAMES);
	std::vector<unsigned> seen(NAMES, ~0u);
	Sample_t last {};

	const auto time = [now](DWORD at) { return Format("%7.1f  ", -static_cast<float>(static_cast<int>(now - at)) / 1000.0f); };
	const auto add_events = [&](DWORD until)
	{
		for (; event < box.event_count && static_cast<int>(box.events[event % EVENTS].time - until) <= 0; event++)
			if (now - box.events[event % EVENTS].time < 75000)
				text += time(box.events[event % EVENTS].time) + "* " + box.events[event % EVENTS].text + "\n";
	};

	for (unsigned i = first; i < box.sample_count; i++)
	{
		const auto &sample = box.samples[i % SAMPLES];
		if (now - sample.time > 75000)
			continue; // From before a pause
		add_events(sample.time);

		// Simon once in a second, and when something about him changes
		const float moved = fabsf(sample.at[0] - last.at[0]) + fabsf(sample.at[1] - last.at[1]) + fabsf(sample.at[2] - last.at[2]);
		if (sample.time - last.time >= 1000 || sample.buttons != last.buttons || sample.health != last.health || abs(sample.fade - last.fade) > 20 || moved > 100.0f || sample.worst > 50.0f)
		{
			const auto keys = Keys(sample.buttons);
			text += time(sample.time) + Format("Simon at %.0f %.0f %.0f, looks %.0f %.0f, speed %.0f, health %d%s%s%s%s\n", sample.at[0], sample.at[1], sample.at[2], sample.pitch, sample.yaw, sample.speed, sample.health,
				keys.empty() ? "" : ", keys ", keys.c_str(), sample.fade ? Format(", screen %d%% faded", sample.fade).c_str() : "", sample.worst > 25.0f ? Format(", a frame took %.0f ms", sample.worst).c_str() : "");
			last = sample;
		}

		for (int k = 0; k < min(int(sample.count), THINGS); k++)
		{
			const auto &thing = sample.things[k];
			const int name = thing.name & (NAMES - 1);
			if (seen[name] == ~0u || i - seen[name] > 10 || IsNews(thing, known[name]))
			{
				text += time(sample.time) + "    " + Text(thing, box) + "\n";
				known[name] = thing;
			}
			seen[name] = i;
		}
	}
	add_events(now);
	return text;
}

static struct
{
	bool is_wanted;
	DWORD at;
	std::string name, text;
} gRequest;

static void WriteBox()
{
	gRequest.is_wanted = false;
	const std::shared_ptr<Box_t> copy(static_cast<Box_t *>(::operator new(sizeof(Box_t))), [](Box_t *box) { ::operator delete(box); });
	memcpy(copy.get(), &Box(), sizeof(Box_t));

	TextLog::Later([copy, now = GetTickCount(), path = U::File::InMod(std::string(FOLDER) + "\\" + gRequest.name), head = std::move(gRequest.text)]
		{
			namespace fs = std::filesystem;
			std::error_code error;
			const auto folder = fs::path(path).parent_path();
			fs::create_directories(folder, error);
			FILE *file = nullptr;
			if (!fopen_s(&file, path.c_str(), "w") && file)
			{
				fputs((head + "\n" + Describe(*copy, now)).c_str(), file);
				fclose(file);
			}

			std::vector<fs::path> files;
			for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error))
				if (it->path().extension() == ".txt")
					files.push_back(it->path());
			std::ranges::sort(files); // The date is in the name.
			for (size_t i = 0; i + FILES < files.size(); i++)
				fs::remove(files[i], error);
		});
}

std::string BlackBox::Request(const char *reason, bool is_important)
{
	if (!IsOn())
		return "";
	static DWORD s_last;
	static int s_count;
	const DWORD now = GetTickCount();
	if (gRequest.is_wanted)
		return gRequest.name; // The same moment
	if (!is_important && ((s_last && now - s_last < 60000) || s_count >= 10))
		return "";
	s_last = now;
	s_count += !is_important;

	const std::time_t clock = std::time(nullptr);
	std::tm local {};
	char when[32] = "";
	if (!localtime_s(&local, &clock))
		std::strftime(when, sizeof(when), "%Y-%m-%d-%H%M%S", &local);
	gRequest.name = std::string(when) + ".txt";
	gRequest.text = std::string(reason) + "\n" + when + ", " + Session::Place() + "\n\n" + Details::Everything();
	gRequest.at = now + AFTERWARDS;
	gRequest.is_wanted = true;
	return gRequest.name;
}

void BlackBox::Frame()
{
	if (gRequest.is_wanted && static_cast<int>(GetTickCount() - gRequest.at) >= 0)
		WriteBox();
}

void BlackBox::Finish()
{
	if (gRequest.is_wanted)
		WriteBox();
}

void BlackBox::Register()
{
	gOn = Settings::Register("smn_black_box", "1");
}
