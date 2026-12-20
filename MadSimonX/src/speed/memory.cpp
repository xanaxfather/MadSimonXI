#include "speed_internal.hpp"

#include <fstream>
#include <string>
#include <vector>

using namespace Speed;

//
// The game may only use 2 GB of memory, and stops or shows black textures when that is
// full. One flag in cof.exe raises it to 4 GB. The game reads it when it starts, so it
// has to be in the file. Windows does not allow to write to a running program, but to
// give it another name. (B277)
//

static std::string PathOf(const char *suffix = "")
{
	char path[MAX_PATH] = {};
	GetModuleFileNameA(nullptr, path, MAX_PATH);
	return std::string(path) + suffix;
}

// The flags of a program in its file. Null if it is none.
static WORD *FlagsOf(std::vector<char> &file)
{
	const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(file.data());
	if (file.size() < sizeof(*dos) || dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 || dos->e_lfanew + sizeof(IMAGE_NT_HEADERS32) > file.size())
		return nullptr;

	const auto nt = reinterpret_cast<IMAGE_NT_HEADERS32 *>(file.data() + dos->e_lfanew);
	return nt->Signature == IMAGE_NT_SIGNATURE && nt->FileHeader.Machine == IMAGE_FILE_MACHINE_I386 ? &nt->FileHeader.Characteristics : nullptr;
}

static std::vector<char> ReadProgram()
{
	std::ifstream in(PathOf(), std::ios::binary);
	return { std::istreambuf_iterator<char>(in), {} };
}

static bool gHasMore;

bool Speed::HasMoreMemory()
{
	return gHasMore;
}

static bool SetMoreMemory(bool is_on)
{
	auto file = ReadProgram();
	const auto flags = FlagsOf(file);

	if (!flags)
		return false;

	*flags = is_on ? *flags | IMAGE_FILE_LARGE_ADDRESS_AWARE : *flags & ~IMAGE_FILE_LARGE_ADDRESS_AWARE;

	const auto path = PathOf(), made = PathOf(".new"), old = PathOf(".old");

	{
		std::ofstream out(made, std::ios::binary | std::ios::trunc);
		out.write(file.data(), file.size());
		out.close();

		if (!out)
		{
			DeleteFileA(made.c_str());
			return false;
		}
	}

	// Changed twice without a restart: the running one has the other name already.
	if (GetFileAttributesA(old.c_str()) != INVALID_FILE_ATTRIBUTES)
	{
		if (!MoveFileExA(made.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
		{
			DeleteFileA(made.c_str());
			return false;
		}
	}
	else
	{
		if (!MoveFileA(path.c_str(), old.c_str()))
		{
			DeleteFileA(made.c_str());
			return false;
		}

		if (!MoveFileA(made.c_str(), path.c_str()))
		{
			MoveFileA(old.c_str(), path.c_str());
			DeleteFileA(made.c_str());
			return false;
		}
	}

	gHasMore = is_on;
	return true;
}

static void MoreMemory_f()
{
	const bool is_on = G::Engine.Cmd_Argc() > 1 ? atoi(G::Engine.Cmd_Argv(1)) != 0 : !gHasMore;

	if (is_on == gHasMore)
		G::Engine.Con_Printf("The game starts with %s GB of memory already.\n", is_on ? "4" : "2");
	else if (SetMoreMemory(is_on))
		G::Engine.Con_Printf("The game can use %s GB of memory when you start it again.\n", is_on ? "4" : "2");
	else
		G::Engine.Con_Printf("cof.exe could not be changed. Nothing is different.\n");
}

void Speed::RegisterMemory()
{
	// The one that was running at the change.
	DeleteFileA(PathOf(".old").c_str());

	auto file = ReadProgram();
	const auto flags = FlagsOf(file);
	gHasMore = flags && (*flags & IMAGE_FILE_LARGE_ADDRESS_AWARE);

	G::Engine.pfnAddCommand("smn_more_memory", MoreMemory_f);
}
