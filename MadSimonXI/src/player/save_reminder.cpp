#include "save_reminder.hpp"

#include "common/comfort.hpp"
#include "fixes/patch.hpp"
#include "log/session_log.hpp"
#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using Fixes::Member;

constexpr float HintTime = 30.0f; // How long a hint stays
constexpr float Height = 34.0f;   // Of the trail above the floor
constexpr float UnitsPerMeter = 39.37f;

static BYTE *gServer;
static bool gHasGraph;

static float gSince;    // Seconds of play since the last save or load
static float gNextAt;   // When to remind, in seconds of gSince
static float gHintUntil = -1.0f;
static float gLastTime;

// The way to the nearest tape recorder, from the player on
static std::vector<Vector> gRoute;
static float gRouteLength;
static float gNextRoute;
static bool gHasTarget;

namespace
{
	struct Wisp_t
	{
		float along, speed, phase, size;
	};
}

static std::vector<Wisp_t> gWisps;
static float gNextWisp;

static bool IsHintOn()
{
	return G::Engine.GetClientTime() < gHintUntil;
}

static int Style()
{
	return static_cast<int>(Comfort::Value(Comfort::SAVE_HINT));
}

// Saves and loads

static int(__cdecl *orgSaveGameSlot)(const char *, const char *);
static int(__cdecl *orgHostLoad)(const char *);

static void Saved()
{
	gSince = 0.0f;
	gNextAt = 0.0f;
	gHintUntil = -1.0f;
	gWisps.clear();
}

static int __cdecl hkSaveGameSlot(const char *name, const char *comment)
{
	Session::BeforeSave();
	const int result = orgSaveGameSlot(name, comment);
	Session::OnSave(name, result != 0);
	if (result)
		Saved();
	return result;
}

static int s_start = -1, s_end = -1;

static int __cdecl hkHostLoad(const char *name)
{
	Saved();
	s_start = s_end = -1; // Another map, perhaps
	Session::OnLoad(name);
	const int result = orgHostLoad(name);
	if (!result)
		Session::Note(Session::SAVE, "Loading \"%s\" did not work", name ? name : "");
	return result;
}

// The node graph of the map, which the monsters walk on

static void *Graph()
{
	return gServer + 0x2238B0;
}

static bool IsGraphReady()
{
	auto graph = Graph();
	return gHasGraph && Member<int>(graph, 0) && Member<int>(graph, 4) && Member<void *>(graph, 0xC) && Member<int>(graph, 0x18) > 0;
}

static int NearestNode(const Vector &origin)
{
	return reinterpret_cast<int(__thiscall *)(void *, const Vector &, int)>(gServer + 0xCCEA0)(Graph(), origin, 1); // Land nodes
}

static Vector NodeAt(int node)
{
	return *reinterpret_cast<Vector *>(Member<BYTE *>(Graph(), 0xC) + node * 0x58);
}

// As a person who opens doors
static int Path(int *path, int start, int end)
{
	return reinterpret_cast<int(__thiscall *)(void *, int *, int, int, int, int)>(gServer + 0xCD5E0)(Graph(), path, start, end, 1, (1 << 6) | (1 << 8) | (1 << 9));
}

// Graphs of maps are often in parts: then the node nearest to the target that can be
// walked to, and from there straight on. Asked again only when a node changes.
static int s_goal = -1;

static int Reachable(int start, int end, const Vector &target)
{
	if (start == s_start && end == s_end)
		return s_goal;

	s_start = start, s_end = end, s_goal = end;
	int path[10];
	if (start < 0 || end < 0 || start == end || Path(path, start, end) > 0)
		return s_goal;

	std::vector<std::pair<float, int>> nodes;
	for (int i = 0; i < Member<int>(Graph(), 0x18); i++)
		nodes.push_back({ (NodeAt(i) - target).Length(), i });
	std::sort(nodes.begin(), nodes.end());

	s_goal = start;
	for (auto [distance, node] : nodes)
	{
		if (node == start || Path(path, start, node) > 0)
		{
			s_goal = node;
			break;
		}
	}
	return s_goal;
}

