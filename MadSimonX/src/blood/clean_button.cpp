#include "blood_internal.hpp"

#include "fixes/patch.hpp"

#include <algorithm>
#include <vector>

//
// "CLEAN" in the menu of a melee weapon in the inventory, below "COMBINE". The
// words of this menu are a picture of the game. The new one is put together from the
// letters in it, so it looks the same, also with another picture.
//

using Fixes::Member;

constexpr int RowHeight = 42, MenuWidth = 126, MenuRows = 5;
constexpr int CommandClean = 57; // The first one that the game does not use
constexpr char c_menu[] = "gfx/vgui/inventory_weapons.tga";

// Places in the inventory of the game
constexpr uintptr_t InventoryPicture = 0x150, InventoryMenu = 0xDC, InventorySelected = 0xF0, InventoryButtons = 0x100;
constexpr size_t ButtonSize = 0x140, ButtonColors = 0x130;
constexpr int ButtonCount = 7;

// Functions of a VGUI panel
constexpr int SetPos = 0, GetPos = 1, SetVisible = 9, IsVisible = 10, SetPanelParent = 16;
constexpr int SetAlignment = 135, SetImage = 127, AddActionSignal = 144, IsArmed = 146;

static BYTE *gClient;
static void *gImage;  // Null if it could not be made
static void *gButton;

static void *(*orgLoadTGA)(const char *name);
static void(__fastcall *orgSelectItem)(void *, int, int slot);
static void(__fastcall *orgActionSignal)(void *, int, int command);
static void(__fastcall *orgSolve)(void *);

template <typename Result_t = void, typename... Args_t>
static Result_t CallPanel(void *panel, int index, Args_t... args)
{
	return (*static_cast<Result_t(__thiscall ***)(void *, Args_t...)>(panel))[index](panel, args...);
}

// The picture

static std::vector<BYTE> gFile;

static BYTE *ReadMenuFile(char *, int, int *length)
{
	if (length)
		*length = gFile.size();

	return gFile.data();
}

static void FreeMenuFile(void *)
{
}

// The words of the game are smeared to the sides. This is how much of it one pixel gets.
static float SmearAt(const float(&line)[MenuWidth], int x)
{
	constexpr int Reach = 9;

	float sum = 0.0f;
	for (int i = max(x - Reach, 0); i <= min(x + Reach, MenuWidth - 1); i++)
		sum += line[i];

	return min(sum / (Reach * 2 + 1) * 0.9f, 0.8f);
}

// Finds the letters that look like this when they are smeared, step by step.
static void RemoveSmear(const float(&seen)[MenuWidth], float(&line)[MenuWidth])
{
	memcpy(line, seen, sizeof(line));

	for (int step = 0; step < 30; step++)
	{
		float next[MenuWidth];
		for (int x = 0; x < MenuWidth; x++)
			next[x] = (line[x] + std::clamp(1.0f - (1.0f - seen[x]) / (1.0f - SmearAt(line, x)), 0.0f, 1.0f)) * 0.5f;

		memcpy(line, next, sizeof(line));
	}
}

