#include "inventory_internal.hpp"

#include "common/comfort.hpp"
#include "utils/file_utils.hpp"
#include "utils/gfx.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <tuple>

//
// The pages in the screen of the inventory: two buttons with the number of the page
// between them, and the size of a stack in the corner of its place. They are made
// when they are needed for the first time, a normal inventory never has them.
//

using namespace Inventory;

constexpr int CommandPrev = 58, CommandNext = 59; // After "CLEAN"
constexpr int CommandCombine = 51, CommandDrop = 52, CommandDual = 53, CommandQuickFirst = 54;
constexpr int CommandDocuments = 16, CommandSort = 60; // The NOTES button, and our sorting of documents

// Places in the inventory of the game
constexpr uintptr_t PanelMenu = 0xDC, PanelDual = 0xE8, PanelCombine = 0xEC, PanelSelected = 0xF0, PanelFrame = 0xF8;
constexpr uintptr_t PanelMenuButtons = 0x100, PanelImages = 0x120, PanelPicture = 0x150, PanelItemButtons = 0x15C;
constexpr int MenuButtonCount = 7;
constexpr int SlotSize = 99, NumberSize = 14, AmountSize = 14;
constexpr size_t ButtonSize = 0x140, ButtonColors = 0x130;

// Functions of a VGUI panel
constexpr int SetPos = 0, GetPos = 1, SetSize = 2, GetSize = 3, SetVisible = 9, IsVisible = 10, SetPanelParent = 16, SetImage = 127, AddActionSignal = 144;

static BYTE *gClient;
static void *gHud;

static void *gPrev, *gNext, *gPrevText, *gNextText, *gNumber;
static void *gAmounts[PageSize], *gGauges[PageSize], *gLinks[PageSize];
static void *gDots, *gHoldFill;
static bool gSeeThrough; // Labels let the mouse through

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

// Ink 0 keeps the light letters of the game, others are 0xRRGGBB for paper.
static const Picture_t &PictureOf(const std::string &text, int size, unsigned ink = 0)
{
	static std::map<std::tuple<std::string, int, unsigned>, Picture_t> s_pictures;

	auto [it, is_new] = s_pictures.try_emplace({ text, size, ink });
	auto &picture = it->second;
	if (is_new)
	{
		auto pixels = U::Gfx::DrawSmearedText(text.c_str(), size, picture.w, picture.h);
		for (size_t i = 0; ink && i + 3 < pixels.size(); i += 4)
		{
			pixels[i] = static_cast<BYTE>(ink), pixels[i + 1] = static_cast<BYTE>(ink >> 8), pixels[i + 2] = static_cast<BYTE>(ink >> 16);
			pixels[i + 3] = static_cast<BYTE>(min(255, pixels[i + 3] * 5 / 4));
		}
		LoadPicture(picture, pixels.data(), "gfx/vgui/madsimon_text.tga");
	}
	return picture;
}

// Pictures that are drawn here, in the colors of the game. Pixels are in the order of
// a TGA file: blue, green, red, alpha.
static const Picture_t &MadePicture(const std::string &key, int w, int h, const std::function<void(BYTE *)> &draw)
{
	static std::map<std::string, Picture_t> s_pictures;

	auto [it, is_new] = s_pictures.try_emplace(key);
	auto &picture = it->second;
	if (is_new)
	{
		std::vector<BYTE> pixels(w * h * 4);
		draw(pixels.data());
		picture.w = w;
		picture.h = h;
		LoadPicture(picture, pixels.data(), "gfx/vgui/madsimon_shape.tga");
	}
	return picture;
}

static void Put(BYTE *pixels, int w, int x, int y, BYTE r, BYTE g, BYTE b, BYTE a)
{
	auto p = pixels + (y * w + x) * 4;
	p[0] = b, p[1] = g, p[2] = r, p[3] = a;
}

