#include "inventory_internal.hpp"

#include "utils/file_utils.hpp"
#include "utils/gfx.hpp"

#include <algorithm>
#include <map>

//
// The pages in the screen of the inventory: two buttons with the number of the page
// between them, and the size of a stack in the corner of its place. They are made
// when they are needed for the first time, a normal inventory never has them.
//

using namespace Inventory;

constexpr int CommandPrev = 58, CommandNext = 59; // After "CLEAN"
constexpr int CommandCombine = 51, CommandDual = 53;

// Places in the inventory of the game
constexpr uintptr_t PanelMenu = 0xDC, PanelDual = 0xE8, PanelCombine = 0xEC, PanelSelected = 0xF0, PanelFrame = 0xF8;
constexpr uintptr_t PanelMenuButtons = 0x100, PanelImages = 0x120, PanelPicture = 0x150, PanelItemButtons = 0x15C;
constexpr int MenuButtonCount = 7;
constexpr int SlotSize = 99, NumberSize = 14, AmountSize = 14;
constexpr size_t ButtonSize = 0x140, ButtonColors = 0x130;

// Functions of a VGUI panel
constexpr int SetPos = 0, GetPos = 1, SetSize = 2, SetVisible = 9, IsVisible = 10, SetPanelParent = 16, SetImage = 127, AddActionSignal = 144;

static BYTE *gClient;
static void *gHud;

static void *gPrev, *gNext, *gPrevText, *gNextText, *gNumber;
static void *gAmounts[PageSize];

static int gPendingPage = -1; // Where the first item of two is
static int gShownPage = -1;

static void(__fastcall *orgSelectItem)(void *, int, int slot);
static void(__fastcall *orgActionSignal)(void *, int, int command);

template <typename Result_t = void, typename... Args_t>
static Result_t CallPanel(void *panel, int index, Args_t... args)
{
	return (*static_cast<Result_t(__thiscall ***)(void *, Args_t...)>(panel))[index](panel, args...);
}

static void *Allocate(size_t size)
{
	auto memory = reinterpret_cast<void *(__cdecl *)(size_t)>(gClient + 0xB44CB)(size);
	if (memory)
		memset(memory, 0, size);
	return memory;
}

// Words, in the smeared letters of the game

namespace // Other files have a Picture_t as well
{
	struct Picture_t
	{
		void *image = nullptr;
		int w = 0, h = 0;
	};
}

static std::vector<BYTE> gFile;

static BYTE *ReadPicture(char *, int, int *length)
{
	if (length)
		*length = gFile.size();

	return gFile.data();
}

static void FreePicture(void *)
{
}

static void LoadPicture(Picture_t &picture, const BYTE *pixels, const char *name)
{
	const int line = picture.w * 4;

	// A file as the game would read it, from the bottom up
	gFile.assign(18, 0);
	gFile[2] = 2;
	gFile[12] = picture.w & 0xFF;
	gFile[13] = picture.w >> 8;
	gFile[14] = picture.h & 0xFF;
	gFile[15] = picture.h >> 8;
	gFile[16] = 32;
	gFile[17] = 8;

	for (int y = picture.h - 1; y >= 0; y--)
		gFile.insert(gFile.end(), pixels + y * line, pixels + (y + 1) * line);

	auto &load = *reinterpret_cast<decltype(&ReadPicture) *>(gClient + 0x1B2744);
	auto &free = *reinterpret_cast<decltype(&FreePicture) *>(gClient + 0x1B274C);
	const auto old_load = std::exchange(load, ReadPicture);
	const auto old_free = std::exchange(free, FreePicture);

	picture.image = reinterpret_cast<void *(__cdecl *)(const char *)>(gClient + 0x8640)(name);

	load = old_load;
	free = old_free;
}

static const Picture_t &PictureOf(const std::string &text, int size)
{
	static std::map<std::pair<std::string, int>, Picture_t> s_pictures;

	auto [it, is_new] = s_pictures.try_emplace({ text, size });
	auto &picture = it->second;
	if (is_new)
	{
		const auto pixels = U::Gfx::DrawSmearedText(text.c_str(), size, picture.w, picture.h);
		LoadPicture(picture, pixels.data(), "gfx/vgui/madsimon_text.tga");
	}
	return picture;
}

