#include "entedit.hpp"
#include "chaos/events.hpp"
#include "utils/catalog.hpp"

#include <algorithm>
#include <cstdarg>
#include <string>
#include <vector>

#include "common/simon.h"
#include "common/viewer.hpp"

#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

// An edict slot is reused after its entity is removed, the serial number tells
// the two entities apart.
struct EntRef_t
{
	int index = 0;
	int serial = 0;

	EntRef_t() = default;
	EntRef_t(const edict_t *ent) : index(U::Ent::IndexOf(ent)), serial(ent->serialnumber) {}

	edict_t *Get() const
	{
		auto ent = index > 0 ? U::Ent::Get(index) : nullptr;
		return (ent && ent->serialnumber == serial) ? ent : nullptr;
	}
};

struct Frozen_t
{
	EntRef_t ref;
	int movetype;
	float framerate;
	float think_delay; // Time that was left until the next think, 0 if there was none
	Vector velocity;
	Vector avelocity;

	// Held while frozen: the game turns monsters back from time to time, even
	// those that do not think.
	Vector angles;
	int sequence;
	float frame;
};

static cvar_t *gInspect;

static EntRef_t gSelected;
static std::vector<Frozen_t> gFrozen;

static EntRef_t gGrabbed;
static float gGrabDistance;
static Vector gGrabOffset; // From the grabbed point to the entity's origin

// Pushers (doors, trains) think in their own local time.
static float GetThinkTime(const edict_t *ent)
{
	return ent->v.movetype == MOVETYPE_PUSH ? ent->v.ltime : (*P::gGlobals)->time;
}

static Vector GetForward()
{
	Vector forward;
	CSimon::Instance().GetViewVectors(&forward);
	return forward;
}

//
// Distance along the ray to the box, or a negative value if the ray misses it.
// Boxes around the start point are ignored: standing inside of a trigger should
// not make it the only thing that can be picked.
//
static float RayToBox(const Vector &start, const Vector &dir, const Vector &mins, const Vector &maxs)
{
	float enter = -1.0f, leave = 8192.0f;

	for (int i = 0; i < 3; i++)
	{
		if (fabsf(dir[i]) < 0.0001f)
		{
			if (start[i] < mins[i] || start[i] > maxs[i])
				return -1.0f;

			continue;
		}

		float a = (mins[i] - start[i]) / dir[i];
		float b = (maxs[i] - start[i]) / dir[i];

		if (a > b)
			std::swap(a, b);

		enter = max(enter, a);
		leave = min(leave, b);
	}

	return enter <= leave ? enter : -1.0f;
}

static edict_t *PickEntity()
{
	const CSimon &me = CSimon::Instance();

	if (!me.GetPlayer())
		return nullptr;

	const Vector eyes = me.GetEyes();
	const Vector forward = GetForward();

	TraceResult tr;
	G::Server.pfnTraceLine(eyes, eyes + forward * 8192.0f, dont_ignore_monsters, me.GetEntity(), &tr);

	edict_t *best = nullptr;
	float best_dist = (tr.vecEndPos - eyes).Length();

	if (tr.pHit && U::Ent::IndexOf((edict_t *)tr.pHit) > 0)
		best = (edict_t *)tr.pHit;

	//
	// Traces pass through triggers, and items lying on the ground are triggers
	// as well. Volumes can only be picked while they are visible.
	//

	for (int i = 1; i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);
		if (!ent || ent == me.GetEntity())
			continue;

		Vector mins = ent->v.absmin, maxs = ent->v.absmax;

		if (ent->v.solid == SOLID_NOT)
		{
			// Furniture and other things that nobody can touch have no size.
			const char *model = U::Ent::Str(ent->v.model);
			if (!ent->v.modelindex || !strstr(model, ".mdl") || strstr(model, "null.mdl") || (ent->v.effects & EF_NODRAW) || ent->v.movetype == MOVETYPE_FOLLOW)
				continue;

			mins = ent->v.origin + Vector(-14.0f, -14.0f, -4.0f);
			maxs = ent->v.origin + Vector(14.0f, 14.0f, 30.0f);
		}
		else if (ent->v.size == G::ZeroVec)
			continue;
		else if (Viewer::IsTriggerVolume(ent))
		{
			if (!Viewer::AreTriggersVisible())
				continue;
		}
		else if (ent->v.solid != SOLID_TRIGGER)
			continue;

		const float dist = RayToBox(eyes, forward, mins, maxs);
		if (dist >= 0.0f && dist < best_dist)
		{
			best = ent;
			best_dist = dist;
		}
	}

	return best;
}

