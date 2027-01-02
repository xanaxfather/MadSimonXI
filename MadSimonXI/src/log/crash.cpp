#include "crash.hpp"

#include "../../resources/resource.h"

#include "common/settings.hpp"
#include "outside.hpp"
#include "session_log.hpp"
#include "fixes/fixes.hpp"
#include "utils/file_utils.hpp"

#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <exception>
#include <stdexcept>
#include <thread>
#include <utility>

#include <DbgHelp.h>
#include <Psapi.h>
#include <intrin.h>

//
// Nothing here may use the heap or std::string once something is wrong: the heap may be
// what broke, or the thread that crashed still holds its lock.
//
namespace
{
	enum Kind_t
	{
		CRASH,
		ENGINE_ERROR, // The engine gave up by itself, and said why
		OWN_ERROR, // This tool did
		FREEZE,
	};

	using Outside::Shared; // What the report says about the game is kept there while everything still works

	constexpr DWORD FROZEN = 25000; // Milliseconds without a picture
	constexpr int REPORTS = 10; // More are deleted

	BYTE *gEngine;
	bool gIsInstalled;
	HANDLE gThread, gEvent, gMainHandle;
	DWORD gThreadId, gMainThread;
	LPTOP_LEVEL_EXCEPTION_FILTER gOldFilter;
	void *gFirstFilter;
	volatile LONG gIsCrashing, gFrames;

	Kind_t gKind;
	EXCEPTION_POINTERS *gPointers;
	EXCEPTION_RECORD gRecord;
	CONTEXT gContext;
	DWORD gCrashedThread;
	char gError[512];

	char gReport[60000], gText[60000];
	size_t gLength;
	char gFile[MAX_PATH], gDump[MAX_PATH];

	int gTest;

	//
	// Text
	//
	void Add(const char *format, ...)
	{
		va_list args;
		va_start(args, format);
		const int added = _vsnprintf_s(gReport + gLength, sizeof(gReport) - gLength, _TRUNCATE, format, args);
		va_end(args);
		gLength = added >= 0 ? gLength + added : strlen(gReport);
	}

	void Title(const char *title)
	{
		Add("\n%s\n", title);
		for (size_t i = strlen(title); i; i--)
			Add("-");
		Add("\n");
	}

	bool Copy(const void *from, void *to, size_t size)
	{
		SIZE_T read = 0;
		return ReadProcessMemory(GetCurrentProcess(), from, to, size, &read) && read == size;
	}

	const char *FileOf(const char *path)
	{
		const char *name = path;
		for (const char *c = path; *c; c++)
			if (*c == '\\' || *c == '/')
				name = c + 1;
		return name;
	}

