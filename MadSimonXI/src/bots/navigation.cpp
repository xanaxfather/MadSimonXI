#include "bots_internal.hpp"

#include <algorithm>
#include <queue>
#include <unordered_map>

#include "utils/ent_utils.hpp"

using namespace Bots;

//
// Finding the way. Whoever walks through the map leaves a trail, and the bots go
// along it: where a player has been, a bot can go as well. For everything beside the
// trail there is a search on a grid.
//

struct Crumb_t
{
	Vector feet;
	bool is_ladder = false, is_ducked = false;
	bool is_warp = false; // The player was put here, there is no way from the one before
	bool is_drop = false; // He fell here, after he had left the ground at the edge
	Vector edge = Vector(0, 0, 0);
};

struct Trail_t
{
	std::deque<Crumb_t> crumbs;
	int first = 0; // Number of the oldest one
	float moved = 0.0f;
	bool was_away = false; // Under water, where nobody follows
	bool is_falling = false;
	Vector edge = Vector(0, 0, 0);

	int Last() const { return first + static_cast<int>(crumbs.size()) - 1; }
	bool Has(int i) const { return i >= first && i <= Last(); }
	const Crumb_t &At(int i) const { return crumbs[i - first]; }
};

constexpr size_t MaxCrumbs = 400;
static Trail_t gTrails[5];

void Bots::ResetTrails()
{
	for (auto &&trail : gTrails)
		trail = {};
}

void Bots::LeaveTrails()
{
	for (int i = 1; i <= min((*P::gGlobals)->maxClients, 4); i++)
	{
		auto ent = U::Ent::Get(i);
		if (!IsPerson(ent) || !IsUp(ent) || ent->v.movetype == MOVETYPE_NOCLIP)
			continue;

		auto &trail = gTrails[i];
		if (IsSwimming(ent))
		{
			trail.was_away = true;
			continue;
		}
		const bool is_ladder = ent->v.movetype == MOVETYPE_FLY;
		if (!is_ladder && !(ent->v.flags & FL_ONGROUND))
		{
			// Some holes are hardly wider than a player, so the exact place matters.
			const Vector at = Feet(ent);
			if (!trail.is_falling && !trail.crumbs.empty() && !trail.was_away && at.z < trail.crumbs.back().feet.z - 20.0f)
				trail.is_falling = true, trail.edge = at;
			continue;
		}
		const bool has_fallen = std::exchange(trail.is_falling, false);

		Crumb_t crumb{ Feet(ent), is_ladder, (ent->v.flags & FL_DUCKING) != 0 };
		if (!trail.crumbs.empty())
		{
			const auto &before = trail.crumbs.back();
			const float dist = (before.feet - crumb.feet).Length(), height = crumb.feet.z - before.feet.z;
			if (dist < 40.0f && !trail.was_away)
			{
				trail.moved = Now();
				continue;
			}
			// Nobody runs that far, so it was a door to somewhere else. A long fall is slower.
			crumb.is_warp = std::exchange(trail.was_away, false) || dist > 160.0f + 700.0f * (Now() - trail.moved);
			crumb.is_drop = has_fallen && !crumb.is_warp && !is_ladder && height < -60.0f;
			crumb.edge = trail.edge;
			// Many ladders are a scene that ends at the other side, and nobody jumps that high.
			if (!is_ladder && !before.is_ladder)
				crumb.is_warp |= height > 70.0f || (height < -90.0f && !crumb.is_drop && Now() - trail.moved > 2.5f);
		}
		trail.moved = Now();
		trail.crumbs.push_back(crumb);
		if (trail.crumbs.size() > MaxCrumbs)
		{
			trail.crumbs.pop_front();
			trail.first++;
		}
	}
	for (auto &&trail : gTrails)
	{
		if (!trail.crumbs.empty() && Now() - trail.moved < 0.0f)
			trail.moved = Now();
	}
}

// Traces

