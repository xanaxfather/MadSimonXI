#include "speed_internal.hpp"

#include <Windows.h>

#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "core/global.hpp"

//
// Picking up an item made the game stutter: the HUD reads the item's file and
// picture from the disk in the frame that needs them, and so do the hints and the
// first draw of a weapon. A thread reads these files once at the start, at the
// lowest priority, so that Windows has them in memory when the game asks. The game
// still reads every file itself, as before. (B363, B365)
//

namespace fs = std::filesystem;

static void Touch(const fs::path &file)
{
	const HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
	if (handle == INVALID_HANDLE_VALUE)
		return;

	static char s_buffer[1 << 16];
	DWORD read = 0;
	while (ReadFile(handle, s_buffer, sizeof(s_buffer), &read, nullptr) && read)
		;
	CloseHandle(handle);
}

static std::vector<fs::path> FilesIn(const fs::path &folder)
{
	std::vector<fs::path> files;
	std::error_code error;
	for (fs::recursive_directory_iterator it(folder, error), end; !error && it != end; it.increment(error))
	{
		if (it->is_regular_file(error))
			files.push_back(it->path());
	}
	return files;
}

// The pictures an item names: "gfx/vgui/ammo/glock_slot.tga" and the like.
static void TouchPictures(const fs::path &game, const fs::path &script)
{
	const HANDLE handle = CreateFileW(script.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
	if (handle == INVALID_HANDLE_VALUE)
		return;

	char text[8192];
	DWORD size = 0;
	ReadFile(handle, text, sizeof(text) - 1, &size, nullptr);
	CloseHandle(handle);
	text[size] = 0;

	for (const char *quote = std::strchr(text, '"'); quote; )
	{
		const char *close = std::strchr(quote + 1, '"');
		if (!close)
			break;

		const std::string word(quote + 1, close);
		if (word.size() > 4 && !_stricmp(word.c_str() + word.size() - 4, ".tga"))
			Touch(game / word);
		quote = std::strchr(close + 1, '"');
	}
}

struct Warm_t
{
	HMODULE self;
	fs::path game;
};

static DWORD WINAPI Warm(void *param)
{
	const auto warm = static_cast<Warm_t *>(param);
	const HMODULE self = warm->self;

	SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);

	for (auto &&script : FilesIn(warm->game / "inventoryitems"))
	{
		Touch(script);
		TouchPictures(warm->game, script);
	}
	for (auto &&file : FilesIn(warm->game / "txtfiles"))
		Touch(file);
	Touch(warm->game / "decals.wad");
	for (auto &&file : FilesIn(warm->game / "models" / "weapons"))
		Touch(file);

	delete warm;

	// The thread keeps Mad Simon XI loaded until it is done.
	FreeLibraryAndExitThread(self, 0);
}

void Speed::WarmFiles()
{
	static bool s_started;
	if (s_started)
		return;
	s_started = true;

	HMODULE self = nullptr;
	if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&Warm), &self))
		return;

	std::error_code error;
	auto warm = new Warm_t { self, fs::absolute(G::Engine.pfnGetGameDirectory(), error) };
	if (const HANDLE thread = CreateThread(nullptr, 0, Warm, warm, 0, nullptr))
		CloseHandle(thread);
	else
	{
		delete warm;
		FreeLibrary(self);
	}
}
