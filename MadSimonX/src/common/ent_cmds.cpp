#include "ent_cmds.hpp"

#include <algorithm>
#include <string_view>
#include <vector>

#include "common/simon.h"

#include "core/global.hpp"

#include "utils/catalog.hpp"
#include "utils/ent_utils.hpp"

// A place on the floor where the player looks, not half inside of a wall.
static Vector FindSpawnSpot()
{
	auto me = CSimon::Instance().GetEntity();
	const Vector eyes = CSimon::Instance().GetEyes();
	Vector forward;
	CSimon::Instance().GetViewVectors(&forward);

	TraceResult tr;
	G::Server.pfnTraceLine(eyes, eyes + forward * 8192.0f, ignore_monsters, me, &tr);

	const bool is_floor = tr.vecPlaneNormal.z > 0.7f;
	const Vector at = tr.vecEndPos + tr.vecPlaneNormal * (is_floor ? 2.0f : 30.0f);
	if (is_floor)
		return at;

	G::Server.pfnTraceLine(at, at - Vector(0.0f, 0.0f, 4096.0f), ignore_monsters, me, &tr);
	return tr.vecEndPos + Vector(0.0f, 0.0f, 2.0f);
}

// What was created by hand, the last one at the end
static std::vector<std::pair<int, int>> gCreated; // Index and serial number

// An effect goes on without its entity until the players are told to stop it.
static void ForgetEffect(int index)
{
	G::Server.pfnMessageBegin(MSG_ALL, G::Server.pfnRegUserMsg("DelPart", -1), nullptr, nullptr);
	G::Server.pfnWriteShort(index);
	G::Server.pfnMessageEnd();
}

static void Entity_Undo_f()
{
	const bool is_all = !strcmp(G::Engine.Cmd_Argv(1), "all");
	bool is_done = false;

	while (!gCreated.empty())
	{
		const auto [index, serial] = gCreated.back();
		gCreated.pop_back();

		auto ent = U::Ent::Get(index);
		if (!ent || ent->serialnumber != serial || !ent->pvPrivateData)
			continue;

		if (!strcmp(U::Ent::Str(ent->v.classname), "env_particle"))
			ForgetEffect(index);

		P::UTIL_Remove(static_cast<CBaseEntity *>(ent->pvPrivateData));
		is_done = true;

		if (!is_all)
			return;
	}

	if (!is_done)
		G::Engine.Con_Printf("Nothing left to remove.\n");
}

static void Entity_KillAll_f()
{
	auto me = CSimon::Instance().GetEntity();
	if (!me)
		return;

	for (int i = 1; i < U::Ent::Count(); i++)
	{
		auto ent = U::Ent::Get(i);

		// Whoever cannot be hurt belongs to the story.
		if (!ent || ent == me || !ent->pvPrivateData || !(ent->v.flags & FL_MONSTER) || ent->v.takedamage == DAMAGE_NO || ent->v.deadflag != DEAD_NO ||
			strncmp(U::Ent::Str(ent->v.classname), "monster_", 8) || (ent->v.origin - me->v.origin).Length() > 2500.0f)
			continue;

		CallVirtual<void>(ent->pvPrivateData, U::Ent::SLOT_KILLED, &me->v, 0);
	}
}

static void Entity_Create_f()
{
	if (G::Engine.Cmd_Argc() < 2)
	{
		G::Engine.Con_Printf("Syntax: %s <Name>\nUse ent_dump for a list of names.\n", G::Engine.Cmd_Argv(0));
		return;
	}

	const char *name = G::Engine.Cmd_Argv(1);
	auto &&simon = CSimon::Instance();

	// Names of the catalog look at the player, any other class is created as it is.
	auto me = U::Ent::Get(1);
	auto entry = U::Catalog::Find(name);
	if (!entry || !me)
	{
		U::Ent::Spawn(name, simon.GetViewTraceEnd());
		return;
	}

	if (auto ent = U::Catalog::Spawn(*entry, FindSpawnSpot(), me->v.v_angle.y + 180.0f))
		gCreated.push_back({ U::Ent::IndexOf(ent), ent->serialnumber });
	else
		G::Engine.Con_Printf("Could not create '%s'.\n", name);
}

