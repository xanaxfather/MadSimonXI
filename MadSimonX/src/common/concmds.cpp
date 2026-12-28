#include "world/ghost.hpp"
#include "world/newgameplus.hpp"
#include "concmds.hpp"

#include "blood/blood.hpp"
#include "inventory/inventory.hpp"

#include "chaos/chaos.hpp"
#include "core/crash.hpp"

#include "common/god.hpp"
#include "common/savehint.hpp"
#include "common/session_log.hpp"
#include "common/comfort.hpp"
#include "common/hud_size.hpp"
#include "common/doors.hpp"
#include "common/movement.hpp"
#include "common/ent_cmds.hpp"
#include "common/entedit.hpp"
#include "common/entinfo.hpp"
#include "common/eventlog.hpp"
#include "common/menu.hpp"
#include "common/positions.hpp"
#include "common/presets.hpp"
#include "common/settings.hpp"
#include "common/viewer.hpp"

#include "core/global.hpp"

#include "common/simon.h"
#include "feel/feel.hpp"
#include "feel/pad.hpp"
#include "common/weapons.hpp"
#include "npc/npc.hpp"
#include "skins/skins.hpp"
#include "picture/picture.hpp"
#include "core/graphics.hpp"
#include "core/quality.hpp"
#include "picture/thrift.hpp"
#include "speed/graph.hpp"
#include "speed/stutter_log.hpp"
#include "core/sync.hpp"
#include "speed/pace.hpp"
#include "speed/speed.hpp"
#include "world/world.hpp"

#include "utils/catalog.hpp"
#include "utils/gfx.hpp"
#include "utils/console_utils.hpp"

// Cut Cmds

static void pfnHost_God_f()
{
	auto ent = CSimon::Instance().GetEntity();
	if (!ent)
		return;

	int *flags = &ent->v.flags;

	*flags ^= FL_GODMODE;
	God::Wanted(*flags & FL_GODMODE);
	if (*flags & FL_GODMODE)
		G::Engine.Con_Printf("godmode ON\n");
	else
		G::Engine.Con_Printf("godmode OFF\n");
};

static void pfnHost_Notarget_f()
{
	auto ent = CSimon::Instance().GetEntity();
	if (!ent)
		return;

	int *flags = &ent->v.flags;

	*flags ^= FL_NOTARGET;
	if (*flags & FL_NOTARGET)
		G::Engine.Con_Printf("notarget ON\n");
	else
		G::Engine.Con_Printf("notarget OFF\n");
};

static void pfnHost_Noclip_f()
{
	auto ent = CSimon::Instance().GetEntity();
	if (!ent)
		return;

	if (ent->v.movetype == MOVETYPE_WALK)
	{
		ent->v.movetype = MOVETYPE_NOCLIP;
		G::Engine.Con_Printf("noclip ON\n");
	}
	else
	{
		ent->v.movetype = MOVETYPE_WALK;
		G::Engine.Con_Printf("noclip OFF\n");
	}
};

// Cmds

#define FCMD_HUD_COMMAND		(1<<0)
#define FCMD_GAME_COMMAND		(1<<1)
#define FCMD_WRAPPER_COMMAND	(1<<2)

