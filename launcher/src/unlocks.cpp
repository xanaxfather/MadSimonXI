#include "unlocks.hpp"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

#include <Windows.h>

namespace fs = std::filesystem;
using Bytes_t = std::vector<char>;

static const fs::path c_file = L"cryoffear\\scriptsettings.dat";
static const fs::path c_session = L"cryoffear\\scriptsettings.dat.maxquality-session"; // The name that the .bat had

// Lines of the file, in the order of the game's table
static constexpr int c_lines[] = { 46, 47, 14, 6, 44, 21, 2, 38, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61,
	69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82 };

static bool Read(const fs::path &path, Bytes_t &data)
{
	std::ifstream file(path, std::ios::binary);
	data.assign(std::istreambuf_iterator<char>(file), {});
	return file.good() || file.eof();
}

// The new one is written completely before it takes the place of the old one.
static bool Replace(const Bytes_t &data, const fs::path &backup, std::wstring &error)
{
	const fs::path fresh = c_file.wstring() + L".new";
	{
		std::ofstream file(fresh, std::ios::binary);
		file.write(data.data(), data.size());
		if (!file.flush())
		{
			error = L"Could not write the unlocks. Nothing was changed.";
			return false;
		}
	}
	if (ReplaceFileW(c_file.c_str(), fresh.c_str(), backup.c_str(), 0, nullptr, nullptr))
		return true;

	DeleteFileW(fresh.c_str());
	error = L"Could not write the unlocks. Nothing was changed.";
	return false;
}

static bool Change(bool is_open, const fs::path &backup, std::wstring &error)
{
	// The Steam build keeps a locked and an unlocked version of every line in hl.dll. A line
	// that is neither of them is left alone, and all others with it.
	constexpr size_t TABLE = 0x1DC124, STEP = 48, OPEN = 24, SIZE = 20, LINE = 22;

	Bytes_t dll, data;
	if (!Read(L"cryoffear\\cl_dlls\\hl.dll", dll) || !Read(c_file, data) || dll.size() < TABLE + STEP * std::size(c_lines))
	{
		error = L"The unlocks of this copy of the game cannot be read.";
		return false;
	}

	const Bytes_t before = data;
	for (size_t i = 0; i < std::size(c_lines); i++)
	{
		const char *locked = dll.data() + TABLE + STEP * i, *open = locked + OPEN;
		const size_t at = LINE * c_lines[i];
		if (at + SIZE > data.size() || !memcmp(locked, open, SIZE) || (memcmp(&data[at], locked, SIZE) && memcmp(&data[at], open, SIZE)))
		{
			error = L"The unlocks look different from what the launcher knows. Nothing was changed.";
			return false;
		}
		memcpy(&data[at], is_open ? open : locked, SIZE);
	}
	return data == before || Replace(data, backup, error);
}

bool Unlocks::OpenAll(std::wstring &error)
{
	return Change(true, c_session, error);
}

bool Unlocks::HasSession()
{
	std::error_code code;
	return fs::exists(c_session, code);
}

bool Unlocks::Restore(std::wstring &error)
{
	if (!HasSession())
		return true;
	if (MoveFileExW(c_session.c_str(), c_file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
		return true;
	error = L"Your unlocks could not be put back. They are in cryoffear\\scriptsettings.dat.maxquality-session.";
	return false;
}

bool Unlocks::Clear(std::wstring &error)
{
	SYSTEMTIME now;
	GetLocalTime(&now);
	wchar_t name[96];
	swprintf_s(name, L"cryoffear\\scriptsettings.dat.before-reset-%04d%02d%02d-%02d%02d%02d-%03d.bak",
		now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
	return Change(false, name, error);
}