static void Hull(const Vector &from, const Vector &to, bool ducked, TraceResult &tr)
{
	const Vector up(0.0f, 0.0f, ducked ? 18.0f : 36.0f);
	G::Server.pfnTraceHull(from + up, to + up, ignore_monsters, ducked ? head_hull : human_hull, nullptr, &tr);
	tr.vecEndPos = tr.vecEndPos - up;
}

static bool IsWater(const Vector &at)
{
	const int contents = G::Server.pfnPointContents(at);
	return (contents <= CONTENTS_WATER && contents >= CONTENTS_LAVA) || (contents <= -9 && contents >= -14); // Or a current
}

bool Bots::IsDeep(const Vector &feet) { return IsWater(feet + Vector(0.0f, 0.0f, 58.0f)); }

bool Bots::IsSwimming(const edict_t *ent)
{
	return ent->v.waterlevel > 2 || (ent->v.waterlevel == 2 && !(ent->v.flags & FL_ONGROUND));
}

bool Bots::Fits(const Vector &feet, bool ducked)
{
	TraceResult tr;
	Hull(feet + Vector(0.0f, 0.0f, 1.0f), feet + Vector(0.0f, 0.0f, 1.0f), ducked, tr);
	return !tr.fStartSolid && !tr.fAllSolid;
}

// One step of up to 32 units: up, across and down again.
bool Bots::StepTo(const Vector &from, const Vector &to, Vector &end, bool ducked)
{
	TraceResult tr;
	Vector at = from + Vector(0.0f, 0.0f, 1.0f);
	Hull(at, at + Vector(0.0f, 0.0f, StepHeight), ducked, tr);
	if (tr.fStartSolid)
		return false;
	const Vector high = tr.vecEndPos;

	Vector across(to.x, to.y, high.z);
	Hull(high, across, ducked, tr);
	if (tr.flFraction < 1.0f)
		return false;

	Hull(across, across - Vector(0.0f, 0.0f, 90.0f), ducked, tr);
	if (tr.fStartSolid || tr.flFraction >= 1.0f || tr.vecPlaneNormal.z < 0.7f)
		return false;
	if (IsDeep(tr.vecEndPos) && !IsDeep(from))
		return false; // They stay on land
	end = tr.vecEndPos;
	return true;
}

bool Bots::CanWalk(const Vector &from, const Vector &to, bool ducked)
{
	Vector way = to - from;
	const float height = way.z;
	way.z = 0.0f;
	const float dist = way.Length();
	if (dist > 700.0f || fabsf(height) > 40.0f + dist)
		return false;
	if (dist < 1.0f)
		return fabsf(height) < 40.0f;

	const Vector dir = way / dist;
	Vector at = from;
	for (float gone = 0.0f; gone < dist;)
	{
		const float step = min(28.0f, dist - gone);
		if (!StepTo(at, at + dir * step, at, ducked))
			return false;
		gone += step;
	}
	return fabsf(at.z - to.z) < 40.0f;
}

// A free place near to somebody, best where he does not look
bool Bots::SpotBeside(const edict_t *person, Vector &feet)
{
	const Vector at = Feet(person);
	const float yaw = person->v.v_angle.y;
	for (float dist : { 70.0f, 110.0f, 45.0f })
	{
		for (float turn : { 180.0f, 140.0f, -140.0f, 95.0f, -95.0f, 40.0f, -40.0f, 0.0f })
		{
			const Vector there = at + Forward(Vector(0.0f, yaw + turn, 0.0f)) * dist;
			Vector end;
			if (!StepTo(at, at + (there - at) * 0.5f, end) || !StepTo(end, there, end))
				continue;

			bool is_taken = false;
			for (auto &&other : gBots)
				is_taken |= other->Ent() && (Feet(other->Ent()) - end).Length() < 34.0f;
			for (int i = 1; i <= (*P::gGlobals)->maxClients; i++)
			{
				auto ent = U::Ent::Get(i);
				is_taken |= ent && ent != person && IsUp(ent) && (Feet(ent) - end).Length() < 34.0f;
			}
			if (is_taken)
				continue;
			feet = end;
			return true;
		}
	}

	// In a narrow place. Partners of the story can stand inside each other, players can not.
	if (IsCoop() || !Fits(at, false))
		return false;
	feet = at;
	return true;
}