// Creates an entity and tells what it turned out to be.
static void Entity_Probe_f()
{
	const char *name = G::Engine.Cmd_Argv(1);

	static int s_index, s_serial; // The last one goes first
	if (auto old = U::Ent::Get(s_index); s_index && old && old->serialnumber == s_serial && old->pvPrivateData)
		P::UTIL_Remove(static_cast<CBaseEntity *>(old->pvPrivateData));
	s_index = 0;

	if (!*name)
		return;

	auto player = CSimon::Instance().GetEntity();
	Vector forward;
	CSimon::Instance().GetViewVectors(&forward, nullptr, nullptr);

	TraceResult tr;
	const Vector eyes = CSimon::Instance().GetEyes(), to = eyes + Vector(forward.x, forward.y, 0.0f) * 110.0f;
	G::Server.pfnTraceLine(eyes, to, ignore_monsters, player, &tr);
	G::Server.pfnTraceLine(tr.vecEndPos, tr.vecEndPos - Vector(0.0f, 0.0f, 200.0f), ignore_monsters, player, &tr);

	auto ent = U::Ent::Create(name, tr.vecEndPos + Vector(0.0f, 0.0f, 2.0f), Vector(0.0f, player->v.v_angle.y + 180.0f, 0.0f));
	if (!ent)
	{
		G::Engine.Con_Printf("probe %s nothing\n", name);
		return;
	}

	s_index = U::Ent::IndexOf(ent);
	s_serial = ent->serialnumber;

	auto &&v = ent->v;
	G::Engine.Con_Printf("probe %s #%d model=%s health=%.0f solid=%s move=%s flags=%x effects=%x size=%.0f,%.0f,%.0f think=%d models=%d sounds=%d\n", name, U::Ent::IndexOf(ent),
		*U::Ent::Str(v.model) ? U::Ent::Str(v.model) : "-", v.health, U::Ent::SolidName(v.solid), U::Ent::MoveTypeName(v.movetype), v.flags, v.effects,
		v.size.x, v.size.y, v.size.z, v.nextthink > 0.0f, U::Ent::LateLoading::ModelCount(), U::Ent::LateLoading::SoundCount());
}

static void Entity_Remove_f()
{
	U::Ent::Despawn(true);
}

static void Entity_Killed_f()
{
	U::Ent::Despawn(false);
}

static void Entity_SetName_f()
{
	if (G::Engine.Cmd_Argc() < 2)
	{
		G::Engine.Con_Printf("Syntax: %s <Name>\n", G::Engine.Cmd_Argv(0));
		return;
	}

	auto pszName = G::Engine.Cmd_Argv(1);
	if (!*pszName)
	{
		G::Engine.Con_Printf("Name is not set.\n");
		return;
	}

	auto edict = CSimon::Instance().GetViewTraceEntity();
	if (!edict)
	{
		G::Engine.Con_Printf("Could not find entity.\n");
		return;
	}

	G::Engine.Con_Printf("Set the name of %s to %s.\n", STRING(edict->v.classname), pszName);
	edict->v.classname = MAKE_STRING(_strdup(pszName));
}

static void Entity_GetName_f()
{
	auto ent = CSimon::Instance().GetViewTraceEntity();
	if (!ent)
	{
		G::Engine.Con_Printf("Could not find entity.\n");
		return;
	}

	G::Engine.Con_Printf("Entity name is %s\n", STRING(ent->v.classname));
}

