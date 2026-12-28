#include "ghost_races.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <vector>

#include "chaos/events.hpp"
#include "common/settings.hpp"
#include "common/simon.h"
#include "core/global.hpp"
#include "npc/npc.hpp"
#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"
#include "world.hpp"

//
// The way through each map is written down, from where it was entered to where it was left.
// Next time a faint Simon walks the fastest one. Loading a saved game goes back to that
// moment of the run, like everything else does, so a death costs only what is done again.
//

namespace
{
	constexpr float Pause = 0.05f; // Between two steps
	constexpr size_t MostSteps = 60 * 60 * 20; // An hour
	constexpr char c_model[] = "models/cutscene/player.mdl";

	enum Pose : unsigned char { STAND, WALK, RUN, SPRINT, CROUCH, CREEP, JUMP, POSES };
	constexpr const char *c_poses[] = { "idle", "walk", "run", "run2", "crouch_idle", "crawl", "jump" };

#pragma pack(push, 1)
	struct Step_t
	{
		float time;
		short at[3]; // In eighths of a unit
		short yaw;   // In 65536ths of a turn
		unsigned char pose;
	};
	struct Head_t
	{
		char name[4];
		int version;
		float time;
		int count;
	};
#pragma pack(pop)

	struct Run_t
	{
		std::string from, map;
		float time = 0.0f;
		bool is_whole = true, counts = true;
		std::vector<Step_t> steps;
	};

	cvar_t *gOn;

	Run_t gRun, gDone; // The one of this map, and of the one that was just left
	bool gHasDone, gIsRunning;
	int gId;
	std::map<int, Run_t> gKnown; // Of saved games of this session, so that they can go on

	std::vector<Step_t> gBest;
	float gBestTime;
	size_t gStep;
	cl_entity_t gFigure;
	int gPose = -1;
	bool gIsShown;

	std::string gLeft; // The map before

	std::string gMessage;
	float gMessageAt = -100.0f, gLastTime;

	bool IsOn() { return gOn && gOn->value > 0.0f; }

	const char *Map() { return U::Ent::Str((*P::gGlobals)->mapname); }

	std::filesystem::path Folder() { return std::filesystem::path(G::Engine.pfnGetGameDirectory()) / "madsimon_ghosts"; }

	bool ReadHead(std::ifstream &file, Head_t &head)
	{
		return file.read(reinterpret_cast<char *>(&head), sizeof(head)) && !memcmp(head.name, "SMNG", 4) && head.version == 1
			&& head.count > 1 && head.count <= static_cast<int>(MostSteps) && head.time > 0.0f;
	}

	// The same way can lead on to different maps. The one that was taken last is the likely one.
	void LoadBest()
	{
		gBest.clear();
		gBestTime = 0.0f;
		gStep = 0;
		gPose = -1;

		std::error_code error;
		const std::string start = gRun.from + '~' + gRun.map + '~';
		std::filesystem::path found;
		std::filesystem::file_time_type when{};
		for (std::filesystem::directory_iterator it(Folder(), error), end; !error && it != end; it.increment(error))
			if (it->path().extension() == ".run" && it->path().filename().string().starts_with(start))
				if (const auto time = it->last_write_time(error); found.empty() || time > when)
				{
					found = it->path();
					when = time;
				}

		Head_t head;
		std::ifstream file(found, std::ios::binary);
		if (found.empty() || !ReadHead(file, head))
			return;
		gBest.resize(head.count);
		if (!file.read(reinterpret_cast<char *>(gBest.data()), head.count * sizeof(Step_t)))
			gBest.clear();
		else
			gBestTime = head.time;
	}

	void Say(const std::string &text)
	{
		gMessage = text;
		gMessageAt = -1.0f; // As soon as the map is there
	}

	std::string Seconds(float time)
	{
		char text[32];
		if (time >= 60.0f)
			snprintf(text, sizeof(text), "%d:%04.1f", static_cast<int>(time) / 60, fmodf(time, 60.0f));
		else
			snprintf(text, sizeof(text), "%.1f seconds", time);
		return text;
	}

	void Finish(const Run_t &run, const std::string &next)
	{
		std::error_code error;
		std::filesystem::create_directories(Folder(), error);
		const auto path = Folder() / (run.from + '~' + run.map + '~' + next + ".run");

		Head_t old{};
		{
			std::ifstream file(path, std::ios::binary);
			if (!ReadHead(file, old))
				old.time = 0.0f;
		}

		if (old.time > 0.0f)
			Say(run.time < old.time ? "Faster than your ghost by " + Seconds(old.time - run.time) : "Your ghost was faster by " + Seconds(run.time - old.time));

		if (!run.is_whole || run.steps.size() < 2)
			return;
		if (old.time > 0.0f && old.time <= run.time)
		{
			std::filesystem::last_write_time(path, std::filesystem::file_time_type::clock::now(), error); // Taken last
			return;
		}
		if (old.time <= 0.0f)
			Say("Your ghost will remember this way: " + Seconds(run.time));

		const auto fresh = path.string() + ".new";
		{
			std::ofstream file(fresh, std::ios::binary);
			const Head_t head{ { 'S', 'M', 'N', 'G' }, 1, run.time, static_cast<int>(run.steps.size()) };
			file.write(reinterpret_cast<const char *>(&head), sizeof(head));
			file.write(reinterpret_cast<const char *>(run.steps.data()), run.steps.size() * sizeof(Step_t));
			if (!file)
				return;
		}
		MoveFileExA(fresh.c_str(), path.string().c_str(), MOVEFILE_REPLACE_EXISTING);
	}

