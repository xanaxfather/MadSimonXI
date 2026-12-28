#include "ladders.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "fixes/patch.hpp"

#include "utils/ent_utils.hpp"

using Fixes::Member;
using Ladders::Box_t;

static std::vector<Box_t> gBoxes;
static float gNextSearch;

static Vector Forward(float yaw)
{
	yaw *= 3.14159265f / 180.0f;
	return Vector(std::cos(yaw), std::sin(yaw), 0.0f);
}

static bool IsClass(const edict_t *ent, const char *name)
{
	return ent && !std::strcmp(U::Ent::Str(ent->v.classname), name);
}

static edict_t *FindByName(const char *name)
{
	for (int i = 1; *name && i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);
		if (ent && !std::strcmp(U::Ent::Str(ent->v.targetname), name))
			return ent;
	}

	return nullptr;
}

bool Box_t::Holds(const Vector &origin, const Vector &mins, const Vector &maxs) const
{
	const Vector delta = origin - center;
	const float depth = DotProduct(delta, forward);

	// In front of the line only one unit counts, so a short jump is enough to get
	// off.
	return depth > -(half_depth + Gap + 1.0f) && depth < half_depth + maxs.x
		&& std::fabs(DotProduct(delta, right)) < half_width + maxs.y
		&& delta.z + maxs.z > -half_height && delta.z + mins.z < half_height;
}

bool Box_t::IsOpen() const
{
	if (manager->free || manager->serialnumber != serials[2])
		return false;

	for (int i = 0; i < 2; i++)
	{
		if (brushes[i] && !brushes[i]->free && brushes[i]->serialnumber == serials[i])
			return true;
	}

	return false;
}

// Whether somebody fits from the bottom to a little above the top floor, and from
// there to where the scene would have let the player go.
static bool IsPathClear(const Vector &line, float bottom, float top, const edict_t *exit, int hull, float half, edict_t *ignore)
{
	TraceResult trace;
	auto is_clear = [&](const Vector &from, const Vector &to)
		{
			G::Server.pfnTraceHull(from, to, ignore_monsters, hull, ignore, &trace);
			return !trace.fStartSolid && !trace.fAllSolid && trace.flFraction == 1.0f;
		};

	const Vector over(line.x, line.y, top + 18.0f + half + 1.0f);

	return is_clear(Vector(line.x, line.y, bottom + half + 1.0f), over)
		&& (!exit || is_clear(over, Vector(exit->v.origin.x, exit->v.origin.y, over.z)));
}

