#include "outfits.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "common/ui.hpp"

#include "utils/file_utils.hpp"
#include "utils/gfx.hpp"
#include "utils/mem_utils.hpp"

struct Outfit_t
{
	std::string name;
	std::string help;
	std::string file;    // For the ones that the player has added
	std::string problem; // Why it cannot be worn
	int number;       // For the command "setclothes"
	int unlock;       // Which bit of the unlocked ones it is, or -1
};

constexpr int CustomNumber = 12;
static const char c_customHoodie[] = "custom_hoodie.tga";
static const char c_stripedHoodie[] = "custom/Striped_hoodie.tga"; // Comes with the mod, from the cutscene with the Slower

// Sizes, see menu_internal.hpp

constexpr float PanelWidth = 400.0f;
constexpr float PanelRight = 32.0f;
constexpr float Pad = 16.0f;

constexpr int TitleSize = 42;
constexpr int HeadingSize = 24;
constexpr int RowSize = 15;
constexpr int TextSize = 13;
constexpr int HintSize = 12;
constexpr int LabelSize = 11;

constexpr int VisibleRows = 12;
constexpr float RowHeight = 27.0f;

constexpr float TitleY = 18.0f;
constexpr float PanelY = 84.0f;
constexpr float ListY = PanelY + 50.0f;
constexpr float ListWidth = PanelWidth - Pad * 2;
constexpr float ListHeight = VisibleRows * RowHeight + 8.0f;
constexpr float HelpY = ListY + ListHeight + 12.0f;
constexpr float ButtonY = HelpY + 70.0f;
constexpr float ButtonHeight = 36.0f;
constexpr float ButtonGap = 12.0f;
constexpr float ButtonWidth = (ListWidth - ButtonGap) / 2.0f;
constexpr float PanelHeight = ButtonY + ButtonHeight + Pad - PanelY;
constexpr float HintY = PanelY + PanelHeight + 6.0f;

// The buttons come after the last row.
enum Button_t
{
	BUTTON_DEFAULT,
	BUTTON_CLOSE,

	BUTTON_COUNT
};

static bool gIsOpen;
static bool gIsNewOutfit; // Look for its sleeves again
static int gUnlocked;
static int gRow; // Also counts the buttons
static int gScroll;
static Ui::Scroller gScroller(0.0f, ListY, ListWidth, VisibleRows, RowHeight); // Where it starts depends on the width of the screen
static std::vector<Outfit_t> gOutfits;

static int(*orgClothes)(const char *, int, void *);
static void(*orgLoadSleeves)();

template <typename T>
static T &Client(uintptr_t offset)
{
	return *reinterpret_cast<T *>(reinterpret_cast<BYTE *>(M::GetClient().Handle) + offset);
}

static int &Worn()
{
	return Client<int>(0x18CA20);
}

// Outfits

//
// What is wrong with a picture, or nothing. The game does not check the size, a
// bigger one than its own would write over other memory and crash it.
//
static std::string FindProblem(const std::string &file)
{
	const std::string path = std::string(G::Engine.pfnGetGameDirectory()) + "\\models\\costumes\\" + file;

	FILE *f = fopen(path.c_str(), "rb");
	if (!f)
		return "Put " + file + " into the folder models\\costumes first.";

	BYTE header[18];
	const bool is_read = fread(header, sizeof(header), 1, f) == 1;
	fclose(f);

	const int w = header[12] | header[13] << 8, h = header[14] | header[15] << 8;
	if (!is_read || header[2] != 2 || header[16] != 24)
		return "This picture has to be an uncompressed TGA with 24 bits.";
	if (!w || !h || w > 512 || h > 512)
		return "This picture is too big, 512 x 512 is the limit.";

	return {};
}

// "custom/Purple_Camo.tga" has its sleeves in "custom/Purple_Camo_sleeve.tga".
static const char c_sleeve[] = "_sleeve.tga";

static std::string SleevesOf(const std::string &file)
{
	const auto dot = file.rfind('.');
	return dot == std::string::npos ? std::string() : file.substr(0, dot) + c_sleeve;
}