	HMODULE ModuleOf(DWORD address, char *name, size_t size)
	{
		HMODULE module = nullptr;
		char path[MAX_PATH] = {};
		if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(address), &module)
			|| !GetModuleFileNameA(module, path, sizeof(path)))
			return nullptr;
		strncpy_s(name, size, FileOf(path), _TRUNCATE);
		return module;
	}

	// "hl.dll + 0xDE170", which stays the same wherever Windows has put the file
	const char *PlaceOf(DWORD address, char *text, size_t size)
	{
		char name[MAX_PATH];
		if (const auto module = ModuleOf(address, name, sizeof(name)))
			sprintf_s(text, size, "%s + 0x%lX", name, address - reinterpret_cast<DWORD>(module));
		else
			sprintf_s(text, size, "0x%08lX, not in any file", address);
		return text;
	}

	bool IsCode(DWORD address)
	{
		MEMORY_BASIC_INFORMATION info;
		return address > 0x10000 && VirtualQuery(reinterpret_cast<void *>(address), &info, sizeof(info)) && info.State == MEM_COMMIT && info.Type == MEM_IMAGE
			&& (info.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
	}

	// Whether the code before it is a call, so that this can be where it returns to
	bool IsReturn(DWORD address)
	{
		BYTE code[7];
		if (!IsCode(address) || !Copy(reinterpret_cast<void *>(address - 7), code, sizeof(code)))
			return false;
		return code[2] == 0xE8 || (code[1] == 0xFF && (code[2] & 0x38) == 0x10) || (code[5] == 0xFF && (code[6] & 0x38) == 0x10)
			|| (code[4] == 0xFF && (code[5] & 0x38) == 0x10) || (code[0] == 0xFF && (code[1] & 0x38) == 0x10) || (code[3] == 0xFF && (code[4] & 0x38) == 0x10);
	}

	const char *NameOf(DWORD code)
	{
		switch (code)
		{
		case EXCEPTION_ACCESS_VIOLATION: return "Access violation";
		case EXCEPTION_STACK_OVERFLOW: return "Stack overflow";
		case EXCEPTION_INT_DIVIDE_BY_ZERO: return "Division by zero";
		case EXCEPTION_FLT_DIVIDE_BY_ZERO: return "Division by zero (float)";
		case EXCEPTION_ILLEGAL_INSTRUCTION: return "Illegal instruction";
		case EXCEPTION_PRIV_INSTRUCTION: return "Privileged instruction";
		case EXCEPTION_IN_PAGE_ERROR: return "File could not be read";
		case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "Array bounds exceeded";
		case EXCEPTION_BREAKPOINT: return "Breakpoint";
		case 0xE06D7363: return "C++ exception";
		case 0xC0000374: return "Heap corruption";
		case 0xC0000409: return "Buffer overrun";
		default: return "Unknown error";
		}
	}

	//
	// What it means for the player
	//
	enum Owner_t
	{
		OWNER_OTHER,
		OWNER_GAME,
		OWNER_ENGINE,
		OWNER_MENU,
		OWNER_US,
		OWNER_CARD,
		OWNER_WINDOWS,
		OWNER_STEAM,
		OWNER_SOUND,
	};

	Owner_t OwnerOf(const char *module, const char **description)
	{
		static const struct { const char *start; Owner_t owner; const char *description; } c_modules[] = {
			{ "hl.dll", OWNER_GAME, "the game: monsters, items and rules" },
			{ "client.dll", OWNER_GAME, "the game: picture, HUD and inventory" },
			{ "hw.dll", OWNER_ENGINE, "the engine" },
			{ "GameUI.dll", OWNER_MENU, "the main menu" },
			{ "vgui", OWNER_MENU, "the menus" },
			{ "CrashRpt.dll", OWNER_US, "Mad Simon XI" },
			{ "nvoglv", OWNER_CARD, "the graphics driver of NVIDIA" },
			{ "ati", OWNER_CARD, "the graphics driver of AMD" },
			{ "amd", OWNER_CARD, "the graphics driver of AMD" },
			{ "ig", OWNER_CARD, "the graphics driver of Intel" },
			{ "opengl32.dll", OWNER_CARD, "the way to the graphics driver" },
			{ "irrKlang.dll", OWNER_SOUND, "music and shots" },
			{ "ikp", OWNER_SOUND, "music" },
			{ "dsound.dll", OWNER_SOUND, "the sound of Windows" },
			{ "steam", OWNER_STEAM, "Steam" },
			{ "GameOverlay", OWNER_STEAM, "the Steam overlay" },
			{ "ntdll.dll", OWNER_WINDOWS, "Windows" },
			{ "kernel", OWNER_WINDOWS, "Windows" },
			{ "ucrtbase", OWNER_WINDOWS, "Windows" },
			{ "msvc", OWNER_WINDOWS, "Windows" },
			{ "user32.dll", OWNER_WINDOWS, "Windows" },
		};

		for (const auto &known : c_modules)
		{
			if (_strnicmp(module, known.start, strlen(known.start)))
				continue;
			*description = known.description;
			return known.owner;
		}
		*description = "not a file of the game";
		return OWNER_OTHER;
	}

	struct Memory_t
	{
		unsigned used, open, largest, limit; // Megabytes
	};

	Memory_t LookAtMemory()
	{
		SYSTEM_INFO system;
		GetSystemInfo(&system);

		SIZE_T used = 0, open = 0, largest = 0;
		MEMORY_BASIC_INFORMATION info;
		const auto end = reinterpret_cast<BYTE *>(system.lpMaximumApplicationAddress);

		for (auto at = static_cast<BYTE *>(system.lpMinimumApplicationAddress); at < end && VirtualQuery(at, &info, sizeof(info)); at = static_cast<BYTE *>(info.BaseAddress) + info.RegionSize)
		{
			if (info.State == MEM_FREE)
			{
				open += info.RegionSize;
				largest = max(largest, info.RegionSize);
			}
			else
				used += info.RegionSize;
		}
		return { used >> 20, open >> 20, largest >> 20, reinterpret_cast<DWORD>(end) >> 30 >= 3 ? 4u : 2u };
	}

	void AddSummary(const Memory_t &memory)
	{
		char module[MAX_PATH] = "", place[MAX_PATH + 32];
		const char *owner = "";
		const DWORD at = gContext.Eip;
		ModuleOf(at, module, sizeof(module));
		const auto who = module[0] ? OwnerOf(module, &owner) : OWNER_OTHER;
		const DWORD code = gRecord.ExceptionCode;
		const bool is_full = memory.open < 150 || memory.largest < 24;

		Add("  What happened   ");
		if (gKind == FREEZE)
			Add("The game has not drawn a picture for %lu seconds.\n", FROZEN / 1000);
		else if (gKind == ENGINE_ERROR)
			Add("The engine gave up: %s\n", gError);
		else if (gKind == OWN_ERROR)
			Add("Mad Simon XI gave up: %s\n", gError);
		else if (code == EXCEPTION_ACCESS_VIOLATION)
		{
			const DWORD address = gRecord.ExceptionInformation[1];
			const char *what = gRecord.ExceptionInformation[0] == 8 ? "run code" : gRecord.ExceptionInformation[0] ? "write to memory" : "read memory";
			if (address < 0x10000)
				Add("The game used something that was not there (%s at 0x%lX).\n", what, address);
			else
				Add("The game tried to %s that does not belong to it (0x%08lX).\n", what, address);
		}
		else if (code == EXCEPTION_STACK_OVERFLOW)
			Add("A function of the game called itself without an end (stack overflow).\n");
		else
			Add("%s (0x%08lX).\n", NameOf(code), code);

		if (gKind != ENGINE_ERROR)
			Add("  Where           %s%s%s%s\n", PlaceOf(at, place, sizeof(place)), owner[0] ? " (" : "", owner, owner[0] ? ")" : "");

		SYSTEMTIME now;
		GetLocalTime(&now);
		const DWORD minutes = (GetTickCount() - Shared().start) / 60000;
		Add("  When            %04d-%02d-%02d %02d:%02d:%02d, the game ran for ", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
		if (minutes >= 60)
			Add("%lu h %lu min\n", minutes / 60, minutes % 60);
		else
			minutes ? Add("%lu min\n", minutes) : Add("less than a minute\n");

		if (Shared().state.is_playing)
			Add("  Map             %s, at %.0f %.0f %.0f\n", Shared().state.map, Shared().state.place[0], Shared().state.place[1], Shared().state.place[2]);
		else
			Add("  Map             %s\n", Shared().state.map[0] ? "Loading, or in the main menu" : "None yet");

		Add("  Memory          %u MB used, %u MB left, %u MB of it in one piece%s\n", memory.used, memory.open, memory.largest, is_full ? ". That is not enough." : "");

		Add("  What may help   ");
		if (is_full && memory.limit < 4)
			Add("The memory was full. Turn on \"4 GB of memory\" in the menu of Mad Simon XI, page Speed.\n");
		else if (is_full)
			Add("The memory was full. Restart the game now and then, or choose lower graphics settings.\n");
		else if (gKind == FREEZE)
			Add("Wait a little longer: this window closes by itself if the game goes on. If nothing changes, end the game and load your last save.\n");
		else if (who == OWNER_CARD)
			Add("Update the graphics driver. If that changes nothing, turn off the picture options in Options, Gameplay, one by one.\n");
		else if (who == OWNER_US)
			Add("This is a mistake of Mad Simon XI. Please report it with this file. Your saves are fine.\n");
		else if (who == OWNER_STEAM)
			Add("Restart Steam, and try it without the overlay of Steam.\n");
		else if (who == OWNER_SOUND)
			Add("Check that your speakers or headphones are plugged in, then start the game again.\n");
		else if (who == OWNER_OTHER && module[0])
			Add("%s belongs to another program. Close programs that draw over games, and try again.\n", module);
		else
			Add("Load your last save. If it happens again at the same place, please report it with this file.\n");

		Add("  Version         Mad Simon XI %s\n", Outside::Version());
	}

	//
	// The parts for those who repair it
	//
	void AddStack()
	{
		char place[MAX_PATH + 32];

		Title("Calls, the last one first");
		Add("  %s\n", PlaceOf(gContext.Eip, place, sizeof(place)));

		// Nearly all code of the game keeps the frame of its caller.
		DWORD frame = gContext.Ebp;
		DWORD last = gContext.Esp;
		DWORD before = gContext.Eip;
		int same = 0, lines = 0;
		for (int count = 0; count < 4000; count++)
		{
			DWORD pair[2];
			if (frame < last || (frame & 3) || !Copy(reinterpret_cast<void *>(frame), pair, sizeof(pair)) || !IsCode(pair[1]))
				break;
			if (pair[1] == before)
				same++;
			else
			{
				if (same)
					Add("  ... %d more times\n", same);
				same = 0;
				Add("  %s\n", PlaceOf(pair[1], place, sizeof(place)));
				if (++lines >= 48)
					break;
			}
			before = pair[1];
			last = frame + 4;
			frame = pair[0];
		}
		if (same)
			Add("  ... %d more times\n", same);

		Title("Other places on the stack that code returns to");
		static DWORD stack[1536];
		size_t size = sizeof(stack);
		while (size >= 256 && !Copy(reinterpret_cast<void *>(gContext.Esp), stack, size))
			size /= 2;

		int found = 0;
		if (size >= 256)
			for (size_t i = 0; i < size / 4 && found < 40; i++)
				if (IsReturn(stack[i]))
				{
					Add("  +%03X  %s\n", static_cast<unsigned>(i * 4), PlaceOf(stack[i], place, sizeof(place)));
					found++;
				}
		if (!found)
			Add("  None\n");
	}

	void AddRegisters()
	{
		const auto &c = gContext;
		Title("Registers");
		Add("  eax %08lX  ebx %08lX  ecx %08lX  edx %08lX\n  esi %08lX  edi %08lX  ebp %08lX  esp %08lX\n  eip %08lX  flags %08lX  thread %lu%s\n",
			c.Eax, c.Ebx, c.Ecx, c.Edx, c.Esi, c.Edi, c.Ebp, c.Esp, c.Eip, c.EFlags, gCrashedThread, gCrashedThread == gMainThread ? " (main)" : "");

		BYTE code[16];
		if (Copy(reinterpret_cast<void *>(c.Eip), code, sizeof(code)))
		{
			Add("  code");
			for (const BYTE byte : code)
				Add(" %02X", byte);
			Add("\n");
		}
	}

	void AddState()
	{
		Title("The game");
		if (Shared().state.is_playing)
			Add("  Map %s for %.0f s, health %.0f, looks to %.0f %.0f\n", Shared().state.map, Shared().state.seconds, Shared().state.health, Shared().state.angles[0], Shared().state.angles[1]);
		Add("  Picture %d x %d, %ld pictures drawn\n", Shared().state.width, Shared().state.height, gFrames);

		Title("What happened before");
		const unsigned most = _countof(Shared().notes);
		const DWORD now = GetTickCount();
		for (unsigned i = Shared().note_count > most ? Shared().note_count - most : 0; i < Shared().note_count; i++)
			Add("  %6.1f s before: %s\n", (now - Shared().notes[i % most].time) / 1000.0f, Shared().notes[i % most].text);
		if (!Shared().note_count)
			Add("  Nothing\n");

		Title("Options that are not at their normal value");
		int count = 0;
		Settings::Each([](const char *name, float value, float normal, void *param)
			{
				if (value != normal)
					Add("  %s %g (%g)\n", name, value, normal), ++*static_cast<int *>(param);
			}, &count);
		if (!count)
			Add("  None\n");
	}

	void AddComputer(const Memory_t &memory)
	{
		MEMORYSTATUSEX status = { sizeof(status) };
		GlobalMemoryStatusEx(&status);

		Title("The computer");
		Add("  Windows    %s\n  Processor  %s\n  Memory     %llu MB, %llu MB of it free\n  Graphics   %s\n  The game may use %u GB\n",
			Shared().windows, Shared().processor, status.ullTotalPhys >> 20, status.ullAvailPhys >> 20, Shared().card[0] ? Shared().card : "Not started yet", memory.limit);
	}

	void AddConsole()
	{
		Title("The last lines of the console");
		const unsigned size = sizeof(Shared().console);
		unsigned i = Shared().console_at > size ? Shared().console_at - size : 0;

		// The first line is cut off.
		if (i)
			while (i < Shared().console_at && Shared().console[i % size] != '\n')
				i++;

		bool is_start = true;
		for (; i < Shared().console_at && gLength + 8 < sizeof(gReport); i++)
		{
			const char c = Shared().console[i % size];
			if (c == '\n')
				is_start = true;
			else if (static_cast<unsigned char>(c) >= 32)
			{
				if (is_start)
					Add("\n  ");
				is_start = false;
				gReport[gLength++] = c;
				gReport[gLength] = 0;
			}
		}
		Add("\n");
	}

	void AddModules()
	{
		static HMODULE modules[400];
		DWORD size = 0;

		Title("Files that were loaded");
		if (!EnumProcessModules(GetCurrentProcess(), modules, sizeof(modules), &size))
			return;

		for (size_t i = 0; i < min(size / sizeof(HMODULE), _countof(modules)); i++)
		{
			char path[MAX_PATH] = {};
			MODULEINFO info = {};
			GetModuleFileNameA(modules[i], path, sizeof(path));
			GetModuleInformation(GetCurrentProcess(), modules[i], &info, sizeof(info));

			IMAGE_DOS_HEADER dos;
			IMAGE_NT_HEADERS nt = {};
			if (Copy(modules[i], &dos, sizeof(dos)))
				Copy(reinterpret_cast<BYTE *>(modules[i]) + dos.e_lfanew, &nt, sizeof(nt));

			Add("  %08lX  %6lu KB  %08lX  %s\n", reinterpret_cast<DWORD>(modules[i]), info.SizeOfImage >> 10, nt.FileHeader.TimeDateStamp, FileOf(path));
		}
	}

	// The report may be sent to others, so nobody's name should be in it.
	void HideName()
	{
		const size_t length = strlen(Shared().user);
		if (length < 3)
			return;
		for (char *at = gReport; *at; at++)
			if (!_strnicmp(at, Shared().user, length))
				memset(at, '*', length);
	}

	bool Write(const char *path, const char *text, size_t length)
	{
		const HANDLE file = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (file == INVALID_HANDLE_VALUE)
			return false;

		// Notepad of old Windows versions wants both ends of a line.
		size_t size = 0;
		for (size_t i = 0; i < length && size + 2 < sizeof(gText); i++)
		{
			if (text[i] == '\n')
				gText[size++] = '\r';
			gText[size++] = text[i];
		}

		DWORD written = 0;
		const bool ok = WriteFile(file, gText, size, &written, nullptr) && written == size;
		CloseHandle(file);
		return ok;
	}

	void WriteDump()
	{
		using Write_t = BOOL(WINAPI *)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE, PMINIDUMP_EXCEPTION_INFORMATION, PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);
		const auto library = LoadLibraryA("dbghelp.dll");
		const auto write = library ? reinterpret_cast<Write_t>(GetProcAddress(library, "MiniDumpWriteDump")) : nullptr;
		if (!write)
			return;

		const HANDLE file = CreateFileA(gDump, GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (file == INVALID_HANDLE_VALUE)
			return;

		EXCEPTION_POINTERS pointers = { &gRecord, &gContext };
		MINIDUMP_EXCEPTION_INFORMATION info = { gCrashedThread, &pointers, FALSE };
		const auto type = static_cast<MINIDUMP_TYPE>(MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithUnloadedModules | MiniDumpWithThreadInfo);

		const bool ok = write(GetCurrentProcess(), GetCurrentProcessId(), file, type, &info, nullptr, nullptr)
			|| write(GetCurrentProcess(), GetCurrentProcessId(), file, MiniDumpNormal, &info, nullptr, nullptr);
		CloseHandle(file);
		if (!ok)
			DeleteFileA(gDump);
	}

	// Only the last ones are kept.
	void DeleteOld()
	{
		for (;;)
		{
			char pattern[MAX_PATH], oldest[MAX_PATH] = "";
			WIN32_FIND_DATAA found;
			int count = 0;

			sprintf_s(pattern, "%s\\crash-*.txt", Shared().folder);
			const HANDLE search = FindFirstFileA(pattern, &found);
			if (search == INVALID_HANDLE_VALUE)
				return;
			do
			{
				count++;
				if (!oldest[0] || strcmp(found.cFileName, oldest) < 0) // The date is in the name.
					strcpy_s(oldest, found.cFileName);
			} while (FindNextFileA(search, &found));
			FindClose(search);

			if (count <= REPORTS)
				return;

			char path[MAX_PATH];
			sprintf_s(path, "%s\\%s", Shared().folder, oldest);
			if (!DeleteFileA(path))
				return;
			strcpy_s(strrchr(path, '.'), 5, ".dmp");
			DeleteFileA(path);
		}
	}

	void WriteReport()
	{
		SYSTEMTIME now;
		GetLocalTime(&now);
		CreateDirectoryA(Shared().folder, nullptr);

		const char *kind = gKind == FREEZE ? "freeze" : "crash";
		sprintf_s(gFile, "%s\\%s-%04d-%02d-%02d-%02d%02d%02d.txt", Shared().folder, kind, now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
		strcpy_s(gDump, gFile);
		strcpy_s(strrchr(gDump, '.'), 5, ".dmp");
		strcpy_s(Shared().report, gFile);
		Shared().has_report = 1; // The process outside has nothing to add but the black box

		gLength = 0;
		const auto memory = LookAtMemory();

		const char *title = gKind == FREEZE ? "Cry of Fear stopped answering" : "Cry of Fear stopped working";
		Add("%s\n===============================\n\n", title);
		AddSummary(memory);

		// Something is written before anything else can go wrong.
		HideName();
		Write(gFile, gReport, gLength);

		AddStack();
		AddRegisters();
		AddState();
		AddComputer(memory);
		AddConsole();
		AddModules();
		HideName();
		Write(gFile, gReport, gLength);

		WriteDump();
		DeleteOld();
	}

	// Another program shows the window: ours is broken, and would stand there with its last
	// picture and the last piece of its sound over and over.
	bool ShowWindowOutside()
	{
		char self[MAX_PATH], short_self[MAX_PATH], windows[MAX_PATH], command[1024];
		HMODULE module = nullptr;

		GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(&ShowWindowOutside), &module);
		GetModuleFileNameA(module, self, sizeof(self));
		GetSystemDirectoryA(windows, sizeof(windows));

		// rundll32 ends the name of the file at the first comma or space.
		if (!GetShortPathNameA(self, short_self, sizeof(short_self)))
			strcpy_s(short_self, self);

		sprintf_s(command, "\"%s\\rundll32.exe\" \"%s\",ShowCrash %s", windows, short_self, gFile);
		SetEnvironmentVariableA("SMN_CRASH_COMMAND", GetCommandLineA());

		STARTUPINFOA start = { sizeof(start) };
		PROCESS_INFORMATION process = {};
		AllowSetForegroundWindow(ASFW_ANY);
		if (!CreateProcessA(nullptr, command, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process))
			return false;
		CloseHandle(process.hThread);
		CloseHandle(process.hProcess);
		return true;
	}

	BOOL CALLBACK FindWindowOf(HWND window, LPARAM param)
	{
		if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER))
			return TRUE;
		*reinterpret_cast<HWND *>(param) = window;
		return FALSE;
	}

	// The window of a freeze closes by itself when the game goes on.
	HANDLE gIsAwake;

	volatile LONG gHasThawed; // For the thread of the game, the log is only for that one

	void LookForFreeze()
	{
		static LONG last_frames;
		static DWORD last_change;
		static bool is_reported;

		const DWORD now = GetTickCount();
		if (gFrames != last_frames || !last_change)
		{
			last_frames = gFrames;
			last_change = now;
			if (std::exchange(is_reported, false))
			{
				Shared().has_report = 0;
				gHasThawed = 1;
				if (gIsAwake)
					SetEvent(gIsAwake);
			}
			return;
		}

		HWND window = nullptr;
		EnumThreadWindows(gMainThread, FindWindowOf, reinterpret_cast<LPARAM>(&window));

		// Loading takes long on some computers, but then the window still answers now and then.
		if (is_reported || !gFrames || now - last_change < FROZEN || !window || !IsHungAppWindow(window) || IsDebuggerPresent())
			return;

		is_reported = true;
		if (SuspendThread(gMainHandle) == static_cast<DWORD>(-1))
			return;

		gContext = {};
		gContext.ContextFlags = CONTEXT_FULL;
		const bool has_context = GetThreadContext(gMainHandle, &gContext);
		gKind = FREEZE;
		gCrashedThread = gMainThread;
		gRecord = {};
		gRecord.ExceptionAddress = reinterpret_cast<void *>(gContext.Eip);

		// It may hold a lock that writing needs, so it goes on before that.
		ResumeThread(gMainHandle);
		if (!has_context)
			return;
		WriteReport();

		char name[64];
		sprintf_s(name, "MadSimonAwake%lu", GetCurrentProcessId());
		if (!gIsAwake)
			gIsAwake = CreateEventA(nullptr, TRUE, FALSE, name);
		ResetEvent(gIsAwake);
		sprintf_s(name, "%lu", GetCurrentProcessId());
		SetEnvironmentVariableA("SMN_FROZEN_GAME", name);
		ClipCursor(nullptr); // It would be caught in the game
		ShowWindowOutside();
		SetEnvironmentVariableA("SMN_FROZEN_GAME", nullptr); // Not for the window of a crash
	}

	DWORD WINAPI Reporter(LPVOID)
	{
		while (WaitForSingleObject(gEvent, 5000) == WAIT_TIMEOUT)
			LookForFreeze();

		WriteReport();

		ClipCursor(nullptr);
		ChangeDisplaySettingsA(nullptr, 0);
		if (!ShowWindowOutside())
		{
			gReport[3000] = 0;
			MessageBoxA(nullptr, gReport, "Cry of Fear", MB_ICONERROR | MB_SETFOREGROUND | MB_TOPMOST);
		}
		TerminateProcess(GetCurrentProcess(), 1);
		return 0;
	}

	// Never returns.
	void Hand(Kind_t kind, const EXCEPTION_RECORD &record, const CONTEXT &context)
	{
		if (GetCurrentThreadId() == gThreadId)
			TerminateProcess(GetCurrentProcess(), 1); // The report itself went wrong. What it has written stays.

		if (InterlockedExchange(&gIsCrashing, 1))
			Sleep(INFINITE);

		gKind = kind;
		gRecord = record;
		gContext = context;
		gCrashedThread = GetCurrentThreadId();
		SetEvent(gEvent);

		// If this thread holds a lock that the report waits for, it must not wait forever.
		Sleep(30000);
		TerminateProcess(GetCurrentProcess(), 1);
	}

	LONG WINAPI Filter(EXCEPTION_POINTERS *pointers)
	{
		if (IsDebuggerPresent())
			return EXCEPTION_CONTINUE_SEARCH;

		Hand(CRASH, *pointers->ExceptionRecord, *pointers->ContextRecord);
		return EXCEPTION_EXECUTE_HANDLER;
	}

	// Windows ends the game without asking the filter when its memory is damaged. Here it still asks.
	LONG WINAPI FirstFilter(EXCEPTION_POINTERS *pointers)
	{
		if (pointers->ExceptionRecord->ExceptionCode == 0xC0000374 && !IsDebuggerPresent())
			Hand(CRASH, *pointers->ExceptionRecord, *pointers->ContextRecord);
		return EXCEPTION_CONTINUE_SEARCH;
	}

	// The same for mistakes that C++ itself notices, in this tool and on any of its threads
	void GiveUp()
	{
		CONTEXT context = {};
		RtlCaptureContext(&context);
		EXCEPTION_RECORD record = {};
		record.ExceptionCode = 0xC0000409;
		record.ExceptionAddress = reinterpret_cast<void *>(context.Eip);
		Hand(OWN_ERROR, record, context);
	}

	void OnAbort(int)
	{
		strcpy_s(gError, "something went wrong that nobody handled");
		if (const auto error = std::current_exception())
		{
			try { std::rethrow_exception(error); }
			catch (const std::exception &what) { strncpy_s(gError, what.what(), _TRUNCATE); }
			catch (...) {}
		}
		GiveUp();
	}

	void OnBadParameter(const wchar_t *, const wchar_t *, const wchar_t *, unsigned, uintptr_t)
	{
		strcpy_s(gError, "a function of C++ got something that it can not use");
		GiveUp();
	}

	// The engine catches everything that happens in its own thread. It wrote a file into the
	// folder of Steam then, and stood still without a word.
	void(*orgMiniDump)(unsigned, EXCEPTION_POINTERS *);

	void hkMiniDump(unsigned code, EXCEPTION_POINTERS *pointers)
	{
		if (pointers && !IsDebuggerPresent())
			Hand(CRASH, *pointers->ExceptionRecord, *pointers->ContextRecord);
		orgMiniDump(code, pointers);
	}

	void(*orgSysError)(const char *, ...);

	void hkSysError(const char *format, ...)
	{
		va_list args;
		va_start(args, format);
		_vsnprintf_s(gError, _TRUNCATE, format, args);
		va_end(args);

		for (char *c = gError; *c; c++)
			if (*c == '\n' || *c == '\r')
				*c = ' ';

		CONTEXT context = {};
		RtlCaptureContext(&context);

		// Who gave up is the one who called this, not we.
		const auto frame = static_cast<const DWORD *>(_AddressOfReturnAddress());
		context.Eip = frame[0];
		context.Ebp = frame[-1];
		context.Esp = reinterpret_cast<DWORD>(frame + 1);

		EXCEPTION_RECORD record = {};
		record.ExceptionAddress = reinterpret_cast<void *>(context.Eip);
		Hand(ENGINE_ERROR, record, context);
	}

	void(*orgConPrintf)(const char *, ...);

	void hkConPrintf(const char *format, ...)
	{
		char text[4096];
		va_list args;
		va_start(args, format);
		_vsnprintf_s(text, _TRUNCATE, format, args);
		va_end(args);

		for (const char *c = text; *c; c++)
			Shared().console[Shared().console_at++ % sizeof(Shared().console)] = *c;
		orgConPrintf("%s", text);
		Session::OnConsole(text);
	}

	//
	// smn_crashtest
	//
	__declspec(noinline) int Endless(volatile int *value)
	{
		volatile int room[256] = {};
		room[*value & 255] = *value + 1;
		return *value < 0 ? 0 : Endless(&room[*value & 255]) + room[0];
	}

	bool gBreaksAtEnd;

	void Test_f()
	{
		gTest = G::Engine.Cmd_Argc() > 1 ? atoi(G::Engine.Cmd_Argv(1)) : 0;
		if (!gTest)
			G::Engine.Con_Printf("Breaks the game to try the report: 1 bad memory, 2 error of the engine, 3 endless calls, 4 in another thread, 5 freeze,\n"
				"6 mistake of C++ in a thread, 7 damaged memory, 8 buffer overrun, 9 while the game is closed\n");
	}

	void Break()
	{
		const int test = gTest;
		gTest = 0;
		volatile int one = 1;

		switch (test)
		{
		case 1:
			*reinterpret_cast<volatile int *>(4) = one;
			break;
		case 2:
			reinterpret_cast<void(*)(const char *, ...)>(gEngine + 0xF2656)("A test of the crash report, number %d", test);
			break;
		case 3:
			Endless(&one);
			break;
		case 4:
			CloseHandle(CreateThread(nullptr, 0, [](LPVOID) -> DWORD { return *reinterpret_cast<volatile DWORD *>(8); }, nullptr, 0, nullptr));
			break;
		case 6:
			std::thread([] { throw std::runtime_error("a test of the crash report"); }).detach();
			break;
		case 7:
			RaiseException(0xC0000374, EXCEPTION_NONCONTINUABLE, 0, nullptr); // What Windows does then
			break;
		case 8:
			__fastfail(FAST_FAIL_FATAL_APP_EXIT);
		case 9:
			gBreaksAtEnd = true;
			break;
		case 5:
			for (const DWORD start = GetTickCount(); GetTickCount() - start < 45000;)
				one = one + 1;
			break;
		}
	}
}

