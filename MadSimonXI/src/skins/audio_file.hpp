#pragma once

#include <filesystem>
#include <string>

//
// Sounds in any format that Windows can play, made into what the engine of the game reads.
//
namespace AudioFile
{
	struct Wish_t
	{
		bool loops = false;	// The game plays it again and again
		bool is_music = false;
		float volume = 1.0f, speed = 1.0f;
	};

	// Whether the engine can play it as it is
	extern bool IsReady(const std::filesystem::path &file, const Wish_t &wish);
	extern bool Loops(const std::filesystem::path &file);

	// Takes a while, so it is for a thread that has started COM. Says what is wrong, or nothing.
	extern std::string Convert(const std::filesystem::path &from, const std::filesystem::path &to, const Wish_t &wish);
}
