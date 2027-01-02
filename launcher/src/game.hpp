#pragma once

#include <functional>
#include <string>

struct Choice_t
{
	int graphics = 0; // Mine, Low, Medium, High, Ultra, Maximum
	int window = 1; // Mine, Borderless, Full screen, Window
	int unlocks = 0; // Mine, all for this session
	std::string load; // The saved game to go on with, empty for the main menu
};

namespace Game
{
	// Goes to the folder of the game, and says what is missing there.
	extern bool Find(std::wstring &error);
	extern bool IsRunning();

	extern Choice_t Load();
	extern void Save(const Choice_t &choice);

	// Starts Steam if it has to, then the game. Comes back when the game is closed. The
	// first function shows what happens, the second one is called when the game is there.
	extern bool Play(const Choice_t &choice, const std::function<void(const wchar_t *)> &say, const std::function<void()> &started, std::wstring &error);
}