static void Cmd_Find_f()
{
	if (G::Engine.Cmd_Argc() < 2)
	{
		auto hdr = G::Engine.Cmd_Argv(0);

		G::Engine.Con_Printf("Usage: %s <SubString>\n", hdr);
		G::Engine.Con_Printf("%s * for full listing\n", hdr);
		G::Engine.Con_Printf("h - hud; g - game; w - wrap\n");
		return;
	}

	auto cmd = reinterpret_cast<cmd_function_t *>(G::Engine.GetFirstCmdFunctionHandle());

	auto str = G::Engine.Cmd_Argv(1);
	if (*str == '*')
		str = nullptr;

	while (cmd)
	{
		if (str)
		{
			if (strstr(cmd->name, str))
			{
				G::Engine.Con_Printf("Name: %s", cmd->name);

				G::Engine.Con_Printf(", Flags: [");

				if (cmd->flags & FCMD_HUD_COMMAND)
					G::Engine.Con_Printf("h");

				if (cmd->flags & FCMD_GAME_COMMAND)
					G::Engine.Con_Printf("g");

				if (cmd->flags & FCMD_WRAPPER_COMMAND)
					G::Engine.Con_Printf("w");

				G::Engine.Con_Printf("]\n");
			}
		}
		else
		{
			G::Engine.Con_Printf("Name: %s", cmd->name);

			G::Engine.Con_Printf(", Flags: [");
			if (cmd->flags != 0)
			{
				if (cmd->flags & FCMD_HUD_COMMAND)
					G::Engine.Con_Printf("h");

				if (cmd->flags & FCMD_GAME_COMMAND)
					G::Engine.Con_Printf("g");

				if (cmd->flags & FCMD_WRAPPER_COMMAND)
					G::Engine.Con_Printf("w");
			}

			G::Engine.Con_Printf("]\n");
		}

		cmd = cmd->next;
	}

	auto cvar = G::Engine.GetFirstCvarPtr();
	while (cvar)
	{
		if (str)
		{
			if (strstr(cvar->name, str))
			{
				G::Engine.Con_Printf("Name: %s, String: %s, Value: %f\n", cvar->name, cvar->string, cvar->value);
			}
		}
		else
		{
			G::Engine.Con_Printf("Name: %s, String: %s, Value: %f\n", cvar->name, cvar->string, cvar->value);
		}

		cvar = cvar->next;
	}
}

static void Cmd_SpawnKohtepSet_f()
{
	if (*P::cstate != ca_active)
	{
		G::Engine.Con_Printf("Can't %s, not connected\n", G::Engine.Cmd_Argv(0));
		return;
	}

	CSimon &simon = CSimon::Instance();

	if (!simon.IsValid())
		return;

	simon.GiveItem("weapon_p345");
	simon.GiveItem("weapon_rifle");

	simon.GiveItem("weapon_g43");
	simon.GiveItem("weapon_nightstick");

	simon.GiveItem("ammo_p345");
	simon.GiveItem("ammo_p345");
	simon.GiveItem("ammo_p345");
	simon.GiveItem("ammo_p345");
	simon.GiveItem("ammo_rifle");
	simon.GiveItem("ammo_rifle");
	simon.GiveItem("ammo_rifle");
	simon.GiveItem("ammo_rifle");
	simon.GiveItem("ammo_g43");
	simon.GiveItem("ammo_g43");
	simon.GiveItem("ammo_g43");
	simon.GiveItem("ammo_g43");

	G::Engine.pfnClientCmd("quickselset1 1; quickselset2 2; quickselset3 3; inventoryequip 2");
}

static void Cmd_Give_f()
{
	if (G::Engine.Cmd_Argc() < 2)
	{
		G::Engine.Con_Printf("Syntax: %s <Item Name>\n", G::Engine.Cmd_Argv(0));
		return;
	}

	U::Catalog::Give(G::Engine.Cmd_Argv(1));
}

static const Color COL_FRAME(160, 160, 160);
static const Color COL_TITLE(255, 220, 50);
static const Color COL_SUBTITLE(150, 200, 255);
static const Color COL_TEXT(220, 220, 220);
static const Color COL_SECTION(255, 180, 80);
static const Color COL_BULLET(255, 120, 120);
static const Color COL_LABEL(180, 220, 180);

static void Cmd_About_f()
{
	U::Console::Print(COL_FRAME, "====================================================\n");

	U::Console::Print(COL_FRAME, "| ");
	U::Console::Print(COL_TITLE, "MadSimonX");
	U::Console::Print(COL_FRAME, " - ");
	U::Console::Print(COL_SUBTITLE, "Cry of Fear Mod Extensions\n");

	U::Console::Print(COL_FRAME, "| ");
	U::Console::Print(COL_TEXT, "Developed by Aleksandr B. (aka kohtep)\n");

	U::Console::Print(COL_FRAME, "|----------------------------------------------------\n");

	U::Console::Print(COL_FRAME, "| ");
	U::Console::Print(COL_SECTION, "Links:\n");

	U::Console::Print(COL_FRAME, "|   ");
	U::Console::Print(COL_BULLET, "* ");
	U::Console::Print(COL_LABEL, "GitHub: ");
	U::Console::Print("https://github.com/kohtep\n");

	U::Console::Print(COL_FRAME, "|   ");
	U::Console::Print(COL_BULLET, "* ");
	U::Console::Print(COL_LABEL, "Steam: ");
	U::Console::Print("https://steamcommunity.com/profiles/76561198045711038\n");

	U::Console::Print(COL_FRAME, "====================================================\n");
}

