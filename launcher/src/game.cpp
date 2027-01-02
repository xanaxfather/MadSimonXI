#include "game.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <vector>

#include <Windows.h>
#include <shellapi.h>
#include <tlhelp32.h>

#include "unlocks.hpp"

namespace fs = std::filesystem;

static const wchar_t *const c_options = L"cryoffear\\madsimon_launcher.txt";
static const wchar_t *const c_key = L"Software\\Valve\\Cry of Fear\\Settings";

bool Game::Find(std::wstring &error)
{
	wchar_t path[MAX_PATH] = {};
	GetModuleFileNameW(nullptr, path, MAX_PATH);
	SetCurrentDirectoryW(fs::path(path).parent_path().c_str());

	std::error_code code;
	if (!fs::exists(L"cof.exe", code))
		error = L"Put this launcher into the Cry of Fear folder, next to cof.exe.";
	else if (!fs::exists(L"cryoffear\\cl_dlls\\CrashRpt.dll", code))
		error = L"Mad Simon XI is missing: cryoffear\\cl_dlls\\CrashRpt.dll";
	return error.empty();
}

static bool HasProcess(const wchar_t *name)
{
	const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (all == INVALID_HANDLE_VALUE)
		return false;

	PROCESSENTRY32W entry = { sizeof(entry) };
	bool is_there = false;
	for (BOOL ok = Process32FirstW(all, &entry); ok && !is_there; ok = Process32NextW(all, &entry))
		is_there = !_wcsicmp(entry.szExeFile, name);
	CloseHandle(all);
	return is_there;
}

bool Game::IsRunning()
{
	return HasProcess(L"cof.exe");
}

Choice_t Game::Load()
{
	Choice_t choice;
	std::ifstream file(c_options);
	file >> choice.graphics >> choice.window;
	choice.graphics = std::clamp(choice.graphics, 0, 5);
	choice.window = std::clamp(choice.window, 0, 3);
	return choice; // All unlocks are asked for each time.
}

void Game::Save(const Choice_t &choice)
{
	std::ofstream(c_options) << choice.graphics << " " << choice.window << "\n";
}

// Registry

static DWORD ReadNumber(HKEY root, const wchar_t *key, const wchar_t *name)
{
	DWORD value = 0, size = sizeof(value);
	RegGetValueW(root, key, name, RRF_RT_REG_DWORD, nullptr, &value, &size);
	return value;
}

static void WriteNumber(const wchar_t *name, DWORD value)
{
	RegSetKeyValueW(HKEY_CURRENT_USER, c_key, name, REG_DWORD, &value, sizeof(value));
}

// What the game remembers of its window
static const wchar_t *const c_names[] = { L"ScreenWindowed", L"ScreenWidth", L"ScreenHeight", L"ScreenBPP", L"MadSimonWidth", L"MadSimonHeight", L"MadSimonBorderless" };

static bool HasSteam()
{
	return HasProcess(L"steam.exe") && ReadNumber(HKEY_CURRENT_USER, L"Software\\Valve\\Steam\\ActiveProcess", L"ActiveUser");
}

bool Game::Play(const Choice_t &choice, const std::function<void(const wchar_t *)> &say, const std::function<void()> &started, std::wstring &error)
{
	enum { MINE, BORDERLESS, FULL_SCREEN, WINDOW };
	constexpr int MAXIMUM = 5;
	static const wchar_t *const presets[] = { L"", L"low", L"medium", L"high", L"ultra" };

	if (IsRunning())
	{
		error = L"Cry of Fear is already running.";
		return false;
	}

	// The game does not start without Steam, and Steam needs a moment to sign in.
	if (!HasSteam())
	{
		say(L"Starting Steam...");
		ShellExecuteW(nullptr, nullptr, L"steam://open/main", nullptr, nullptr, SW_SHOWNORMAL);
		// What is left from its last run looks like a sign-in, so not at once
		Sleep(5000);
		for (int i = 0; i < 180 && !HasSteam(); i++)
			Sleep(500);
		if (!HasSteam())
		{
			error = L"Steam is not ready. Sign in to Steam, then press Play again.";
			return false;
		}
		Sleep(5000);
	}

	if (!Unlocks::Restore(error) || (choice.unlocks && !Unlocks::OpenAll(error)))
		return false;

	const int width = GetSystemMetrics(SM_CXSCREEN), height = GetSystemMetrics(SM_CYSCREEN);
	std::vector<DWORD> before;

	// B279: one failed start makes the game use sw.dll from then on, without the graphics card. It can't work so.
	RegSetKeyValueW(HKEY_CURRENT_USER, c_key, L"EngineDLL", REG_SZ, L"hw.dll", sizeof(L"hw.dll"));

	std::wstring line = L"cof.exe -basedir cryoffear -game cryoffear -hw -heapsize 1536000";

	if (choice.graphics == MAXIMUM)
	{
		// Only for this session, so the size that the game remembers comes back afterwards.
		for (const auto name : c_names)
			before.push_back(ReadNumber(HKEY_CURRENT_USER, c_key, name));
		line += L" -windowed -w " + std::to_wstring(width) + L" -h " + std::to_wstring(height) + L" -maxquality -supersample 2 -samples 4 -anisotropy 16";
	}
	else
	{
		if (choice.graphics)
			line += std::wstring(L" -graphics ") + presets[choice.graphics];
		if (choice.window != MINE)
		{
			WriteNumber(L"ScreenWindowed", choice.window != FULL_SCREEN);
			WriteNumber(L"MadSimonBorderless", choice.window == BORDERLESS);
			if (choice.window != WINDOW)
			{
				WriteNumber(L"ScreenWidth", width);
				WriteNumber(L"ScreenHeight", height);
				WriteNumber(L"MadSimonWidth", choice.window == BORDERLESS ? width : 0);
				WriteNumber(L"MadSimonHeight", choice.window == BORDERLESS ? height : 0);
			}
		}
	}

	if (!choice.load.empty())
		line += L" +load " + std::wstring(choice.load.begin(), choice.load.end());

	SetEnvironmentVariableW(L"__COMPAT_LAYER", L"HighDpiAware"); // Real pixels, not stretched by Windows
	SetEnvironmentVariableW(L"SHIM_MCCOMPAT", L"0x800000001"); // On laptops: the NVIDIA card

	say(L"Starting Cry of Fear...");
	STARTUPINFOW startup = { sizeof(startup) };
	PROCESS_INFORMATION process = {};
	const bool ok = CreateProcessW(L"cof.exe", line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process);
	if (ok)
	{
		WaitForInputIdle(process.hProcess, 15000);
		started();
		WaitForSingleObject(process.hProcess, INFINITE);
		CloseHandle(process.hThread);
		CloseHandle(process.hProcess);
	}
	else
		error = L"cof.exe did not start.";

	for (size_t i = 0; i < before.size(); i++)
		WriteNumber(c_names[i], before[i]);

	std::wstring problem;
	if (!Unlocks::Restore(problem))
		error = problem;
	return error.empty();
}
