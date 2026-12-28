#include "new_game_plus.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include "common/settings.hpp"
#include "common/simon.h"
#include "core/global.hpp"
#include "inventory/inventory.hpp"
#include "utils/ent_utils.hpp"
#include "utils/file_utils.hpp"

using Fixes::Member;

//
// Whoever sees the credits of a game that they began at the beginning can begin the next
// one with their weapons. These lie beside Simon where he wakes up, as six of them in his
// pockets would leave no room for what the story gives him.
//
// The level is in the saved game (see inventory/saved_pages.cpp), the weapons are in a text file.
//

namespace
{
	constexpr int MostLevel = 5;
	constexpr char c_first[] = "c_intro", c_awake[] = "c_start";
	constexpr const char *c_credits[] = { "c_ending1c", "c_ending2c", "c_ending3c", "c_ending4b", "c_ending5c" };

	struct Kept_t
	{
		int level = 0; // Of the next game
		Inventory::Gear_t gear;
	};

	Kept_t gKept, gLast;
	bool gIsRead, gIsChanged;

	int gLevel, gCarried; // The one of the map before, for the places of the enemies
	bool gHasGiven;
	bool gHasFinished; // The credits of this map are counted
	bool gWants; // The box is ticked
	std::string gFirst = c_first;
	float gAwake, gNextLook;

	cvar_t *gGhost;

	const char *Map() { return U::Ent::Str((*P::gGlobals)->mapname); }

	// Text file

	std::string Path() { return U::File::InMod("madsimon_newgameplus.txt"); }

	void Read()
	{
		if (gIsRead)
			return;
		gIsRead = true;

		std::ifstream file(Path());
		std::string line;
		Kept_t *into = nullptr;
		while (std::getline(file, line))
		{
			std::istringstream words(line);
			std::string key, name;
			int count = 0;
			if (!(words >> key >> name >> count))
				continue;
			if (key == "game")
			{
				into = name == "next" ? &gKept : &gLast;
				into->level = std::clamp(count, 0, MostLevel);
			}
			else if (into && key == "item" && into->gear.items.size() < 24)
				into->gear.items.push_back({ name, std::clamp(count, 1, 3) });
			else if (into && key == "rounds" && into->gear.rounds.size() < 24)
				into->gear.rounds.push_back({ name, std::clamp(count, 0, 500) });
		}
	}