static edict_t *RequireTarget()
{
	auto ent = EntEdit::GetTarget();
	if (!ent)
		G::Engine.Con_Printf("Could not find entity. Look at one or use 'ent_select'.\n");

	return ent;
}

static std::string Describe(const edict_t *ent)
{
	return std::string(U::Ent::Str(ent->v.classname)) + " #" + std::to_string(U::Ent::IndexOf(ent));
}

static void SetOrigin(edict_t *ent, const Vector &origin)
{
	G::Server.pfnSetOrigin(ent, origin);

	// Let things fall or slide from their new place.
	ent->v.flags &= ~FL_ONGROUND;
	ent->v.groundentity = nullptr;
}

// Freezing

static auto FindFrozen(const edict_t *ent)
{
	return std::find_if(gFrozen.begin(), gFrozen.end(), [ent](auto &&f) { return f.ref.Get() == ent; });
}

static void Freeze(edict_t *ent)
{
	Frozen_t f;
	f.ref = ent;
	f.movetype = ent->v.movetype;
	f.framerate = ent->v.framerate;
	f.think_delay = ent->v.nextthink > 0.0f ? max(ent->v.nextthink - GetThinkTime(ent), 0.01f) : 0.0f;
	f.velocity = ent->v.velocity;
	f.avelocity = ent->v.avelocity;
	f.angles = ent->v.angles;
	f.sequence = ent->v.sequence;
	f.frame = ent->v.frame;

	gFrozen.push_back(f);
}

static void Unfreeze(const Frozen_t &f)
{
	auto ent = f.ref.Get();
	if (!ent)
		return;

	ent->v.movetype = f.movetype;
	ent->v.framerate = f.framerate;
	ent->v.velocity = f.velocity;
	ent->v.avelocity = f.avelocity;
	ent->v.nextthink = f.think_delay > 0.0f ? GetThinkTime(ent) + f.think_delay : 0.0f;
}

static void UpdateFrozen()
{
	std::erase_if(gFrozen, [](auto &&f)
		{
			auto ent = f.ref.Get();
			if (!ent)
				return true;

			// Let it die: its death is played by the entity's own thinking.
			if (ent->v.deadflag != DEAD_NO)
			{
				Unfreeze(f);
				return true;
			}

			ent->v.movetype = MOVETYPE_NONE;
			ent->v.framerate = 0.0f;
			ent->v.velocity = G::ZeroVec;
			ent->v.avelocity = G::ZeroVec;
			ent->v.nextthink = 0.0f;
			ent->v.angles = f.angles;
			ent->v.sequence = f.sequence;
			ent->v.frame = f.frame;

			return false;
		});
}

// Commands

static void Select_f()
{
	if (G::Engine.Cmd_Argc() > 1)
	{
		const int index = atoi(G::Engine.Cmd_Argv(1));
		auto ent = index > 0 ? U::Ent::Get(index) : nullptr;

		if (!ent)
		{
			G::Engine.Con_Printf("There is no entity with this index.\n");
			return;
		}

		gSelected = ent;
	}
	else if (auto ent = PickEntity(); ent && ent != EntEdit::GetSelected())
	{
		gSelected = ent;
	}
	else
	{
		// Looking at nothing, or at the selected entity again.
		gSelected = {};
		G::Engine.Con_Printf("Selection cleared.\n");
		return;
	}

	G::Engine.Con_Printf("Selected %s.\n", Describe(gSelected.Get()).c_str());
}