static edict_t *Player()
{
	auto player = U::Ent::Get(1);
	return player && !player->free && player->pvPrivateData ? player : nullptr;
}

static edict_t *NearestRecorder(const Vector &from)
{
	edict_t *best = nullptr;
	float best_distance = 0.0f;

	for (int i = 2; i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);
		if (!ent || ent->free || strcmp(U::Ent::Str(ent->v.classname), "tape_recorder"))
			continue;

		const float distance = ((ent->v.absmin + ent->v.absmax) * 0.5f - from).Length();
		if (!best || distance < best_distance)
			best = ent, best_distance = distance;
	}

	return best;
}

static void FindRoute()
{
	gRoute.clear();
	gRouteLength = 0.0f;

	auto player = Player();
	auto recorder = player ? NearestRecorder(player->v.origin) : nullptr;
	gHasTarget = recorder != nullptr;
	if (!recorder)
		return;

	const Vector feet = player->v.origin + Vector(0, 0, player->v.mins.z);
	Vector target = (recorder->v.absmin + recorder->v.absmax) * 0.5f;
	target.z = recorder->v.absmin.z;

	gRoute.push_back(feet);

	if (IsGraphReady())
	{
		const int start = NearestNode(player->v.origin);
		int path[10] = {};
		const int goal = Reachable(start, NearestNode(target), target);
		const int count = start >= 0 && goal >= 0 && start != goal ? Path(path, start, goal) : 0;

		for (int i = 0; i < min(count, 10); i++)
		{
			// The first node may be behind the player.
			if (i == 0 && count > 1 && (NodeAt(path[1]) - feet).Length() < (NodeAt(path[1]) - NodeAt(path[0])).Length())
				continue;
			gRoute.push_back(NodeAt(path[i]));
		}

		// A path that was cut off ends at its last node, the rest is found on the way.
		if (count < 10)
			gRoute.push_back(target);
	}
	else
		gRoute.push_back(target);

	for (size_t i = 1; i < gRoute.size(); i++)
		gRouteLength += (gRoute[i] - gRoute[i - 1]).Length();
}

static Vector PointAlong(float along)
{
	for (size_t i = 1; i < gRoute.size(); i++)
	{
		const float leg = (gRoute[i] - gRoute[i - 1]).Length();
		if (along <= leg || i + 1 == gRoute.size())
			return gRoute[i - 1] + (gRoute[i] - gRoute[i - 1]) * (leg > 0.0f ? min(along / leg, 1.0f) : 0.0f);
		along -= leg;
	}
	return gRoute.empty() ? Vector(0, 0, 0) : gRoute.back();
}

// Where to walk: the first point of the route that is a few steps away.
static Vector Heading()
{
	return PointAlong(min(gRouteLength, 160.0f));
}

// Degrees to the right of where the player looks, -180 to 180.
static float Bearing(const Vector &to)
{
	auto player = Player();
	Vector angles;
	G::Engine.GetViewAngles(angles);
	const Vector d = to - (player ? player->v.origin : Vector(0, 0, 0));
	const float yaw = atan2f(d.y, d.x) * 180.0f / 3.14159265f;
	return remainderf(angles.y - yaw, 360.0f);
}

// Messages, in the words of the game

static void Say(const std::string &text)
{
	if (auto player = Player())
		reinterpret_cast<void(__cdecl *)(void *, const char *, int, int)>(gServer + 0x119810)(player->pvPrivateData, text.c_str(), 2, 0);
}

static std::string Directions()
{
	const float bearing = Bearing(Heading());
	const char *where = fabsf(bearing) < 45.0f ? "up ahead" : fabsf(bearing) > 135.0f ? "back the way I came" : bearing > 0.0f ? "off to my right" : "off to my left";

	auto player = Player();
	const float rise = gRoute.empty() || !player ? 0.0f : gRoute.back().z - (player->v.origin.z + player->v.mins.z);
	const char *level = rise > 96.0f ? ", upstairs" : rise < -96.0f ? ", downstairs" : "";
	const char *distance = gRouteLength < 600.0f ? ", not far from here" : gRouteLength > 3000.0f ? ", quite a way from here" : "";

	return std::string("There was a tape recorder ") + where + level + distance + ".";
}

