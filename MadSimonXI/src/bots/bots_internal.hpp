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
		bool head, tidy; // Aims at heads, reloads in time
		int wits;		// How many tricks it knows, see tactics.cpp
	};

	enum Say_t { SAY_HELLO, SAY_SPOT, SAY_KILL, SAY_HURT, SAY_DOWN, SAY_HELPING, SAY_THANKS, SAY_FOLLOW, SAY_WAIT, SAY_IDLE, SAY_NOOB, SAY_MEDIC, SAY_PANIC, SAY_GIFT, SAY_LURE, SAY_COUNT };

	// What a bot wants to do in this frame
	struct Command_t
	{
		Vector move = Vector(0, 0, 0); // Direction on the ground
		float speed = 0.0f;
		float climb = 0.0f; // Up or down on a ladder
		bool jump = false, duck = false, use = false, attack = false, reload = false, sprint = false, hop = false;
		bool careful = false; // No leaps: a hole to go down is ahead
		Vector leap = Vector(0, 0, 0); // The dodge of the game, in this direction
	};

	// Enemies that need more than to be shot at
	enum Kind_flags_t
	{
		KIND_CHASER = 1 << 0,	// Never fought, everybody runs
		KIND_DEADLY = 1 << 1,	// Kept away from, and only fought if they can win
		KIND_SAW = 1 << 2,
		KIND_SHOCK = 1 << 3,	// Only electricity hurts it
		KIND_SUICIDER = 1 << 4,
		KIND_FAR = 1 << 5,		// Only with a gun
		KIND_WEAK = 1 << 6,		// Not worth a bullet
		KIND_SLOW = 1 << 7,		// Not worth one either, if it is alone
		KIND_ANNOYING = 1 << 8,
		KIND_REACH = 1 << 9,	// Fought, but never within reach of its arms
		KIND_FLYER = 1 << 10,
		KIND_ROOTED = 1 << 11,	// Stays where it is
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
		int spot = -1;			// The box of its body that it aims at, or -1 for the middle
		float spot_up = 0.0f;
		bool is_head = false, can_hit = false;
		Vector shot_at = Vector(0, 0, 0); // What a bullet would hit now
		float shot_time = 0.0f, body_since = 0.0f;
		Ref_t ignored;
		float ignored_until = 0.0f;
		float panic_until = 0.0f, freeze_until = 0.0f;
		Vector error = Vector(0, 0, 0), next_error = Vector(0, 0, 0);
		float error_time = 0.0f;
		float strafe_until = 0.0f, strafe = 0.0f;
		float low_until = 0.0f;	// Ducks for somebody behind it who shoots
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
		int back_crumb = -1;	// On the way back
		float back_check = 0.0f;
		Vector stuck_at = Vector(0, 0, 0);
		float stuck_time = 0.0f, stuck_total = 0.0f, side_until = 0.0f, side = 1.0f, jump_until = 0.0f, duck_until = 0.0f, duck_since = 0.0f;
		float lost_since = 0.0f, last_warp = -100.0f;
		float closest = 0.0f, closer_at = 0.0f; // To the one it follows, and since when it gets no closer

		// Helping
		Ref_t patient;
		float patient_since = 0.0f, patient_wait = 0.0f, use_since = 0.0f, help_since = 0.0f;
		float patient_dist = 0.0f, patient_closer = 0.0f; // The closest it got, and when
		bool is_reviving = false, is_helping = false; // The second one on its way, too
		float dares_until = 0.0f, lure_since = 0.0f, lure_check = -10.0f;
		float flight = 0.0f;	// At least so fast, as the bait
		Vector lure_at = Vector(0, 0, 0);
		Ref_t provoked;			// Shot at only for that
		bool is_followed = false; // By the one with the saw
		Ref_t item;
		float item_since = 0.0f, item_look = 0.0f;
		Ref_t left_item[4];
		float left_until[4] = {};
		float medic_at = 0.0f;

		// Tricks
		float way_until = 0.0f, clear_check = 0.0f, leap_at = 0.0f;
		Vector way_out = Vector(0, 0, 0);
		bool is_clear = false;	// Nothing is in the way of a leap
		float swing = 0.0f;		// No other blow to look for until then
		float swung_at = 0.0f;	// Its own
		float shock = 0.0f, shock_jump = 0.0f;
		bool is_ashore = false;	// The player dives

		// What it carries
		bool has_light = false, is_dark = false;
		float dark_check = 0.0f;
		Ref_t gift, old_gift;
		float gift_look = 0.0f, gift_since = 0.0f;
		bool carries = false;
		Vector gift_home = Vector(0, 0, 0);
		int gift_solid = 0, gift_movetype = 0;

		// Hands
		float next_shot = 0.0f, next_weapon = 0.0f, heal_until = 0.0f, reload_at = 0.0f;
		int burst = 0;			// Shots since the last rest
		float next_bullets = 0.0f, next_dose = 0.0f; // Of its own, see Supply
		int asked_for = 0, asks = 0; // The weapon it wants in its hands, and how often it did not get it
		float second_shot = 0.0f; // Of the other gun
		int old_gun = 0, old_clip = 0;

		// Sharing
		Ref_t needy;
		int needed = 0;			// The gun
		bool gives_gun = false;
		float share_look = 0.0f, share_since = 0.0f;

		// Hopping
		bool was_jumping = false;
		float hop_side = 1.0f;
		bool was_attacking = false, was_armed = false;
		float msec_left = 0.0f;
		float down_since = 0.0f;
		float last_health = 0.0f;
		float next_say = 0.0f;

		// Only the ones of the story
		float health = 100.0f, hurt_at = -100.0f;
		int weapon = -1, clip = 0;
		bool uses_melee = false, is_dual = false;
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
	extern cvar_t *gCount, *gStory, *gSkill, *gStyle, *gDistance, *gLoadout, *gLoot, *gRevive, *gMedic, *gDamage, *gImmortal, *gCatchUp, *gTalk, *gNames, *gHoldFire, *gHunted, *gRunnerHunts, *gCrazyHunts, *gHurtBots, *gHurtPlayer, *gLight, *gFetch, *gChaos, *gShare, *gSupplies, *gDual;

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
	extern bool CanWalk(const Vector &from, const Vector &to, bool ducked = false);
	extern bool StepTo(const Vector &from, const Vector &to, Vector &end, bool ducked = false);
	extern bool SpotBeside(const edict_t *person, Vector &feet);
	extern void Follow(Bot_t &bot, edict_t *leader, float distance, Command_t &command);
	extern bool WalkTo(Bot_t &bot, const Vector &goal, float distance, Command_t &command); // True at the goal
	extern void Search(); // Looks for the ways, a little each frame
	extern bool IsSwimming(const edict_t *ent);
	extern bool IsDeep(const Vector &feet); // Over the head
	extern void Unstick(Bot_t &bot, Command_t &command);
	extern bool CatchUp(Bot_t &bot, edict_t *leader = nullptr, const char *reason = "there is no other way"); // Suddenly beside him
	extern void NoteWarp(const Bot_t &bot, const Vector &from, const Vector &to, const char *reason);
	extern bool RunBack(Bot_t &bot, int whose, const Vector &danger, Command_t &command);

	// brain.cpp
	extern void Think(Bot_t &bot, Command_t &command);
	extern void Turn(Bot_t &bot, const Vector &wanted, float speed);

	// aim.cpp
	extern bool SeesPart(const Vector &eyes, edict_t *foe, const edict_t *skip, Vector &at);
	extern bool FindSpot(Bot_t &bot, edict_t *foe); // False if no bullet would hurt it
	extern Vector SpotNow(const Bot_t &bot, edict_t *foe);
	extern bool IsWorthIt(Bot_t &bot, edict_t *foe); // A bullet
	extern float SpreadOf(const Bot_t &bot); // Of what the gun has

	// rescue.cpp
	extern void PlanRescue();
	extern void ForgetRescue();
	extern bool IsBait(const Bot_t &bot);
	extern bool Lure(Bot_t &bot, Command_t &command);
	extern bool StandAside(Bot_t &bot, Command_t &command);
	extern bool Revive(Bot_t &bot, Command_t &command);
	extern bool MayFight(const edict_t *foe);

	// tactics.cpp
	extern void LookAtDangers(); // Once in each frame
	extern void ForgetDangers();
	extern const std::vector<Ref_t> &Foes();
	extern bool IsKind(const edict_t *ent, unsigned flags);
	extern edict_t *EnemyOf(const edict_t *monster);
	extern void Escape(Bot_t &bot, const edict_t *from, const Vector &wish, Command_t &command);
	extern void Escape(Bot_t &bot, const Vector &from, const Vector &wish, Command_t &command);
	extern float KeepsFrom(const edict_t *foe);
	extern bool PrefersMelee(const Bot_t &bot, const edict_t *foe);
	extern bool NeedsTwoGuns(const Bot_t &bot, const edict_t *foe);
	extern bool FightByPlan(Bot_t &bot, edict_t *foe, Command_t &command, float reach, bool is_ready);
	extern bool RunAway(Bot_t &bot, edict_t *leader, Command_t &command);
	extern void UseTricks(Bot_t &bot, edict_t *leader, Command_t &command);
	extern void Hurry(Bot_t &bot, Command_t &command);

	// carry.cpp
	extern void MeasureLight();
	extern void TendLight(Bot_t &bot);
	extern void DrawLights();
	extern bool Fetch(Bot_t &bot, edict_t *leader, Command_t &command);
	extern void CarryGift(Bot_t &bot);
	extern void PutBack(Bot_t &bot);
	extern void BringThis(Bot_t &bot, edict_t *item);
	extern bool CanBring(const Bot_t &bot, const edict_t *item);

	// party.cpp: players of a co-op game
	extern void UpdateParty();
	extern void Move(Bot_t &bot, const Command_t &command);
	extern void Leave(Bot_t &bot);
	extern bool IsInLobby();
	extern void TellLobby(); // Who is there, and who is ready
	extern void Speak(edict_t *ent, const std::string &command); // As if the player had typed it
	extern void StartCoop(const std::string &map, int bots);
	extern int &Wanted();
	extern bool HasGun(edict_t *ent);
	extern void TendWeapons(Bot_t &bot, const edict_t *foe);
	extern bool CanFire(Bot_t &bot, bool &reload, bool &is_melee);
	extern bool NeedsReload(const Bot_t &bot);
	extern bool HasBullets(const Bot_t &bot);
	extern bool HasPlenty(const Bot_t &bot); // At least a magazine
	extern bool HoldsBigGun(const Bot_t &bot);
	extern bool Heal(Bot_t &bot, Command_t &command);
	extern bool NeedsAmmo(const Bot_t &bot, const char *name); // Itself, or somebody it could give it to
	extern bool Share(Bot_t &bot, Command_t &command);
	extern void KeepFit(Bot_t &bot);
	extern void AddFirepower(const Bot_t &bot, float dist, float &damage, float &rate); // All it has, and in a second

	// companion.cpp: allies of the story
	extern bool Appear(Bot_t &bot, edict_t *leader);
	extern void Vanish(Bot_t &bot);
	extern void MoveCompanion(Bot_t &bot, const Command_t &command);
	extern void UpdateCompanion(Bot_t &bot);
	extern bool IsMelee(const Bot_t &bot);
	extern bool IsBig(const Bot_t &bot);
	extern bool OwnsGun(const Bot_t &bot);
	extern void AddPartner(const Bot_t &bot, float dist, float hits, float &damage, float &rate); // See AddFirepower()
	extern void TendHands(Bot_t &bot, const edict_t *foe);
	extern void ShootAs(edict_t *ent, int pellets, const Vector &from, const Vector &dir, float spread, float range, float damage);
	extern float Loaded(const Bot_t &bot); // Share of the magazine
	extern void PlaceAt(Bot_t &bot, const Vector &feet);
	extern void ChooseWeapon(Bot_t &bot);
	extern const char *WeaponName(const Bot_t &bot);
	extern const char *HandsOf(const Bot_t &bot); // Now

	// talk.cpp
	extern std::string NewName();
	extern void Say(Bot_t &bot, Say_t what, float chance = 1.0f);
	extern void DrawTalk();
	extern void ForgetTalk();
}
