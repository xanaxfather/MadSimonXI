#pragma once

#include "core/global.hpp"
#include "world/world.hpp"

#include <string>
#include <vector>

//
// Partners who are played by the computer. In co-op they are players like everybody
// else. The story only has room for one player, so there they are an ally that
// this tool moves, shoots and draws.
//
// The idea comes from the CoF Bots of Angel (gitAngelHub123). This is new code.
//
namespace Bots
{
	struct Bot_t;

	extern void Register();
	extern bool Install();
	extern void InitDrawing(void *studio, void *renderer); // The tables of the client

	extern void ServerFrame(); // Before the game thinks
	extern void Watch();	// Once in a second, for the log
	extern std::string Report(); // All about them, for a bug report
	extern void Draw();		// Names, and what they say
	extern void OnMapStart();
	extern void OnMapEnd();
	extern void Frame(bool is_menu); // Every picture, also without a game

	extern bool IsCompanion(const edict_t *ent); // One of the story
	using MonsterThink_t = void(__thiscall *)(void *);
	extern void ThinkWithPartners(edict_t *ent, MonsterThink_t think); // Some enemies only know players
	extern bool AreSpared(const edict_t *monster, const edict_t *target); // This enemy leaves the bots alone

	// Shots of players and bots at each other
	extern bool MayHurt(const edict_t *victim, const edict_t *attacker);
	extern void SteadyShot(const void *player, unsigned shots, const Vector &from, Vector &aim, Vector &spread);

	// Chaos events do the same to the bots as to the player.
	extern void PushAll(const Vector &velocity);
	extern void HurtAll(float damage, bool may_kill);
	extern void HealAll(float amount);

	// What a bot has in its hand lies where the map has put it, as long as this exists.
	class AtHome_t
	{
	public:
		explicit AtHome_t(edict_t *item);
		~AtHome_t();

	private:
		edict_t *m_item = nullptr;
		Vector m_origin = Vector(0, 0, 0);
		int m_solid = 0, m_movetype = 0;
	};

	// Counts for a bot if the victim dies as long as this exists
	class Kill_t
	{
	public:
		Kill_t(const edict_t *victim, const edict_t *attacker);
		~Kill_t();

	private:
		const edict_t *m_victim = nullptr, *m_attacker = nullptr;
		float m_takes = 0.0f;
	};

	// The game never lets players of a co-op game hurt each other. As long as this
	// exists it takes the victim for a bot, which it does not protect.
	class Hurt_t
	{
	public:
		Hurt_t(edict_t *victim, const edict_t *attacker);
		~Hurt_t();

	private:
		edict_t *m_victim = nullptr;
	};

	extern bool IsDrawnAsPlayer(int index);
	extern int DrawCompanion(int flags);
	extern Bot_t *DrawnClient(int index); // The one of co-op that is this player, or 0
	extern int DrawClient(Bot_t &bot, int flags, entity_state_s *state, int (*draw)(int, entity_state_s *));
	extern void SeenActor(const cl_entity_s *entity, const studiohdr_t *header, const float (*bones)[3][4]); // Of a scene
	extern void PoseBones(const studiohdr_t *header, float (*bones)[3][4]); // While it is drawn

	// For the menu
	struct Info_t
	{
		int id;
		std::string name, state;
		int skill; // Its own, -1 is the one of all
		int kills;
	};

	extern std::vector<Info_t> List();

	// The page of the main menu, see page.cpp. In pixels of its plate of 800 by 600.
	enum PageAnswer_t { PAGE_NOT_USED, PAGE_STAYS, PAGE_BACK, PAGE_LEFT, PAGE_NEW_GAME, PAGE_LOAD, PAGE_CUSTOM };
	extern const char *ChosenCampaign(); // Its first map, or 0
	extern void DrawPage(int x, int y);
	extern PageAnswer_t ClickPage(int x, int y);
	extern PageAnswer_t KeyOnPage(int key);
	extern std::vector<World::Map_t> CoopMaps();
	extern const char *SkillName(int skill);
	extern bool IsCoop();
}
