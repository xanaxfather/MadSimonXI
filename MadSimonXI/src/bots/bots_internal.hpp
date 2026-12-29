#pragma once

#include "bots.hpp"

#include <deque>
#include <memory>

namespace Bots
{
	constexpr int MaxBots = 3; // The game lets four players in
	constexpr float StepHeight = 18.0f;

	// An entity that can be gone at any time
	struct Ref_t
	{
		int index = 0, serial = 0;

		void Set(const edict_t *ent);
		edict_t *Get() const;
		explicit operator bool() const { return Get() != nullptr; }
	};

	enum Order_t { ORDER_FOLLOW, ORDER_WAIT };
	enum Style_t { STYLE_MIXED, STYLE_BALANCED, STYLE_CAREFUL, STYLE_BOLD };
	enum Skill_t { SKILL_NOOB, SKILL_ROOKIE, SKILL_REGULAR, SKILL_VETERAN, SKILL_AIMBOT, SKILL_MIXED };

	// What makes one of them good or bad
	struct Talent_t
	{
		const char *name;
		float reaction;	// Seconds until the first shot
		float turn;		// Degrees in a second
		float error;	// Degrees beside the target
		float pause;	// Seconds more between two shots
		float sight;	// Units
		float view;		// Half of the angle that is seen
		float strafe;	// How much it moves in a fight
		float heal_at;	// Health
		float panic;	// Chance to lose the head when somebody is close
		bool head, leads, tidy; // Aims at heads, ahead of who runs, reloads in time
	};

	enum Say_t { SAY_HELLO, SAY_SPOT, SAY_KILL, SAY_HURT, SAY_DOWN, SAY_HELPING, SAY_THANKS, SAY_FOLLOW, SAY_WAIT, SAY_IDLE, SAY_NOOB, SAY_MEDIC, SAY_PANIC, SAY_COUNT };

	// What a bot wants to do in this frame
	struct Command_t
	{
		Vector move = Vector(0, 0, 0); // Direction on the ground
		float speed = 0.0f;
		float climb = 0.0f; // Up or down on a ladder
		bool jump = false, duck = false, use = false, attack = false, reload = false;
	};

	struct Bot_t
	{
		int id = 0;
		std::string name;
		int skill = -1, luck_skill = SKILL_REGULAR; // Its own and the one for "Mixed"
		Style_t style = STYLE_BALANCED;
		int look = 1; // police1 to police4
		int kills = 0;

		Ref_t body;
		bool is_client = false;
		float born = 0.0f, join_at = 0.0f;
		bool is_leaving = false;

		// Orders
		Order_t order = ORDER_FOLLOW;
		Vector place = Vector(0, 0, 0);
		Ref_t ordered; // To attack

		// Senses
		float look_again = 0.0f;
		Ref_t target;
		float target_since = 0.0f, target_health = 0.0f, target_hurt = 0.0f, target_seen = 0.0f;
		Vector aim = Vector(0, 0, 0);
		Ref_t ignored;
		float ignored_until = 0.0f;
		float panic_until = 0.0f, freeze_until = 0.0f;
		Vector error = Vector(0, 0, 0), next_error = Vector(0, 0, 0);
		float error_time = 0.0f;
		float strafe_until = 0.0f, strafe = 0.0f;
		float blocked_since = 0.0f; // Somebody stands in the line of fire

		// Where it looks
		Vector view = Vector(0, 0, 0), idle_view = Vector(0, 0, 0);
		float idle_until = 0.0f;

		// The way
		int crumb = -1; // Of the trail
		int trail = 0;	// Whose
		std::vector<Vector> path;
		size_t path_step = 0;
		Vector path_goal = Vector(0, 0, 0);
		float path_time = -100.0f, walk_check = 0.0f;
		bool is_direct = false;
		Vector stuck_at = Vector(0, 0, 0);
		float stuck_time = 0.0f, stuck_total = 0.0f, side_until = 0.0f, side = 1.0f, jump_until = 0.0f, duck_until = 0.0f;
		float lost_since = 0.0f, last_warp = -100.0f;
		float closest = 0.0f, closer_at = 0.0f; // To the one it follows, and since when it gets no closer

		// Helping
		Ref_t patient;
		float patient_since = 0.0f, patient_wait = 0.0f, use_since = 0.0f;
		bool is_reviving = false;
		Ref_t item;
		float item_since = 0.0f, item_look = 0.0f;
		Ref_t left_item[4];
		float left_until[4] = {};
		float medic_at = 0.0f;

