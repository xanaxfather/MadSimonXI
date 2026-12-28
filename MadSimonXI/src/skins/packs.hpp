#pragma once

#include <string>
#include <unordered_set>
#include <vector>

//
// Mods that replace files of the game, next to the files of the game. Each one is a pack, a
// folder of its own in madsimon/skins, with the folders models, sound and mp3 in it.
// Monsters, music and weapon sounds can come from different ones.
//
namespace Skins
{
	enum Kind_t
	{
		KIND_MONSTERS, // Models and sounds
		KIND_MUSIC,
		KIND_WEAPONS,  // Sounds

		KIND_COUNT
	};

	constexpr int NO_PACK = -1, ALL_PACKS = -2; // All of them is only for monsters

	struct Pack_t
	{
		std::string folder; // How it is remembered
		std::string root;	// From the folder of the game, with a slash behind it
		std::string name, author, link, help;
		int count[KIND_COUNT]{};
		std::unordered_set<std::string> files; // By the path inside of it: "models/slower.mdl"
	};

	extern const std::vector<Pack_t> &Packs();
	extern void FindPacks();

	// Which one is chosen, whether the option is on or not. NO_PACK if there is none.
	extern int ChosenPack(Kind_t kind);
	extern bool ChoosePack(Kind_t kind, int pack);
	extern int FindPack(const std::string &name); // By its folder, its name or a part of it
	extern int PackVersion(Kind_t kind); // Another number after each change
	extern std::string PackName(int pack);

	// The file from the folder of the game, or nothing if the pack does not have it
	extern std::string FileOf(int pack, const std::string &file);
	extern std::string FileOf(Kind_t kind, const std::string &file); // Of the chosen one

	//
	// The engine has room for 63 letters, and only knows plain ones. A file with a longer path
	// gets a second, short name in madsimon/cache. It is a link, so it takes no space, and a
	// copy only where the disk does not know links. Empty if that did not work.
	//
	extern std::string ShortPath(const std::string &file, size_t room = 63);

	extern std::string Tidy(const char *path); // Lower case, one kind of slash
	extern unsigned Hash(const std::string &text);
}