	void Record(const edict_t *me)
	{
		if (!gRun.is_whole || gRun.steps.size() >= MostSteps || (!gRun.steps.empty() && gRun.time - gRun.steps.back().time < Pause))
			return;

		const float speed = me->v.velocity.Length2D();
		const bool is_low = (me->v.flags & FL_DUCKING) != 0;
		Pose pose = is_low ? speed > 10.0f ? CREEP : CROUCH : speed < 10.0f ? STAND : speed < 130.0f ? WALK : speed < 240.0f ? RUN : SPRINT;
		if (!(me->v.flags & FL_ONGROUND) && !is_low && fabsf(me->v.velocity.z) > 60.0f)
			pose = JUMP;

		Step_t step{ gRun.time, {}, static_cast<short>(static_cast<int>(me->v.v_angle.y * (65536.0f / 360.0f))), pose };
		for (int i = 0; i < 3; i++)
			step.at[i] = static_cast<short>(std::clamp((&me->v.origin.x)[i] * 8.0f, -32767.0f, 32767.0f));
		gRun.steps.push_back(step);
	}

	void MoveFigure(const Vector &eyes, float now)
	{
		gIsShown = false;
		if (gBest.size() < 2)
			return;

		while (gStep + 2 < gBest.size() && gBest[gStep + 1].time <= gRun.time)
			gStep++;
		while (gStep > 0 && gBest[gStep].time > gRun.time)
			gStep--;

		const auto &a = gBest[gStep], &b = gBest[gStep + 1];
		const float after = gRun.time - gBest.back().time;
		if (after > 1.0f)
			return; // It has left the map

		const float part = std::clamp((gRun.time - a.time) / max(b.time - a.time, 0.01f), 0.0f, 1.0f);
		const Vector from(a.at[0] / 8.0f, a.at[1] / 8.0f, a.at[2] / 8.0f), to(b.at[0] / 8.0f, b.at[1] / 8.0f, b.at[2] / 8.0f);
		const Vector at = (to - from).Length() > 90.0f ? from : from + (to - from) * part; // Doors carry him along
		const float yaw = (a.yaw + static_cast<short>(b.yaw - a.yaw) * part) * (360.0f / 65536.0f);

		const auto model = Chaos::ClientModelPtr(c_model);
		if (!model)
			return;

		auto &state = gFigure.curstate;
		const int pose = min(static_cast<int>(a.pose), POSES - 1);
		if (gFigure.model != model || gPose != pose)
		{
			if (gFigure.model != model)
				gFigure = {};
			gPose = pose;
			gFigure.model = model;
			state.modelindex = Chaos::ClientModel(c_model);
			state.sequence = max(Chaos::FindSequence(c_model, c_poses[pose]), 0);
			state.animtime = gFigure.latched.prevanimtime = now;
			gFigure.latched.prevsequence = state.sequence;
			state.scale = 1.0f;
			state.framerate = 1.0f;
		}

		gFigure.origin = state.origin = gFigure.latched.prevorigin = at;
		gFigure.angles = state.angles = gFigure.latched.prevangles = Vector(0.0f, yaw, 0.0f);
		Chaos::LightFrom(gFigure);

		// Faint and unsteady, and gone where he would be in the way
		const float distance = (eyes - at).Length();
		const float alpha = 105.0f * std::clamp((distance - 50.0f) / 90.0f, 0.0f, 1.0f) * std::clamp(1.0f - after, 0.0f, 1.0f) * std::clamp(gRun.time, 0.0f, 1.0f)
			* (0.86f + 0.14f * sinf(now * 5.3f) * sinf(now * 2.1f + 1.0f));
		if (alpha < 3.0f)
			return;
		state.rendermode = kRenderTransTexture;
		state.renderamt = static_cast<int>(alpha);
		// A thin pale outline, or he can't be seen where it is dark
		const float pale = alpha / 105.0f;
		state.renderfx = kRenderFxGlowShell;
		state.rendercolor = { static_cast<BYTE>(46 * pale), static_cast<BYTE>(56 * pale), static_cast<BYTE>(66 * pale) };
		gIsShown = true;
	}
}

void Ghost::Register()
{
	gOn = G::Engine.pfnGetCvarPointer("smn_ghost");
	G::Engine.pfnAddCommand("smn_ghost_state", []
		{
			G::Engine.Con_Printf("Ghost: %s from %s, %.1f seconds, %d steps%s%s, the best %.1f with %d steps, %s\n", gRun.map.c_str(), gRun.from.c_str(), gRun.time, int(gRun.steps.size()),
				gRun.is_whole ? "" : ", not whole", gRun.counts ? "" : ", does not count", gBestTime, int(gBest.size()), gIsShown ? "in sight" : "not shown");
		});
}

