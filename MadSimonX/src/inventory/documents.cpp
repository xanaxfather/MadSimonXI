#include "inventory_internal.hpp"
#include "inventory.hpp"

#include "common/comfort.hpp"
#include "common/settings.hpp"

#include <algorithm>
#include <map>

//
// The screen of the documents: typing searches their words, Tab or a button sorts
// them by title, and the ones found since the screen was last open say "NEW". The
// rows of the game are only moved and hidden, and put back when the screen closes.
//

using namespace Inventory;

constexpr int Documents = 16;
constexpr int RowHeight = 30;
constexpr int TextSize = 14;
constexpr size_t MaxQuery = 24;
constexpr unsigned Dim = 0x807D78; // The game's grey for words that only explain
constexpr int LabelsAbove = 64; // Over the notebook, on the dark background

// Members of the screen, arrays from document 1 on
constexpr uintptr_t ScreenButtons = 0x100, ScreenPanel = 0x148, ScreenNotes = 0x2A8;
constexpr uintptr_t ScreenDigits[] = { 0x154, 0x198, 0x1DC, 0x220 };

// A note of the HUD: the start of its fifth line is known from the code.
constexpr uintptr_t NoteSize = 0x1A0, NoteLabelFromLine = 0x100 + 0x30 + 0x40 - 0x80; // szText3, from szLine[4]

constexpr int SetPos = 0, GetPos = 1, SetSize = 2, GetSize = 3, SetVisible = 9, IsVisible = 10;

static BYTE *gClient;
static bool gNotesKnown;
static cvar_t *gOrder;

static bool gNew[Documents + 1];
static std::string gQuery;
static bool gIsOpen;
static void *gSearchKey, *gSearch, *gSortKey, *gSort, *gSortText, *gNewLabels[Documents + 1];

namespace
{
	struct Row_t
	{
		int y = 0;
		bool digits[4] = {};
	};
}

static Row_t gRows[Documents + 1]; // As the game had them

template <typename Result_t = void, typename... Args_t>
static Result_t CallPanel(void *panel, int index, Args_t... args)
{
	return (*static_cast<Result_t(__thiscall ***)(void *, Args_t...)>(panel))[index](panel, args...);
}

static void *Screen()
{
	auto viewport = gClient ? *reinterpret_cast<void **>(gClient + 0x1B2600) : nullptr;
	return viewport ? Member<void *>(viewport, 0x1480) : nullptr;
}

static void *&Part(void *screen, uintptr_t member, int i)
{
	return (&Member<void *>(screen, member))[i];
}

// szLine[4] of note 0, read each time: B133 moves the notes.
static const char *Line(int i, uintptr_t from = 0)
{
	const auto notes = *reinterpret_cast<uintptr_t *>(gClient + 0x2B019) - reinterpret_cast<uintptr_t>(gClient);
	if (notes != 0x18B05C && notes != 0x18B05C - NoteSize)
		return "";
	return reinterpret_cast<const char *>(gClient + notes + i * NoteSize + from);
}

static bool IsThere(int i)
{
	return gNotesKnown && strlen(Line(i)) > 1;
}

static bool IsOn()
{
	return gNotesKnown && Comfort::IsOn(Comfort::DOCUMENT_TOOLS);
}

// The text of a document is in a file, its first line is the title.
namespace
{
	struct Text_t
	{
		std::string title, words; // Words in small letters
	};
}

static std::string Lower(std::string text)
{
	std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
	return text;
}

static const Text_t &TextOf(int i)
{
	static std::map<std::string, Text_t> s_texts;

	const std::string file = Line(i);
	const std::string label = Line(i, NoteLabelFromLine);

	auto [it, is_new] = s_texts.try_emplace(file + "|" + label);
	if (!is_new)
		return it->second;

	auto &text = it->second;
	int size = 0;
	if (auto bytes = G::Engine.COM_LoadFile(const_cast<char *>(("notes/" + file).c_str()), 5, &size))
	{
		const std::string all(reinterpret_cast<const char *>(bytes), max(size, 0));
		G::Engine.COM_FreeFile(bytes);

		text.title = all.substr(0, all.find_first_of("\r\n"));
		text.words = Lower(all);
	}

	// Codes have no file: the game calls them "nerds".
	if (text.title.empty())
	{
		auto name = label.substr(label.find_last_of("/\\") + 1);
		name = name.substr(0, name.find('.'));
		text.title = file == "nerds" || name == "nerds" || name.empty() ? "Code" : name;
		text.words = Lower(text.title);
	}

	return text;
}

// Not yet read: the game shows a blank page, and searching must not give it away.
static bool IsHidden(void *screen, int i)
{
	return (&Member<int>(screen, 0xBC))[i] != 0;
}

