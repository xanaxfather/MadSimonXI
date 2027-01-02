#include "fixes.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>

#include "common/comfort.hpp"
#include "core/global.hpp"

#include "patch.hpp"

using Fixes::Member;

//
// The letters of the menus. The game asks Windows for letters without smoothing,
// but gets ones with ClearType, which are up to a pixel wider on both sides than
// Windows says. The game copied only the width it was told, so the last column of
// most letters was missing ("1.00" looked like "1.CC"). Every letter gets that
// pixel here, and the gap to the next one gets smaller by the same amount.
//

static void(__fastcall *orgGetCharABCWidths)(void *, int, int, int &, int &, int &);

static void __fastcall hkGetCharABCWidths(void *font, int, int letter, int &a, int &b, int &c)
{
	orgGetCharABCWidths(font, 0, letter, a, b, c);

	const bool is_antialiased = Member<bool>(font, 0x2C);
	const bool is_underlined = Member<bool>(font, 0x34);

	// These are drawn in another way, or have no gaps.
	if (is_antialiased || is_underlined || b <= 0)
		return;

	a--;
	b += 2;
	c--;
}

static BYTE *gEngine;

template <typename T = void>
static T *EngineAt(uintptr_t offset)
{
	return reinterpret_cast<T *>(gEngine + offset);
}

//
// B544: the clock of the sounds went on while the game was paused. A line that
// somebody was saying lost the time that the menu was open, or ended.
//

static void(*orgPaintChannels)(int);

struct Channel_t
{
	const char *Sound; // Starts with its name
	int Volume[2];
	int End;
	BYTE Other[0x38];
};

static_assert(sizeof(Channel_t) == 0x48);

// A paused game mixes nothing at all, so with "Pause while reading" the pages and buttons of
// a note were silent. Sounds that started since then are heard, and the last ones of the
// interface. The world stays quiet and goes on where it was.
static bool PaintReading(int end, int advance)
{
	constexpr int MAX_CHANNELS = 128;
	static Channel_t before[MAX_CHANNELS];
	static bool was_reading;

	auto channels = EngineAt<Channel_t>(0xA64A20);
	auto &paused = *EngineAt<int>(0x11119E4);
	const int count = *EngineAt<int>(0xA649EC);

	if (!paused || *EngineAt<int>(0x791D38) || !Comfort::IsPausedToRead() || count > MAX_CHANNELS)
		return was_reading = false;

	if (!std::exchange(was_reading, true))
	{
		std::copy_n(channels, count, before);
		std::for_each(before + count, before + MAX_CHANNELS, [](Channel_t &channel) { channel.Sound = nullptr; });
	}

	const char *hidden[MAX_CHANNELS] = {};
	for (int i = 0; i < count; i++)
	{
		auto &channel = channels[i];
		const bool is_old = channel.Sound && channel.Sound == before[i].Sound && channel.End == before[i].End;
		if (!is_old || !_strnicmp(channel.Sound, "notes/", 6) || !_strnicmp(channel.Sound, "inventory/", 10))
		{
			before[i].Sound = nullptr;
			continue;
		}
		hidden[i] = std::exchange(channel.Sound, nullptr);
		channel.End += advance;
		before[i].End = channel.End;
	}

	paused = 0;
	orgPaintChannels(end);
	paused = 1;

	for (int i = 0; i < count; i++)
		if (hidden[i])
			channels[i].Sound = hidden[i];
	return true;
}

static void hkPaintChannels(int end)
{
	const bool is_paused = *EngineAt<int>(0x11119E4) || *EngineAt<int>(0x791D38);
	const int advance = end - *EngineAt<int>(0xA63560);

	if (advance > 0 && PaintReading(end, advance))
		return;

	if (is_paused && advance > 0)
	{
		auto channels = EngineAt<Channel_t>(0xA64A20);
		const int count = *EngineAt<int>(0xA649EC);

		for (int i = 0; i < count; i++)
			channels[i].End += advance;
	}

	orgPaintChannels(end);
}

//
// B352: closing the window left the game without shutting it down, which ended in
// a crash every time. Now it does the same as "Quit".
//

static void hkCloseWindow()
{
	constexpr int ACTIVE = 1;

	void *engine = *EngineAt<void *>(0x1CFD7C);
	const auto get_state = (*reinterpret_cast<int(__thiscall ***)(void *)>(engine))[4];

	if (get_state(engine) == ACTIVE)
		G::Engine.pfnClientCmd("quit\n");
}

//
// B242: after a tape recorder had refused to save, the next save from the console
// was allowed.
//

static void hkSaveGame()
{
	reinterpret_cast<void(*)()>(EngineAt(0x829D5))();

	*EngineAt<int>(0x6C9F1C) = 0;
}

