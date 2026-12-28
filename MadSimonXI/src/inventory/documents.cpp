#include "inventory_internal.hpp"
#include "inventory.hpp"

#include "common/comfort.hpp"
#include "common/settings.hpp"
#include "utils/ent_utils.hpp"
#include "utils/text_utils.hpp"

#include <algorithm>
#include <map>
#include <vector>

//
// The screen of the documents: typing searches their words, Tab or a button sorts
// them by title, and the ones found since the screen was last open say "NEW". The
// rows of the game are only moved and hidden, and put back when the screen closes.
//

using namespace Inventory;
using Fixes::Virtual;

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
		text.words = U::Text::Lower(all);
	}

	// Codes have no file: the game calls them "nerds".
	if (text.title.empty())
	{
		auto name = label.substr(label.find_last_of("/\\") + 1);
		name = name.substr(0, name.find('.'));
		text.title = file == "nerds" || name == "nerds" || name.empty() ? "Code" : name;
		text.words = U::Text::Lower(text.title);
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
	const auto query = U::Text::Lower(gQuery);

	for (int i = 1; i <= Documents; i++)
	{
		if (IsThere(i) && (query.empty() || !IsHidden(screen, i) && TextOf(i).words.find(query) != std::string::npos))
			order.push_back(i);
	}

	const auto title = [screen](int i) { return IsHidden(screen, i) ? std::string("~") : U::Text::Lower(TextOf(i).title); };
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
	Virtual(note, GetPos, &x, &old_y);
	Virtual(note, SetPos, x, y);
	Virtual(note, SetVisible, is_shown);

	Virtual(button, GetPos, &x, &old_y);
	Virtual(button, SetPos, x, y);
	Virtual(button, SetVisible, is_shown);

	for (int d = 0; d < 4; d++)
	{
		if (auto digit = Part(screen, ScreenDigits[d], i))
		{
			Virtual(digit, GetPos, &x, &old_y);
			Virtual(digit, SetPos, x, y);
			Virtual(digit, SetVisible, is_shown && gRows[i].digits[d]);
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
			Virtual(gNewLabels[i], SetVisible, false);
	}

	// Center the whole toolbar on the notebook, independent of the text
	// margin. Measure the actual VGUI images, including their faded edges.
	if (!gSearchKey || !gSearch || !gSortKey || !gSortText)
		return;
	const int y = top - LabelsAbove;
	int width, unused;
	Virtual(panel, GetSize, &width, &unused);
	auto measure = [&](void *label, const std::string &text, unsigned ink) {
		ShowTextLabel(label, text, TextSize, 0, y, false, ink);
		int w;
		Virtual(label, GetSize, &w, &unused);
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
	Virtual(gSearchKey, SetPos, x, y);
	x += search + gap;
	Virtual(gSearch, SetPos, x, y);
	x += value + groups;
	Virtual(gSortKey, SetPos, x, y);
	Virtual(gSortText, SetPos, x + tab + gap, y);
	if (gSort)
	{
		Virtual(gSort, SetPos, x, y - 4);
		Virtual(gSort, SetSize, tab + gap + sort, 22);
		Virtual(gSort, SetVisible, true);
	}
}

static void Restore(void *screen)
{
	for (int i = 1; i <= Documents; i++)
	{
		ShowRow(screen, i, gRows[i].y, IsThere(i));
		if (auto button = Part(screen, ScreenButtons, i))
			Virtual(button, SetVisible, true); // The game never hides them
		if (gNewLabels[i])
			Virtual(gNewLabels[i], SetVisible, false);
	}

	for (auto label : { gSearchKey, gSearch, gSortKey, gSortText, gSort })
		if (label)
			Virtual(label, SetVisible, false);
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
				Virtual(note, GetPos, &x, &gRows[i].y);
			for (int d = 0; d < 4; d++)
			{
				auto digit = Part(screen, ScreenDigits[d], i);
				gRows[i].digits[d] = digit && Virtual<bool>(digit, IsVisible);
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
	if (!screen || !Virtual<bool>(screen, IsVisible))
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

//
// B103: a door code that Simon has learned is a document of the name "nerds". With each new map
// and each loaded game the server sends all documents again, but the codes as normal ones and
// without the number, so the journal showed an empty page. The number is kept behind the end
// of the name now, where the game saves it along and doesn't look.
//

constexpr uintptr_t PlayerNotes = 0x6C8, PlayerNoteSize = 0x120; // note1 of document 0, 16 letters
constexpr size_t CodeAt = 6;
static const char c_code[] = "nerds";

static char *SavedNote(int i)
{
	const auto simon = U::Ent::Get(1);
	return simon && simon->pvPrivateData && (*P::gGlobals)->maxClients == 1 ? static_cast<char *>(simon->pvPrivateData) + PlayerNotes + i * PlayerNoteSize : nullptr;
}

// Each time a code is shown, the game moves the numbers to the right, from where they are.
static void PutDigitsBack(void *screen, int i)
{
	static void *s_screen;
	static int s_x[Documents + 1];

	const auto first = Part(screen, ScreenDigits[0], i);
	if (!first)
		return;

	int x, y;
	Virtual(first, GetPos, &x, &y);
	if (s_screen != screen)
	{
		s_screen = screen;
		std::fill(std::begin(s_x), std::end(s_x), -1);
	}
	if (s_x[i] < 0)
		s_x[i] = x;
	Virtual(first, SetPos, s_x[i], y);

	// They may be from another saved game. The game shows them again for a code that it knows.
	for (const auto digits : ScreenDigits)
		if (const auto digit = Part(screen, digits, i))
			Virtual(digit, SetVisible, false);
}

static int __cdecl hkAddNote(const char *name, int size, void *buffer)
{
	// The number of the document, whether it is hidden, the code (2 bytes), where it is from, the texts
	constexpr int TextAt = 5;

	auto bytes = static_cast<const BYTE *>(buffer);
	if (!bytes || size <= TextAt || bytes[0] < 1 || bytes[0] > Documents)
		return orgAddNote(name, size, buffer);

	const int i = bytes[0];
	const bool is_code = size > TextAt + static_cast<int>(sizeof(c_code)) && !memcmp(bytes + TextAt, c_code, sizeof(c_code));
	bool is_again = false;
	std::vector<BYTE> whole;

	if (const auto saved = is_code ? SavedNote(i) : nullptr; saved && !memcmp(saved, c_code, sizeof(c_code)))
	{
		short code;
		memcpy(&code, bytes + 2, sizeof(code));
		if (code > 0 && bytes[4])
			sprintf_s(saved + CodeAt, 16 - CodeAt, "#%d%d", bytes[4] % 10, code);
		else if (!bytes[1])
		{
			// Without a number, from a game that was saved before this fix, there is only its place.
			is_again = true;
			const int kept = saved[CodeAt] == '#' ? atoi(saved + CodeAt + 2) : 0;
			code = static_cast<short>(kept > 0 && kept < 10000 ? kept : 0);
			whole.assign(bytes, bytes + size);
			whole[1] = 1;
			memcpy(&whole[2], &code, sizeof(code));
			whole[4] = code ? static_cast<BYTE>(saved[CodeAt + 1] - '0') : 0;
			buffer = whole.data();
		}
	}

	if (const auto screen = Screen())
		PutDigitsBack(screen, i);
	if (!is_again && !Comfort::IsQuiet())
		gNew[i] = true;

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
