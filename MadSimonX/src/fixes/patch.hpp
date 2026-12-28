#pragma once

#include <initializer_list>

#include <Windows.h>

#include "core/global.hpp"

#include "utils/mem_utils.hpp"

//
// Small changes to the code of the game. Each one first looks whether the code is
// what it expects, and leaves it alone if not.
//

namespace Fixes
{
	class Module
	{
	public:
		explicit Module(U::Memory::module_t &module)
			: Module(module.Handle) {}

		explicit Module(HMODULE handle)
			: mBase(reinterpret_cast<BYTE *>(handle)) {}

		template <typename T = void>
		T *At(uintptr_t offset) const
		{
			return reinterpret_cast<T *>(mBase + offset);
		}

		// Replaces bytes, as many as there were.
		bool Bytes(uintptr_t offset, std::initializer_list<BYTE> from, std::initializer_list<BYTE> to) const;

		// Replaces an address within the code.
		bool Address(uintptr_t offset, uintptr_t from, const void *to) const;

		// Replaces an address that the game keeps in its data.
		bool Value(uintptr_t offset, const void *from, const void *to) const;

		// Sends one call of a function somewhere else. Works for "call x" and "call [x]".
		bool Call(uintptr_t offset, uintptr_t from, const void *to) const;

		// Replaces a piece of code with a call.
		bool Code(uintptr_t offset, std::initializer_list<BYTE> from, const void *to) const;

		// Makes the code go on somewhere else.
		bool Jump(uintptr_t offset, std::initializer_list<BYTE> from, uintptr_t to) const;

		// Sends all calls of a function somewhere else.
		template <typename T>
		bool Hook(uintptr_t offset, T *to, T **original) const
		{
			if (!U::Memory::Splice(At(offset), reinterpret_cast<void *>(to), original, false))
				return false;

			Remember(reinterpret_cast<void *>(*original));
			return true;
		}

	private:
		// Keeps a hook for Fixes::Remove().
		static void Remember(void *hook);

		BYTE *mBase;
	};

	// A virtual function of an object of the game, by its place in the table
	template <typename Result_t = void, typename... Args_t>
	Result_t Virtual(void *object, int index, Args_t... args)
	{
		return (*static_cast<Result_t(__thiscall ***)(void *, Args_t...)>(object))[index](object, args...);
	}

	// A member of an object of the game.
	template <typename T>
	T &Member(void *object, uintptr_t offset)
	{
		return *reinterpret_cast<T *>(static_cast<BYTE *>(object) + offset);
	}
	// pev of an entity of the server
	inline entvars_t *Vars(void *entity)
	{
		return Member<entvars_t *>(entity, 0x4);
	}

}