static void Entity_Dump_f()
{
	for (int kind = 0; kind < U::Catalog::KIND_COUNT; kind++)
	{
		G::Engine.Con_Printf("%s:\n", U::Catalog::Kind(kind).name);

		for (auto &&entry : U::Catalog::All())
		{
			if (entry.kind == kind)
				G::Engine.Con_Printf("  %s (%s)\n", entry.id.c_str(), entry.name.c_str());
		}
	}
}

static void Entity_Find_f()
{
	if (G::Engine.Cmd_Argc() < 2)
	{
		G::Engine.Con_Printf("Syntax: %s <SubString>\n", G::Engine.Cmd_Argv(0));
		return;
	}

	auto pfn = [](const char *name, void *func, void *func_table, void *arg) -> bool
		{
			const char *c_badFuncs[] =
			{
				"GiveFnptrsToDll",
				"DelayedUse",
				"GetEntityAPI2",
				"DllEntryPoint"
			};

			for (auto &&s : c_badFuncs)
			{
				if (!strcmp(s, name))
					return true;
			}

			if (strstr(name, "::"))
				return true;

			if (strstr(name, G::Engine.Cmd_Argv(1)))
			{
				G::Engine.Con_Printf("%s\n", name);
			}

			return true;
		};

	U::Ent::Enumerate(pfn, nullptr);
}

// Three rows in front of the player. Not all of the classes do something.
static void Entity_SpawnAll_f()
{
	if (*P::cstate != ca_active)
	{
		G::Engine.Con_Printf("Can't %s, not connected\n", G::Engine.Cmd_Argv(0));
		return;
	}

	auto &&simon = CSimon::Instance();
	if (!simon.IsValid())
		return;

	struct Row_t
	{
		const char *prefix;
		float side;
		std::vector<std::string_view> skipped;
		int count = 0;
	};

	struct Rows_t
	{
		Vector start, forward, right;
		Row_t rows[3];
	} rows =
	{
		.rows =
		{
			{ "weapon_", 64.0f, { "weapon_dualweapon", "weapon_action" } },
			{ "ammo_", 0.0f, { "ammo_flashlightbattery", "ammo_mp5" } },
			{ "item_", -64.0f, { "item_suit", "item_battery", "item_security", "item_longjump", "item_antidote", "item_sodacan", "item_padlock", "item_armour" } },
		}
	};

	Vector up;
	simon.GetViewVectors(&rows.forward, &rows.right, &up);
	rows.start = simon.GetEyes() + rows.forward * 64.0f + up * 32.0f;

	U::Ent::Enumerate([](const char *name, void *, void *, void *arg)
		{
			auto &&all = *static_cast<Rows_t *>(arg);

			for (auto &&row : all.rows)
			{
				if (strncmp(name, row.prefix, strlen(row.prefix)) || std::ranges::find(row.skipped, name) != row.skipped.end())
					continue;

				U::Ent::Spawn(name, all.start + all.forward * (28.0f * row.count++) + all.right * row.side);
				break;
			}

			return true;
		}, &rows);
}

void EntCmds::Register()
{
	G::Engine.pfnAddCommand("ent_create", Entity_Create_f);
	G::Engine.pfnAddCommand("ent_probe", Entity_Probe_f);
	G::Engine.pfnAddCommand("ent_undo", Entity_Undo_f);
	G::Engine.pfnAddCommand("ent_remove", Entity_Remove_f);
	G::Engine.pfnAddCommand("ent_killed", Entity_Killed_f);
	G::Engine.pfnAddCommand("ent_killall", Entity_KillAll_f);
	G::Engine.pfnAddCommand("ent_setname", Entity_SetName_f);
	G::Engine.pfnAddCommand("ent_getname", Entity_GetName_f);
	G::Engine.pfnAddCommand("ent_dump", Entity_Dump_f);
	G::Engine.pfnAddCommand("ent_find", Entity_Find_f);
	G::Engine.pfnAddCommand("smn_kohtep2", Entity_SpawnAll_f);
}