static bool ReadVectorArgs(Vector &out, const char *syntax)
{
	if (G::Engine.Cmd_Argc() < 4)
	{
		G::Engine.Con_Printf("Syntax: %s %s\n", G::Engine.Cmd_Argv(0), syntax);
		return false;
	}

	for (int i = 0; i < 3; i++)
		out[i] = static_cast<float>(atof(G::Engine.Cmd_Argv(i + 1)));

	return true;
}

static void Move_f()
{
	Vector delta;
	if (!ReadVectorArgs(delta, "<X> <Y> <Z>"))
		return;

	if (auto ent = RequireTarget())
		SetOrigin(ent, ent->v.origin + delta);
}

static void Rotate_f()
{
	Vector delta;
	if (!ReadVectorArgs(delta, "<Pitch> <Yaw> <Roll>"))
		return;

	auto ent = RequireTarget();
	if (!ent)
		return;

	for (int i = 0; i < 3; i++)
		ent->v.angles[i] = fmodf(ent->v.angles[i] + delta[i], 360.0f);

	// Monsters turn back to their ideal direction otherwise.
	ent->v.ideal_yaw = ent->v.angles.y;

	if (auto it = FindFrozen(ent); it != gFrozen.end())
		it->angles = ent->v.angles;

	// Links the entity again, its bounds depend on the angles.
	G::Server.pfnSetOrigin(ent, ent->v.origin);
}

static void Here_f()
{
	// The selection is what moves, the crosshair tells where to.
	auto ent = EntEdit::GetSelected();
	if (!ent)
	{
		G::Engine.Con_Printf("Select an entity first with 'ent_select'.\n");
		return;
	}

	const CSimon &me = CSimon::Instance();
	const Vector eyes = me.GetEyes();

	TraceResult tr;
	G::Server.pfnTraceLine(eyes, eyes + GetForward() * 8192.0f, ignore_monsters, me.GetEntity(), &tr);

	// Put the middle of the box's bottom on the point. The origin is not always
	// inside of the box: it is at the center of the world for most brushes.
	const Vector center = (ent->v.mins + ent->v.maxs) * 0.5f;
	SetOrigin(ent, tr.vecEndPos - Vector(center.x, center.y, ent->v.mins.z - 1.0f));
}

static void Grab_f()
{
	if (EntEdit::IsGrabbing())
	{
		gGrabbed = {};
		G::Engine.Con_Printf("Released.\n");
		return;
	}

	auto ent = RequireTarget();
	if (!ent)
		return;

	const Vector eyes = CSimon::Instance().GetEyes();
	const Vector center = ent->v.origin + (ent->v.mins + ent->v.maxs) * 0.5f;

	gGrabbed = ent;
	gGrabDistance = (center - eyes).Length();
	gGrabOffset = ent->v.origin - (eyes + GetForward() * gGrabDistance);

	G::Engine.Con_Printf("Grabbed %s. Use '%s' again to release.\n", Describe(ent).c_str(), G::Engine.Cmd_Argv(0));
}

static void Freeze_f()
{
	auto ent = RequireTarget();
	if (!ent)
		return;

	const std::string name = Describe(ent);

	if (auto it = FindFrozen(ent); it != gFrozen.end())
	{
		Unfreeze(*it);
		gFrozen.erase(it);
		G::Engine.Con_Printf("Unfroze %s.\n", name.c_str());
	}
	else if (ent->v.deadflag != DEAD_NO)
	{
		G::Engine.Con_Printf("%s is dead.\n", name.c_str());
	}
	else
	{
		Freeze(ent);
		G::Engine.Con_Printf("Froze %s.\n", name.c_str());
	}
}

static void UnfreezeAll_f()
{
	for (auto &&f : gFrozen)
		Unfreeze(f);

	gFrozen.clear();
}

// Interface

edict_t *EntEdit::GetSelected()
{
	return gSelected.Get();
}

