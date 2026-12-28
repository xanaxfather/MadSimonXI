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

static void *(__fastcall *pfnFindChild)(void *panel, int, const char *name, bool is_recursive);
static void(__fastcall *pfnSetBounds)(void *panel, int, int x, int y, int w, int h);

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
	const int shift = std::clamp(*x0, 0, ButtonInset);
	*x0 -= shift;
	*x1 -= shift;
}

// GameUI 1.6a. QueryBox and PropertyDialog both reserve fixed minimum
// widths. Keep their button heights and focus handling, but measure labels
// after the scheme and localization have been applied.
static void(__fastcall *orgPropertyLayout)(void *, int);
static void(__fastcall *pfnGetSize)(void *, int, int *, int *);
static void(__fastcall *pfnGetPos)(void *, int, int *, int *);

struct ActionButton_t
{
	void *panel;
	int x = 0, y = 0, width = 0, height = 0, fitted = 0;

	explicit ActionButton_t(void *button) : panel(button)
	{
		if (!panel)
			return;
		pfnGetSize(panel, 0, &width, &height);
		pfnGetPos(panel, 0, &x, &y);
		int text = 0, tall = 0;
		auto table = *static_cast<void ***>(panel);
		reinterpret_cast<void(__thiscall *)(void *, int *, int *)>(table[0x228 / 4])(panel, &text, &tall);
		fitted = text > 0 ? min(width, text + 14) : width;
	}

	void Place(int left) const
	{
		if (panel && (left != x || fitted != width))
			pfnSetBounds(panel, 0, left, y, fitted, height);
	}
};

static void __fastcall hkLayout(void *dialog, int)
{
	orgLayout(dialog);
	ActionButton_t ok(Fixes::Member<void *>(dialog, OkButton)), cancel(Fixes::Member<void *>(dialog, CancelButton));
	if (!ok.panel || !cancel.panel)
		return;
	int w, h;
	pfnGetSize(dialog, 0, &w, &h);
	const int left = (w - ok.fitted - cancel.fitted - 8) / 2;
	ok.Place(left);
	cancel.Place(left + ok.fitted + 8);
}

static void __fastcall hkPropertyLayout(void *dialog, int)
{
	orgPropertyLayout(dialog, 0);
	int right = 0;
	for (int offset : { 0x11C, 0x118, 0x114 })
	{
		auto button = Fixes::Member<void *>(dialog, offset);
		if (!button || !reinterpret_cast<bool(__thiscall *)(void *)>((*static_cast<void ***>(button))[0x78 / 4])(button))
			continue;
		ActionButton_t b(button);
		if (!right)
			right = b.x + b.width;
		b.Place(right - b.fitted);
		right -= b.fitted + 6;
	}

	// The pages have the widths in their files. Those at the left keep their left
	// edge, the others the right one, so doing it again does not move them.
	for (auto name : { "Defaults", "TestMicrophone" })
	{
		if (auto button = pfnFindChild(dialog, 0, name, true))
		{
			ActionButton_t b(button);
			b.Place(b.x);
		}
	}
	if (auto button = pfnFindChild(dialog, 0, "Advanced", true))
	{
		ActionButton_t b(button);
		b.Place(b.x + b.width - b.fitted);
	}

	auto edit = pfnFindChild(dialog, 0, "ChangeKeyButton", true);
	auto clear = pfnFindChild(dialog, 0, "ClearKeyButton", true);
	if (edit && clear)
	{
		ActionButton_t a(edit), b(clear);
		const int left = b.x + b.width - b.fitted;
		b.Place(left);
		a.Place(left - 6 - a.fitted);
	}
}

void Fixes::InstallButtons()
{
	const Module gameui(M::GetGameUI());

	orgAlign = reinterpret_cast<decltype(orgAlign)>(gameui.At(0x5B618));
	orgLayout = reinterpret_cast<decltype(orgLayout)>(gameui.At(0x94D27));
	pfnFindChild = gameui.At<std::remove_pointer_t<decltype(pfnFindChild)>>(0x5ED82);
	pfnSetBounds = gameui.At<std::remove_pointer_t<decltype(pfnSetBounds)>>(0x5E17F);

	pfnGetSize = gameui.At<std::remove_pointer_t<decltype(pfnGetSize)>>(0x5E14A);
	pfnGetPos = gameui.At<std::remove_pointer_t<decltype(pfnGetPos)>>(0x5E0E0);

	static constexpr BYTE c_layout[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x1C, 0x89, 0x4D, 0xE4 };
	Check("options buttons", !memcmp(gameui.At(0x8CA31), c_layout, sizeof(c_layout))
		&& gameui.Hook(0x8CA31, hkPropertyLayout, &orgPropertyLayout));

	// Places in the two tables of virtual functions
	Check("buttons", gameui.Value(0xCFA70 + 162 * 4, gameui.At(0x5B618), hkAlign)
		&& gameui.Value(0xD526C + 111 * 4, gameui.At(0x94D27), hkLayout));
}
