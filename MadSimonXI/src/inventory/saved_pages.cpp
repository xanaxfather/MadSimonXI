#include "inventory_internal.hpp"

#include "utils/ent_utils.hpp"
#include "world/ghost_races.hpp"
#include "world/new_game_plus.hpp"

#include <algorithm>
#include <sstream>

//
// A block of our own behind what the game writes for the player. A game without us
// never gets to it, and an older saved game simply does not have it. It is made of
// words and numbers only.
//

using namespace Inventory;

constexpr int FormatVersion = 1;
constexpr int PieceSize = 4096, MaxPieces = 64;

struct Field_t // TYPEDESCRIPTION
{
	int type;
	const char *name;
	int offset;
	short count, flags;
};

struct Header_t
{
	int version, length;
};

static Field_t c_header[] = {
	{ FIELD_INTEGER, "smn_version", offsetof(Header_t, version), 1, 0 },
	{ FIELD_INTEGER, "smn_length", offsetof(Header_t, length), 1, 0 },
};

static int(__fastcall *orgSave)(void *, int, void *save);
static int(__fastcall *orgRestore)(void *, int, void *restore);

static bool IsOwnGame(void *player)
{
	auto ent = (*P::gGlobals)->maxClients == 1 ? U::Ent::Get(1) : nullptr;
	return gServer && ent && ent->pvPrivateData == player;
}

static std::string Write(void *player)
{
	const bool is_needed = gState.pages.size() > 1 || gState.tapes > 1 || HasVariants(player);
	const std::string run = NewGamePlus::Lines() + Ghost::Lines();
	if (!is_needed)
		return run;

	std::ostringstream out;
	out << run;

	out << "pages " << gState.pages.size() << ' ' << gState.open << ' ' << gState.page_size << '\n';

	for (size_t page = 0; page < gState.pages.size(); page++)
	{
		for (int slot = 1; slot <= PageSize && static_cast<int>(page) != gState.open; slot++)
		{
			if (auto &&item = gState.pages[page].items[slot - 1]; !item.empty())
				out << "item " << page << ' ' << slot << ' ' << item << '\n';
		}
	}

	for (int stack = 0; stack < STACK_COUNT; stack++)
	{
		if (!gState.counted[stack].empty())
			out << "counted " << stack << " 0 " << gState.counted[stack] << '\n';
		for (auto &&[script, count] : gState.counts[stack])
			out << "count " << stack << ' ' << count << ' ' << script << '\n';
	}

	for (int i = 1; i <= 3; i++)
	{
		if (!gState.quick[i].empty())
			out << "quick " << i << " 0 " << gState.quick[i] << '\n';
	}

	for (int i = 0; i < 2; i++)
	{
		if (!gState.dual[i].empty())
			out << "dual " << i << " 0 " << gState.dual[i] << '\n';
	}

	out << "tapes " << gState.tapes << " 0 0\n";
	return out.str();
}

static void Read(const std::string &text)
{
	std::istringstream in(text);
	std::string line;

	while (std::getline(in, line))
	{
		std::istringstream words(line);
		std::string key, script;
		int first = 0, second = 0;

		if (!(words >> key >> first >> second))
			continue;
		words >> std::ws;
		std::getline(words, script);

		if (NewGamePlus::ReadLine(key, first, second) || Ghost::ReadLine(key, first, second, script))
			continue;

		if (key == "pages")
		{
			gState.pages.assign(std::clamp(first, 1, 256), {});
			gState.open = std::clamp(second, 0, static_cast<int>(gState.pages.size()) - 1);
			gState.page_size = atoi(script.c_str()) == SmallPageSize ? SmallPageSize : PageSize;
		}
		else if (key == "item" && first >= 0 && first < static_cast<int>(gState.pages.size()) && second >= 1 && second <= PageSize)
			gState.pages[first].items[second - 1] = script;
		else if (key == "counted" && first >= 0 && first < STACK_COUNT)
			gState.counted[first] = script;
		else if (key == "count" && first >= 0 && first < STACK_COUNT)
			gState.counts[first][script] = std::clamp(second, 1, MaxAmount);
		else if (key == "quick" && first >= 1 && first <= 3)
			gState.quick[first] = script;
		else if (key == "dual" && first >= 0 && first < 2)
			gState.dual[first] = script;
		else if (key == "tapes")
			gState.tapes = std::clamp(first, 0, MaxAmount);
	}
}

static int __fastcall hkSave(void *player, int, void *save)
{
	const bool is_own = IsOwnGame(player);

	// Something can have happened in this frame, and both parts have to fit together.
	if (is_own)
		Update(player);

	const int result = orgSave(player, 0, save);
	if (!result || !is_own)
		return result;

	const auto text = Write(player);
	if (text.empty() || text.size() > PieceSize * MaxPieces)
		return result;

	const auto write = [=](const char *block, void *data, Field_t *fields, int count)
	{
		return Call<int>(0x11ADC0, save, "CBasePlayer", block, data, fields, count);
	};

	Header_t header{ FormatVersion, static_cast<int>(text.size()) };
	write("SMNINV", &header, c_header, std::size(c_header));

	for (size_t i = 0; i < text.size(); i += PieceSize)
	{
		const short length = static_cast<short>(min(text.size() - i, static_cast<size_t>(PieceSize)));
		Field_t field{ FIELD_CHARACTER, "smn_text", 0, length, 0 };
		write("SMNDATA", const_cast<char *>(text.data() + i), &field, 1);
	}

	return result;
}

static int __fastcall hkRestore(void *player, int, void *restore)
{
	const int result = orgRestore(player, 0, restore);

	if (!IsOwnGame(player))
		return result;

	gState = {};
	gState.page_size = PageSizeOf(player);
	ForgetUndo();
	NewGamePlus::OnRestore();
	Ghost::OnRestore();

	if (!result)
		return result;

	const auto read = [=](const char *block, void *data, Field_t *fields, int count)
	{
		return Call<int>(0x117010, restore, block, data, fields, count);
	};

	Header_t header{};
	if (!read("SMNINV", &header, c_header, std::size(c_header)))
		return result;

	if (header.version != FormatVersion || header.length < 1 || header.length > PieceSize * MaxPieces)
	{
		G::Engine.Con_Printf("The other pages of the inventory are from another version of Mad Simon XI.\n");
		return result;
	}

	std::string text(header.length, '\0');
	for (int i = 0; i < header.length; i += PieceSize)
	{
		Field_t field{ FIELD_CHARACTER, "smn_text", 0, static_cast<short>(min(header.length - i, PieceSize)), 0 };
		if (!read("SMNDATA", text.data() + i, &field, 1))
		{
			G::Engine.Con_Printf("The other pages of the inventory could not be read.\n");
			return result;
		}
	}

	Read(text);
	return result;
}

bool Inventory::InstallSaves()
{
	const Fixes::Module server(M::GetModLib());

	return server.Hook(0xF1940, hkSave, &orgSave) && server.Hook(0xF14C0, hkRestore, &orgRestore);
}
