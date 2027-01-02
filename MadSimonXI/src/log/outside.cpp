#include "outside.hpp"

#include "../../resources/resource.h"

#include <cstdio>
#include <string>

#include "utils/text_utils.hpp"

//
// rundll32.exe CrashRpt.dll,WatchGame <process>
//
#pragma comment(linker, "/EXPORT:WatchGame=_WatchGame@16")

using U::Text::Format;

extern "C" void CALLBACK ShowCrash(HWND, HINSTANCE, LPSTR line, int);

static Outside::Shared_t gOwn; // Until there is a shared one, and if there can be none
static Outside::Shared_t *gShared = &gOwn;

Outside::Shared_t &Outside::Shared() { return *gShared; }

extern "C" IMAGE_DOS_HEADER __ImageBase;

// Many builds have the same version.
const char *Outside::Version()
{
	static char s_text[64];
	if (!*s_text)
		sprintf_s(s_text, "%s (build %08lX)", PRODUCTVER_STR, reinterpret_cast<const IMAGE_NT_HEADERS *>(reinterpret_cast<const BYTE *>(&__ImageBase) + __ImageBase.e_lfanew)->FileHeader.TimeDateStamp);
	return s_text;
}

static std::string NameOf(DWORD process) { return Format("Local\\MadSimonXI-%lu", process); }

bool Outside::Start()
{
	gOwn.size = sizeof(gOwn);
	const DWORD process = GetCurrentProcessId();
	const HANDLE memory = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Shared_t), NameOf(process).c_str());
	const auto view = memory ? static_cast<Shared_t *>(MapViewOfFile(memory, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared_t))) : nullptr;
	if (!view)
		return false;
	*view = gOwn; // This also brings all of it into memory now, and not while somebody plays
	gShared = view;

	char self[MAX_PATH], short_self[MAX_PATH], windows[MAX_PATH], command[1024];
	HMODULE module = nullptr;
	GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(&gOwn), &module);
	GetModuleFileNameA(module, self, sizeof(self));
	GetSystemDirectoryA(windows, sizeof(windows));
	if (!GetShortPathNameA(self, short_self, sizeof(short_self)))
		strcpy_s(short_self, self); // rundll32 ends the name of the file at the first comma or space.
	sprintf_s(command, "\"%s\\rundll32.exe\" \"%s\",WatchGame %lu", windows, short_self, process);

	// The window of a crash starts the game again in the same way.
	SetEnvironmentVariableA("SMN_CRASH_COMMAND", GetCommandLineA());
	STARTUPINFOA start = { sizeof(start) };
	PROCESS_INFORMATION started = {};
	if (!CreateProcessA(nullptr, command, nullptr, nullptr, FALSE, BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &start, &started))
		return false;
	CloseHandle(started.hThread);
	CloseHandle(started.hProcess);
	return true;
}

// From here on: the other process

static bool Write(const std::string &path, const std::string &text, const char *mode = "w")
{
	FILE *file = nullptr;
	if (fopen_s(&file, path.c_str(), mode) || !file)
		return false;
	fputs(text.c_str(), file);
	fclose(file);
	return true;
}

static std::string Meaning(DWORD code)
{
	switch (code)
	{
	case 0xC0000005: return "It used memory that does not belong to it (access violation)";
	case 0xC0000374: return "Its memory was damaged (heap corruption). The mistake happened some time before";
	case 0xC0000409: return "Windows ended it at once: a buffer overrun, or a mistake that nobody handled";
	case 0xC00000FD: return "A function called itself without an end (stack overflow)";
	case 0xC0000017: return "There was no memory left";
	case 3: return "The game itself gave up (abort)";
	default: return "Unknown error";
	}
}

static std::string HideName(std::string text, const char *name)
{
	const size_t length = strlen(name);
	for (size_t at = 0; length >= 3 && at + length <= text.size(); at++)
		if (!_strnicmp(text.c_str() + at, name, length))
			std::fill_n(text.begin() + at, length, '*');
	return text;
}