// Rows from the bottom up, 4 bytes for each pixel
static bool MakePicture()
{
	constexpr int Header = 18, Line = MenuWidth * 4, Row = RowHeight * Line;

	int length = 0;
	auto file = G::Engine.COM_LoadFile(const_cast<char *>(c_menu), 5, &length);
	if (!file)
		return false;

	const bool is_known = length >= Header + Row * MenuRows && !file[0] && file[2] == 2 && file[16] == 32 && !(file[17] & 0x30)
		&& (file[12] | file[13] << 8) == MenuWidth && (file[14] | file[15] << 8) == RowHeight * MenuRows;

	if (!is_known)
	{
		G::Engine.COM_FreeFile(file);
		return false;
	}

	const BYTE *from = file + Header;
	gFile.assign(file, file + Header);
	gFile.insert(gFile.end(), from, from + Row * MenuRows);
	gFile.insert(gFile.begin() + Header + Row * 3, Row, 0);

	const int height = RowHeight * (MenuRows + 1);
	gFile[14] = height & 0xFF;
	gFile[15] = height >> 8;

	// Both count from the top.
	auto pixel = [&](int x, int y) { return from + ((RowHeight * MenuRows - 1 - y) * MenuWidth + x) * 4; };
	auto out = [&](int x, int y) { return gFile.data() + Header + ((height - 1 - (y + RowHeight * 2)) * MenuWidth + x) * 4; };

	// The button without its word: the lines with letters are replaced by those around.
	constexpr int Top = 11, Bottom = 31;

	for (int y = 0; y < RowHeight; y++)
	{
		const int line = y < Top || y >= Bottom ? y : y < (Top + Bottom) / 2 ? Top - 1 - (y - Top) % 7 : Bottom + (Bottom - 1 - y) % 7;
		for (int x = 0; x < MenuWidth; x++)
			memcpy(out(x, y), pixel(x, line), 4);
	}

	struct Letter_t
	{
		int row, left, right;
		int down; // The last row of the game is a little higher than the others.
	};

	// From COMBINE, DUAL WIELD, COMBINE, DUAL WIELD and COMBINE
	constexpr Letter_t c_letters[] = { { 1, 30, 40, 0 }, { 3, 50, 58, 1 }, { 1, 90, 98, 0 }, { 3, 39, 50, 1 }, { 1, 79, 88, 0 } };
	constexpr int Space = 1;

	int width = Space * (std::size(c_letters) - 1);
	for (auto &&letter : c_letters)
		width += letter.right - letter.left;

	float word[RowHeight][MenuWidth]{};
	int left = (MenuWidth - width) / 2;

	for (auto &&letter : c_letters)
	{
		for (int y = Top; y < Bottom - letter.down; y++)
		{
			float seen[MenuWidth];
			for (int x = 0; x < MenuWidth; x++)
			{
				const BYTE *p = pixel(x, letter.row * RowHeight + y);
				seen[x] = std::clamp((max(max(p[0], p[1]), p[2]) - 26) / 229.0f, 0.0f, 1.0f);
			}

			float line[MenuWidth];
			RemoveSmear(seen, line);

			for (int x = letter.left; x < letter.right; x++)
				word[y + letter.down][left + x - letter.left] = line[x] < 0.06f ? 0.0f : line[x];
		}

		left += letter.right - letter.left + Space;
	}

	for (int y = Top; y < Bottom; y++)
	{
		for (int x = 0; x < MenuWidth; x++)
		{
			const float alpha = 1.0f - (1.0f - word[y][x]) * (1.0f - SmearAt(word[y], x));
			BYTE *p = out(x, y);
			for (int i = 0; i < 3; i++)
				p[i] = static_cast<BYTE>(p[i] + (255 - p[i]) * alpha);
		}
	}

	G::Engine.COM_FreeFile(file);
	return true;
}

// The game makes the picture out of our file as if it had read it itself.
static void *LoadPicture()
{
	if (!MakePicture())
		return nullptr;

	auto &load = *reinterpret_cast<decltype(&ReadMenuFile) *>(gClient + 0x1B2744);
	auto &free = *reinterpret_cast<decltype(&FreeMenuFile) *>(gClient + 0x1B274C);
	const auto old_load = load;
	const auto old_free = free;

	load = ReadMenuFile;
	free = FreeMenuFile;
	auto image = orgLoadTGA(c_menu);
	load = old_load;
	free = old_free;

	return image;
}

// The button

// The same steps as in the game, with the colors of one of its own buttons
static void *MakeButton(void *inventory)
{
	const auto allocate = reinterpret_cast<void *(__cdecl *)(size_t)>(gClient + 0xB44CB);

	auto button = static_cast<BYTE *>(allocate(ButtonSize));
	auto signal = static_cast<void **>(allocate(sizeof(void *) * 3));
	if (!button || !signal)
		return nullptr;

	using Construct_t = void(__thiscall *)(void *, const char *text, int x, int y, int w, int h, bool, bool);
	reinterpret_cast<Construct_t>(gClient + 0x97020)(button, "", 0, 0, MenuWidth, RowHeight, false, false);

	auto other = Member<BYTE *>(inventory, InventoryButtons);
	*reinterpret_cast<void **>(button) = *reinterpret_cast<void **>(other);
	memcpy(button + ButtonColors, other + ButtonColors, ButtonSize - ButtonColors);

	signal[0] = gClient + 0x147DE0;
	signal[1] = inventory;
	signal[2] = reinterpret_cast<void *>(CommandClean);

	// It belongs to the picture of the menu, and comes and goes with it.
	CallPanel(button, SetPanelParent, Member<void *>(inventory, InventoryMenu));
	CallPanel(button, AddActionSignal, signal);
	CallPanel(button, SetAlignment, 4);

	return button;
}

static const char *ClassnameOf(int slot)
{
	const auto hud = gClient + 0x18A0C0;
	const auto item = reinterpret_cast<char *(__thiscall *)(void *, int)>(gClient + 0x6CDD0)(hud, slot);
	const auto classname = reinterpret_cast<char *(__thiscall *)(void *, const char *, char *)>(gClient + 0x6EE90)(hud, "classname", item);

	return classname ? classname : "";
}