edict_t *EntEdit::GetLookedAt()
{
	return PickEntity();
}

edict_t *EntEdit::GetTarget()
{
	auto ent = GetSelected();
	return ent ? ent : PickEntity();
}

bool EntEdit::IsFrozen(const edict_t *ent)
{
	return FindFrozen(ent) != gFrozen.end();
}

bool EntEdit::IsGrabbing()
{
	return gGrabbed.Get() != nullptr;
}

void EntEdit::Update()
{
	if (auto ent = gGrabbed.Get())
	{
		SetOrigin(ent, CSimon::Instance().GetEyes() + GetForward() * gGrabDistance + gGrabOffset);
		ent->v.velocity = G::ZeroVec;
	}

	UpdateFrozen();
}

void EntEdit::Reset()
{
	gSelected = {};
	gGrabbed = {};
	gFrozen.clear();
}

void EntEdit::DrawInspector()
{
	if (gInspect->value <= 0.0f)
		return;

	auto ent = GetTarget();
	if (!ent)
		return;

	auto &&v = ent->v;

	std::vector<std::pair<const char *, std::string>> rows;

	auto add = [&rows](const char *label, const char *fmt, ...)
		{
			char buf[192];
			va_list va;
			va_start(va, fmt);
			vsnprintf(buf, sizeof(buf), fmt, va);
			va_end(va);
			rows.emplace_back(label, buf);
		};

	auto add_string = [&rows](const char *label, string_t s)
		{
			if (*U::Ent::Str(s))
				rows.emplace_back(label, std::string(U::Ent::Str(s)).substr(0, 64));
		};

	add_string("targetname", v.targetname);
	add_string("target", v.target);
	add_string("globalname", v.globalname);
	add_string("netname", v.netname);
	add_string("message", v.message);
	add_string("model", v.model);

	add("origin", "%.1f  %.1f  %.1f", v.origin.x, v.origin.y, v.origin.z);
	add("angles", "%.1f  %.1f  %.1f", v.angles.x, v.angles.y, v.angles.z);
	add("size", "%.1f  %.1f  %.1f", v.size.x, v.size.y, v.size.z);
	add("speed", "%.1f", v.velocity.Length());
	add("health", "%.0f / %.0f", v.health, v.max_health);
	add("movetype", "%s (%d)", U::Ent::MoveTypeName(v.movetype), v.movetype);
	add("solid", "%s (%d)", U::Ent::SolidName(v.solid), v.solid);
	add("flags", "%08X", v.flags);
	add("spawnflags", "%d", v.spawnflags);
	add("rendermode", "%d, amount %.0f", v.rendermode, v.renderamt);
	add("sequence", "%d, frame %.0f", v.sequence, v.frame);

	if (v.nextthink > 0.0f)
		add("next think", "%.2f s", v.nextthink - GetThinkTime(ent));

	if (v.owner)
		rows.emplace_back("owner", Describe((edict_t *)v.owner));

	if (v.deadflag != DEAD_NO)
		add("deadflag", "%d", v.deadflag);

	if (IsFrozen(ent))
		rows.emplace_back("frozen", "yes");

	constexpr int TextSize = 13;
	constexpr float RowHeight = 18.0f;

	const char *name = U::Ent::Str(v.classname);
	const std::string number = (ent == GetSelected() ? "selected  #" : "#") + std::to_string(U::Ent::IndexOf(ent));

	// Wide enough for the title and for the longest value.
	float w = max(300.0f, U::Gfx::TextWidth(name, 20) + U::Gfx::TextWidth(number.c_str(), TextSize) + 60.0f);
	for (auto &&row : rows)
		w = max(w, U::Gfx::TextWidth(row.second.c_str(), TextSize) + 138.0f);

	const float h = rows.size() * RowHeight + 78.0f;
	const float x = U::Gfx::Width() - w - 28.0f;
	const float y = (U::Gfx::Height - h) / 2.0f;

	U::Gfx::Panel(x, y, w, h);
	U::Gfx::SmearText(x + 17.0f, y + 14.0f, name, 20, U::Gfx::White);
	U::Gfx::Text(x + w - 16.0f - U::Gfx::TextWidth(number.c_str(), TextSize), y + 21.0f, number.c_str(), TextSize, U::Gfx::Dim);

	U::Gfx::Slot(x + 14.0f, y + 48.0f, w - 28.0f, rows.size() * RowHeight + 16.0f);

	float row_y = y + 56.0f;
	for (auto &&[label, value] : rows)
	{
		U::Gfx::Text(x + 26.0f, row_y, label, TextSize, U::Gfx::Dim);
		U::Gfx::Text(x + 110.0f, row_y, value.c_str(), TextSize, U::Gfx::Normal);
		row_y += RowHeight;
	}
}