void Ghost::OnMapStart()
{
	const char *const from = (*P::gGlobals)->startspot ? U::Ent::Str((*P::gGlobals)->startspot) : "";
	const bool is_change = *from && !gLeft.empty();
	const std::string map = Map();

	gFigure = {};
	gIsShown = false;
	if (gHasDone && is_change && gDone.counts && gDone.map != map)
		Finish(gDone, map);
	gHasDone = false;

	// A saved game or the way back into a map have told already where the run is.
	if (!gIsRunning)
	{
		gRun = {};
		gRun.from = is_change ? gLeft : "start";
		gRun.map = map;
		gRun.counts = (*P::gGlobals)->maxClients == 1 && !map.empty();
		gIsRunning = true;
	}
	if (IsOn() && gRun.counts)
		LoadBest();
	else
		gBest.clear();
}

void Ghost::OnMapEnd()
{
	gHasDone = gIsRunning && IsOn() && gRun.time > 1.0f;
	if (gHasDone)
		gDone = std::move(gRun);
	gLeft = Map();
	gRun = {};
	gIsRunning = false;
	gIsShown = false;
}

void Ghost::OnRestore()
{
	gIsRunning = false;
}

void Ghost::Spoil()
{
	gRun.counts = false;
	gBest.clear();
}

void Ghost::Frame(const ref_params_t *view)
{
	const float passed = std::clamp(view->time - gLastTime, 0.0f, 0.2f);
	gLastTime = view->time;
	if (!gIsRunning || view->paused || passed <= 0.0f)
		return;

	static bool s_was_on;
	if (IsOn() != s_was_on)
	{
		s_was_on = IsOn();
		if (s_was_on && gRun.time > 1.0f)
			gRun.is_whole = false; // The first part of the way is missing
		if (s_was_on && gRun.counts && gBest.empty())
			LoadBest();
	}

	gRun.time += passed;
	if (!IsOn())
	{
		gIsShown = false;
		return;
	}

	const auto me = CSimon::Instance().GetEntity();
	if (!me || !gRun.counts)
	{
		gIsShown = false;
		return;
	}

	if (me->v.movetype == MOVETYPE_NOCLIP || World::IsTimeFrozen() || Npc::IsPossessing())
	{
		Spoil();
		gIsShown = false;
		return;
	}

	Record(me);
	MoveFigure(Vector(view->vieworg[0], view->vieworg[1], view->vieworg[2]), view->time);
}

void Ghost::CreateEntities()
{
	if (gIsShown && IsOn())
		G::Engine.CL_CreateVisibleEntity(ET_NORMAL, &gFigure);
}

void Ghost::DrawHud()
{
	if (gMessage.empty())
		return;

	const float now = G::Engine.GetAbsoluteTime();
	if (gMessageAt < 0.0f)
		gMessageAt = now + 1.0f; // The picture fades in first
	const float age = now - gMessageAt;
	if (age > 6.0f)
	{
		gMessage.clear();
		return;
	}
	if (age < 0.0f)
		return;

	constexpr int SIZE = 16;
	U::Gfx::SetOpacity(std::clamp(age / 0.6f, 0.0f, 1.0f) * std::clamp((6.0f - age) / 1.2f, 0.0f, 1.0f));
	U::Gfx::SmearText((U::Gfx::Width() - U::Gfx::TextWidth(gMessage.c_str(), SIZE)) * 0.5f, 96.0f, gMessage.c_str(), SIZE, U::Gfx::Normal);
	U::Gfx::SetOpacity(1.0f);
}

// Two things for the saved game: how far the run was, and a number to find its steps again.
std::string Ghost::Lines()
{
	if (!IsOn() || !gIsRunning || !gRun.counts || gRun.map.empty())
		return {};

	gId = (gId + 1) & 0x7FFFFF;
	static const int s_session = static_cast<int>(GetTickCount() & 0xFF) << 23;
	const int id = (s_session | gId) & 0x7FFFFFFF;
	if (gRun.is_whole)
	{
		if (gKnown.size() >= 12)
			gKnown.erase(gKnown.begin());
		gKnown[id] = gRun;
	}
	return "race " + std::to_string(static_cast<int>(gRun.time * 1000.0f)) + ' ' + std::to_string(id) + ' ' + gRun.from + '~' + gRun.map + '\n';
}

bool Ghost::ReadLine(const std::string &key, int first, int second, const std::string &rest)
{
	if (key != "race")
		return false;

	const auto cut = rest.find('~');
	if (cut == std::string::npos || rest.substr(cut + 1) != Map())
		return true; // On the way to the next map

	gRun = {};
	if (const auto known = gKnown.find(second); known != gKnown.end())
		gRun = known->second;
	else
		gRun.is_whole = false;
	gRun.from = rest.substr(0, cut);
	gRun.map = rest.substr(cut + 1);
	gRun.time = first / 1000.0f;
	gIsRunning = true;
	return true;
}