//
// The search: A*, a few steps in each frame, for one bot at a time
//

struct Node_t
{
	Vector feet;
	int from;
	float cost;
	bool is_done;
};

static struct
{
	int bot = 0; // Its id, 0 if nobody is searching
	Vector goal = Vector(0, 0, 0);
	std::vector<Node_t> nodes;
	std::unordered_map<long long, int> known;
	std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> open;
	int best = 0;
	float best_dist = 0.0f;
} gSearch;

constexpr float Grid = 32.0f;
constexpr size_t MaxNodes = 1600;
constexpr int StepsPerFrame = 16;

static long long KeyOf(const Vector &feet)
{
	const auto part = [](float v, float size) { return static_cast<long long>(floorf(v / size) + 4096.0f) & 0x3FFF; };
	return part(feet.x, Grid) | part(feet.y, Grid) << 14 | part(feet.z, 48.0f) << 28;
}

static void StartSearch(Bot_t &bot, const Vector &goal)
{
	if (gSearch.bot)
		return; // Its turn comes
	gSearch.bot = bot.id;
	gSearch.goal = goal;
	gSearch.nodes.clear();
	gSearch.known.clear();
	gSearch.open = {};
	const Vector feet = Feet(bot.Ent());
	gSearch.nodes.push_back({ feet, -1, 0.0f, false });
	gSearch.known[KeyOf(feet)] = 0;
	gSearch.best = 0;
	gSearch.best_dist = (goal - feet).Length();
	gSearch.open.push({ gSearch.best_dist, 0 });
	bot.path_time = Now();
	bot.path_goal = goal;
}

static void EndSearch()
{
	for (auto &&bot : gBots)
	{
		if (bot->id != gSearch.bot)
			continue;
		std::vector<Vector> path;
		for (int i = gSearch.best; i > 0; i = gSearch.nodes[i].from)
			path.push_back(gSearch.nodes[i].feet);
		std::reverse(path.begin(), path.end());
		bot->path = std::move(path);
		bot->path_step = 0;
	}
	gSearch.bot = 0;
}

void Bots::Search()
{
	if (!gSearch.bot)
		return;

	static constexpr float c_dirs[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };
	for (int step = 0; step < StepsPerFrame; step++)
	{
		if (gSearch.open.empty() || gSearch.nodes.size() >= MaxNodes)
			return EndSearch();

		const int now = gSearch.open.top().second;
		gSearch.open.pop();
		if (std::exchange(gSearch.nodes[now].is_done, true))
			continue;

		const Vector feet = gSearch.nodes[now].feet;
		const float left = (gSearch.goal - feet).Length();
		if (left < gSearch.best_dist)
		{
			gSearch.best_dist = left;
			gSearch.best = now;
		}
		if (left < Grid * 1.5f)
		{
			gSearch.best = now;
			return EndSearch();
		}

		for (auto &&dir : c_dirs)
		{
			Vector end;
			if (!StepTo(feet, feet + Vector(dir[0] * Grid, dir[1] * Grid, 0.0f), end))
				continue;
			const float cost = gSearch.nodes[now].cost + (end - feet).Length();
			const auto [it, is_new] = gSearch.known.try_emplace(KeyOf(end), static_cast<int>(gSearch.nodes.size()));
			if (is_new)
				gSearch.nodes.push_back({ end, now, cost, false });
			else if (gSearch.nodes[it->second].is_done || gSearch.nodes[it->second].cost <= cost)
				continue;
			else
				gSearch.nodes[it->second] = { end, now, cost, false };
			gSearch.open.push({ cost + (gSearch.goal - end).Length() * 1.2f, it->second });
		}
	}
}

// Walking

static void Head(Bot_t &bot, const Vector &to, float speed, Command_t &command)
{
	Vector way = to - Feet(bot.Ent());
	way.z = 0.0f;
	const float dist = way.Length();
	if (dist > 1.0f)
		command.move = way / dist;
	command.speed = speed;
}