static void ShowHint(bool is_reminder)
{
	FindRoute();
	gNextRoute = G::Engine.GetClientTime() + 0.5f;

	const std::string first = is_reminder ? "I haven't saved in a while. " : "";
	if (!gHasTarget)
		return Say(first + "I should look for a tape recorder.");

	gHintUntil = G::Engine.GetClientTime() + HintTime;
	gWisps.clear();

	if (Style() == 2)
		Say(first + Directions());
	else if (is_reminder)
		Say("I haven't saved in a while.");
}

void SaveHint::Update()
{
	const float now = G::Engine.GetClientTime();
	const float step = now - gLastTime;
	gLastTime = now;

	if (!gServer || !Player())
		return;

	if (step > 0.0f && step < 0.25f)
		gSince += step;

	const float minutes = Comfort::Value(Comfort::SAVE_REMINDER);
	if (minutes > 0.0f && gSince >= (gNextAt > 0.0f ? gNextAt : minutes * 60.0f))
	{
		gNextAt = gSince + minutes * 60.0f;
		ShowHint(true);
	}

	if (IsHintOn() && now >= gNextRoute)
	{
		FindRoute();
		gNextRoute = now + 0.5f;
	}
}

// The compass: a line at the top with a mark for the way to go

void SaveHint::Draw()
{
	if (!IsHintOn() || Style() != 3 || gRoute.size() < 2)
		return;

	using namespace U::Gfx;

	const float left_time = gHintUntil - G::Engine.GetClientTime();
	const float alpha = std::clamp(min(HintTime - left_time, left_time), 0.0f, 1.0f);
	SetOpacity(alpha);

	constexpr float Span = 300.0f, Range = 90.0f, Y = 64.0f;
	const float center = Width() / 2.0f, left = center - Span / 2.0f;

	// The line, gone at both ends, with a tick every 15 degrees
	FadeIn(left, Y, Span / 2.0f, 1.0f, Normal, 0.45f);
	Fade(center, Y, Span / 2.0f, 1.0f, Normal, 0.45f);
	for (int degrees = -90; degrees <= 90; degrees += 15)
	{
		const float x = center + degrees / Range * Span / 2.0f;
		const float fade = 1.0f - fabsf(static_cast<float>(degrees)) / 100.0f;
		Rect(x, Y - (degrees % 45 ? 2.0f : 4.0f), 1.0f, degrees % 45 ? 2.0f : 4.0f, Normal, 0.4f * fade);
	}

	// The mark, at the edge with a pulse when the way is out of view
	const float bearing = Bearing(Heading());
	const bool is_outside = fabsf(bearing) > Range;
	const float x = center + std::clamp(bearing, -Range, Range) / Range * Span / 2.0f;
	const float pulse = is_outside ? 0.6f + 0.4f * sinf(G::Engine.GetClientTime() * 6.0f) : 1.0f;

	for (float r = 7.0f; r >= 3.0f; r -= 2.0f)
		Rect(x - r, Y - r, r * 2.0f, r * 2.0f, Color(150, 22, 16), 0.12f * pulse);
	Rect(x - 2.0f, Y - 2.0f, 4.0f, 4.0f, White, 0.95f * pulse);

	if (is_outside)
		SmearText(bearing < 0.0f ? x - 18.0f : x + 9.0f, Y - 9.0f, bearing < 0.0f ? "<" : ">", 14, White);

	const std::string text = "SAVE  " + std::to_string(static_cast<int>(gRouteLength / UnitsPerMeter + 0.5f)) + " M";
	SmearText(center - TextWidth(text.c_str(), 13) / 2.0f, Y + 10.0f, text.c_str(), 13, Normal);

	SetOpacity(1.0f);
}