// The sideways blur of the game's letters, lighter.
static void Smear(BYTE *pixels, int w, int h)
{
	static constexpr float c_weights[] = { 1.0f, 0.34f, 0.14f, 0.05f };
	const std::vector<BYTE> source(pixels, pixels + w * h * 4);

	for (int y = 0; y < h; y++)
	{
		for (int x = 0; x < w; x++)
		{
			float alpha = 0.0f, sum = 0.0f, color[3] = {};
			for (int k = -3; k <= 3; k++)
			{
				if (x + k < 0 || x + k >= w)
					continue;
				auto p = &source[(y * w + x + k) * 4];
				const float a = p[3] * c_weights[abs(k)];
				alpha = max(alpha, a);
				sum += a;
				for (int c = 0; c < 3; c++)
					color[c] += p[c] * a;
			}

			auto p = pixels + (y * w + x) * 4;
			for (int c = 0; c < 3 && sum > 0.0f; c++)
				p[c] = static_cast<BYTE>(color[c] / sum);
			p[3] = static_cast<BYTE>(min(alpha, 255.0f));
		}
	}
}

// Input goes through these, to the buttons below them.
static bool __fastcall IsNotWithin(void *, int, int, int)
{
	return false;
}

static void MakeSeeThrough(void *label)
{
	static void **s_table;
	static bool s_tried;


	if (!std::exchange(s_tried, true))
	{
		constexpr int MaxCount = 256;
		auto table = *static_cast<void ***>(label);
		const auto within = reinterpret_cast<void *>(GetProcAddress(GetModuleHandleA("vgui.dll"), "?isWithin@Panel@vgui@@UAE_NHH@Z"));

		MEMORY_BASIC_INFORMATION info{};
		VirtualQuery(table, &info, sizeof(info));
		const int count = min(MaxCount, static_cast<int>((static_cast<BYTE *>(info.BaseAddress) + info.RegionSize - reinterpret_cast<BYTE *>(table)) / 4));

		for (int i = 0; within && i < count; i++)
		{
			if (table[i] != within)
				continue;

			// With the slot before the table, which C++ keeps for itself
			static void *s_copy[MaxCount + 1];
			memcpy(s_copy, table - 1, (count + 1) * sizeof(void *));
			s_copy[i + 1] = reinterpret_cast<void *>(IsNotWithin);
			s_table = s_copy + 1;
			gSeeThrough = true;
			break;
		}
	}

	if (s_table)
		*static_cast<void ***>(label) = s_table;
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
	MakeSeeThrough(label);
	CallPanel(label, SetPanelParent, parent);
	CallPanel(label, SetVisible, false);

	return label;
}

// The position is the right end, or the middle.
static void ShowText(void *label, const std::string &text, int size, int x, int y, bool is_centered, unsigned ink = 0)
{
	const auto &picture = PictureOf(text, size, ink);

	CallPanel(label, SetImage, picture.image);
	CallPanel(label, SetSize, picture.w, picture.h);
	CallPanel(label, SetPos, is_centered ? x - picture.w / 2 : x - picture.w, y);
	CallPanel(label, SetVisible, true);
}

// The same steps as in the game, with the colors of one of its own buttons
static void *MakeButton(void *inventory, int w, int h, int command, void *parent = nullptr)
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

	CallPanel(button, SetPanelParent, parent ? parent : Member<void *>(inventory, PanelPicture));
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

	// The game opened and read the file again for every answer, several times per frame
	// while the inventory is open.
	static std::map<std::string, std::string> s_answers;
	const std::string question = std::string(script) + '\n' + key;

	auto it = s_answers.find(question);
	if (it == s_answers.end())
	{
		const char *answer = orgCheckItem(hud, 0, key, script);
		it = s_answers.emplace(question, answer ? answer : "").first;
	}
	return it->second.data();
}

static const char *ReadText(const char *key, const char *script)
{
	auto value = reinterpret_cast<char *(__thiscall *)(void *, const char *, const char *)>(gClient + 0x6EE90)(gHud, key, script);
	return value ? value : "";
}

// The functions of VGUI that tell whether a button is held down
static void *(__cdecl *gGetApp)();
static bool(__thiscall *gIsMouseDown)(void *app, int code, void *panel);
static void(__thiscall *gSetArmed)(void *button, bool is_armed);