static void *MakeLabel(void *parent)
{
	const auto find = [](const char *name) { return reinterpret_cast<void *>(GetProcAddress(GetModuleHandleA("vgui.dll"), name)); };

	const auto construct = reinterpret_cast<void *(__thiscall *)(void *, const char *, int, int, int, int)>(find("??0Label@vgui@@QAE@PBDHHHH@Z"));
	const auto background = reinterpret_cast<void(__thiscall *)(void *, bool)>(find("?setPaintBackgroundEnabled@Panel@vgui@@UAEX_N@Z"));

	auto label = construct && background ? Allocate(ButtonSize) : nullptr;
	if (!label)
		return nullptr;

	construct(label, "", 0, 0, 1, 1);
	background(label, false);
	CallPanel(label, SetPanelParent, parent);
	CallPanel(label, SetVisible, false);

	return label;
}

// The position is the right end, or the middle.
static void ShowText(void *label, const std::string &text, int size, int x, int y, bool is_centered)
{
	const auto &picture = PictureOf(text, size);

	CallPanel(label, SetImage, picture.image);
	CallPanel(label, SetSize, picture.w, picture.h);
	CallPanel(label, SetPos, is_centered ? x - picture.w / 2 : x - picture.w, y);
	CallPanel(label, SetVisible, true);
}

// The same steps as in the game, with the colors of one of its own buttons
static void *MakeButton(void *inventory, int w, int h, int command)
{
	auto button = static_cast<BYTE *>(Allocate(ButtonSize));
	auto signal = static_cast<void **>(Allocate(sizeof(void *) * 3));
	if (!button || !signal)
		return nullptr;

	using Construct_t = void(__thiscall *)(void *, const char *text, int x, int y, int w, int h, bool, bool);
	reinterpret_cast<Construct_t>(gClient + 0x97020)(button, "", 0, 0, w, h, false, false);

	auto other = Member<BYTE *>(inventory, PanelItemButtons);
	*reinterpret_cast<void **>(button) = *reinterpret_cast<void **>(other);
	memcpy(button + ButtonColors, other + ButtonColors, ButtonSize - ButtonColors);

	signal[0] = gClient + 0x147DE0;
	signal[1] = inventory;
	signal[2] = reinterpret_cast<void *>(command);

	CallPanel(button, SetPanelParent, Member<void *>(inventory, PanelPicture));
	CallPanel(button, AddActionSignal, signal);
	CallPanel(button, SetVisible, false);

	return button;
}

// The inventory of the game, null if it is not on the screen.
static void *ShownInventory()
{
	auto viewport = gClient ? *reinterpret_cast<void **>(gClient + 0x1B2600) : nullptr;
	auto inventory = viewport ? Member<void *>(viewport, 0x1404) : nullptr;

	return inventory && CallPanel<bool>(inventory, IsVisible) ? inventory : nullptr;
}

bool Inventory::IsPanelOpen()
{
	return ShownInventory() != nullptr;
}

static void CloseMenu(void *inventory)
{
	CallPanel(Member<void *>(inventory, PanelMenu), SetVisible, false);
	for (int i = 0; i < MenuButtonCount; i++)
		CallPanel((&Member<void *>(inventory, PanelMenuButtons))[i], SetVisible, false);
}

static char *SlotText(int slot)
{
	return reinterpret_cast<char *(__thiscall *)(void *, int)>(gClient + 0x6CDD0)(gHud, slot);
}

const char *Inventory::OwnPicture(const char *script, const char *key)
{
	static constexpr const char *c_slot = "gfx/vgui/weapons/sledgehammer/640_pickaxe_slot.tga";
	static constexpr const char *c_check = "gfx/vgui/weapons/sledgehammer/640_pickaxe_check.tga";
	static constexpr const char *c_hammer = "gfx/vgui/weapons/sledgehammer/640_sledgehammer_check_centered.tga";

	if (!script || !key)
		return nullptr;

	if (!_stricmp(script, "inventoryitems/weapons/weapon_pickaxe.txt"))
	{
		static const bool s_installed = U::File::FileExists(c_slot) && U::File::FileExists(c_check);
		if (!s_installed)
			return nullptr;
		if (!strcmp(key, "inventory_picture") || !strcmp(key, "quick_picture"))
			return c_slot;
		return strcmp(key, "check_picture") ? nullptr : c_check;
	}

	// The stock one is small and off to the right, unlike the other weapons
	if (!_stricmp(script, "inventoryitems/weapons/weapon_sledgehammer.txt") && !strcmp(key, "check_picture"))
	{
		static const bool s_installed = U::File::FileExists(c_hammer);
		return s_installed ? c_hammer : nullptr;
	}
	return nullptr;
}

