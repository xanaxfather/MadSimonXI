#pragma once

#include "core/global.hpp"

// Utility
namespace U::Ent
{
	// The game has one virtual function more at the start of its entities than the
	// headers of this project, so a normal call ends up in the function before
	// the wanted one. These are the real places.
	enum VirtualSlot_t
	{
		SLOT_PRECACHE = 12,
		SLOT_TRACEATTACK = 24,
		SLOT_TAKEDAMAGE = 25,
		SLOT_KILLED = 27,
		SLOT_SET_ACTIVITY = 108, // Monsters only
		SLOT_PARTICLE_SEND = 70, // Only env_particle has it: tells the players about the effect
	};

	template <typename Result_t, typename... Args_t>
	Result_t CallVirtual(void *entity, VirtualSlot_t slot, Args_t... args)
	{
		using Func_t = Result_t(__thiscall *)(void *, Args_t...);
		return (*static_cast<Func_t **>(entity))[slot](entity, args...);
	}

	using IterFunc_t = bool(*)(const char *name, void *addr, void *table_addr, void *arg);

	// The same text at a place that stays valid: the game only keeps the pointer.
	extern const char *KeepName(const char *name);

	//
	// Models and sounds can normally only be loaded together with the map, and
	// the game stops with an error when something asks for a new one later. As
	// long as this object exists they can be loaded, so any class works anywhere.
	//
	class LateLoading
	{
	public:
		LateLoading();
		~LateLoading();

		LateLoading(const LateLoading &) = delete;
		LateLoading &operator=(const LateLoading &) = delete;

		// The tables of the engine are limited, a full one is an error as well.
		static bool HasRoom(int models = 24, int sounds = 40);
		static int ModelCount();
		static int SoundCount();
		static model_s *ModelAt(int index); // Null if there is none
		static int FindModel(const char *name); // 0 if it is not loaded
		static bool IsLoading(); // The map is, so this object is not needed

	private:
		int m_state;
		int m_models, m_sounds;
	};

	// Null if there is no such class, no room, or if it removed itself at once.
	extern edict_t *Create(const char *name, const Vector &pos, const Vector &angles);
	extern bool Exists(const char *name);

	// Puts a weapon or an item straight into the inventory, even if it has not been
	// unlocked yet.
	extern bool Give(const char *name);
	extern bool GiveTo(edict_t *player, const char *name);
	extern void PickUp(edict_t *item, edict_t *player); // For one that exists already

	// What the player has in the hand, or null.
	extern CBasePlayerItem *HeldItem();
	extern CBasePlayerItem *HeldItem(const edict_t *player);

	// Lets everybody carry the TMP and the MP5. Once, when the game has loaded.
	extern void OpenDonatorWeapons();

	extern void Spawn(const char *name, const Vector &pos);
	extern void Despawn(bool bFullDelete);
	extern void Remove(edict_t *ent); // Without leaving anything of it behind

	// Safe to call at any time: returns null for free slots and when there is no
	// local server.
	extern edict_t *Get(int index);
	extern int Count();
	extern int IndexOf(const edict_t *ent);
	extern int FreeSlots(); // How many more entities fit into the map

	// Never null.
	extern const char *Str(string_t s);
	extern const char *MoveTypeName(int movetype);
	extern const char *SolidName(int solid);

	extern void Enumerate(IterFunc_t pfnEnumer, void *arg);
}