static void NpcCommand()
{
	auto me = CSimon::Instance().GetEntity();
	if (!me || G::Engine.GetMaxClients() != 1 || G::Engine.Cmd_Argc() < 2)
		return;
	const std::string action = G::Engine.Cmd_Argv(1);
	const bool all = G::Engine.Cmd_Argc() > 2 && !strcmp(G::Engine.Cmd_Argv(2), "all");
	auto target = all ? nullptr : EntEdit::GetTarget();
	int changed = 0;
	const int count = U::Ent::Count();
	for (int i = 2; i < count; ++i)
	{
		auto ent = U::Ent::Get(i);
		if (!ent || !ent->pvPrivateData || !(ent->v.flags & FL_MONSTER) || (ent->v.flags & (FL_CLIENT | FL_KILLME))
			|| ent->v.deadflag != DEAD_NO || (!all && ent != target))
			continue;
		// Some custom NPCs have no damageable health. Allow movement controls
		// for those, but never give health to a dead actor.
		const auto entry = U::Catalog::Find(U::Ent::Str(ent->v.classname));
		const bool combat = Chaos::IsMonster(ent);
		if (all && (Chaos::IsBoss(ent) || (entry && (entry->flags & U::Catalog::IS_BOSS))
			|| (!combat && (!entry || !(entry->flags & (U::Catalog::IS_WEAK | U::Catalog::IS_STRONG))))))
			continue;
		if (!combat && (action == "heal" || action == "weaken"))
			continue;
		auto frozen = FindFrozen(ent);
		if (action == "freeze" && frozen == gFrozen.end() && ent != gGrabbed.Get())
			Freeze(ent);
		else if (action == "resume" && frozen != gFrozen.end())
		{
			Unfreeze(*frozen);
			gFrozen.erase(frozen);
		}
		else if (action == "heal" && ent->v.max_health > ent->v.health)
			ent->v.health = ent->v.max_health;
		else if (action == "weaken" && ent->v.health > 1)
			ent->v.health = 1;
		else if (action == "face")
		{
			const Vector delta = me->v.origin - ent->v.origin;
			ent->v.ideal_yaw = ent->v.angles.y = atan2f(delta.y, delta.x) * 57.29578f;
			if (frozen != gFrozen.end())
				frozen->angles = ent->v.angles;
		}
		else
			continue;
		changed++;
	}
	G::Engine.Con_Printf("NPC %s: %d changed.\n", action.c_str(), changed);
}

void EntEdit::Register()
{
	gInspect = G::Engine.pfnRegisterVariable("smn_inspect", "0", 0);

	G::Engine.pfnAddCommand("ent_select", Select_f);
	G::Engine.pfnAddCommand("ent_move", Move_f);
	G::Engine.pfnAddCommand("ent_rotate", Rotate_f);
	G::Engine.pfnAddCommand("ent_here", Here_f);
	G::Engine.pfnAddCommand("ent_grab", Grab_f);
	G::Engine.pfnAddCommand("smn_npc", NpcCommand);
	G::Engine.pfnAddCommand("ent_freeze", Freeze_f);
	G::Engine.pfnAddCommand("ent_unfreeze_all", UnfreezeAll_f);
}