//
// The game has sleeves for all outfits but the custom ones, where the weapons would keep
// the grey ones. With the name of a picture of its own it loads them for every number.
//
static void hkLoadSleeves()
{
	auto &is_loaded = Client<bool>(0x4D26C6);
	if (is_loaded || Worn() != CustomNumber || !Client<int>(0x18CA1C))
	{
		orgLoadSleeves();
		return;
	}

	auto *picture = &Client<char>(0x18A0DC); // For the maps that bring their own
	if (strlen(picture) > 2)
		return;

	// This is asked for in every frame, so only look at the disk for a new one.
	static std::string s_file, s_sleeves;
	const std::string file = G::Engine.pfnGetCvarString(const_cast<char *>("sv_custom_hoodie"));
	if (gIsNewOutfit || file != s_file)
	{
		gIsNewOutfit = false;
		s_file = file;
		s_sleeves = SleevesOf(file);
		if (s_sleeves.size() > 200 || !FindProblem(s_sleeves).empty())
			s_sleeves.clear();
	}

	if (s_sleeves.empty())
		return;

	strcpy(picture, ("models/costumes/" + s_sleeves).c_str());
	Worn() = 1;
	orgLoadSleeves();
	Worn() = CustomNumber;
	*picture = '\0';

	if (!is_loaded)
		s_sleeves.clear();
}