//
// B227: only the first three steps of a flickering light came back with a save.
//

static void hkLoadLightStyle(char *style, const char *saved, int)
{
	// The caller made room for all of it.
	std::strcpy(style, saved);
}

//
// B254: the game was tied to the first processor core, which Windows itself uses
// the most.
//

// B248: after each level change the game ignored the keys for up to half a second. It
// compares the time of the player with its own to catch cheaters, and loading looks like
// one. There is nobody to cheat when playing alone.
static void(*orgCheckTimes)();

static void hkCheckTimes()
{
	if (!G::Engine.GetMaxClients || G::Engine.GetMaxClients() > 1) // The server of the menu starts before the rest
		orgCheckTimes();
}

// The game looks for the last map in the list of the next one, and minds capital letters.
// After "map C_start" it did not find it, left Simon behind and crashed. The game itself
// compares the names of maps in many places, too, so they are spelled like their files.
static int(*orgSpawnServer)(int, char *, char *);

static int hkSpawnServer(int is_demo, char *map, char *spot)
{
	static char spelled[64];

	const auto folder = G::Engine.pfnGetGameDirectory ? G::Engine.pfnGetGameDirectory() : nullptr;
	const size_t length = map ? strlen(map) : 0;
	if (!folder || !length || length >= sizeof(spelled) || strpbrk(map, "*?"))
		return orgSpawnServer(is_demo, map, spot);

	WIN32_FIND_DATAA file;
	const auto search = FindFirstFileA((std::string(folder) + "/maps/" + map + ".bsp").c_str(), &file);
	if (search == INVALID_HANDLE_VALUE)
		return orgSpawnServer(is_demo, map, spot);
	FindClose(search);

	// The short name of a file would be found as well.
	if (_strnicmp(file.cFileName, map, length) || _stricmp(file.cFileName + length, ".bsp") || !strncmp(file.cFileName, map, length))
		return orgSpawnServer(is_demo, map, spot);

	memcpy(spelled, file.cFileName, length);
	spelled[length] = '\0';
	return orgSpawnServer(is_demo, spelled, spot);
}

// B210: the texts that the engine puts together have 16 places in turn, but these began only 16 bytes
// after each other, so a longer text ran over the ones before it that were still in use.
static char *(*orgVa)(const char *, ...);

static char *hkVa(const char *format, ...)
{
	static char s_texts[16][1024];
	static unsigned s_next;

	const auto text = s_texts[++s_next % std::size(s_texts)];
	va_list args;
	va_start(args, format);
	_vsnprintf_s(text, sizeof(s_texts[0]), _TRUNCATE, format, args);
	va_end(args);
	return text;
}

// B005, B545: a player was thrown out with "Reliable channel overflowed" when the server had more to say to
// him at once than fits, as with a full inventory or a new map. The engine can send that in pieces, and does so for
// messages to everybody. Now it also does so for messages to one player, before the next one would not fit.
static void(*orgMessageEnd)();

static void hkMessageEnd()
{
	constexpr int CLIENT_SIZE = 0x5018, NETCHAN = 0x20, WAITING = 0x7C;
	constexpr int HEADER = 16; // the number of the message, its size and, for a new one, its name

	const auto dest = *reinterpret_cast<int *>(gEngine + 0x72F2F8);
	const auto player = *reinterpret_cast<edict_t **>(gEngine + 0x72F2F4);
	const auto is_started = *reinterpret_cast<int *>(gEngine + 0x72F300);

	if (is_started && dest == MSG_ONE && player && !(player->v.flags & FL_FAKECLIENT))
	{
		const int slot = reinterpret_cast<int(*)(const edict_t *)>(gEngine + 0xA8405)(player);
		const auto clients = *reinterpret_cast<BYTE **>(gEngine + 0x81F324);

		if (clients && slot >= 1 && slot <= *reinterpret_cast<int *>(gEngine + 0x81F328))
		{
			const auto client = clients + (slot - 1) * CLIENT_SIZE;
			const int size = *reinterpret_cast<int *>(gEngine + 0x1C1AA8);
			const int room = Member<int>(client, WAITING + 0xC);
			const int waiting = Member<int>(client, WAITING + 0x10);

			if (waiting > 0 && size + HEADER <= room && waiting + size + HEADER > room)
			{
				// An empty text: what waits already is all that has to go.
				BYTE nothing[0x14] = {};
				reinterpret_cast<void(*)(int, void *, void *)>(gEngine + 0x90AAD)(TRUE, client + NETCHAN, nothing);
			}
		}
	}

	orgMessageEnd();
}

//
// The picture that the engine has used last. It does not choose the same one again, but
// the models of client.dll choose theirs without telling it.
//

