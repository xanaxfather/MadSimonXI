#include "comfort.hpp"

#include "common/settings.hpp"
#include "fixes/patch.hpp"
#include "inventory/inventory.hpp"
#include "utils/gfx.hpp"

#include <algorithm>
#include <deque>
#include <string>

using Fixes::Member;

static const struct
{
	const char *name, *value;
} c_options[Comfort::OPTION_COUNT] = {
	{ "smn_stack_sizes", "1" },
	{ "smn_ammo_counts", "1" },
	{ "smn_healing_gauge", "1" },
	{ "smn_page_dots", "1" },
	{ "smn_pickup_notes", "1" },
	{ "smn_hold_to_drop", "0" },
	{ "smn_esc_closes", "1" },
	{ "smn_document_tools", "1" },
	{ "smn_quick_heal_key", "72" }, // H
	{ "smn_save_reminder", "15" },
	{ "smn_save_hint_style", "1" },
	{ "smn_locked_doors", "1" },
	{ "smn_pause_reading", "1" },
	{ "smn_combine_hints", "1" },
	{ "smn_footsteps", "1" },
	{ "smn_step_reflections", "1" },
	{ "smn_weapon_obstruction", "1" },
	{ "smn_magazine_drops", "1" },
};

static cvar_t *gOptions[Comfort::OPTION_COUNT];

static BYTE *gClient;

bool Comfort::IsOn(Option option)
{
	return gOptions[option] && gOptions[option]->value != 0.0f;
}

float Comfort::Value(Option option)
{
	return gOptions[option] ? gOptions[option]->value : 0.0f;
}

void Comfort::Register()
{
	for (int i = 0; i < OPTION_COUNT; i++)
		gOptions[i] = Settings::Register(c_options[i].name, c_options[i].value);
}

static void *Viewport()
{
	return gClient ? *reinterpret_cast<void **>(gClient + 0x1B2600) : nullptr;
}

static const char *ReadText(const char *key, const char *script)
{
	auto value = reinterpret_cast<char *(__thiscall *)(void *, const char *, const char *)>(gClient + 0x6EE90)(gClient + 0x18A0C0, key, script);
	return value ? value : "";
}

//
// Esc on the screens that only a click of their own button closes. Each one is
// closed by the signal of that button, so the game cleans up as it always does.
//

namespace
{
	struct Screen_t
	{
		uintptr_t member;   // In the viewport
		uintptr_t function; // ActionSignal
		int signal;         // Of the button that closes it
		BYTE start[9];      // Of the function, to know that it is the one
	};
}

static const Screen_t c_screens[] = {
	{ 0x1438, 0x46230, 1, { 0x55, 0x8B, 0xEC, 0x8B, 0x45, 0x08, 0x83, 0xF8, 0x0A } }, // Keypad
	{ 0x1460, 0x308B0, 5, { 0x55, 0x8B, 0xEC, 0x8B, 0x45, 0x08, 0x48, 0x56, 0x8B } }, // Padlock, also tells the server
	{ 0x1450, 0x3EEF0, 2, { 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x84, 0x02, 0x00, 0x00 } }, // Computer
	{ 0x1434, 0x470B0, 3, { 0x55, 0x8B, 0xEC, 0x8B, 0x45, 0x08, 0x83, 0xE8, 0x01 } }, // A note being read, which then goes to the documents
};

static bool gScreensOk;
static bool gIsPausedHere; // Pause while reading asked for the pause
static bool gSkipChar; // The Esc that Windows makes out of the key

// A screen of the game that takes the keys: the inventory, notes, puzzles, menus
static bool AnyScreenOpen()
{
	static constexpr uintptr_t c_members[] = { 0x1404, 0x1434, 0x1438, 0x143C, 0x1444, 0x1448, 0x144C, 0x1450, 0x1460, 0x147C, 0x1480 };

	auto viewport = Viewport();
	if (!viewport)
		return true;

	for (auto member : c_members)
	{
		auto panel = Member<void *>(viewport, member);
		if (panel && (*static_cast<bool(__thiscall ***)(void *)>(panel))[10](panel)) // isVisible
			return true;
	}
	return false;
}