// The trail: wisps of red smoke that drift along the way, as in Killing Floor

void SaveHint::DrawWorld()
{
	if (!IsHintOn() || Style() != 1 || gRoute.size() < 2)
	{
		gWisps.clear();
		return;
	}

	const float now = G::Engine.GetClientTime();
	static float s_last;
	const float step = std::clamp(now - s_last, 0.0f, 0.1f);
	s_last = now;

	// New ones start in front of the player, a few each second
	if (now >= gNextWisp)
	{
		gNextWisp = now + 0.045f;
		gWisps.push_back({ 48.0f, 300.0f + (rand() % 100), static_cast<float>(rand() % 628) / 100.0f, 14.0f + (rand() % 10) });
	}

	const float left_time = gHintUntil - now;
	const float fade = std::clamp(min(HintTime - left_time, left_time), 0.0f, 1.0f);

	Vector angles, forward, right, up;
	G::Engine.GetViewAngles(angles);
	G::Engine.pfnAngleVectors(angles, forward, right, up);

	std::vector<U::Gfx::Puff_t> puffs;
	const float end = min(gRouteLength, 1400.0f); // As far as it makes sense to see

	for (auto it = gWisps.begin(); it != gWisps.end();)
	{
		it->along += it->speed * step;
		if (it->along > end)
		{
			it = gWisps.erase(it);
			continue;
		}

		const float t = it->along / max(end, 1.0f);
		const float wobble = sinf(now * 2.3f + it->phase) * 6.0f;
		Vector at = PointAlong(it->along) + Vector(0, 0, Height + sinf(now * 1.7f + it->phase * 2.0f) * 4.0f);
		at = at + right * wobble;

		// Faint close to the eyes, so that it leads and does not blind
		const float alpha = fade * std::clamp((it->along - 48.0f) / 260.0f, 0.0f, 1.0f) * (1.0f - t * t) * 0.5f;
		const float size = it->size * (1.0f + t * 1.5f);

		// A bright core in a wider haze
		puffs.push_back({ { at.x, at.y, at.z }, size * 2.2f, Color(120, 12, 8), alpha * 0.45f });
		puffs.push_back({ { at.x, at.y, at.z }, size, Color(235, 50, 30), alpha });
		++it;
	}

	U::Gfx::Puffs(puffs, &right.x, &up.x, true);
}

void SaveHint::Reset()
{
	s_start = s_end = -1;
	gWisps.clear();
	gRoute.clear();
	gHintUntil = -1.0f;
}

void SaveHint::Register()
{
	G::Engine.pfnAddCommand("smn_save_hint", []
	{
		if (!gServer || !Player())
			return;
		ShowHint(false);
		if (gHasTarget)
			G::Engine.Con_Printf("Tape recorder %.0f m away, %d points, hint %d\n", gRouteLength / UnitsPerMeter, static_cast<int>(gRoute.size()), Style());
	});
}

bool SaveHint::Install()
{
	const Fixes::Module engine(M::GetEngine()), server(M::GetModLib());
	gServer = server.At<BYTE>(0);

	static constexpr BYTE c_near[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10, 0x53, 0x56 };
	static constexpr BYTE c_path[] = { 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x4C, 0x03, 0x00 };
	gHasGraph = !memcmp(server.At(0xCCEA0), c_near, sizeof(c_near)) && !memcmp(server.At(0xCD5E0), c_path, sizeof(c_path));

	static constexpr BYTE c_save[] = { 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x8C, 0x02, 0x00, 0x00 };
	static constexpr BYTE c_load[] = { 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x90, 0x01, 0x00, 0x00 };
	if (memcmp(engine.At(0x825D5), c_save, sizeof(c_save)) || memcmp(engine.At(0x82E53), c_load, sizeof(c_load)))
	{
		gServer = nullptr;
		return false;
	}

	return engine.Hook(0x825D5, hkSaveGameSlot, &orgSaveGameSlot) && engine.Hook(0x82E53, hkHostLoad, &orgHostLoad);
}