static int *gLastTexture;

void Fixes::ForgetTexture()
{
	if (gLastTexture)
		*gLastTexture = -1;
}

static bool FixPictures(const Fixes::Module &engine)
{
	static constexpr BYTE c_bind[] = { 0x3B, 0x55, 0x08, 0x75, 0x02, 0xEB, 0x29, 0x8B, 0x45, 0x08, 0xA3 };
	if (std::memcmp(engine.At(0x5D90C), c_bind, sizeof(c_bind)) || *engine.At<int *>(0x5D908) != engine.At<int>(0x1B50D8))
		return false;

	gLastTexture = engine.At<int>(0x1B50D8);
	return true;
}

void Fixes::InstallOptions()
{
	Check("screen mode", InstallScreen());
	Check("B397", InstallMenus());
	InstallStutter();

	// The Video page sets a flag when a slider has moved, and then restarts. Both
	// sliders change settings that the renderer reads in every frame.
	const auto gameui = GetModuleHandleA("GameUI.dll");

	// B496: the music of the menu started, stopped after half a second and started again.
	// Two parts of the game play it, and the first one doesn't know how loud it should be.
	Check("B496", gameui && Module(gameui).Bytes(0x3134B, { 0xFF, 0x52, 0x50 }, { 0x90, 0x90, 0x90 }));
	Check("sliders", gameui && Module(gameui).Bytes(0x571BD, { 0xC7, 0x45, 0xF4, 0x01, 0x00, 0x00, 0x00 }, { 0xC7, 0x45, 0xF4, 0x00, 0x00, 0x00, 0x00 }));
}

void Fixes::FreeProcessor()
{
	DWORD_PTR process = 0;
	DWORD_PTR system = 0;

	if (GetProcessAffinityMask(GetCurrentProcess(), &process, &system) && process)
		SetThreadAffinityMask(GetCurrentThread(), process);
}

void Fixes::InstallEngine()
{
	const Module engine(M::GetEngine());
	gEngine = engine.At<BYTE>(0);

	Check("boxes of blood", FixPictures(engine));
	Check("letters", engine.Hook(0x165C10, hkGetCharABCWidths, &orgGetCharABCWidths));
	// B233: the wobble of the room echo set the left side twice, and never the right one.
	Check("B233", engine.Address(0xCEE84, 0xA55BC8, engine.At(0xA55BD0)));
	Check("B210", engine.Hook(0x48F0D, hkVa, &orgVa));
	Check("B545", engine.Hook(0xA64AA, hkMessageEnd, &orgMessageEnd));
	// B208: the last letter that fits into the line of the chat wrote one byte behind it.
	Check("B208", engine.Bytes(0x89B3C, { 0x83, 0x3D }, { 0x83, 0x3D }) && engine.Bytes(0x89B42, { 0x78 }, { 0x77 }));
	// B219: sounds came back after a fade as fast as they had gone, not as fast as the map asked.
	Check("B219", engine.Address(0x2E4C2, 0x10D35E8, engine.At(0x10D35F0)));
	// B230: while a recording is played, the volume of a sound and how far it is heard were mixed up.
	Check("B230", engine.Bytes(0x2727A, { 0x8B, 0x85, 0xF8 }, { 0x8B, 0x85, 0xEC }) && engine.Bytes(0x27281, { 0x8B, 0x8D, 0xEC }, { 0x8B, 0x8D, 0xF8 }));
	Check("B544", engine.Hook(0xCCFF3, hkPaintChannels, &orgPaintChannels));
	Check("B352", engine.Code(0xF914C, { 0x83, 0xF8, 0x01, 0x75, 0x12 }, hkCloseWindow)
		&& engine.Bytes(0xF9151, { 0x6A, 0x01 }, { 0xEB, 0x10 }));
	Check("B248", engine.Hook(0xE3342, hkCheckTimes, &orgCheckTimes));
	Check("B242", engine.Call(0x21B7F, 0x829D5, hkSaveGame) && engine.Call(0x21C00, 0x829D5, hkSaveGame));
	Check("map names", engine.Hook(0xE04D1, hkSpawnServer, &orgSpawnServer)
		&& engine.Call(0x843F7, 0x4676F, engine.At<void>(0x468CD))  // The same comparisons,
		&& engine.Call(0x84987, 0x4676F, engine.At<void>(0x468CD))  // but without minding
		&& engine.Call(0x84ADC, 0x4676F, engine.At<void>(0x468CD))); // the capital letters
	Check("B227", engine.Call(0x83E48, 0x4666A, hkLoadLightStyle)
		&& engine.Bytes(0x83E5A, { 0xC6, 0x41, 0x03, 0x00 }, { 0x90, 0x90, 0x90, 0x90 }));
}
