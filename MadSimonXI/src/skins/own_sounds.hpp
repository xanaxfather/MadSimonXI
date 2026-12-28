#pragma once

#include <string>
#include <vector>

//
// Single sounds and songs of the player, in madsimon/sounds. One that is called like a sound of
// the game takes its place, and sounds.txt says it for all others. They go before the packs.
//
namespace OwnSounds
{
	struct Take_t
	{
		std::string source; // The file of the player, in madsimon/sounds
		std::string file;	// What is played, from the folder of the game. Empty for the original sound
		bool is_muted = false;
		bool is_long = false; // Read from the disk while it plays
	};

	extern void Register();
	extern void Frame();
	extern void Reload();

	// What to play instead of "slower/slower_pain1.wav" or "mp3/city.mp3", or nothing. For a
	// change of a sound that already plays, it is the same one as before.
	extern const Take_t *Find(const std::string &name, int who = 0, bool is_change = false);
	extern bool Has(const std::string &name);
	extern const Take_t *FindFile(const std::string &source); // One of madsimon/sounds, by its name there

	extern void Remember(const std::string &name); // That it was heard
	extern const std::vector<std::string> &Heard(); // The last one first

	extern int Count(); // How many sounds of the game have something else
	extern bool IsBusy();
	extern const std::vector<std::string> &Files();
	extern const std::vector<std::string> &Problems();

	extern std::string Describe(const std::string &name); // "Original", "Muted" or a file
	extern void Choose(const std::string &name, const std::string &what); // The same words
	extern void Play(const std::string &name);
}