static bool Measure(edict_t *manager, Box_t &box)
{
	constexpr int HumanHull = 1, HeadHull = 3;

	const char *name = U::Ent::Str(manager->v.targetname);
	if (!*name || !manager->v.model || !manager->pvPrivateData)
		return false;

	box = {};
	box.forward = Forward(manager->v.angles.y);
	box.right = Vector(box.forward.y, -box.forward.x, 0.0f);

	// The brushes stand on the ladder, so they tell its depth and width.
	float front = 99999.0f, back = -99999.0f, left = 99999.0f, right = -99999.0f, brush_top = -99999.0f;
	int count = 0;

	for (int i = 1; i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);
		if (!IsClass(ent, "cof_ladder_manager_use") || std::strcmp(U::Ent::Str(ent->v.target), name) != 0)
			continue;

		if (count < 2)
		{
			box.brushes[count] = ent;
			box.serials[count++] = ent->serialnumber;
		}

		for (int k = 0; k < 4; k++)
		{
			const Vector corner(
				ent->v.origin.x - manager->v.origin.x + ((k & 1) ? ent->v.maxs.x : ent->v.mins.x),
				ent->v.origin.y - manager->v.origin.y + ((k & 2) ? ent->v.maxs.y : ent->v.mins.y), 0.0f);

			front = min(front, DotProduct(corner, box.forward));
			back = max(back, DotProduct(corner, box.forward));
			left = min(left, DotProduct(corner, box.right));
			right = max(right, DotProduct(corner, box.right));
		}

		brush_top = max(brush_top, ent->v.origin.z + ent->v.maxs.z);
	}

	if (!count)
		return false;

	const float bottom = manager->v.origin.z;
	float top = brush_top - 2.0f;

	auto exit = FindByName(U::Ent::Str(Member<string_t>(manager->pvPrivateData, 0x10C)));
	if (exit)
	{
		TraceResult trace;
		const Vector from = exit->v.origin + Vector(0.0f, 0.0f, 37.0f);
		G::Server.pfnTraceHull(from, from - Vector(0.0f, 0.0f, 64.0f), ignore_monsters, HumanHull, manager, &trace);
		top = trace.vecEndPos.z - 36.0f;
	}

	// The scene takes the player up one unit in front of the ladder.
	const float depth = front - 17.0f;
	const float side = (left + right) * 0.5f;
	const Vector line = manager->v.origin + box.forward * depth + box.right * side;

	// Where only somebody who ducks fits over the edge, the player has to duck.
	if (!IsPathClear(line, bottom, top, exit, HumanHull, 36.0f, manager) && !IsPathClear(line, bottom, top, exit, HeadHull, 18.0f, manager))
		return false;

	box.half_depth = std::ceil((back - (depth + Box_t::Gap)) * 0.5f);
	box.half_width = std::ceil((right - left) * 0.5f);
	box.half_height = std::floor((top - bottom) * 0.5f);

	if (box.half_depth < 1.0f || box.half_width < 1.0f || box.half_height < 16.0f)
		return false;

	box.center = manager->v.origin + box.forward * (depth + Box_t::Gap + box.half_depth) + box.right * side;
	box.center.z = std::floor(bottom) + box.half_height;

	box.manager = manager;
	box.serials[2] = manager->serialnumber;
	return true;
}

bool Ladders::IsConverted(const edict_t *manager)
{
	return std::any_of(gBoxes.begin(), gBoxes.end(), [manager](const Box_t &box) { return box.manager == manager && box.IsOpen(); });
}

void Ladders::Clear()
{
	gBoxes.clear();
	gNextSearch = 0.0f;
}

const Box_t *Ladders::Find(const Vector &origin, const Vector &mins, const Vector &maxs)
{
	for (auto &&box : gBoxes)
	{
		if (box.Holds(origin, mins, maxs) && box.IsOpen())
			return &box;
	}

	return nullptr;
}

// A ladder sets something off at the end of its scene, like a scare. Here that is
// when the player gets off somewhere else than where the climb began.
static void FireTarget(Box_t &box, edict_t *player)
{
	const char *target = U::Ent::Str(box.manager->v.target);
	if (!*target || !box.IsOpen())
		return;

	auto activator = static_cast<CBaseEntity *>(player->pvPrivateData);
	const float feet = player->v.origin.z + player->v.mins.z;

	if (player->v.movetype == MOVETYPE_FLY && box.Holds(player->v.origin, player->v.mins, player->v.maxs))
	{
		if (!box.is_climbed)
			box.climbed_from = feet;
		box.is_climbed = true;
	}
	else if (box.is_climbed)
	{
		box.is_climbed = false;

		if (std::fabs(feet - box.climbed_from) >= 48.0f)
			P::FireTargets(target, activator, activator, USE_TOGGLE, 0.0f);
	}
}

void Ladders::Update(edict_t *player)
{
	const float now = (*P::gGlobals)->time;

	// Again from time to time: a ladder can be blocked at first, or appear later.
	if (now >= gNextSearch || now < gNextSearch - 10.0f)
	{
		gNextSearch = now + 3.0f;

		for (int i = 1; i < U::Ent::Count(); i++)
		{
			auto ent = U::Ent::Get(i);
			if (!IsClass(ent, "cof_ladder_manager") || IsConverted(ent))
				continue;

			Box_t box;
			if (Measure(ent, box))
				gBoxes.push_back(box);
		}
	}

	for (size_t i = 0; i < gBoxes.size(); i++)
		FireTarget(gBoxes[i], player);
}