	void Write()
	{
		if (!gIsChanged)
			return;
		gIsChanged = false;

		const auto path = Path(), fresh = path + ".new";
		{
			std::ofstream file(fresh);
			for (const auto kept : { &gKept, &gLast })
			{
				file << "game " << (kept == &gKept ? "next " : "last ") << kept->level << '\n';
				for (const auto &[name, count] : kept->gear.items)
					file << "item " << name << ' ' << count << '\n';
				for (const auto &[name, count] : kept->gear.rounds)
					file << "rounds " << name << ' ' << count << '\n';
			}
			if (!file)
				return;
		}
		MoveFileExA(fresh.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
	}

	// The game notes this when Simon leaves the first map of the story.
	bool IsWholeGame()
	{
		const auto player = CSimon::Instance().GetPlayer();
		return player && (*P::gGlobals)->maxClients == 1 && Member<bool>(player, 0x678) && !Member<bool>(player, 0x680);
	}

	bool IsStoryMap() { return !strncmp(Map(), "c_", 2) && strncmp(Map(), "c_doc_", 6) && strncmp(Map(), "c_ending", 8); }

	void Remember()
	{
		if (!IsWholeGame() || !IsStoryMap())
			return;
		auto gear = Inventory::GetGear();
		if (gear.items.empty())
			return; // The end of the story takes them away
		gLast = { gLevel, std::move(gear) };
		gIsChanged = true;
	}

	// The boxes on the difficulty screen, which are the ones of the game

	BYTE *gClient;

	struct Handler_t
	{
		void **table;
	};

	void *gPlusBox, *gGhostBox;

	template <typename Result_t = void, typename... Args_t>
	Result_t Virtual(void *panel, int offset, Args_t... args)
	{
		return (*reinterpret_cast<Result_t(__thiscall **)(void *, Args_t...)>(*static_cast<BYTE **>(panel) + offset))(panel, args...);
	}

	template <typename... Args_t>
	void Call(uintptr_t function, void *object, Args_t... args)
	{
		reinterpret_cast<void(__thiscall *)(void *, Args_t...)>(gClient + function)(object, args...);
	}

	bool IsChecked(void *box) { return reinterpret_cast<bool(__thiscall *)(void *)>(gClient + 0x3B10)(box); }

	void __fastcall OnBox(Handler_t *, int, void *box)
	{
		if (box == gPlusBox)
			gWants = IsChecked(box);
		else if (gGhost)
			G::Engine.pfnClientCmd(IsChecked(box) ? "smn_ghost 1\n" : "smn_ghost 0\n");
	}

	void *gHandlerTable[] = { reinterpret_cast<void *>(OnBox) };
	Handler_t gHandler{ gHandlerTable };

	void SetText(void *box, const char *text)
	{
		reinterpret_cast<void(__cdecl *)(void *, const char *, ...)>(gClient + 0x3BE0)(box, "%s", text);
	}

	void *MakeBox(void *screen)
	{
		// Bigger than it is, and never freed: the panels of the game live as long as it does.
		const auto box = calloc(1, 2048);
		if (!box)
			return nullptr;
		Call(0x2340, box);
		Virtual(box, 0x40, screen);
		Call(0x3BA0, box, reinterpret_cast<const char *>(gClient + 0x13E374), reinterpret_cast<const char *>(gClient + 0x13E35C));
		SetText(box, "New Game+");
		Call(0x3B20, box, true);
		Call(0x3B60, box, &gHandler);
		return box;
	}

	void Place(void *box, int y)
	{
		int wide = 0, tall = 0;
		Virtual(box, 0xC, &wide, &tall);
		Virtual(box, 0, (Member<int>(gClient, 0x18F430) - wide) / 2, y);
	}

	void(__fastcall *orgSetVisible)(void *screen, int, bool is_visible);

	void __fastcall hkSetVisible(void *screen, int, bool is_visible)
	{
		orgSetVisible(screen, 0, is_visible);
		if (!is_visible)
			return;

		static void *s_screen; // A new one with every start of the video
		if (s_screen != screen)
		{
			s_screen = screen;
			gPlusBox = MakeBox(screen);
			gGhostBox = MakeBox(screen);
		}
		if (!gPlusBox || !gGhostBox)
			return;

		// What the game shows with the fourth difficulty: somebody has seen an ending.
		Read();
		const auto unlocks = Member<unsigned>(gClient, 0x18A3F8);
		const auto viewport = Member<void *>(gClient, 0x1B2600);
		const auto menu = viewport ? Member<void *>(viewport, 0x1468) : nullptr;
		const bool is_story = !menu || !Member<const char *>(menu, 0xC6A4);
		const bool has_plus = is_story && (gKept.level > 0 || (unlocks & 32));

		gWants = false;
		Call(0x3B40, gPlusBox, false);
		SetText(gPlusBox, gKept.level > 1 ? ("New Game+ " + std::to_string(gKept.level)).c_str() : "New Game+");
		SetText(gGhostBox, "Race against your ghost");
		Call(0x3B40, gGhostBox, gGhost && gGhost->value > 0.0f);

		// Below the board like the one of the game, closer together on small screens
		const int height = Member<int>(gClient, 0x18F434), rows = 1 + has_plus + ((unlocks & 0x400000) != 0);
		int y = height / 2 - 240 + 490;
		const int step = std::clamp((height - y) / rows, 14, 24);
		if (unlocks & 0x400000)
			y += step;
		if (has_plus)
		{
			Place(gPlusBox, y);
			y += step;
		}
		Place(gGhostBox, y);
		Virtual(gPlusBox, 0x24, has_plus);
		Virtual(gGhostBox, 0x24, true);
	}

	// Beside Simon, where he can walk to

	void LayOut()
	{
		const auto me = CSimon::Instance().GetEntity();
		if (!me)
			return;

		auto gear = gKept.gear;
		if (gear.items.empty())
			gear = gLast.gear;
		if (gear.items.empty()) // They finished the game before there was New Game+
			gear = { { { "weapon_glock", 1 }, { "weapon_nightstick", 1 } }, { { "glock", 45 } } };

		std::vector<std::string> names;
		for (const auto &[name, count] : gear.items)
			for (int i = 0; i < count; i++)
				names.push_back(name);

		const Vector from = me->v.origin;
		int placed = 0;
		for (int i = 0; i < static_cast<int>(names.size()); i++)
		{
			const float turn = (me->v.v_angle.y + (i - (static_cast<int>(names.size()) - 1) * 0.5f) * 32.0f) * 0.0174533f;
			const Vector way(cosf(turn), sinf(turn), 0.0f);
			TraceResult hit = {};
			G::Server.pfnTraceLine(from, from + way * 60.0f, 1, me, &hit);
			const Vector at = from + way * max(60.0f * hit.flFraction - 14.0f, 0.0f);
			placed += U::Ent::Create(names[i].c_str(), at, Vector(0.0f, turn * 57.29578f + 90.0f, 0.0f)) != nullptr;
		}
		Inventory::GiveRounds(gear);

		if (placed)
			Inventory::Tell("Your weapons are still here");
	}
}

int NewGamePlus::Level() { return gLevel; }
float NewGamePlus::Health() { return 1.0f + 0.25f * gLevel; }
float NewGamePlus::Damage() { return 1.0f + 0.2f * gLevel; }
float NewGamePlus::Speed() { return 1.0f + 0.05f * gLevel; }

void NewGamePlus::Register()
{
	gGhost = Settings::Register("smn_ghost", "0");
	G::Engine.pfnAddCommand("smn_new_game_plus", []
		{
			Read();
			if (G::Engine.Cmd_Argc() > 1)
			{
				gKept.level = std::clamp(atoi(G::Engine.Cmd_Argv(1)), 1, MostLevel);
				gWants = true;
				gFirst = G::Engine.Cmd_Argc() > 2 ? G::Engine.Cmd_Argv(2) : c_first;
				std::erase_if(gFirst, [](char c) { return !isalnum(static_cast<unsigned char>(c)) && c != '_'; });
				G::Engine.pfnClientCmd(const_cast<char *>(("map " + gFirst + "\n").c_str()));
				return;
			}
			G::Engine.Con_Printf("New Game+: this game %d, the next one %d with %d things%s. smn_new_game_plus <1-%d> [map] starts one.\n", gLevel, gKept.level, int(gKept.gear.items.size()), gHasGiven ? ", yours are given" : "", MostLevel);
		});
}

bool NewGamePlus::Install(const Fixes::Module &client)
{
	// The screen and the functions of its box
	static constexpr struct { uintptr_t at; BYTE bytes[4]; } c_known[] = {
		{ 0x40590, { 0x55, 0x8B, 0xEC, 0x57 } }, { 0x2340, { 0x55, 0x8B, 0xEC, 0x6A } }, { 0x3BE0, { 0x55, 0x8B, 0xEC } } };
	for (const auto &known : c_known)
		if (memcmp(client.At<BYTE>(known.at), known.bytes, 3))
			return false;
	if (strcmp(client.At<char>(0x13E374), "gfx/vgui/checked.tga") || strcmp(client.At<char>(0x13E35C), "gfx/vgui/unchecked.tga"))
		return false;

	gClient = client.At<BYTE>(0);
	return client.Hook(0x40590, hkSetVisible, &orgSetVisible);
}

void NewGamePlus::OnRestore()
{
	gLevel = 0;
	gHasGiven = false;
}

void NewGamePlus::OnMapStart()
{
	gAwake = gNextLook = 0.0f;
	if ((*P::gGlobals)->maxClients != 1)
		return;

	Read();
	if (gWants && gFirst == Map())
	{
		gLevel = max(gKept.level, 1);
		gHasGiven = false;
	}
	gWants = false;
	gFirst = c_first;
	gHasFinished = false;
}

// Only on the way from one map to the next, where the level of the map before is right.
bool NewGamePlus::MovesEnemies()
{
	const auto from = (*P::gGlobals)->startspot;
	return (gLevel > 0 || gCarried > 0) && from && *U::Ent::Str(from);
}

void NewGamePlus::OnMapEnd()
{
	Remember();
	Write();
	gCarried = gLevel;
	OnRestore();
}

void NewGamePlus::Frame(const ref_params_t *view)
{
	if (view->paused || (*P::gGlobals)->maxClients != 1)
		return;

	// Here and not at the start of the map, as the player comes to it later
	if (!gHasFinished && std::ranges::any_of(c_credits, [](const char *name) { return !strcmp(Map(), name); }) && IsWholeGame())
	{
		gHasFinished = true;
		if (gLast.gear.items.empty())
			gLast.level = gLevel; // Without weapons there are the ones for beginners
		gKept = { std::clamp(gLast.level + 1, gKept.level, MostLevel), gLast.gear }; // A normal game in between takes nothing back
		gIsChanged = true;
		Write();
	}

	const float now = view->time;
	if (now >= gNextLook || gNextLook - now > 6.0f)
	{
		gNextLook = now + 5.0f;
		Remember();
	}

	if (gLevel < 1 || gHasGiven || strcmp(Map(), c_awake))
		return;

	const auto me = CSimon::Instance().GetEntity();
	const bool is_awake = me && view->viewentity == 1 && !(me->v.flags & FL_FROZEN) && (me->v.flags & FL_ONGROUND) && me->v.movetype == MOVETYPE_WALK && me->v.health > 0.0f && me->v.maxspeed != 1.0f;
	if (!is_awake)
		gAwake = 0.0f;
	else if (gAwake <= 0.0f || gAwake > now)
		gAwake = now;
	else if (now - gAwake > 1.5f)
	{
		gHasGiven = true;
		LayOut();
	}
}

std::string NewGamePlus::Lines()
{
	return gLevel > 0 ? "plus " + std::to_string(gLevel) + ' ' + std::to_string(gHasGiven) + '\n' : std::string();
}

bool NewGamePlus::ReadLine(const std::string &key, int first, int second)
{
	if (key != "plus")
		return false;
	gLevel = std::clamp(first, 0, MostLevel);
	gHasGiven = second != 0;
	return true;
}