// Every picture of an item is read from its script here
static char *(__fastcall *orgCheckItem)(void *hud, int, const char *key, const char *script);

static char *__fastcall hkCheckItem(void *hud, int, const char *key, const char *script)
{
	// The game copies the answer, but it is not const: give it a buffer of its own
	static char s_answer[128];
	if (auto own = Inventory::OwnPicture(script, key))
		return strcpy_s(s_answer, own) ? orgCheckItem(hud, 0, key, script) : s_answer;
	return orgCheckItem(hud, 0, key, script);
}

static const char *ReadText(const char *key, const char *script)
{
	auto value = reinterpret_cast<char *(__thiscall *)(void *, const char *, const char *)>(gClient + 0x6EE90)(gHud, key, script);
	return value ? value : "";
}

// Turning pages

static void Turn(bool is_next)
{
	G::Engine.pfnServerCmd(const_cast<char *>(is_next ? "smn_inventory_page next\n" : "smn_inventory_page prev\n"));
	G::Engine.pfnPlaySoundByName(const_cast<char *>("inventory/inventory_toggle.wav"), 1.0f);
}

static void __fastcall hkActionSignal(void *inventory, int, int command)
{
	if (command == CommandPrev || command == CommandNext)
		return Turn(command == CommandNext);

	if (command == CommandCombine || command == CommandDual)
		gPendingPage = gState.open;

	orgActionSignal(inventory, 0, command);
}

// Two items on different pages, which the game has no words for.
static void __fastcall hkSelectItem(void *inventory, int, int slot)
{
	auto &dual = Member<int>(inventory, PanelDual), &combine = Member<int>(inventory, PanelCombine);
	const bool is_dual = dual != 0;
	const int first = is_dual ? dual : combine;

	if (!first || gPendingPage == gState.open || gPendingPage < 0 || gPendingPage >= static_cast<int>(gState.pages.size()) || !Player())
		return orgSelectItem(inventory, 0, slot);

	const auto from = Get(Player(), { gPendingPage, first });
	const std::string to = SlotText(slot);
	const char *key = is_dual ? "classname" : "combined_result";

	if (strlen(ReadText(key, to.c_str())) > 1 && strlen(ReadText(key, from.c_str())) > 1)
	{
		char text[64];
		sprintf_s(text, "smn_inventory_pair %s %i %i %i %i\n", is_dual ? "dual" : "combine", gPendingPage + 1, first, gState.open + 1, slot);
		G::Engine.pfnServerCmd(text);
	}
	else
		G::Engine.pfnPlaySoundByName(const_cast<char *>("inventory/inventory_no.wav"), 1.0f);

	dual = combine = 0;
	CallPanel(Member<void *>(inventory, PanelFrame), SetVisible, false);
}

bool Inventory::ProcessInput(UINT msg, WPARAM wParam)
{
	const bool is_key = msg == WM_KEYDOWN && (wParam == VK_PRIOR || wParam == VK_NEXT || wParam == VK_LEFT || wParam == VK_RIGHT);
	if ((!is_key && msg != WM_MOUSEWHEEL) || gState.pages.size() < 2 || !Player() || !ShownInventory())
		return false;

	Turn(is_key ? wParam == VK_NEXT || wParam == VK_RIGHT : GET_WHEEL_DELTA_WPARAM(wParam) < 0);
	return true;
}

// Every frame

// The quick slots of the game only know places on the page that is open.
static void UpdateQuickPictures(void *inventory)
{
	static constexpr int c_images[] = { 0, 6, 7, 9 };

	for (int i = 1; i <= 3; i++)
	{
		auto text = reinterpret_cast<char *>(gClient + 0x18D024 + (i - 1) * 0x80);
		auto &&script = gState.quick[i];

		if (script == text)
			continue;

		strncpy_s(text, 0x80, script.c_str(), _TRUNCATE);

		auto picture = script.empty() ? nullptr : reinterpret_cast<void *(__cdecl *)(const char *)>(gClient + 0x8640)(ReadText("inventory_picture", text));
		CallPanel((&Member<void *>(inventory, PanelImages))[c_images[i]], SetImage, picture);
	}
}