static std::string Report(const Outside::Shared_t &game, DWORD code, const SYSTEMTIME &now, DWORD ticks)
{
	const auto &state = game.state;
	std::string text = "Cry of Fear stopped working\n===============================\n\n";
	text += Format("  What happened   %s (0x%08lX).\n", Meaning(code).c_str(), code);
	text += game.is_closing ? "  Where           While it was closed. Nothing is lost.\n" : "  Where           Unknown, Windows ended the game before it could say so\n";
	text += Format("  When            %04d-%02d-%02d %02d:%02d:%02d, the game ran for %lu min\n", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, (ticks - game.start) / 60000);
	text += state.is_playing ? Format("  Map             %s, at %.0f %.0f %.0f\n", state.map, state.place[0], state.place[1], state.place[2])
		: Format("  Map             %s\n", state.map[0] ? "Loading, or in the main menu" : "None yet");
	text += "  What may help   Load your last save. If it happens again at the same place, please report it with this file.\n";
	text += Format("  Version         Mad Simon XI %s\n", Outside::Version());

	text += "\nWhat happened before\n--------------------\n";
	const unsigned most = _countof(game.notes);
	for (unsigned i = game.note_count > most ? game.note_count - most : 0; i < game.note_count; i++)
		text += Format("  %6.1f s before: %s\n", (ticks - game.notes[i % most].time) / 1000.0f, game.notes[i % most].text);

	text += Format("\nThe computer\n------------\n  Windows    %s\n  Processor  %s\n  Graphics   %s\n", game.windows, game.processor, game.card);

	text += "\nThe last lines of the console\n-----------------------------\n";
	for (unsigned i = game.console_at > sizeof(game.console) ? game.console_at - sizeof(game.console) : 0; i < game.console_at; i++)
		if (const char c = game.console[i % sizeof(game.console)]; c == '\n' || static_cast<unsigned char>(c) >= 32)
			text += c;
	return text + "\n";
}

extern "C" void CALLBACK WatchGame(HWND, HINSTANCE, LPSTR line, int)
{
	const DWORD id = strtoul(line ? line : "", nullptr, 10);
	const HANDLE process = id ? OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id) : nullptr;
	const HANDLE memory = id ? OpenFileMappingA(FILE_MAP_READ, FALSE, NameOf(id).c_str()) : nullptr;
	const auto view = memory ? static_cast<const Outside::Shared_t *>(MapViewOfFile(memory, FILE_MAP_READ, 0, 0, 0)) : nullptr;
	if (!process || !view || view->size != sizeof(*view))
		return;

	SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1)); // It only waits, and needs next to nothing for that
	WaitForSingleObject(process, INFINITE);
	DWORD code = 0;
	GetExitCodeProcess(process, &code);
	const DWORD ticks = GetTickCount();
	SYSTEMTIME now;
	GetLocalTime(&now);

	const auto &game = *view;
	const bool is_forced = code == 1 || code == 0xFFFFFFFF; // The task manager, or another program
	const bool is_crash = !is_forced && (code >= 0x80000000 || code == 3);
	if (!game.has_report && !is_crash && (!is_forced || game.is_closing))
		return;

	std::string path = game.report, said;
	if (game.has_report)
		said = "The game crashed or froze.";
	else if (is_crash)
	{
		CreateDirectoryA(game.folder, nullptr);
		path = Format("%s\\crash-%04d-%02d-%02d-%02d%02d%02d.txt", game.folder, now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
		Write(path, HideName(Report(game, code, now, ticks), game.user));
		said = Format("The game crashed%s. %s (0x%08lX).", game.is_closing ? " while it was closed" : " without a word", Meaning(code).c_str(), code);
	}
	else
		said = "The game was ended from outside, for example by the task manager.";

	if (!path.empty())
	{
		Write(path.substr(0, path.rfind('.')) + ".blackbox.txt", BlackBox::Describe(game.box, ticks));
		said += " Report: crashes\\" + path.substr(path.find_last_of('\\') + 1);
	}
	if (game.session[0])
		Write(game.session, Format("%02d:%02d:%02d  CRASH    %s\n", now.wHour, now.wMinute, now.wSecond, said.c_str()), "a");

	// Nobody has to hear about a mistake after the end of the game.
	if (is_crash && !game.has_report && !game.is_closing)
		ShowCrash(nullptr, nullptr, path.data(), 0);
}