static bool gIsRepeat;

bool Comfort::IsScreenOpen()
{
	return AnyScreenOpen();
}

static bool IsQuickHealKey(UINT msg, WPARAM wParam)
{
	gIsRepeat = false;

	const int key = static_cast<int>(Comfort::Value(Comfort::QUICK_HEAL));
	if (key <= 0)
		return false;

	// Mouse 4 and 5 are VK_XBUTTON1 and 2.
	if (key == VK_XBUTTON1 || key == VK_XBUTTON2)
		return msg == WM_XBUTTONDOWN && HIWORD(wParam) == (key == VK_XBUTTON1 ? XBUTTON1 : XBUTTON2);

	// Once for each press, not again while the key is held
	static bool s_isHeld;
	if (static_cast<int>(wParam) != key)
		return false;
	if (msg == WM_KEYUP)
		s_isHeld = false;
	if (msg != WM_KEYDOWN || GetKeyState(VK_CONTROL) & 0x8000)
		return false;

	gIsRepeat = std::exchange(s_isHeld, true);
	return true;
}

bool Comfort::ProcessInput(UINT msg, WPARAM wParam)
{
	if (msg == WM_CHAR && wParam == VK_ESCAPE && std::exchange(gSkipChar, false))
		return true;

	if (Inventory::DocumentsInput(msg, wParam))
	{
		gSkipChar = msg == WM_KEYDOWN && wParam == VK_ESCAPE;
		return true;
	}

	if (IsQuickHealKey(msg, wParam))
	{
		if (AnyScreenOpen())
			return false;
		if (!gIsRepeat)
			G::Engine.pfnClientCmd(const_cast<char *>("smn_quick_heal\n"));
		return true;
	}

	if (msg != WM_KEYDOWN || wParam != VK_ESCAPE || !gScreensOk || !IsOn(ESC_CLOSES))
		return false;

	auto viewport = Viewport();
	if (!viewport)
		return false;

	for (auto &&screen : c_screens)
	{
		auto panel = Member<void *>(viewport, screen.member);
		if (!panel || !(*static_cast<bool(__thiscall ***)(void *)>(panel))[10](panel)) // isVisible
			continue;

		reinterpret_cast<void(__thiscall *)(void *, int)>(gClient + screen.function)(panel, screen.signal);
		gSkipChar = true;
		return true;
	}

	return false;
}

//
// Pickup notes: the picture of the item at the right edge, with its name and how
// many there were, like a slot of the inventory on a strip of the game's hints.
//

namespace
{
	struct Note_t
	{
		std::string picture, name;
		std::string suffix; // After the amount
		int amount = 0;     // 0 for items
		float start = -1.0f, y = 0.0f;
	};
}

constexpr size_t MaxNotes = 4;
constexpr float NoteLife = 4.0f, NoteIn = 0.25f, NoteOut = 0.7f;
constexpr float NoteHeight = 50.0f, NoteGap = 6.0f, NoteTop = 252.0f;
constexpr int NameSize = 15, AmountSize = 20;

static std::deque<Note_t> gNotes;
static float gQuietUntil = -1.0f; // Nothing new after a load until then; below 0: not yet known
static float gLastTime;

bool Comfort::IsQuiet()
{
	return gQuietUntil < 0.0f || G::Engine.GetClientTime() < gQuietUntil;
}

static void AddNote(const std::string &script, const std::string &name, int amount, const char *suffix)
{
	if (!Comfort::IsOn(Comfort::PICKUP_NOTES) || Comfort::IsQuiet())
		return;

	std::string picture = ReadText("inventory_picture", script.c_str());
	if (picture.size() < 2)
		picture.clear();

	// A gun brings its rounds with it, and the game tells of both.
	const float now = G::Engine.GetClientTime();
	for (auto &&note : gNotes)
	{
		if (note.picture == picture && note.name == name && (note.start < 0.0f || now - note.start < NoteLife - NoteOut))
		{
			note.amount += amount;
			if (amount)
				note.suffix = suffix;
			if (note.start >= 0.0f)
				note.start = max(note.start, now - NoteIn);
			return;
		}
	}

	if (gNotes.size() >= MaxNotes)
		gNotes.pop_front();

	gNotes.push_back({ picture, name, suffix, amount });
}

