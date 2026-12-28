#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/global.hpp"

//
// Entities of the player. Every text file in madsimon/entities is one: a monster, a thing or an
// effect of the game that looks, sounds and behaves in another way. They are in the spawn menu
// and can have places on the maps.
//
namespace OwnEntities
{
	struct Place_t
	{
		std::string map;
		Vector origin;
		float yaw;
	};

	struct Own_t
	{
		std::string id, name, help;
		std::string base;	// Of the catalog, or any class of the game
		std::string kind;	// Empty for the one of the base
		std::string model;	// From the folder of the game
		std::string animation;	// Of the model, for things that are no monsters

		float health = 0.0f;	// 0 for the usual
		float speed = 1.0f, damage = 1.0f;
		float size = 0.0f;		// 0 for the usual
		float opacity = 1.0f;
		int body = -1, skin = -1;
		int side = 0;			// Npc::Side_t
		bool glows = false;
		Vector glow;

		std::vector<std::pair<std::string, std::string>> keys;		// Like in the level editor
		std::vector<std::pair<std::string, std::string>> sounds;	// One of the game, and what is heard instead
		std::vector<std::string> drops;
		std::vector<Place_t> places;
	};

	// own_entity_files.cpp
	extern std::vector<std::shared_ptr<const Own_t>> ReadFiles(std::vector<std::string> &problems);
	extern std::string PathOf(const std::string &id);

	extern void Register();
	extern void Reload();
	extern void OnMapStart(bool is_new); // Not one that comes from a saved game
	extern void Update();
	extern void Reset();

	extern const std::vector<std::shared_ptr<const Own_t>> &All();
	extern const std::vector<std::string> &Problems();

	// Which one it is, also after loading a saved game. Null for all others, and if its file is gone.
	extern const Own_t *Of(const edict_t *ent);

	extern edict_t *Spawn(const Own_t &own, const Vector &pos, float yaw);
	extern void Apply(edict_t *ent, const Own_t &own); // To one that is there already
	extern void OnDeath(const edict_t *ent);

	// These come from the entity itself, so they stay without the file.
	extern float SpeedOf(const edict_t *ent);
	extern float DamageOf(const edict_t *ent);

	extern std::string ModelOf(const edict_t *ent); // Empty if it has none of its own
	extern std::string AnimationOf(const edict_t *ent);
	extern std::string SoundOf(int index, const std::string &name); // The same, "slower/slower_pain1.wav"
}