		// Hands
		float next_shot = 0.0f, next_weapon = 0.0f, heal_until = 0.0f, reload_at = 0.0f;
		bool was_attacking = false, was_armed = false;
		float msec_left = 0.0f;
		float down_since = 0.0f;
		float last_health = 0.0f;
		float next_say = 0.0f;

		// Only the ones of the story
		float health = 100.0f, hurt_at = -100.0f;
		int weapon = -1, clip = 0;
		float reload_until = 0.0f, act_until = 0.0f, fall = 0.0f, step_at = 0.0f;
		bool is_down = false, is_ducked = false, on_ground = true;
		float help = 0.0f; // Seconds that the player has helped
		int gait = 0;
		const char *why = ""; // It is not here
		Ref_t ground; // Lifts and trains
		Vector speed = Vector(0, 0, 0);

		edict_t *Ent() const { return body.Get(); }
	};

	extern std::vector<std::unique_ptr<Bot_t>> gBots;
	extern cvar_t *gCount, *gStory, *gSkill, *gStyle, *gDistance, *gLoadout, *gLoot, *gRevive, *gMedic, *gDamage, *gImmortal, *gCatchUp, *gTalk, *gNames, *gHoldFire, *gHunted, *gHurtBots, *gHurtPlayer;

	// bots.cpp
	extern float Now();
	extern float Passed(); // Of this frame
	extern float Random(float low, float high);
	extern const Talent_t &TalentOf(const Bot_t &bot);
	extern Style_t StyleOf(const Bot_t &bot);
	extern Bot_t *BotOf(const edict_t *ent);
	extern bool IsPerson(const edict_t *ent); // A player who is no bot
	extern bool IsUp(const edict_t *ent);
	extern bool IsBotUp(const Bot_t &bot);
	extern edict_t *LeaderOf(const Bot_t &bot);
	extern bool IsFoe(const edict_t *ent);
	extern Vector Forward(const Vector &angles);
	extern Vector AnglesTo(const Vector &from, const Vector &to);
	extern float TurnTo(float from, float to, float most);
	extern float Difference(float a, float b);
	extern Vector Eyes(const edict_t *ent);
	extern Vector Middle(const edict_t *ent);
	extern Vector Feet(const edict_t *ent);
	extern bool Sees(const Vector &from, const Vector &to, const edict_t *skip);
	extern Bot_t &NewBot();
	extern void Forget(Bot_t &bot); // Everything about the map

	// navigation.cpp
	extern void ResetTrails();
	extern void LeaveTrails();
	extern bool Fits(const Vector &feet, bool ducked);
	extern bool CanWalk(const Vector &from, const Vector &to);
	extern bool StepTo(const Vector &from, const Vector &to, Vector &end, bool ducked = false);
	extern bool SpotBeside(const edict_t *person, Vector &feet);
	extern void Follow(Bot_t &bot, edict_t *leader, float distance, Command_t &command);
	extern bool WalkTo(Bot_t &bot, const Vector &goal, float distance, Command_t &command); // True at the goal
	extern void Search(); // Looks for the ways, a little each frame
	extern void Unstick(Bot_t &bot, Command_t &command);
	extern bool CatchUp(Bot_t &bot);

	// brain.cpp
	extern void Think(Bot_t &bot, Command_t &command);

	// party.cpp: players of a co-op game
	extern void UpdateParty();
	extern void Move(Bot_t &bot, const Command_t &command);
	extern void Leave(Bot_t &bot);
	extern bool IsInLobby();
	extern void Speak(edict_t *ent, const std::string &command); // As if the player had typed it
	extern void StartCoop(const std::string &map, int bots);
	extern int &Wanted();
	extern bool HasGun(edict_t *ent);
	extern void TendWeapons(Bot_t &bot, bool in_fight);
	extern bool CanFire(Bot_t &bot, bool &reload, bool &is_melee);
	extern bool NeedsReload(const Bot_t &bot);
	extern bool Heal(Bot_t &bot, Command_t &command);

	// companion.cpp: allies of the story
	extern bool Appear(Bot_t &bot, edict_t *leader);
	extern void Vanish(Bot_t &bot);
	extern void MoveCompanion(Bot_t &bot, const Command_t &command);
	extern void UpdateCompanion(Bot_t &bot);
	extern bool IsMelee(const Bot_t &bot);
	extern float Loaded(const Bot_t &bot); // Share of the magazine
	extern void PlaceAt(Bot_t &bot, const Vector &feet);
	extern void ChooseWeapon(Bot_t &bot);
	extern const char *WeaponName(const Bot_t &bot);

	// talk.cpp
	extern std::string NewName();
	extern void Say(Bot_t &bot, Say_t what, float chance = 1.0f);
	extern void DrawTalk();
	extern void ForgetTalk();
}
