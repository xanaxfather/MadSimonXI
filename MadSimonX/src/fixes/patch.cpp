#include "patch.hpp"

#include "fixes.hpp"

#include <cstring>
#include <vector>

namespace
{
	constexpr BYTE OP_CALL = 0xE8;
	constexpr BYTE OP_JUMP = 0xE9;
	constexpr BYTE OP_NOP = 0x90;

	bool Write(BYTE *code, const void *data, size_t size)
	{
		U::Memory::CreateMemoryBackup(code, size);
		return U::Memory::WriteMemory(code, data, size);
	}

	// A jump or a call to an address.
	void MakeBranch(BYTE *branch, BYTE op, const BYTE *code, const void *to)
	{
		const INT32 distance = static_cast<const BYTE *>(to) - (code + 5);

		branch[0] = op;
		std::memcpy(branch + 1, &distance, sizeof(distance));
	}
}

static std::vector<void *> gHooks;

void Fixes::Remove()
{
	RemoveOptions();

	for (auto hook = gHooks.rbegin(); hook != gHooks.rend(); ++hook)
		U::Memory::Unsplice(*hook);

	gHooks.clear();
}

namespace Fixes
{
	void Module::Remember(void *hook)
	{
		gHooks.push_back(hook);
	}

	bool Module::Bytes(uintptr_t offset, std::initializer_list<BYTE> from, std::initializer_list<BYTE> to) const
	{
		BYTE *code = At<BYTE>(offset);

		if (from.size() != to.size() || std::memcmp(code, from.begin(), from.size()) != 0)
			return false;

		return Write(code, to.begin(), to.size());
	}

	bool Module::Address(uintptr_t offset, uintptr_t from, const void *to) const
	{
		BYTE *code = At<BYTE>(offset);
		const void *expected = At(from);

		if (std::memcmp(code, &expected, sizeof(expected)) != 0)
			return false;

		return Write(code, &to, sizeof(to));
	}

	bool Module::Value(uintptr_t offset, const void *from, const void *to) const
	{
		const void **value = At<const void *>(offset);

		return *value == from && Write(reinterpret_cast<BYTE *>(value), &to, sizeof(to));
	}

	bool Module::Call(uintptr_t offset, uintptr_t from, const void *to) const
	{
		BYTE *code = At<BYTE>(offset);
		BYTE expected[6] = { 0xFF, 0x15 };
		BYTE call[6];
		size_t size = 6;

		if (code[0] == OP_CALL)
		{
			MakeBranch(expected, OP_CALL, code, At(from));
			size = 5;
		}
		else
		{
			const void *pointer = At(from);
			std::memcpy(expected + 2, &pointer, sizeof(pointer));
		}

		if (std::memcmp(code, expected, size) != 0)
			return false;

		MakeBranch(call, OP_CALL, code, to);
		call[5] = OP_NOP;

		return Write(code, call, size);
	}

	bool Module::Code(uintptr_t offset, std::initializer_list<BYTE> from, const void *to) const
	{
		BYTE *code = At<BYTE>(offset);
		BYTE call[32];

		if (from.size() < 5 || from.size() > sizeof(call) || std::memcmp(code, from.begin(), from.size()) != 0)
			return false;

		std::memset(call, OP_NOP, sizeof(call));
		MakeBranch(call, OP_CALL, code, to);

		return Write(code, call, from.size());
	}

	bool Module::Jump(uintptr_t offset, std::initializer_list<BYTE> from, uintptr_t to) const
	{
		BYTE *code = At<BYTE>(offset);
		BYTE jump[5];

		if (std::memcmp(code, from.begin(), from.size()) != 0)
			return false;

		MakeBranch(jump, OP_JUMP, code, At(to));

		return Write(code, jump, sizeof(jump));
	}
}