static void AddOwnOutfits()
{
	const std::string folder = std::string(G::Engine.pfnGetGameDirectory()) + "\\models\\costumes\\custom\\";

	WIN32_FIND_DATAA found;
	HANDLE search = FindFirstFileA((folder + "*.tga").c_str(), &found);
	if (search == INVALID_HANDLE_VALUE)
		return;

	do
	{
		std::string name = found.cFileName;

		// These would end the command that puts it on.
		if (name.find_first_of(";\"") != std::string::npos)
			continue;

		const std::string file = "custom/" + name;
		std::string small_name = name;
		std::transform(small_name.begin(), small_name.end(), small_name.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
		if (!_stricmp(file.c_str(), c_stripedHoodie) || small_name.ends_with(c_sleeve))
			continue;

		name.resize(name.size() - 4); // ".tga"
		std::replace(name.begin(), name.end(), '_', ' ');
		gOutfits.push_back({ name, "Your own outfit: " + std::string(found.cFileName), file, FindProblem(file), CustomNumber, -1 });
	} while (FindNextFileA(search, &found));

	FindClose(search);
}

// Read every time, so a new picture only needs the screen to be opened again.
static void MakeList()
{
	gOutfits =
	{
		{ "David Leatherhoff suit", "Changes the hoodie, the jeans and the sleeves.", "", "", 1, 0 },
		{ "ModDB hoodie", "Changes the hoodie and the sleeves.", "", "", 2, 1 },
		{ "Hello Kitty suit", "Changes the hoodie, the jeans and the sleeves.", "", "", 3, 2 },
		{ "Afraid of Monsters suit", "Changes the hoodie and the jeans.", "", "", 4, 3 },
		{ "Camouflage hoodie", "Changes the hoodie and the sleeves.", "", "", 5, 4 },
		{ "Half-Life Creations hoodie", "Changes the hoodie and the sleeves.", "", "", 6, 5 },
		{ "Black Metal suit", "Changes the face, the hoodie and the jeans.", "", "", 7, 6 },
		{ "Team Psykskallar hoodie", "Changes the hoodie.", "", "", 8, 7 },
		{ "Awesome suit", "Changes the hoodie, the jeans and the sleeves.", "", "", 9, 8 },
		{ "Sick Simon suit", "Changes the face, the hoodie, the jeans and the sleeves.", "", "", 10, 9 },
		{ "AoM Twitcher suit", "Changes the face, the hoodie, the jeans and the sleeves.", "", "", 11, 10 },
		{ "Custom hoodie", "Your own picture: custom_hoodie.tga", c_customHoodie, FindProblem(c_customHoodie), CustomNumber, 11 },
		{ "Striped hoodie", "Changes the hoodie and the sleeves. From the farm cutscene.", c_stripedHoodie, FindProblem(c_stripedHoodie), CustomNumber, -1 },
	};

	AddOwnOutfits();
}

static bool IsLocked(const Outfit_t &outfit)
{
	return outfit.unlock >= 0 && !(gUnlocked & (1 << outfit.unlock));
}

static bool IsWorn(const Outfit_t &outfit)
{
	if (Worn() != outfit.number)
		return false;

	return outfit.file.empty() || !_stricmp(G::Engine.pfnGetCvarString(const_cast<char *>("sv_custom_hoodie")), outfit.file.c_str());
}

// The game does not change any clothes before something has been unlocked.
static void EnableOutfits()
{
	if (Worn())
		Client<int>(0x18CA1C) = 1;
}

static void Wear(int number, const std::string &file = "")
{
	Worn() = number;
	gIsNewOutfit = true;
	EnableOutfits();

	// The face, the hoodie, the jeans and the sleeves are loaded again.
	for (uintptr_t is_loaded : { 0x4D26C5, 0x4D26C6, 0x4D26D1, 0x4D26D2 })
		Client<bool>(is_loaded) = false;

	Ui::Run("setclothes " + std::to_string(number) + (file.empty() ? "" : " \"" + file + "\""));
}

// State

static int RowCount()
{
	return static_cast<int>(gOutfits.size());
}

static void SetRow(int row)
{
	const int count = RowCount() + BUTTON_COUNT;

	gRow = (row + count) % count;
	if (gRow < RowCount())
		gScroll = Ui::ScrollTo(gRow, gScroll, VisibleRows);
}

static void Open(int unlocked)
{
	gUnlocked = unlocked;
	MakeList();

	// Start at what Simon wears.
	gScroll = 0;
	gScroller.Reset();
	gScroller.x = U::Gfx::Width() - PanelRight - PanelWidth + Pad;
	SetRow(0);
	for (int i = 0; i < RowCount(); i++)
	{
		if (IsWorn(gOutfits[i]))
			SetRow(i);
	}

	Ui::OnOpen();
	Ui::Pointer.x = U::Gfx::Width() - PanelRight - PanelWidth / 2.0f;
	Ui::Pointer.y = ListY + (gRow - gScroll + 0.5f) * RowHeight;

	gIsOpen = true;
}

static void Close()
{
	gIsOpen = false;

	// The game holds the player and the camera until it gets this.
	Ui::PlaySound("inventory/inventory_close.wav");
	Ui::Run("closeclothes");
}

void Outfits::Reset()
{
	gIsOpen = false;
}

bool Outfits::IsOpen()
{
	return gIsOpen && !P::gameui->IsGameUIActive();
}

static void Use()
{
	const int button = gRow - RowCount();

	if (button == BUTTON_CLOSE)
	{
		Close();
		return;
	}

	if (button == BUTTON_DEFAULT)
		Wear(0);
	else
	{
		auto &&outfit = gOutfits[gRow];
		if (IsLocked(outfit) || !outfit.problem.empty())
			return;

		Wear(outfit.number, outfit.file);
	}

	Ui::PlaySound("inventory/inventory_click.wav");
}

// The game fills its own menu first, as other parts of it look there. Then it is
// hidden again before anybody has seen it.
static int hkClothes(const char *name, int size, void *data)
{
	const int result = orgClothes(name, size, data);
	EnableOutfits();

	constexpr uintptr_t UpdateCursor = 0xAAAD0;
	constexpr int Slot_SetVisible = 0x24 / 4, Slot_IsVisible = 0x28 / 4;

	auto viewport = Client<BYTE *>(0x1B2600);
	auto menu = viewport ? *reinterpret_cast<BYTE **>(viewport + 0x148C) : nullptr;
	if (!menu || !U::Gfx::IsReady())
		return result;

	auto table = *reinterpret_cast<void ***>(menu);
	if (!reinterpret_cast<bool(__thiscall *)(void *)>(table[Slot_IsVisible])(menu))
		return result;

	reinterpret_cast<void(__thiscall *)(void *, bool)>(table[Slot_SetVisible])(menu, false);
	reinterpret_cast<void(__thiscall *)(void *)>(&Client<BYTE>(UpdateCursor))(viewport);

	Open(*reinterpret_cast<int *>(menu + 0xF4));
	return result;
}

void Outfits::Install()
{
	U::Memory::Splice(&Client<BYTE>(0x1FED0), hkClothes, &orgClothes, false);

	// Only if the client is the one these places are from
	const auto load_sleeves = &Client<BYTE>(0x64D60);
	constexpr BYTE Expected[] = { 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x04, 0x01, 0x00, 0x00, 0xA1 };
	if (!memcmp(load_sleeves, Expected, sizeof(Expected)))
		U::Memory::Splice(load_sleeves, hkLoadSleeves, &orgLoadSleeves, false);
}

void Outfits::Remove()
{
	if (orgClothes)
		U::Memory::Unsplice(orgClothes);

	if (orgLoadSleeves)
		U::Memory::Unsplice(orgLoadSleeves);

	orgClothes = nullptr;
	orgLoadSleeves = nullptr;
}

// Input

bool Outfits::ProcessInput(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	if (!IsOpen())
		return false;

	if (const auto handled = Ui::ProcessMouse(hwnd, msg, lParam))
		return handled == Ui::SWALLOW;

	switch (msg)
	{
	case WM_MOUSEWHEEL:
		gScroller.OnWheel(wParam, RowCount(), gRow, gScroll);
		return true;

	case WM_CHAR:
		return true;

	case WM_KEYDOWN:
		// The console and the function keys keep working.
		if (wParam == VK_OEM_3 || (wParam >= VK_F1 && wParam <= VK_F12))
			return false;

		switch (wParam)
		{
		case VK_UP: SetRow(gRow >= RowCount() ? RowCount() - 1 : gRow - 1); break;
		case VK_DOWN: SetRow(gRow >= RowCount() ? 0 : gRow + 1); break;
		case VK_LEFT: if (gRow >= RowCount()) SetRow(RowCount() + BUTTON_DEFAULT); break;
		case VK_RIGHT: if (gRow >= RowCount()) SetRow(RowCount() + BUTTON_CLOSE); break;
		case VK_PRIOR: SetRow(max(min(gRow, RowCount()) - VisibleRows, 0)); break;
		case VK_NEXT: SetRow(min(gRow + VisibleRows, RowCount() - 1)); break;
		case VK_HOME: SetRow(0); break;
		case VK_END: SetRow(RowCount() - 1); break;

		case VK_TAB: SetRow(gRow >= RowCount() ? 0 : RowCount()); break;

		case VK_RETURN:
		case VK_SPACE:
			if (!(lParam & (1 << 30)))
				Use();
			break;

		case VK_ESCAPE: Close(); break;
		}
		return true;
	}

	return false;
}

// Drawing

static void DrawCentered(float x, float y, float w, const char *text, int size, const Color &c, bool is_smeared)
{
	x += (w - U::Gfx::TextWidth(text, size)) / 2.0f;

	if (is_smeared)
		U::Gfx::SmearText(x, y, text, size, c);
	else
		U::Gfx::Text(x, y, text, size, c);
}

static void DrawHighlight(float x, float y, float w, float h)
{
	U::Gfx::Fade(x, y, w, h, Color(120, 6, 4), 0.5f);
	U::Gfx::Rect(x, y, 2.0f, h, U::Gfx::Red, 1.0f);
}

static void DrawRow(const Outfit_t &outfit, float x, float y, bool is_selected)
{
	const Color Selected(236, 34, 26);

	const bool is_locked = IsLocked(outfit), is_usable = !is_locked && outfit.problem.empty();
	const char *label = is_locked ? "Locked" : outfit.name.c_str();

	if (is_selected)
	{
		DrawHighlight(x + 1.0f, y, ListWidth - 2.0f, RowHeight);
		U::Gfx::SmearText(x + 14.0f, y + 5.0f, label, RowSize, is_usable ? Selected : U::Gfx::Dim);
	}
	else
		U::Gfx::Text(x + 14.0f, y + 5.0f, label, RowSize, is_usable ? U::Gfx::Normal : Color(96, 94, 90));

	if (!is_usable)
		return;

	constexpr float Box = 13.0f;

	const bool is_worn = IsWorn(outfit);
	const float box_x = x + ListWidth - 14.0f - Box, box_y = y + (RowHeight - Box) / 2.0f;

	U::Gfx::Rect(box_x, box_y, Box, Box, Color(0, 0, 0), 0.7f);
	U::Gfx::Outline(box_x, box_y, Box, Box, Color(150, 146, 138), is_worn ? 0.8f : 0.45f);

	if (is_worn)
	{
		U::Gfx::Rect(box_x + 3.0f, box_y + 3.0f, Box - 6.0f, Box - 6.0f, U::Gfx::Red, 1.0f);
		U::Gfx::Text(box_x - 8.0f - U::Gfx::TextWidth("Worn", TextSize), y + 6.0f, "Worn", TextSize, U::Gfx::White);
	}
}

static void DrawButton(const char *label, float x, bool is_selected)
{
	U::Gfx::Slot(x, ButtonY, ButtonWidth, ButtonHeight);

	if (is_selected)
	{
		DrawHighlight(x + 1.0f, ButtonY + 1.0f, ButtonWidth - 2.0f, ButtonHeight - 2.0f);
		U::Gfx::Outline(x, ButtonY, ButtonWidth, ButtonHeight, U::Gfx::Red, 0.8f);
	}

	DrawCentered(x, ButtonY + 9.0f, ButtonWidth, label, RowSize, is_selected ? Color(255, 255, 255) : U::Gfx::Normal, is_selected);
}

static std::string HelpText()
{
	if (gRow == RowCount() + BUTTON_DEFAULT)
		return "Back to the clothes Simon has on from the start.";
	if (gRow == RowCount() + BUTTON_CLOSE)
		return "Keeps what Simon is wearing now.";

	auto &&outfit = gOutfits[gRow];
	if (IsLocked(outfit))
		return "You have not unlocked this outfit yet.";
	return outfit.problem.empty() ? outfit.help : outfit.problem;
}

void Outfits::Draw()
{
	static Ui::Fade s_fade;

	// The camera is back at once when it closes, so the list may not stay longer.
	const float opacity = s_fade.Update(IsOpen(), 0.03f);
	if (opacity <= 0.0f || gOutfits.empty())
		return;

	U::Gfx::SetOpacity(opacity);

	const float panel_x = U::Gfx::Width() - PanelRight - PanelWidth;
	const float list_x = panel_x + Pad;
	const float button_x[BUTTON_COUNT] = { list_x, list_x + ButtonWidth + ButtonGap };

	// The mouse first, as it can change what is selected.
	auto point_at = [](int row, float x, float y, float w, float h)
	{
		if (!Ui::Pointer.IsOver(x, y, w, h) || !IsOpen())
			return;

		if (Ui::Pointer.moved || Ui::Pointer.clicked)
			gRow = row;
		if (Ui::Pointer.clicked)
			Use();
	};

	gScroller.x = list_x;
	const bool is_dragging = gScroller.Drag(IsOpen(), RowCount(), gRow, gScroll);

	const int last = min(gScroll + VisibleRows, RowCount());
	for (int i = gScroll; i < last && !is_dragging; i++)
		point_at(i, list_x, ListY + 4.0f + (i - gScroll) * RowHeight, ListWidth, RowHeight);
	for (int i = 0; i < BUTTON_COUNT && !is_dragging; i++)
		point_at(RowCount() + i, button_x[i], ButtonY, ButtonWidth, ButtonHeight);

	if (IsOpen())
		Ui::Pointer.clicked = Ui::Pointer.moved = false;

	// Simon stands on the left, so only the right side gets dark.
	const float dark = PanelWidth + PanelRight + 260.0f;
	U::Gfx::FadeIn(U::Gfx::Width() - dark, 0.0f, dark, U::Gfx::Height, Color(0, 0, 0), 0.72f);

	DrawCentered(panel_x, TitleY, PanelWidth, "OUTFITS", TitleSize, U::Gfx::White, true);

	U::Gfx::Panel(panel_x, PanelY, PanelWidth, PanelHeight);
	U::Gfx::SmearText(list_x + 2.0f, PanelY + 13.0f, "WARDROBE", HeadingSize, U::Gfx::White);

	const auto open = std::count_if(gOutfits.begin(), gOutfits.end(), [](auto &&outfit) { return !IsLocked(outfit); });
	const std::string counter = std::to_string(open) + " of " + std::to_string(RowCount()) + " unlocked";
	U::Gfx::Text(panel_x + PanelWidth - Pad - U::Gfx::TextWidth(counter.c_str(), HintSize), PanelY + 26.0f, counter.c_str(), HintSize, U::Gfx::Dim);

	U::Gfx::Slot(list_x, ListY, ListWidth, ListHeight);
	for (int i = gScroll; i < last; i++)
		DrawRow(gOutfits[i], list_x, ListY + 4.0f + (i - gScroll) * RowHeight, i == gRow);

	gScroller.Draw(RowCount(), gScroll, Color(236, 34, 26));

	U::Gfx::SmearText(list_x + 1.0f, HelpY, "DESCRIPTION", LabelSize, U::Gfx::White);
	U::Gfx::Slot(list_x, HelpY + 18.0f, ListWidth, 38.0f);
	U::Gfx::Text(list_x + 12.0f, HelpY + 29.0f, HelpText().c_str(), TextSize, U::Gfx::Normal);

	DrawButton("Default clothes", button_x[BUTTON_DEFAULT], gRow == RowCount() + BUTTON_DEFAULT);
	DrawButton("Close", button_x[BUTTON_CLOSE], gRow == RowCount() + BUTTON_CLOSE);

	U::Gfx::HintBar(panel_x, HintY, PanelWidth, 26.0f);
	DrawCentered(panel_x, HintY + 6.0f, PanelWidth, "Arrows and Enter to change    Tab for the buttons    Esc to close", HintSize, U::Gfx::White, false);

	if (IsOpen())
		U::Gfx::Cursor(Ui::Pointer.x, Ui::Pointer.y);

	U::Gfx::SetOpacity(1.0f);
}

//
// Pickaxe
//
static constexpr char c_stock[] = "models/weapons/sledgehammer/v_e3cc3_pickaxe.mdl";
static constexpr char c_simon[] = "models/weapons/sledgehammer/v_e3cc3_pickaxe_simon.mdl";

bool Outfits::IsSameViewModel(const char *given, const char *drawn)
{
	return !strcmp(given, drawn) || (!_stricmp(given, c_stock) && !_stricmp(drawn, c_simon));
}

void Outfits::DressViewModel()
{
	auto hands = G::Engine.GetViewModel();
	if (!hands || !hands->model || _stricmp(hands->model->name, c_stock))
		return;

	// Where the arms are not Simon's
	const char *level = G::Engine.pfnGetLevelName();
	if (!level || !_strnicmp(level, "maps/c_doc_", 11) || !_strnicmp(level, "maps/c_outofit", 14))
		return;

	// The engine keeps its models in one place, so the pointer stays good.
	static model_s *s_simon;
	static bool s_isLooked;
	if (!s_isLooked)
	{
		s_isLooked = true;
		auto &studio = Client<engine_studio_api_t>(0x5457B0); // The client's copy
		if (U::File::FileExists(c_simon))
			s_simon = studio.Mod_ForName(c_simon, 0);
	}

	if (s_simon)
		hands->model = s_simon;
}
