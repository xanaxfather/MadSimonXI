#include "fixes.hpp"
#include "patch.hpp"

#include <algorithm>

//
// The buttons of the dialogs. Their text stands at the left, so a button that is
// wider than its text looks half empty. Only the plain button has these two
// tables, lists, tabs and check boxes have their own and stay as they are.
//
using Fixes::Member;

enum Offset_t : uintptr_t
{
	Alignment = 0x74,
	TextInset = 0x90,

	// Of the dialog that asks a question
	OkButton = 0x110,
	CancelButton = 0x128,
};

constexpr int AlignWest = 3, AlignCenter = 4;
constexpr int ButtonInset = 6; // The one that every button starts with

static void(__thiscall *orgAlign)(void *self, int *x0, int *y0, int *x1, int *y1);
static void(__thiscall *orgLayout)(void *self);

static void(__thiscall *pfnGetPos)(void *self, int &x, int &y);
static void(__thiscall *pfnSetPos)(void *self, int x, int y);
static void(__thiscall *pfnGetSize)(void *self, int &wide, int &tall);
static void(__thiscall *pfnSetSize)(void *self, int wide, int tall);

static void __fastcall hkAlign(void *self, int, int *x0, int *y0, int *x1, int *y1)
{
	int &alignment = Member<int>(self, Alignment);

	// The titles of columns are buttons as well, with another distance to the edge.
	if (alignment != AlignWest || Member<int>(self, TextInset) != ButtonInset)
		return orgAlign(self, x0, y0, x1, y1);

	alignment = AlignCenter;
	orgAlign(self, x0, y0, x1, y1);
	alignment = AlignWest;

	// The distance is added once more when the text is drawn.
	const int shift = std::clamp(*x0, 0, ButtonInset / 2);
	*x0 -= shift;
	*x1 -= shift;
}

// Both buttons get the same width, with the gap in the middle of the dialog.
static void __fastcall hkLayout(void *self, int)
{
	orgLayout(self);

	const auto ok = Member<void *>(self, OkButton), cancel = Member<void *>(self, CancelButton);
	if (!ok || !cancel)
		return;

	int ok_x, ok_y, ok_wide, ok_tall, cancel_x, cancel_y, cancel_wide, cancel_tall, wide, tall;
	pfnGetPos(ok, ok_x, ok_y);
	pfnGetSize(ok, ok_wide, ok_tall);
	pfnGetPos(cancel, cancel_x, cancel_y);
	pfnGetSize(cancel, cancel_wide, cancel_tall);
	pfnGetSize(self, wide, tall);

	const int both = max(ok_wide, cancel_wide), middle = ok_x + ok_wide + 1;
	const int half_gap = 8;
	if (middle - half_gap - both < 4 || middle + half_gap + both > wide - 4)
		return;

	pfnSetSize(ok, both, ok_tall);
	pfnSetPos(ok, middle - half_gap - both, ok_y);
	pfnSetSize(cancel, both, cancel_tall);
	pfnSetPos(cancel, middle + half_gap, cancel_y);
}

void Fixes::InstallButtons()
{
	const Module gameui(M::GetGameUI());

	orgAlign = reinterpret_cast<decltype(orgAlign)>(gameui.At(0x5B618));
	orgLayout = reinterpret_cast<decltype(orgLayout)>(gameui.At(0x94D27));
	pfnGetPos = reinterpret_cast<decltype(pfnGetPos)>(gameui.At(0x5E0E0));
	pfnSetPos = reinterpret_cast<decltype(pfnSetPos)>(gameui.At(0x5E0AB));
	pfnGetSize = reinterpret_cast<decltype(pfnGetSize)>(gameui.At(0x5E14A));
	pfnSetSize = reinterpret_cast<decltype(pfnSetSize)>(gameui.At(0x5E115));

	// Places in the two tables of virtual functions
	Check("buttons", gameui.Value(0xCFA70 + 162 * 4, gameui.At(0x5B618), hkAlign)
		&& gameui.Value(0xD526C + 111 * 4, gameui.At(0x94D27), hkLayout));
}