static float Flat(const Vector &a, const Vector &b)
{
	return Vector(a.x - b.x, a.y - b.y, 0.0f).Length();
}

// What the game takes for a fall. Players only, the partners of the story land softly.
static bool IsDeadly(const Bot_t &bot, float height)
{
	static cvar_t *const s_gravity = G::Engine.pfnGetCvarPointer("sv_gravity");
	const float speed = sqrtf(2.0f * (s_gravity ? s_gravity->value : 800.0f) * max(height, 0.0f));
	return bot.is_client && (speed - 580.0f) * 100.0f / (1024.0f - 580.0f) > bot.Ent()->v.health - 5.0f;
}

// Down where the player went down: slowly to that very place, or it runs across the hole.
static void DropDown(Bot_t &bot, const Crumb_t &crumb, Command_t &command)
{
	const Vector feet = Feet(bot.Ent());
	if (feet.z > crumb.edge.z && IsDeadly(bot, feet.z - crumb.feet.z))
	{
		CatchUp(bot, nullptr, "the way down is too deep");
		return;
	}
	// Ducked players are three times as slow, so that is slow enough.
	const float dist = Flat(crumb.edge, feet), least = command.duck && bot.is_client ? 320.0f : 80.0f;
	if (dist > 1.5f)
		Head(bot, crumb.edge, std::clamp(dist * 6.0f, least, 320.0f), command);
	command.sprint = command.hop = false;
	command.careful = true;
	bot.lost_since = 0.0f;
}

// Along what the search has found. False if there is nothing.
static bool AlongPath(Bot_t &bot, const Vector &goal, float speed, Command_t &command)
{
	const Vector feet = Feet(bot.Ent());
	while (bot.path_step < bot.path.size() && Flat(bot.path[bot.path_step], feet) < 20.0f)
		bot.path_step++;

	const bool is_old = (bot.path_goal - goal).Length() > 120.0f || bot.path_step >= bot.path.size();
	if (is_old && Now() - bot.path_time > 1.2f)
		StartSearch(bot, goal);

	if (bot.path_step >= bot.path.size())
		return false;
	Head(bot, bot.path[bot.path_step], speed, command);
	return true;
}

bool Bots::WalkTo(Bot_t &bot, const Vector &goal, float distance, Command_t &command)
{
	const Vector feet = Feet(bot.Ent());
	if (Flat(goal, feet) < distance && fabsf(goal.z - feet.z) < 72.0f)
		return true;

	if (Now() > bot.walk_check)
	{
		bot.walk_check = Now() + 0.25f;
		bot.is_direct = CanWalk(feet, goal);
	}
	if (bot.is_direct)
		Head(bot, goal, 320.0f, command);
	else if (!AlongPath(bot, goal, 320.0f, command) && !gSearch.bot)
		Head(bot, goal, 200.0f, command);
	return false;
}

bool Bots::CatchUp(Bot_t &bot, edict_t *leader, const char *reason)
{
	if (!leader)
		leader = LeaderOf(bot);
	auto ent = bot.Ent();
	Vector feet;
	if (!leader || !ent || !SpotBeside(leader, feet))
		return false;

	NoteWarp(bot, Feet(ent), feet, reason);
	if (bot.is_client)
	{
		G::Server.pfnSetOrigin(ent, feet + Vector(0.0f, 0.0f, 37.0f));
		ent->v.velocity = Vector(0.0f, 0.0f, 0.0f);
	}
	else
	{
		PlaceAt(bot, feet);
	}
	bot.path.clear();
	bot.crumb = -1;
	bot.stuck_total = 0.0f;
	bot.stuck_at = feet;
	bot.lost_since = 0.0f;
	bot.last_warp = Now();
	bot.walk_check = 0.0f;
	return true;
}

