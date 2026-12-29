#pragma once

#include "core/global.hpp"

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
	extern void Register();
	extern bool Install();
	extern void InitDrawing(void *studio, void *renderer); // The tables of the client

	extern void ServerFrame(); // Before the game thinks
	extern void Draw();		// Names, and what they say
	extern void OnMapStart();
	extern void OnMapEnd();

	extern bool IsCompanion(const edict_t *ent); // One of the story
	extern bool AreHunted();

	// Shots of players and bots at each other
	extern bool MayHurt(const edict_t *victim, const edict_t *attacker);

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

	// For the menu
	struct Info_t
	{
		int id;
		std::string name, state;
		int skill; // Its own, -1 is the one of all
		int kills;
	};

	extern std::vector<Info_t> List();
	extern const char *SkillName(int skill);
	extern bool IsCoop();
}