static std::vector<int> Order(void *screen)
{
	std::vector<int> order;
	const auto query = Lower(gQuery);

	for (int i = 1; i <= Documents; i++)
	{
		if (IsThere(i) && (query.empty() || !IsHidden(screen, i) && TextOf(i).words.find(query) != std::string::npos))
			order.push_back(i);
	}

	const auto title = [screen](int i) { return IsHidden(screen, i) ? std::string("~") : Lower(TextOf(i).title); };
	if (gOrder && gOrder->value != 0.0f)
		std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return title(a) < title(b); });

	return order;
}

static void ShowRow(void *screen, int i, int y, bool is_shown)
{
	auto note = Part(screen, ScreenNotes, i);
	auto button = Part(screen, ScreenButtons, i);
	if (!note || !button)
		return;

	int x, old_y;
	CallPanel(note, GetPos, &x, &old_y);
	CallPanel(note, SetPos, x, y);
	CallPanel(note, SetVisible, is_shown);

	CallPanel(button, GetPos, &x, &old_y);
	CallPanel(button, SetPos, x, y);
	CallPanel(button, SetVisible, is_shown);

	for (int d = 0; d < 4; d++)
	{
		if (auto digit = Part(screen, ScreenDigits[d], i))
		{
			CallPanel(digit, GetPos, &x, &old_y);
			CallPanel(digit, SetPos, x, y);
			CallPanel(digit, SetVisible, is_shown && gRows[i].digits[d]);
		}
	}
}

static void Layout(void *screen)
{
	auto panel = Member<void *>(screen, ScreenPanel);
	if (!panel || !gIsOpen)
		return;

	if (!gSearch)
	{
		gSearchKey = MakeTextLabel(panel);
		gSearch = MakeTextLabel(panel);
		gSortKey = MakeTextLabel(panel);
		gSortText = MakeTextLabel(panel);
		gSort = MakeScreenButton(panel, 120, 22, 60);
		for (int i = 1; i <= Documents; i++)
			gNewLabels[i] = MakeTextLabel(panel);
	}

	const auto order = Order(screen);
	const int top = gRows[1].y, left = 230;

	for (int i = 1; i <= Documents; i++)
	{
		const auto at = std::find(order.begin(), order.end(), i);
		const int place = static_cast<int>(at - order.begin());
		const bool is_shown = at != order.end();

		ShowRow(screen, i, is_shown ? top + place * RowHeight : gRows[i].y, is_shown);

		// A drop of blood in the margin
		if (gNewLabels[i] && is_shown && gNew[i])
			ShowDrop(gNewLabels[i], left + 30, top + place * RowHeight + RowHeight / 2);
		else if (gNewLabels[i])
			CallPanel(gNewLabels[i], SetVisible, false);
	}

	// Center the whole toolbar on the notebook, independent of the text
	// margin. Measure the actual VGUI images, including their faded edges.
	if (!gSearchKey || !gSearch || !gSortKey || !gSortText)
		return;
	const int y = top - LabelsAbove;
	int width, unused;
	CallPanel(panel, GetSize, &width, &unused);
	auto measure = [&](void *label, const std::string &text, unsigned ink) {
		ShowTextLabel(label, text, TextSize, 0, y, false, ink);
		int w;
		CallPanel(label, GetSize, &w, &unused);
		return w;
	};
	constexpr int gap = 6, groups = 32, paper = 480;
	const int search = measure(gSearchKey, "SEARCH", Dim);
	const int tab = measure(gSortKey, "TAB", Dim);
	const int sort = measure(gSortText, gOrder && gOrder->value ? "A - Z" : "FOUND FIRST", 0);
	const int fixed = search + tab + sort + groups + gap * 2;
	auto query = gQuery.empty() ? "TYPE A WORD" : gQuery + "_";
	int value = measure(gSearch, query, gQuery.empty() ? Dim : 0);
	while (fixed + value > paper && query.size() > 4)
	{
		query = "..." + query.substr(4);
		value = measure(gSearch, query, 0);
	}

	int x = (width - fixed - value) / 2;
	CallPanel(gSearchKey, SetPos, x, y);
	x += search + gap;
	CallPanel(gSearch, SetPos, x, y);
	x += value + groups;
	CallPanel(gSortKey, SetPos, x, y);
	CallPanel(gSortText, SetPos, x + tab + gap, y);
	if (gSort)
	{
		CallPanel(gSort, SetPos, x, y - 4);
		CallPanel(gSort, SetSize, tab + gap + sort, 22);
		CallPanel(gSort, SetVisible, true);
	}
}

static void Restore(void *screen)
{
	for (int i = 1; i <= Documents; i++)
	{
		ShowRow(screen, i, gRows[i].y, IsThere(i));
		if (auto button = Part(screen, ScreenButtons, i))
			CallPanel(button, SetVisible, true); // The game never hides them
		if (gNewLabels[i])
			CallPanel(gNewLabels[i], SetVisible, false);
	}

	for (auto label : { gSearchKey, gSearch, gSortKey, gSortText, gSort })
		if (label)
			CallPanel(label, SetVisible, false);
}