void Crash::Install()
{
	gEngine = reinterpret_cast<BYTE *>(GetModuleHandleA("hw.dll"));
	Shared().size = sizeof(Shared());
	Shared().start = GetTickCount();
	gMainThread = GetCurrentThreadId();
}

bool Crash::InstallGame(const Fixes::Module &engine)
{
	if (G::Engine.CheckParm("-nocrashreport", nullptr))
		return true;

	sprintf_s(Shared().folder, "%s\\crashes", G::Engine.pfnGetGameDirectory());
	char full[MAX_PATH];
	if (GetFullPathNameA(Shared().folder, sizeof(full), full, nullptr))
		strcpy_s(Shared().folder, full);

	DWORD size = sizeof(Shared().user);
	GetUserNameA(Shared().user, &size);

	size = sizeof(Shared().processor);
	RegGetValueA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "ProcessorNameString", RRF_RT_REG_SZ, nullptr, Shared().processor, &size);

	OSVERSIONINFOW version = { sizeof(version) };
	const auto get = reinterpret_cast<LONG(WINAPI *)(OSVERSIONINFOW *)>(GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlGetVersion"));
	if (get)
		get(&version);
	sprintf_s(Shared().windows, "%s, build %lu", version.dwBuildNumber >= 22000 ? "11" : version.dwMajorVersion == 10 ? "10" : version.dwMajorVersion == 6 ? "7 or 8" : "Unknown", version.dwBuildNumber);

	const bool ok = !memcmp(engine.At(0xF4BF2), "\x55\x8B\xEC\x81\xEC\x00\x01\x00\x00\x68", 10) && engine.Hook(0xF4BF2, hkMiniDump, &orgMiniDump)
		&& !memcmp(engine.At(0xF2656), "\x55\x8B\xEC\x81\xEC\x04\x04\x00\x00", 9) && engine.Hook(0xF2656, hkSysError, &orgSysError)
		&& !memcmp(engine.At(0x4AA99), "\x55\x8B\xEC", 3) && engine.Hook(0x4AA99, hkConPrintf, &orgConPrintf);

	gMainThread = GetCurrentThreadId();
	DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &gMainHandle, 0, FALSE, DUPLICATE_SAME_ACCESS);
	gEvent = CreateEventA(nullptr, FALSE, FALSE, nullptr);
	gThread = CreateThread(nullptr, 256 * 1024, Reporter, nullptr, 0, &gThreadId);

	// Room to say something after endless calls
	ULONG room = 32 * 1024;
	SetThreadStackGuarantee(&room);

	gOldFilter = SetUnhandledExceptionFilter(Filter);
	gFirstFilter = AddVectoredExceptionHandler(0, FirstFilter);
	_set_abort_behavior(0, _WRITE_ABORT_MSG);
	signal(SIGABRT, OnAbort);
	_set_invalid_parameter_handler(OnBadParameter);
	gIsInstalled = true;

	Outside::Version(); // Ready before anything breaks
	strcpy_s(Shared().session, U::File::InMod("madsimon_session.txt").c_str());
	if (GetFullPathNameA(Shared().session, sizeof(full), full, nullptr))
		strcpy_s(Shared().session, full);
	Outside::Start(); // Without it there is only the report from in here
	return ok && gThread;
}