// The labels belong to the inventory, while CLEAN is a child of the
// background. Move the seven hit areas together with that background.
static void FitMenu(void *inventory, void *menu, int rows)
{
	constexpr int GetSize = 3;
	int x, y, width, height;
	CallPanel(menu, GetPos, &x, &y);
	CallPanel(Member<void *>(inventory, InventoryPicture), GetSize, &width, &height);
	if (width < MenuWidth || height < rows * RowHeight)
		return;
	const int dx = std::clamp(x, 6, max(6, width - MenuWidth - 8)) - x;
	const int dy = std::clamp(y, 6, max(6, height - rows * RowHeight - 12)) - y;
	if (!dx && !dy)
		return;
	CallPanel(menu, SetPos, x + dx, y + dy);
	auto buttons = &Member<void *>(inventory, InventoryButtons);
	for (int i = 0; i < ButtonCount; ++i)
	{
		CallPanel(buttons[i], GetPos, &x, &y);
		CallPanel(buttons[i], SetPos, x + dx, y + dy);
	}
}

static void __fastcall hkSelectItem(void *inventory, int, int slot)
{
	orgSelectItem(inventory, 0, slot);

	auto menu = Member<void *>(inventory, InventoryMenu);
	const bool is_open = CallPanel<bool>(menu, IsVisible) && Member<int>(inventory, InventorySelected) == slot;

	if (!is_open)
		return;

	const bool is_melee = Blood::IsOn() && Blood::IsMelee(ClassnameOf(slot));

	if (is_melee && !gButton)
	{
		gImage = LoadPicture();
		if (gImage)
			gButton = MakeButton(inventory);
	}

	if (gButton)
		CallPanel(gButton, SetVisible, is_melee);
	if (!gButton || !is_melee)
	{
		auto buttons = &Member<void *>(inventory, InventoryButtons);
		FitMenu(inventory, menu, CallPanel<bool>(buttons[3], IsVisible) ? MenuRows : 3);
		return;
	}

	// The game puts everything in its place each time, so this only has to make room.
	CallPanel(menu, SetImage, gImage);

	auto buttons = &Member<void *>(inventory, InventoryButtons);
	for (int i = 2; i < ButtonCount; i++)
	{
		int x, y;
		CallPanel(buttons[i], GetPos, &x, &y);
		CallPanel(buttons[i], SetPos, x, y + RowHeight);
	}

	int x, y, menu_x, menu_y;
	CallPanel(buttons[1], GetPos, &x, &y);
	CallPanel(menu, GetPos, &menu_x, &menu_y);
	CallPanel(gButton, SetPos, x - menu_x, y - menu_y + RowHeight);
	FitMenu(inventory, menu, MenuRows + 1);
}

static void __fastcall hkActionSignal(void *inventory, int, int command)
{
	if (command != CommandClean)
		return orgActionSignal(inventory, 0, command);

	const int slot = Member<int>(inventory, InventorySelected);
	bool held;
	const bool is_dirty = Blood::IsDirty(slot, ClassnameOf(slot), held);

	if (is_dirty)
	{
		char text[32];
		sprintf_s(text, "inventoryclean %i\n", slot);
		G::Engine.pfnServerCmd(text);
	}

	if (!held || !is_dirty)
		G::Engine.pfnPlaySoundByName(const_cast<char *>(is_dirty ? "weapons/sleeve_generic1.wav" : "inventory/inventory_no.wav"), 1.0f);

	CallPanel(Member<void *>(inventory, InventoryMenu), SetVisible, false);
	for (int i = 0; i < ButtonCount; i++)
		CallPanel((&Member<void *>(inventory, InventoryButtons))[i], SetVisible, false);
}

// The menu closes as soon as the mouse is pressed anywhere but on its own buttons,
// so one of them lends its place while the mouse is on this one.
static void __fastcall hkSolve(void *inventory)
{
	const bool is_armed = gButton && CallPanel<bool>(Member<void *>(inventory, InventoryMenu), IsVisible)
		&& CallPanel<bool>(gButton, IsVisible) && CallPanel<bool>(gButton, IsArmed);

	auto &place = Member<void *>(inventory, InventoryButtons);
	const auto old = place;

	if (is_armed)
		place = gButton;

	orgSolve(inventory);
	place = old;
}

bool Blood::InstallButton()
{
	const Fixes::Module client(M::GetClient());
	gClient = client.At<BYTE>(0);

	orgLoadTGA = reinterpret_cast<decltype(orgLoadTGA)>(gClient + 0x8640);

	return client.Hook(0x44670, hkSelectItem, &orgSelectItem)
		&& client.Hook(0x43130, hkActionSignal, &orgActionSignal)
		&& client.Hook(0x451F0, hkSolve, &orgSolve);
}