// Back along the way a player has come, which is known to lead somewhere. False if there is
// none, or if the danger stands in it.
bool Bots::RunBack(Bot_t &bot, int whose, const Vector &danger, Command_t &command)
{
	const auto &trail = gTrails[std::clamp(whose, 0, 4)];
	const Vector feet = Feet(bot.Ent());
	if (Now() > bot.back_check)
	{
		bot.back_check = Now() + 0.25f;
		bot.back_crumb = -1;
		int best = -1;
		float best_dist = 400.0f;
		for (int i = trail.Last(); i >= trail.first; i--)
		{
			const float dist = (trail.At(i).feet - feet).Length();
			if (dist < best_dist)
				best = i, best_dist = dist;
		}
		for (int back = 6; best >= 0 && back > 0; back -= back > 2 ? 2 : 1)
		{
			bool is_plain = trail.Has(best - back);
			for (int i = best - back; is_plain && i <= best; i++)
				is_plain = !trail.At(i).is_warp && !trail.At(i).is_ladder;
			if (!is_plain || !CanWalk(feet, trail.At(best - back).feet))
				continue;
			const Vector way = trail.At(best - back).feet - feet, to = danger - feet;
			if (way.x * to.x + way.y * to.y < 0.3f * way.Length() * to.Length())
				bot.back_crumb = best - back;
			break;
		}
	}
	if (!trail.Has(bot.back_crumb))
		return false;
	Head(bot, trail.At(bot.back_crumb).feet, 330.0f, command);
	return true;
}

void Bots::Follow(Bot_t &bot, edict_t *leader, float distance, Command_t &command)
{
	auto ent = bot.Ent();
	const Vector feet = Feet(ent), goal = Feet(leader);
	const float dist = (goal - feet).Length();
	const int whose = U::Ent::IndexOf(leader);
	auto &trail = gTrails[std::clamp(whose, 0, 4)];
	if (bot.trail != whose)
	{
		bot.trail = whose;
		bot.crumb = -1;
	}

	const bool is_low = !Fits(feet, false); // Where nobody can stand up
	command.duck |= is_low;

	if (Now() > bot.walk_check)
	{
		bot.walk_check = Now() + 0.2f;
		bot.is_direct = CanWalk(feet, goal, is_low);

		// Cut corners, but never past a ladder or a door to somewhere else.
		if (!bot.is_direct && trail.Has(bot.crumb))
		{
			for (int ahead = 6; ahead > 0; ahead -= 2)
			{
				bool is_plain = trail.Has(bot.crumb + ahead);
				for (int i = bot.crumb; is_plain && i <= bot.crumb + ahead; i++)
					is_plain = !trail.At(i).is_warp && !trail.At(i).is_ladder && !trail.At(i).is_drop;
				if (is_plain && CanWalk(feet, trail.At(bot.crumb + ahead).feet, is_low))
				{
					bot.crumb += ahead;
					break;
				}
			}
		}
		else if (!bot.is_direct)
		{
			// Back to the trail, where it is the newest
			int tries = 0;
			for (int i = trail.Last(); i >= trail.first && tries < 12; i--)
			{
				const Vector &at = trail.At(i).feet;
				if ((at - feet).Length() > 400.0f)
					continue;
				// Too far below or above to walk there. Below a hole there were enough of them to use
				// up all tries, and whoever had run past it never found back to it.
				if (fabsf(at.z - feet.z) > Flat(at, feet) + 56.0f)
					continue;
				tries++;
				if (CanWalk(feet, trail.At(i).feet, is_low))
				{
					bot.crumb = i;
					break;
				}
			}
		}
	}

	const float speed = dist > distance * 1.6f ? 320.0f : dist > distance * 1.2f ? 240.0f : 160.0f;
	if (bot.is_direct)
	{
		bot.crumb = -1;
		bot.lost_since = 0.0f;
		if (Flat(goal, feet) > distance)
			Head(bot, goal, speed, command);
		return;
	}

	// It stands above or below, like on stairs
	if (trail.Has(bot.crumb))
	{
		const auto *crumb = &trail.At(bot.crumb);
		if (Flat(crumb->feet, feet) < 24.0f && fabsf(crumb->feet.z - feet.z) < (crumb->is_ladder ? 20.0f : 56.0f))
		{
			bot.crumb++;
			if (trail.Has(bot.crumb) && trail.At(bot.crumb).is_warp)
			{
				CatchUp(bot, nullptr, "the player was moved by the map here");
				return;
			}
		}
		if (trail.Has(bot.crumb))
		{
			crumb = &trail.At(bot.crumb);
			if (crumb->is_drop && feet.z > crumb->feet.z + 56.0f)
			{
				command.duck |= trail.Has(bot.crumb - 1) && trail.At(bot.crumb - 1).is_ducked;
				return DropDown(bot, *crumb, command);
			}
			Head(bot, crumb->feet, 320.0f, command);
			for (int i = bot.crumb; i <= bot.crumb + 8 && trail.Has(i); i++)
				command.careful |= trail.At(i).is_drop;
			command.duck |= crumb->is_ducked;
			if (crumb->is_ladder || (bot.crumb > trail.first && trail.At(bot.crumb - 1).is_ladder))
				command.climb = crumb->feet.z > feet.z + 4.0f ? 1.0f : crumb->feet.z < feet.z - 4.0f ? -1.0f : 0.0f;
			bot.lost_since = 0.0f;
			return;
		}
		bot.crumb = -1;
	}

	if (!bot.lost_since)
		bot.lost_since = Now();
	if (!AlongPath(bot, goal, 320.0f, command) && !gSearch.bot && dist > distance)
		Head(bot, goal, 200.0f, command);
}