static bool CanHold()
{
	static bool s_found = []
	{
		const auto vgui = GetModuleHandleA("vgui.dll");
		gGetApp = reinterpret_cast<decltype(gGetApp)>(GetProcAddress(vgui, "?getInstance@App@vgui@@SAPAV12@XZ"));
		gIsMouseDown = reinterpret_cast<decltype(gIsMouseDown)>(GetProcAddress(vgui, "?isMouseDown@App@vgui@@UAE_NW4MouseCode@2@PAVPanel@2@@Z"));
		gSetArmed = reinterpret_cast<decltype(gSetArmed)>(GetProcAddress(vgui, "?setArmed@Button@vgui@@UAEX_N@Z"));
		return gGetApp && gIsMouseDown && gSetArmed && gGetApp();
	}();
	return s_found;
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

	if (command == CommandSort)
		return ToggleDocumentOrder();

	if (command == CommandCombine || command == CommandDual)
		gPendingPage = gState.open;

	// Dropped by UpdateHold() once the button was held long enough
	if (command == CommandDrop && Comfort::IsOn(Comfort::HOLD_TO_DROP) && CanHold())
		return;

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

bool Inventory::ProcessInput(UINT msg, WPARAM wParam, LPARAM flags)
{
	// Use the same action as the three buttons, including the game's checks,
	// click sound and quick-slot tracking across inventory pages.
	const int index = wParam >= '1' && wParam <= '3' ? int(wParam - '1') :
		wParam >= VK_NUMPAD1 && wParam <= VK_NUMPAD3 ? int(wParam - VK_NUMPAD1) : -1;
	if (msg == WM_KEYDOWN && index >= 0)
	{
		auto inventory = ShownInventory();
		if (!inventory || !CallPanel<bool>(Member<void *>(inventory, PanelMenu), IsVisible))
			return false;
		auto button = (&Member<void *>(inventory, PanelMenuButtons))[4 + index];
		const int selected = Member<int>(inventory, PanelSelected);
		if (!button || !CallPanel<bool>(button, IsVisible) || selected < 1 || selected > PageSize)
			return false;
		if (!(flags & (1L << 30)))
			hkActionSignal(inventory, 0, CommandQuickFirst + index);
		return true;
	}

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

int Inventory::RoundsIn(void *player, const std::string &script)
{
	auto weapon = player && IsWeapon(script) ? FindWeapon(player, script) : nullptr;
	const int type = weapon ? Member<int>(weapon, WeaponAmmoType) : 0;
	int loaded = weapon ? Member<int>(weapon, 0x1E4) : -1;

	// A gun that was found empty has this until it is drawn for the first time. Without it,
	// the number stayed away and new rounds for it only showed up after that.
	constexpr int NOT_DRAWN_YET = -666;
	if (loaded == NOT_DRAWN_YET)
		loaded = 0;

	// Two guns at once are a weapon of their own with its own numbers. The game only gives them
	// back to the guns when it is put away, so until then the guns themselves are out of date.
	const auto active = weapon ? Member<void *>(player, PlayerActive) : nullptr;
	if (active && !strcmp(ClassOf(active), "weapon_dualweapon"))
	{
		const int id = Member<int>(weapon, WeaponId);
		const int held = Member<int>(player, PlayerDualLeft) == id ? Member<int>(player, PlayerDualLeftAmmo)
			: Member<int>(player, PlayerDualRight) == id ? Member<int>(player, PlayerDualRightAmmo) : -1;
		if (held >= 0)
			loaded = held;
	}

	// Batteries, syringes and flares are ammunition too, but not rounds.
	if (type <= 0 || loaded < 0 || type == AmmoIndex("flashlight") || type == AmmoIndex("syringe") || type == AmmoIndex("flares"))
		return -1;

	return loaded;
}

int Inventory::LoadedRounds(const std::string &script)
{
	return gClient ? RoundsIn(Player(), script) : -1;
}

// What the corner of a slot says: the size of a stack, or the rounds of a gun.
static std::string CornerText(void *player, const std::string &script)
{
	if (script.empty())
		return {};

	if (script == c_tape)
		return Comfort::IsOn(Comfort::STACK_SIZES) && IsStackingOn() && gState.tapes > 1 ? "x" + std::to_string(gState.tapes) : "";

	if (const int amount = CountOf(player, script); amount)
		return Comfort::IsOn(Comfort::STACK_SIZES) && amount > 1 ? "x" + std::to_string(amount) : "";

	const int loaded = Comfort::IsOn(Comfort::AMMO_COUNTS) ? RoundsIn(player, script) : -1;
	if (loaded < 0)
		return {};

	auto weapon = FindWeapon(player, script);
	return std::to_string(loaded) + " / " + std::to_string(AmmoOf(player, Member<int>(weapon, WeaponAmmoType)));
}

// Ten marks for the ten syringes that the game lets Simon carry.
static const Picture_t &GaugePicture(int count)
{
	constexpr int Marks = 10, MarkW = 5, MarkH = 5, Gap = 1, W = Marks * (MarkW + Gap) - Gap + 4, H = MarkH + 4;

	const int full = std::clamp(count, 0, Marks);
	return MadePicture("gauge" + std::to_string(full), W, H, [full](BYTE *pixels)
	{
		for (int y = 0; y < H; y++)
			for (int x = 0; x < W; x++)
				Put(pixels, W, x, y, 0, 0, 0, (x == 0 || y == 0 || x == W - 1 || y == H - 1) ? 90 : 165);

		for (int i = 0; i < Marks; i++)
		{
			const int left = 2 + i * (MarkW + Gap);
			for (int y = 0; y < MarkH; y++)
			{
				for (int x = 0; x < MarkW; x++)
				{
					if (i < full)
					{
						// Lit from above, like the letters of the game
						const int light = 238 - y * 16 - (x == MarkW - 1 ? 18 : 0);
						Put(pixels, W, left + x, 2 + y, light, light - 4, light - 10, 255);
					}
					else
						Put(pixels, W, left + x, 2 + y, 58, 55, 52, y == 0 ? 150 : 200);
				}
			}
		}
	});
}

// Combine hints: items whose script names another one that Simon has. The game
// takes the other's map name or its name.
namespace
{
	struct Names_t
	{
		std::string with, map, nice; // In small letters
	};
}

static const Names_t &NamesOf(const std::string &script)
{
	static std::map<std::string, Names_t> s_names;

	auto [it, is_new] = s_names.try_emplace(script);
	if (is_new)
	{
		const auto lower = [](std::string text)
		{
			std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
			return text;
		};
		it->second.with = lower(ReadText("combined_with", script.c_str()));
		it->second.map = lower(ReadText("map_name", script.c_str()));
		it->second.nice = lower(ReadText("nice_name", script.c_str()));
	}
	return it->second;
}

static bool GoTogether(const std::string &a, const std::string &b)
{
	if (a.empty() || b.empty() || a == b)
		return false;

	const auto &x = NamesOf(a), &y = NamesOf(b);
	const auto names = [](const Names_t &with, const Names_t &other) { return !with.with.empty() && (with.with == other.map || with.with == other.nice); };
	return names(x, y) || names(y, x);
}

// Two links of a chain on a dark badge, so they read on any item's picture
static const Picture_t &LinkPicture(bool is_bright)
{
	constexpr int W = 26, H = 19;

	return MadePicture(is_bright ? "link1" : "link0", W, H, [=](BYTE *pixels)
	{
		const auto ring = [](float x, float y, float cx, float cy)
		{
			// A rounded box drawn as a line, turned by 30 degrees
			constexpr float c = 0.866f, s = 0.5f;
			const float rx = (x - cx) * c + (y - cy) * s, ry = -(x - cx) * s + (y - cy) * c;
			const float dx = max(fabsf(rx) - 2.4f, 0.0f), dy = max(fabsf(ry) - 0.4f, 0.0f);
			return std::clamp(1.0f - fabsf(sqrtf(dx * dx + dy * dy) - 3.1f) / 0.95f, 0.0f, 1.0f);
		};
		const auto badge = [](float x, float y)
		{
			const float dx = max(fabsf(x - W / 2.0f) - (W / 2.0f - 5.0f), 0.0f), dy = max(fabsf(y - H / 2.0f) - (H / 2.0f - 5.0f), 0.0f);
			return std::clamp(5.0f - sqrtf(dx * dx + dy * dy), 0.0f, 1.0f);
		};

		for (int y = 0; y < H; y++)
		{
			for (int x = 0; x < W; x++)
			{
				const float px = x + 0.5f, py = y + 0.5f;
				const float line = max(ring(px, py, 9.6f, 11.0f), ring(px, py, 16.0f, 7.8f));
				const float back = badge(px, py) * 0.62f;
				const float a = line + (1.0f - line) * back;
				if (a <= 0.0f)
					continue;

				const float v = (is_bright ? 236.0f : 178.0f) * line / a, d = 14.0f * (1.0f - line / a);
				Put(pixels, W, x, y, static_cast<BYTE>(v + d), static_cast<BYTE>(v * 0.985f + d * 0.8f), static_cast<BYTE>(v * 0.96f + d * 0.7f), static_cast<BYTE>(a * 255));
			}
		}
	});
}

static void UpdateLinks(void *inventory, void *player)
{
	// Everything that Simon has, on every page
	std::vector<std::string> all;
	for (int i = 0; i < gState.page_size; i++)
		all.push_back(ItemAt(player, i + 1));
	for (int p = 0; p < static_cast<int>(gState.pages.size()); p++)
	{
		if (p != gState.open)
			all.insert(all.end(), gState.pages[p].items.begin(), gState.pages[p].items.end());
	}

	// While one is chosen to be combined, only what goes with it
	const int chosen = Member<int>(inventory, PanelCombine);
	const auto first = chosen >= 1 && chosen <= gState.page_size ? ItemAt(player, chosen) : std::string();

	for (int i = 0; i < PageSize; i++)
	{
		const auto script = i < gState.page_size ? ItemAt(player, i + 1) : std::string();
		bool is_shown = false, is_bright = false;

		if (Comfort::IsOn(Comfort::COMBINE_HINTS) && !script.empty())
		{
			if (!first.empty())
				is_shown = is_bright = GoTogether(first, script);
			else
				is_shown = std::any_of(all.begin(), all.end(), [&](const std::string &other) { return GoTogether(script, other); });
		}

		auto &link = gLinks[i];
		if (is_shown && !link)
			link = MakeLabel(Member<void *>(inventory, PanelPicture));
		if (!link)
			continue;
		if (!is_shown)
		{
			CallPanel(link, SetVisible, false);
			continue;
		}

		int x = 0, y = 0;
		CallPanel((&Member<void *>(inventory, PanelItemButtons))[i], GetPos, &x, &y);
		const auto &picture = LinkPicture(is_bright);
		CallPanel(link, SetImage, picture.image);
		CallPanel(link, SetSize, picture.w, picture.h);
		// The top left corner: the counts are at the bottom right
		CallPanel(link, SetPos, x + 4, y + 4);
		CallPanel(link, SetVisible, true);
	}
}

// The numbers are newer than the menu of an item, so they are drawn above it. What it covers is hidden.
static void HideBehindMenu(void *inventory)
{
	const auto menu = Member<void *>(inventory, PanelMenu);
	if (!menu || !CallPanel<bool>(menu, IsVisible))
		return;

	struct Area_t
	{
		int x = 0, y = 0, w = 0, h = 0;
		bool Touches(const Area_t &b) const { return x < b.x + b.w && b.x < x + w && y < b.y + b.h && b.y < y + h; }
	};
	const auto area_of = [](void *panel)
	{
		Area_t area;
		CallPanel(panel, GetPos, &area.x, &area.y);
		CallPanel(panel, GetSize, &area.w, &area.h);
		return area;
	};

	Area_t covers[MenuButtonCount + 1] = { area_of(menu) };
	for (int i = 0; i < MenuButtonCount; i++)
		if (const auto button = (&Member<void *>(inventory, PanelMenuButtons))[i]; button && CallPanel<bool>(button, IsVisible))
			covers[i + 1] = area_of(button);

	constexpr int SOFT = 4; // The edge of the letters, which may lie under the menu
	for (const auto &labels : { gAmounts, gGauges, gLinks })
		for (int i = 0; i < PageSize; i++)
			if (const auto label = labels[i]; label && CallPanel<bool>(label, IsVisible))
				if (auto area = area_of(label); area.x += SOFT, area.y += SOFT, area.w -= 2 * SOFT, area.h -= 2 * SOFT, std::any_of(std::begin(covers), std::end(covers), [&](const Area_t &c) { return c.w > 0 && area.Touches(c); }))
					CallPanel(label, SetVisible, false);
}

static void UpdateAmounts(void *inventory, void *player)
{
	UpdateLinks(inventory, player);

	for (int i = 0; i < PageSize; i++)
	{
		const auto script = i < gState.page_size ? ItemAt(player, i + 1) : std::string();
		const auto text = CornerText(player, script);
		const bool is_gauge = Comfort::IsOn(Comfort::HEALING_GAUGE) && !script.empty() && StackOf(ClassOfItem(script)) == STACK_SYRINGE;

		auto &label = gAmounts[i], &gauge = gGauges[i];
		if (!text.empty() && !label)
			label = MakeLabel(Member<void *>(inventory, PanelPicture));
		if (is_gauge && !gauge)
			gauge = MakeLabel(Member<void *>(inventory, PanelPicture));

		int x = 0, y = 0;
		if ((!text.empty() && label) || (is_gauge && gauge))
			CallPanel((&Member<void *>(inventory, PanelItemButtons))[i], GetPos, &x, &y);

		if (label && text.empty())
			CallPanel(label, SetVisible, false);
		else if (label)
			ShowText(label, text, AmountSize, x + SlotSize - 1, y + SlotSize - AmountSize * 5 / 4 - 4, false);

		if (gauge && !is_gauge)
			CallPanel(gauge, SetVisible, false);
		else if (gauge)
		{
			const auto &picture = GaugePicture(CountOf(player, script));
			CallPanel(gauge, SetImage, picture.image);
			CallPanel(gauge, SetSize, picture.w, picture.h);
			CallPanel(gauge, SetPos, x + 8, y + SlotSize - picture.h - 8);
			CallPanel(gauge, SetVisible, true);
		}
	}
}

// One dot for each page, the open one filled.
static const Picture_t &DotsPicture(int open, int count)
{
	constexpr int Size = 7, Step = 14, Pad = 4, H = Size + 4;

	const int w = (count - 1) * Step + Size + Pad * 2;
	return MadePicture("dots" + std::to_string(open) + "/" + std::to_string(count), w, H, [=](BYTE *pixels)
	{
		const float radius = Size / 2.0f;
		for (int i = 0; i < count; i++)
		{
			const float cx = Pad + radius + i * Step, cy = H / 2.0f;
			for (int y = 0; y < H; y++)
			{
				for (int x = Pad + i * Step - 1; x < Pad + i * Step + Size + 1; x++)
				{
					const float distance = hypotf(x + 0.5f - cx, y + 0.5f - cy);
					const float inside = std::clamp(radius - distance + 0.5f, 0.0f, 1.0f);
					const float ring = inside * std::clamp(distance - (radius - 1.6f) + 0.5f, 0.0f, 1.0f);

					if (i == open && inside > 0.0f)
						Put(pixels, w, x, y, 232, 230, 226, static_cast<BYTE>(inside * 255));
					else if (i != open && ring > 0.0f)
						Put(pixels, w, x, y, 150, 146, 138, static_cast<BYTE>(ring * 210));
				}
			}
		}
		Smear(pixels, w, H);
	});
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

	if (count > 1 && !gDots)
		gDots = MakeLabel(Member<void *>(inventory, PanelPicture));

	const void *const parts[] = { gPrev, gNext, gPrevText, gNextText, gNumber, gDots };
	if (std::find(std::begin(parts), std::end(parts), nullptr) != std::end(parts))
		return;

	if (count < 2)
	{
		for (auto part : { gPrev, gNext, gPrevText, gNextText, gNumber, gDots })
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

	// Dots for as many pages as fit between the arrows, words for more
	constexpr int MaxDots = 6;
	if (Comfort::IsOn(Comfort::PAGE_DOTS) && count <= MaxDots)
	{
		const auto &picture = DotsPicture(gState.open, count);
		CallPanel(gNumber, SetVisible, false);
		CallPanel(gDots, SetImage, picture.image);
		CallPanel(gDots, SetSize, picture.w, picture.h);
		CallPanel(gDots, SetPos, next - NumberWidth / 2 - picture.w / 2, y + (Height - picture.h) / 2);
		CallPanel(gDots, SetVisible, true);
		return;
	}

	CallPanel(gDots, SetVisible, false);
	ShowText(gNumber, "PAGE " + std::to_string(gState.open + 1) + " / " + std::to_string(count), NumberSize, next - NumberWidth / 2, text_y, true);
}

//
// Hold to drop: the button fills from the left while it is held down, and the item
// is dropped when it is full. Letting go earlier drops nothing.
//

constexpr ULONGLONG HoldTime = 600; // Milliseconds
constexpr int HoldSteps = 24;

static const Picture_t &FillPicture(int w, int h, int step)
{
	const int width = max(2, w * step / HoldSteps);
	return MadePicture("fill" + std::to_string(w) + "x" + std::to_string(h) + "/" + std::to_string(step), width, h, [=](BYTE *pixels)
	{
		for (int y = 0; y < h; y++)
		{
			for (int x = 0; x < width; x++)
			{
				// A soft light, brighter at the edge that moves
				const int edge = width - 1 - x;
				const BYTE a = edge < 2 ? 150 : static_cast<BYTE>(26 + 30 * (h - y) / h + max(0, 40 - edge * 4));
				Put(pixels, width, x, y, 232, 228, 220, a);
			}
		}
	});
}

static void UpdateHold(void *inventory)
{
	static ULONGLONG s_start;

	auto button = (&Member<void *>(inventory, PanelMenuButtons))[CommandDrop - 50];
	const bool is_held = Comfort::IsOn(Comfort::HOLD_TO_DROP) && CanHold() && button && CallPanel<bool>(button, IsVisible)
		&& gIsMouseDown(gGetApp(), 0, button); // MOUSE_LEFT, on this button

	if (!is_held)
	{
		s_start = 0;
		if (gHoldFill)
			CallPanel(gHoldFill, SetVisible, false);
		return;
	}

	const ULONGLONG now = GetTickCount64();
	if (!s_start)
		s_start = now;

	if (now - s_start >= HoldTime)
	{
		s_start = 0;
		gSetArmed(button, false);
		if (gHoldFill)
			CallPanel(gHoldFill, SetVisible, false);
		orgActionSignal(inventory, 0, CommandDrop);
		return;
	}

	// Over the button, which only works if the mouse goes through it
	if (!gHoldFill && gSeeThrough)
		gHoldFill = MakeLabel(Member<void *>(inventory, PanelPicture));
	if (!gHoldFill || !gSeeThrough)
		return;

	int x, y, w, h;
	CallPanel(button, GetPos, &x, &y);
	CallPanel(button, GetSize, &w, &h);

	const auto &picture = FillPicture(w, h, static_cast<int>((now - s_start) * HoldSteps / HoldTime) + 1);
	CallPanel(gHoldFill, SetImage, picture.image);
	CallPanel(gHoldFill, SetSize, picture.w, picture.h);
	CallPanel(gHoldFill, SetPos, x, y);
	CallPanel(gHoldFill, SetVisible, true);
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
	HideBehindMenu(inventory);
	UpdateHold(inventory);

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

// For the other screens

void *Inventory::MakeTextLabel(void *parent)
{
	return MakeLabel(parent);
}

void Inventory::ShowTextLabel(void *label, const std::string &text, int size, int x, int y, bool is_centered, unsigned ink)
{
	ShowText(label, text, size, x, y, is_centered, ink);
}

void *Inventory::MakeScreenButton(void *parent, int w, int h, int command)
{
	auto viewport = gClient ? *reinterpret_cast<void **>(gClient + 0x1B2600) : nullptr;
	auto inventory = viewport ? Member<void *>(viewport, 0x1404) : nullptr;
	return inventory ? MakeButton(inventory, w, h, command, parent) : nullptr;
}

void Inventory::OpenDocuments()
{
	auto viewport = gClient ? *reinterpret_cast<void **>(gClient + 0x1B2600) : nullptr;
	auto inventory = viewport ? Member<void *>(viewport, 0x1404) : nullptr;
	if (inventory && Member<void *>(viewport, 0x1480))
		orgActionSignal(inventory, 0, CommandDocuments);
}

void Inventory::ShowDrop(void *label, int x, int y)
{
	constexpr int Size = 24, Samples = 4;

	// A wet drop on paper: a lens of dark red with a thinner rim, light from the top
	// left, a soft shadow below and a few small drops that splashed off.
	static constexpr float c_blots[][3] = { { 12.0f, 12.6f, 6.3f }, { 14.9f, 9.6f, 2.6f }, { 9.2f, 15.2f, 2.2f }, { 18.6f, 6.2f, 1.15f }, { 5.6f, 18.4f, 0.9f }, { 19.6f, 15.6f, 0.7f } };
	const auto inside = [](float px, float py)
	{
		float d = -99.0f;
		for (auto &&blot : c_blots)
			d = max(d, blot[2] - sqrtf((px - blot[0]) * (px - blot[0]) + (py - blot[1]) * (py - blot[1])));
		const float a = atan2f(py - 12.6f, px - 12.0f);
		return d + 0.25f * sinf(a * 5.0f + 1.3f) + 0.15f * sinf(a * 9.0f);
	};

	const auto &picture = MadePicture("drop", Size, Size, [&](BYTE *pixels)
	{
		for (int py = 0; py < Size; py++)
		{
			for (int px = 0; px < Size; px++)
			{
				float r = 0.0f, g = 0.0f, b = 0.0f, alpha = 0.0f;
				for (int s = 0; s < Samples * Samples; s++)
				{
					const float sx = px + (s % Samples + 0.5f) / Samples, sy = py + (s / Samples + 0.5f) / Samples;
					const float d = inside(sx, sy);
					const float cover = std::clamp(d * 1.5f + 0.5f, 0.0f, 1.0f);
					const float shadow = std::clamp((inside(sx - 0.9f, sy - 1.1f) + 1.2f) / 2.4f, 0.0f, 1.0f) * 0.35f;

					const float h = sqrtf(std::clamp(d / 5.5f, 0.0f, 1.0f));
					const float nx = inside(sx - 0.3f, sy) - inside(sx + 0.3f, sy), ny = inside(sx, sy - 0.3f) - inside(sx, sy + 0.3f);
					const float light = std::clamp(0.5f + 0.5f * (-nx * 0.6f - ny * 0.8f), 0.0f, 1.0f);
					const float rim = std::clamp(1.0f - d / 1.6f, 0.0f, 1.0f);
					const float shine = std::clamp(d / 2.0f, 0.0f, 1.0f) * (powf(std::clamp(1.0f - sqrtf((sx - 9.6f) * (sx - 9.6f) + (sy - 9.4f) * (sy - 9.4f)) / 1.4f, 0.0f, 1.0f), 2.0f)
						+ 0.3f * powf(std::clamp(1.0f - sqrtf((sx - 14.6f) * (sx - 14.6f) + (sy - 15.2f) * (sy - 15.2f)) / 1.2f, 0.0f, 1.0f), 2.0f));

					float cr = 55.0f + 75.0f * h + 25.0f * light - 30.0f * rim, cg = 2.0f + 4.0f * h, cb = 3.0f + 4.0f * h;
					cr += (255.0f - cr) * shine, cg += (215.0f - cg) * shine, cb += (210.0f - cb) * shine;

					const float body = cover * 0.97f, under = (1.0f - cover) * shadow;
					r += cr * body + 20.0f * under, g += cg * body + 18.0f * under, b += cb * body + 18.0f * under;
					alpha += body + under;
				}

				const float n = Samples * Samples;
				const float w = alpha > 0.0f ? 1.0f / alpha : 0.0f;
				Put(pixels, Size, px, py, static_cast<BYTE>(r * w), static_cast<BYTE>(g * w), static_cast<BYTE>(b * w), static_cast<BYTE>(std::clamp(alpha / n, 0.0f, 1.0f) * 255.0f));
			}
		}
	});

	CallPanel(label, SetImage, picture.image);
	CallPanel(label, SetSize, picture.w, picture.h);
	CallPanel(label, SetPos, x - Size / 2, y - Size / 2);
	CallPanel(label, SetVisible, true);
}