static void Cmd_HurtMe_f()
{
	if (G::Engine.Cmd_Argc() < 2)
	{
		G::Engine.Con_Printf("Syntax: %s <Damage>\n", G::Engine.Cmd_Argv(0));
		G::Engine.Con_Printf("Current health: %0.f\n", CSimon::Instance().GetHealth());
		return;
	}

	auto value = atoi(G::Engine.Cmd_Argv(1));

	CSimon::Instance().SetHealth(CSimon::Instance().GetHealth() - value);
	G::Engine.Con_DPrintf("Your health is now %0.f.\n", CSimon::Instance().GetHealth());
}

void Cmd_Simon_Balls_Out_f()
{
	if (const auto player = CSimon::Instance().GetPlayer())
		player->m_bScaredBreathing = false;
}

void InitConCmds()
{
	// Register MadSimon commands

	G::Engine.pfnAddCommand("find", Cmd_Find_f);

	EntCmds::Register();
	Crash::Register();

	G::Engine.pfnAddCommand("give", Cmd_Give_f);
	G::Engine.pfnAddCommand("hurtme", Cmd_HurtMe_f);

	G::Engine.pfnAddCommand("smn_kohtep", Cmd_SpawnKohtepSet_f);
	G::Engine.pfnAddCommand("smn_nofear", Cmd_Simon_Balls_Out_f);
	G::Engine.pfnAddCommand("smn_about", Cmd_About_f);

	// Register MadSimon CVars

	C::nprintf_time = G::Engine.pfnRegisterVariable("hud_nprintf_time", "4", 0);

	EntInfo::Register();

	C::always_first_deploy = Settings::Register("smn_always_first_deploy", "0");
	C::infinite_stamina = Settings::Register("smn_infinite_stamina", "0");
	C::infinite_health = Settings::Register("smn_infinite_health", "0");
	C::infinite_ammo = Settings::Register("smn_infinite_ammo", "0");
	C::noviewpunch = Settings::Register("smn_noviewpunch", "0");
	C::bhop = Settings::Register("smn_bhop", "0");
	C::show_info = Settings::Register("smn_showinfo", "1");
	C::vsync = Settings::Register("smn_vsync", "1");

	// Find & register native stuff

	C::sv_cheats = G::Engine.pfnGetCvarPointer("sv_cheats");

	G::Engine.pfnAddCommand("god", pfnHost_God_f);
	G::Engine.pfnAddCommand("notarget", pfnHost_Notarget_f);
	G::Engine.pfnAddCommand("noclip", pfnHost_Noclip_f);

	// Raw Input

	C::sensitivity = G::Engine.pfnGetCvarPointer("sensitivity");
	C::m_rawinput = Settings::Register("m_rawinput", "0");
	C::m_yaw = G::Engine.pfnGetCvarPointer("m_yaw");
	C::m_pitch = G::Engine.pfnGetCvarPointer("m_pitch");

	if (!U::Gfx::Init())
		G::Engine.Con_Printf("MadSimonX: OpenGL is not available, the menu and the viewer will not be drawn.\n");

	Positions::Register();
	EntEdit::Register();
	Viewer::Register();
	Movement::Register();
	Doors::Register();
	Blood::Register();
	Blood::RegisterDecals();
	Weapons::Register();
	Npc::Register();
	Skins::Register();
	Inventory::Register();
	EventLog::Register();
	Chaos::Register();
	World::Register();
	NewGamePlus::Register();
	Ghost::Register();
	SmoothMonsters::Register();
	Speed::Register();
	Picture::Register();
	Quality::Register();
	Graphics::Register();
	Thrift::Register();
	Pace::Register();
	Graph::Register();
	Stutter::Register();
	Session::Register();
	Sync::Register();
	Camera::Register();
	Highlight::Register();
	Menu::Register();
	Comfort::Register();
	HudSize::Register();
	SaveHint::Register();
	Feel::Register();
	Pad::Register();
	Presets::Register(); // Last, it looks at all of the others
}