void Comfort::NoteAmmo(const char *ammo, int amount, const char *script)
{
	if (!gClient || !ammo || amount < 1 || !strcmp(ammo, "flashlight"))
		return;

	const std::string name = ammo;
	std::string item = script ? script : "";

	if (item.empty())
	{
		const char *weapon = name == "buckshot" ? "shotgun" : name == "flares" ? "flare" : name == "browningwheelchair" ? "browning_wheelchair" : ammo;
		item = std::string("inventoryitems/weapons/weapon_") + weapon + ".txt";
	}

	std::string nice = ReadText("nice_name", item.c_str());
	if (nice.size() < 2)
		nice = name;

	const bool is_rounds = name != "syringe" && name != "flares";
	AddNote(item, nice, amount, !is_rounds ? "" : name == "buckshot" ? " shells" : " rounds");
}

static int(__cdecl *orgInventoryMessage)(const char *, int, void *);

// Slot, reset, script, and two flags of which the second is "silent".
static int __cdecl hkInventoryMessage(const char *name, int size, void *buffer)
{
	auto bytes = static_cast<const char *>(buffer);

	if (bytes && size > 3 && bytes[0] && !bytes[1])
	{
		const std::string script(bytes + 2, strnlen(bytes + 2, size - 2));
		const auto after = bytes + 2 + script.size() + 1;

		if (after + 1 < bytes + size && !after[1] && script.size() > 1)
		{
			const std::string nice = ReadText("nice_name", script.c_str());
			const int rounds = nice.size() > 1 ? Inventory::LoadedRounds(script) : -1;
			if (nice.size() > 1)
				AddNote(script, nice, max(rounds, 0), rounds > 0 ? " rounds" : "");
		}
	}

	return orgInventoryMessage(name, size, buffer);
}

static void DrawNote(const Note_t &note, float right, float y)
{
	using namespace U::Gfx;

	const std::string amount = note.amount ? "+" + std::to_string(note.amount) + note.suffix : "";
	const float picture = NoteHeight - 8.0f;
	const float name_w = TextWidth(note.name.c_str(), NameSize), amount_w = amount.empty() ? 0.0f : TextWidth(amount.c_str(), AmountSize);
	const float text_right = right - picture - 14.0f;
	const float left = text_right - max(name_w, amount_w) - 60.0f;

	// A strip that comes out of the edge of the screen, with fine lines above and below
	constexpr float FadeWidth = 70.0f;
	const Color black(0, 0, 0), line(150, 146, 138);
	FadeIn(left, y, FadeWidth, NoteHeight, black, 0.72f);
	Rect(left + FadeWidth, y, Width() - left - FadeWidth, NoteHeight, black, 0.72f);
	FadeIn(left, y, FadeWidth, 1.0f, line, 0.35f);
	Rect(left + FadeWidth, y, Width() - left - FadeWidth, 1.0f, line, 0.35f);
	FadeIn(left, y + NoteHeight - 1.0f, FadeWidth, 1.0f, line, 0.2f);
	Rect(left + FadeWidth, y + NoteHeight - 1.0f, Width() - left - FadeWidth, 1.0f, line, 0.2f);

	const float px = right - picture, py = y + 4.0f;
	Slot(px, py, picture, picture);
	if (!note.picture.empty())
	{
		// Inside the frame, whatever its shape: the art of many items goes to its edges.
		const float room = picture - 6.0f;
		const float wide = PictureWidth(note.picture, room);
		const float h = wide > room ? room * room / wide : room;
		const float w = PictureWidth(note.picture, h);
		Picture(note.picture, px + (picture - w) / 2.0f, py + (picture - h) / 2.0f, h);
	}

	if (amount.empty())
	{
		SmearText(text_right - name_w, y + (NoteHeight - NameSize * 1.25f) / 2.0f, note.name.c_str(), NameSize, Normal);
		return;
	}

	SmearText(text_right - name_w, y + 5.0f, note.name.c_str(), NameSize, Dim);
	SmearText(text_right - amount_w, y + 21.0f, amount.c_str(), AmountSize, White);
}