void Crash::Closing() { Shared().is_closing = 1; }

void Crash::Remove()
{
	if (!gIsInstalled)
		return;

	if (gBreaksAtEnd)
		*reinterpret_cast<volatile int *>(4) = 1;

	// It would go on in code that is not there anymore. It only waits, and holds nothing.
	SetUnhandledExceptionFilter(gOldFilter);
	RemoveVectoredExceptionHandler(gFirstFilter);
	signal(SIGABRT, SIG_DFL);
	TerminateThread(gThread, 0);
	CloseHandle(gThread);
	CloseHandle(gEvent);
	CloseHandle(gMainHandle);
	gIsInstalled = false;
}

void Crash::Register()
{
	G::Engine.pfnAddCommand(const_cast<char *>("smn_crashtest"), Test_f);
}

void Crash::Update()
{
	if (gHasThawed && InterlockedExchange(&gHasThawed, 0))
		Session::Note(Session::WARN, "The game stood still for more than 25 seconds, and goes on now. %s", strrchr(gFile, '\\') ? strrchr(gFile, '\\') + 1 : "");

	InterlockedIncrement(&gFrames);
	if (gTest)
		Break();

	// Twice a second is enough.
	static DWORD last;
	const DWORD now = GetTickCount();
	if (now - last < 500)
		return;
	last = now;

	if (!Shared().card[0])
	{
		const auto get = reinterpret_cast<const char *(WINAPI *)(unsigned)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glGetString"));
		const char *card = get ? get(0x1F01) : nullptr; // GL_RENDERER, GL_VERSION
		if (card)
			sprintf_s(Shared().card, "%s, OpenGL %s", card, get(0x1F02));
	}

	// Others set their own when they start, like the drivers and Steam.
	if (gIsInstalled)
		SetUnhandledExceptionFilter(Filter);

	SCREENINFO screen = { sizeof(screen) };
	G::Engine.pfnGetScreenInfo(&screen);
	Shared().state.width = screen.iWidth;
	Shared().state.height = screen.iHeight;

	Shared().state.is_playing = *P::cstate == ca_active;
	const auto player = Shared().state.is_playing ? G::Engine.GetLocalPlayer() : nullptr;
	if (!player)
		return;

	const auto level = G::Engine.pfnGetLevelName();
	strncpy_s(Shared().state.map, level ? FileOf(level) : "", _TRUNCATE);
	if (const auto dot = strrchr(Shared().state.map, '.'))
		*dot = 0;
	for (int i = 0; i < 3; i++)
		Shared().state.place[i] = player->origin[i];
	Shared().state.angles[0] = player->angles[0];
	Shared().state.angles[1] = player->angles[1];
	Shared().state.seconds = G::Engine.GetClientTime();
	if (const auto simon = G::Server.pfnPEntityOfEntIndex(1); simon && !simon->free)
		Shared().state.health = simon->v.health;
}

bool Crash::HasComputer() { return Shared().card[0] != 0; }

std::string Crash::Computer()
{
	return std::string(Shared().card[0] ? Shared().card : "unknown graphics card") + "; " + Shared().processor + "; Windows " + Shared().windows;
}

void Crash::Note(const char *format, ...)
{
	auto &note = Shared().notes[Shared().note_count % _countof(Shared().notes)];
	va_list args;
	va_start(args, format);
	_vsnprintf_s(note.text, _TRUNCATE, format, args);
	va_end(args);
	note.time = GetTickCount();
	Shared().note_count++;
	const auto is = [&note](const char *word) { return !strncmp(note.text, word, strlen(word)); };
	Session::Note(is("Chaos") ? Session::EVENT : is("Saved") || is("NOT saved") || is("Loads") ? Session::SAVE : Session::MAP, "%s", note.text);
}