static void(__fastcall *orgSetVisible)(void *, int, bool);

static void __fastcall hkSetVisible(void *screen, int, bool is_visible)
{
	const bool was_open = gIsOpen;

	if (was_open && !is_visible)
	{
		Restore(screen);
		gIsOpen = false;
		gQuery.clear();

		// Seen now
		for (int i = 1; i <= Documents; i++)
			gNew[i] = false;
	}

	orgSetVisible(screen, 0, is_visible);

	if (is_visible && !was_open && IsOn())
	{
		// Where the game put everything, and which codes have digits
		for (int i = 1; i <= Documents; i++)
		{
			int x;
			if (auto note = Part(screen, ScreenNotes, i))
				CallPanel(note, GetPos, &x, &gRows[i].y);
			for (int d = 0; d < 4; d++)
			{
				auto digit = Part(screen, ScreenDigits[d], i);
				gRows[i].digits[d] = digit && CallPanel<bool>(digit, IsVisible);
			}
		}

		gIsOpen = true;
		gQuery.clear();
		Layout(screen);
	}
}

void Inventory::ToggleDocumentOrder()
{
	if (!gOrder || !gIsOpen)
		return;

	G::Engine.Cvar_SetValue(const_cast<char *>("smn_documents_sort"), gOrder->value != 0.0f ? 0.0f : 1.0f);
	G::Engine.pfnPlaySoundByName(const_cast<char *>("inventory/inventory_toggle.wav"), 1.0f);
	Layout(Screen());
}

bool Inventory::DocumentsInput(UINT msg, WPARAM wParam)
{
	auto screen = gIsOpen ? Screen() : nullptr;
	if (!screen || !CallPanel<bool>(screen, IsVisible))
		return false;

	if (msg == WM_KEYDOWN && wParam == VK_TAB)
	{
		ToggleDocumentOrder();
		return true;
	}

	if (msg == WM_KEYDOWN && wParam == VK_ESCAPE)
	{
		if (!gQuery.empty())
		{
			gQuery.clear();
			Layout(screen);
			return true;
		}

		if (!Comfort::IsOn(Comfort::ESC_CLOSES))
			return false;

		reinterpret_cast<void(__thiscall *)(void *, int)>(gClient + 0x2AFB0)(screen, 20); // The close button
		return true;
	}

	if (msg != WM_CHAR)
		return false;

	if (wParam == VK_BACK)
	{
		if (!gQuery.empty())
			gQuery.pop_back();
	}
	else if (wParam >= 32 && wParam < 127 && wParam != '`' && wParam != '~' && gQuery.size() < MaxQuery)
	{
		if (gQuery.empty() && wParam == ' ')
			return true;
		gQuery += static_cast<char>(toupper(static_cast<int>(wParam)));
	}
	else
		return wParam == VK_TAB || wParam == VK_ESCAPE;

	Layout(screen);
	return true;
}

static int(__cdecl *orgAddNote)(const char *, int, void *);

static int __cdecl hkAddNote(const char *name, int size, void *buffer)
{
	auto bytes = static_cast<const BYTE *>(buffer);
	if (bytes && size > 0 && bytes[0] >= 1 && bytes[0] <= Documents && !Comfort::IsQuiet())
		gNew[bytes[0]] = true;

	return orgAddNote(name, size, buffer);
}

bool Inventory::InstallDocuments()
{
	const Fixes::Module client(M::GetClient());
	gClient = client.At<BYTE>(0);
	gOrder = Settings::Register("smn_documents_sort", "0");

	static constexpr BYTE c_visible[] = { 0x55, 0x8B, 0xEC, 0x51, 0x80, 0x7D, 0x08, 0x00 };
	static constexpr BYTE c_signal[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x44 };
	static constexpr BYTE c_message[] = { 0x55, 0x8B, 0xEC, 0xFF, 0x75, 0x10, 0xFF, 0x75, 0x0C };

	// The notes of the HUD, where the game has them or where B133 moved them
	const auto notes = *client.At<uintptr_t>(0x2B019) - reinterpret_cast<uintptr_t>(gClient);
	const bool is_known = notes == 0x18B05C || notes == 0x18B05C - NoteSize;

	if (!is_known || memcmp(client.At(0x2B140), c_visible, sizeof(c_visible)) || memcmp(client.At(0x2AFB0), c_signal, sizeof(c_signal))
		|| memcmp(client.At(0x6E440), c_message, sizeof(c_message)))
		return false;

	gNotesKnown = true;
	return client.Hook(0x2B140, hkSetVisible, &orgSetVisible) && client.Hook(0x6E440, hkAddNote, &orgAddNote);
}
