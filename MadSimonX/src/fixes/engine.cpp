#include "fixes.hpp"

#include <cstring>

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

static void hkPaintChannels(int end)
{
	struct Channel_t
	{
		void *Sound;
		int Volume[2];
		int End;
		BYTE Other[0x38];
	};

	static_assert(sizeof(Channel_t) == 0x48);

	const bool is_paused = *EngineAt<int>(0x11119E4) || *EngineAt<int>(0x791D38);
	const int advance = end - *EngineAt<int>(0xA63560);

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

//
// The Video page of the options restarted the whole engine to apply a new screen
// mode, and also when only Brightness or Gamma had moved. The game crashed in that
// restart, and the game in progress was lost with it. Brightness and Gamma work at
// once, and a new screen mode is saved before the restart and used from the next
// start of the game.
//

static void Restart_f()
{
	static constexpr const char *c_text = "The new screen mode is saved. Start the game again to use it.";

	G::Engine.Con_Printf("%s\n", c_text);
	G::Engine.pfnCenterPrint(c_text);
}

static cmd_function_t *gRestart;
static xcommand_t gOrgRestart;

static bool ReplaceRestart()
{
	for (auto cmd = reinterpret_cast<cmd_function_t *>(G::Engine.GetFirstCmdFunctionHandle()); cmd; cmd = cmd->next)
	{
		if (cmd->name && !std::strcmp(cmd->name, "_restart"))
		{
			if (cmd->callback != Restart_f)
				gOrgRestart = cmd->callback;
			gRestart = cmd;
			cmd->callback = Restart_f;
			return true;
		}
	}
	return false;
}

// The engine keeps the command when MadSimonX is unloaded.
void Fixes::RemoveOptions()
{
	if (gRestart && gOrgRestart)
		gRestart->callback = gOrgRestart;
	gRestart = nullptr;
}

void Fixes::InstallOptions()
{
	Check("restart", ReplaceRestart());

	// The Video page sets a flag when a slider has moved, and then restarts. Both
	// sliders change settings that the renderer reads in every frame.
	const auto gameui = GetModuleHandleA("GameUI.dll");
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

	Check("letters", engine.Hook(0x165C10, hkGetCharABCWidths, &orgGetCharABCWidths));
	Check("B544", engine.Hook(0xCCFF3, hkPaintChannels, &orgPaintChannels));
	Check("B352", engine.Code(0xF914C, { 0x83, 0xF8, 0x01, 0x75, 0x12 }, hkCloseWindow)
		&& engine.Bytes(0xF9151, { 0x6A, 0x01 }, { 0xEB, 0x10 }));
	Check("B242", engine.Call(0x21B7F, 0x829D5, hkSaveGame) && engine.Call(0x21C00, 0x829D5, hkSaveGame));
	Check("B227", engine.Call(0x83E48, 0x4666A, hkLoadLightStyle)
		&& engine.Bytes(0x83E5A, { 0xC6, 0x41, 0x03, 0x00 }, { 0x90, 0x90, 0x90, 0x90 }));
}