// A door in the way that belongs to nobody's plan
static bool OpenDoor(Bot_t &bot, const Vector &dir)
{
	auto ent = bot.Ent();
	TraceResult tr;
	G::Server.pfnTraceLine(Middle(ent), Middle(ent) + dir * 72.0f, ignore_monsters, ent, &tr);
	auto door = tr.flFraction < 1.0f ? tr.pHit : nullptr;
	if (!door || door->free || !door->pvPrivateData || strncmp(U::Ent::Str(door->v.classname), "func_door", 9) || door->v.targetname || door->v.target)
		return false;
	auto who = bot.is_client ? ent : LeaderOf(bot);
	if (who)
		G::EntityInterface.pfnUse(door, who);
	return true;
}

void Bots::Unstick(Bot_t &bot, Command_t &command)
{
	auto ent = bot.Ent();
	const Vector feet = Feet(ent);
	const bool wants = command.speed > 50.0f && command.move.Length() > 0.1f;
	// A jump on the spot is no way out. It counted as one, so they jumped forever. Ladders go higher.
	const Vector way = feet - bot.stuck_at;

	if (!wants || Vector(way.x, way.y, 0.0f).Length() > 24.0f || fabsf(way.z) > 60.0f)
	{
		bot.stuck_at = feet;
		bot.stuck_time = Now();
		if (wants)
			bot.stuck_total = max(0.0f, bot.stuck_total - 0.5f);
	}
	else if (Now() - bot.stuck_time > 0.6f)
	{
		bot.stuck_time = Now();
		bot.stuck_total += 0.6f;

		if (!OpenDoor(bot, command.move))
		{
			// Something else each time
			switch (static_cast<int>(bot.stuck_total / 0.6f) % 4)
			{
			case 1: bot.jump_until = Now() + 0.1f; break;
			case 2: bot.side = Random(0.0f, 1.0f) < 0.5f ? 1.0f : -1.0f; bot.side_until = Now() + 0.5f; break;
			case 3: bot.duck_until = Now() + 0.9f; break;
			default: bot.path.clear(); bot.path_time = -100.0f; bot.crumb = -1; break;
			}
		}
	}

	if (Now() < bot.side_until)
		command.move = (command.move * 0.4f + Vector(-command.move.y, command.move.x, 0.0f) * bot.side).Normalize();
	command.jump |= Now() < bot.jump_until;
	command.duck |= Now() < bot.duck_until;
	command.jump |= IsDeep(feet); // Up, where the air is
}
