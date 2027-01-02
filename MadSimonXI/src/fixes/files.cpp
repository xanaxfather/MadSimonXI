#include "fixes.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <string>
#include <unordered_map>

#include "hlsdk/public/FileSystem.h"

#include "core/global.hpp"

#include "patch.hpp"

//
// Models, pictures and sounds with mistakes of their own. The repaired ones are in
// madsimon/fixed, and the game gets them when it asks for the old ones. So no file of
// the game is changed, and whoever has replaced one of them keeps his own.
// They are from the Unofficial Patch by Kralich, Jane Thrace and Maximustheone.
//

constexpr int OpenIndex = 10; // In the table of the file system
constexpr const char *c_folder = "madsimon/fixed/";

using Open_t = FileHandle_t(__thiscall *)(void *, const char *, const char *, const char *);

static Open_t orgOpen;
static IFileSystem *gFileSystem;

// The size that the file of the game has. Afterwards -1 if it is another one, and 0 if it is fine.
static std::unordered_map<std::string, int> gFiles;

static std::string NameOf(const char *path)
{
	std::string name = path;
	for (auto &letter : name)
		letter = letter == '\\' ? '/' : static_cast<char>(tolower(static_cast<unsigned char>(letter)));
	return name;
}

static int SizeOf(void *self, const char *path, const char *id)
{
	const auto file = orgOpen(self, path, "rb", id);
	if (!file)
		return -1;
	const int size = static_cast<int>(gFileSystem->Size(file));
	gFileSystem->Close(file);
	return size;
}

static FileHandle_t __fastcall hkOpen(void *self, int, const char *path, const char *options, const char *id)
{
	if (!path || !options || *options != 'r' || strchr(options, '+'))
		return orgOpen(self, path, options, id);

	// Most files are not one of them, so this has to be quick.
	const auto length = strlen(path);
	if (length < 5 || length > 200)
		return orgOpen(self, path, options, id);
	const auto it = gFiles.find(NameOf(path));
	if (it == gFiles.end() || it->second < 0)
		return orgOpen(self, path, options, id);

	if (it->second > 0)
		it->second = SizeOf(self, path, id) == it->second ? 0 : -1;
	if (!it->second)
	{
		if (const auto file = orgOpen(self, (c_folder + it->first).c_str(), options, id))
			return file;
	}
	return orgOpen(self, path, options, id);
}

static std::string FolderOfMod()
{
	char path[MAX_PATH] = "";
	GetModuleFileNameA(GetModuleHandleA("CrashRpt.dll"), path, MAX_PATH);
	std::string folder = path;
	for (int i = 0; i < 2; i++) // Up from cl_dlls
		folder = folder.substr(0, folder.find_last_of("/\\"));
	return folder + "\\";
}

// The saved option, as the variable does not exist yet.
static bool IsWanted(const std::string &mod)
{
	std::ifstream file(mod + "madsimon_settings.txt");
	std::string name;
	float value;
	while (file >> name >> value)
		if (name == "smn_fixed_files")
			return value > 0.0f;
	return true;
}

// Before the first map: it loads its models earlier than the other fixes are installed.
bool Fixes::InstallFiles()
{
	const auto mod = FolderOfMod();
	std::ifstream list(mod + "madsimon\\fixed\\files.txt");
	if (!list || !IsWanted(mod))
		return true; // Without the list only the DLL was installed.

	std::string path;
	int size = 0;
	while (list >> size >> path)
		gFiles[NameOf(path.c_str())] = size;

	static constexpr BYTE c_open[] = { 0xFF, 0x50, 0x28 }; // FS_Open: call [eax + 28h]
	const Module engine(GetModuleHandleA("hw.dll"));
	gFileSystem = *engine.At<IFileSystem *>(0x37B424);
	if (!gFileSystem || gFiles.empty() || std::memcmp(engine.At(0x5D267), c_open, sizeof(c_open))
		|| *engine.At<void *>(0x5D25B) != engine.At(0x37B424))
		return false;

	const auto slot = *reinterpret_cast<void ***>(gFileSystem) + OpenIndex;
	orgOpen = reinterpret_cast<Open_t>(*slot);
	return U::Memory::CreateMemoryBackup(slot, sizeof(*slot)) && U::Memory::WritePointer(slot, hkOpen);
}