void Comfort::Draw()
{
	const float now = G::Engine.GetClientTime();
	const float step = std::clamp(now - gLastTime, 0.0f, 0.1f);

	// A load or a new level starts the clock again, and the game sends what Simon has.
	if (gQuietUntil < 0.0f || now < gLastTime - 0.5f || now > gLastTime + 2.0f)
	{
		gQuietUntil = now + 1.5f;
		gNotes.clear();
	}
	gLastTime = now;

	if (gNotes.empty())
		return;

	if (!IsOn(PICKUP_NOTES))
	{
		gNotes.clear();
		return;
	}

	U::Gfx::PrepareFonts({ NameSize, AmountSize });
	if (!U::Gfx::AreFontsReady())
		return;

	const float right = U::Gfx::Width() - 30.0f;
	float target = NoteTop;

	for (auto it = gNotes.begin(); it != gNotes.end();)
	{
		auto &note = *it;
		if (note.start < 0.0f)
		{
			note.start = now;
			note.y = target;
		}

		const float age = now - note.start;
		if (age > NoteLife)
		{
			it = gNotes.erase(it);
			continue;
		}

		note.y += (target - note.y) * min(1.0f, step * 12.0f);

		const float in = min(age / NoteIn, 1.0f), out = std::clamp((NoteLife - age) / NoteOut, 0.0f, 1.0f);
		const float slide = (1.0f - in) * (1.0f - in) * (1.0f - in) * 80.0f;

		U::Gfx::SetOpacity(min(in, out));
		DrawNote(note, right + slide, note.y);

		target += NoteHeight + NoteGap;
		++it;
	}

	U::Gfx::SetOpacity(1.0f);
}

void Comfort::Reset()
{
	gIsPausedHere = false;
	gNotes.clear();
	gQuietUntil = -1.0f;
	gSkipChar = false;
}

bool Comfort::Install()
{
	const Fixes::Module client(M::GetClient());
	gClient = client.At<BYTE>(0);

	gScreensOk = true;
	for (auto &&screen : c_screens)
		gScreensOk = gScreensOk && !memcmp(client.At(screen.function), screen.start, sizeof(screen.start));

	// __MsgFunc_Inventory, which hands the message to the HUD
	static constexpr BYTE c_message[] = { 0x55, 0x8B, 0xEC, 0xFF, 0x75, 0x10, 0xFF, 0x75, 0x0C };
	const bool notes = !memcmp(client.At(0x6E760), c_message, sizeof(c_message)) && client.Hook(0x6E760, hkInventoryMessage, &orgInventoryMessage);

	return gScreensOk && notes;
}

//
// Pause while reading: the game stands still while a note or the documents are open,
// as it does in the pause menu. The menu pauses and unpauses on its own, so after it
// the pause is asked for again.
//


bool Comfort::IsPausedToRead()
{
	return gIsPausedHere;
}

static void Unpause()
{
	if (std::exchange(gIsPausedHere, false))
		G::Engine.pfnClientCmd(const_cast<char *>("unpause\n"));
}

void Comfort::Update()
{
	auto viewport = Viewport();
	const auto visible = [viewport](uintptr_t member)
	{
		auto panel = viewport ? Member<void *>(viewport, member) : nullptr;
		return panel && (*static_cast<bool(__thiscall ***)(void *)>(panel))[10](panel);
	};

	const bool is_reading = IsOn(PAUSE_READING) && G::Engine.GetMaxClients() == 1 && (visible(0x1434) || visible(0x1480));

	if (P::gameui->IsGameUIActive())
		gIsPausedHere = false; // Its own pause, and it takes it away again
	else if (is_reading && !gIsPausedHere)
	{
		G::Engine.pfnClientCmd(const_cast<char *>("setpause\n"));
		gIsPausedHere = true;
	}
	else if (!is_reading)
		Unpause();
}