static void UpdateAmounts(void *inventory, void *player)
{
	for (int i = 0; i < PageSize; i++)
	{
		int amount = 0;

		if (IsStackingOn() && i < gState.page_size)
		{
			if (const auto script = ItemAt(player, i + 1); script == c_tape)
				amount = gState.tapes;
			else if (!script.empty())
				amount = CountOf(player, script);
		}

		auto &label = gAmounts[i];
		if (amount > 1 && !label)
			label = MakeLabel(Member<void *>(inventory, PanelPicture));
		if (!label)
			continue;

		if (amount < 2)
		{
			CallPanel(label, SetVisible, false);
			continue;
		}

		int x, y;
		CallPanel((&Member<void *>(inventory, PanelItemButtons))[i], GetPos, &x, &y);
		ShowText(label, "x" + std::to_string(amount), AmountSize, x + SlotSize - 1, y + SlotSize - AmountSize * 5 / 4 - 4, false);
	}
}

//
// Right of the heading, above the first row. There is room in each of the pictures
// that the game has for this screen, and it is never in the way of an item.
//
static void UpdatePages(void *inventory, int count)
{
	constexpr int Width = 24, Height = 24, NumberWidth = 92;

	if (count > 1 && !gNumber)
	{
		auto parent = Member<void *>(inventory, PanelPicture);

		gPrevText = MakeLabel(parent);
		gNextText = MakeLabel(parent);
		gNumber = MakeLabel(parent);
		gPrev = MakeButton(inventory, Width, Height, CommandPrev);
		gNext = MakeButton(inventory, Width, Height, CommandNext);
	}

	const void *const parts[] = { gPrev, gNext, gPrevText, gNextText, gNumber };
	if (std::find(std::begin(parts), std::end(parts), nullptr) != std::end(parts))
		return;

	if (count < 2)
	{
		for (auto part : { gPrev, gNext, gPrevText, gNextText, gNumber })
			CallPanel(part, SetVisible, false);
		return;
	}

	int x, y;
	CallPanel((&Member<void *>(inventory, PanelItemButtons))[2], GetPos, &x, &y);

	const int right = x + SlotSize, next = right - Width, prev = next - NumberWidth - Width;
	y -= Height + 5;

	CallPanel(gPrev, SetPos, prev, y);
	CallPanel(gNext, SetPos, next, y);
	CallPanel(gPrev, SetVisible, true);
	CallPanel(gNext, SetVisible, true);

	const int text_y = y + (Height - NumberSize * 5 / 4) / 2;
	ShowText(gPrevText, "<", NumberSize, prev + Width / 2, text_y, true);
	ShowText(gNextText, ">", NumberSize, next + Width / 2, text_y, true);
	ShowText(gNumber, "PAGE " + std::to_string(gState.open + 1) + " / " + std::to_string(count), NumberSize, next - NumberWidth / 2, text_y, true);
}

void Inventory::UpdatePanel()
{
	auto player = gClient ? Player() : nullptr;
	auto inventory = player ? ShownInventory() : nullptr;

	if (!inventory)
	{
		gPendingPage = gShownPage = -1;
		return;
	}

	if (gState.was_active)
		UpdateQuickPictures(inventory);

	UpdateAmounts(inventory, player);

	const int count = gState.pages.size();

	UpdatePages(inventory, count);

	if (gShownPage != gState.open && gShownPage >= 0)
		CloseMenu(inventory);
	gShownPage = gState.open;

	// The frame around the first item of two stays with it.
	if (gPendingPage >= 0 && (Member<int>(inventory, PanelDual) || Member<int>(inventory, PanelCombine)) && count > 1)
		CallPanel(Member<void *>(inventory, PanelFrame), SetVisible, gPendingPage == gState.open);
}

bool Inventory::InstallPanel()
{
	const Fixes::Module client(M::GetClient());

	if (!client.Hook(0x44670, hkSelectItem, &orgSelectItem) || !client.Hook(0x43130, hkActionSignal, &orgActionSignal) ||
		!client.Hook(0x6EE90, hkCheckItem, &orgCheckItem))
		return false;

	gClient = client.At<BYTE>(0);
	gHud = gClient + 0x18A0C0;
	return true;
}
