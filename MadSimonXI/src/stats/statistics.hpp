#pragma once

#include <map>
#include <string>
#include <vector>

#include <Windows.h>

//
// What the player has done, for the card on Discord and for the page in the main menu.
// Kept between sessions for each campaign in madsimon_statistics.txt, never in saved games.
//
namespace Statistics
{
	struct Weapon_t
	{
		int kills = 0;
		double seconds = 0.0; // In the hand
	};

	struct Numbers_t
	{
		double seconds = 0.0, damage = 0.0, distance = 0.0; // Distance in units, 40 are a meter
		int kills = 0, deaths = 0, bosses = 0, events = 0;
		unsigned endings = 0; // A bit for each
		std::map<std::string, Weapon_t> weapons; // By name
		std::map<std::string, int> died_on; // By map

		void Add(const Numbers_t &other);
	};

	struct Campaign_t
	{
		std::string name;
		Numbers_t numbers;
	};

	struct Boss_t
	{
		std::string name; // Empty without a fight
		float part = 0.0f; // Of its health
	};

	extern void Register();
	extern bool Install();
	extern void Update(bool is_playing); // Every frame
	extern void OnMapStart();
	extern void OnSave(); // Also on the way to another map
	extern void OnKill();
	extern void OnChaosEvent();
	extern void Write(); // To the file, if something is new

	extern const Numbers_t &Session(); // Since the game was started
	extern const std::vector<Campaign_t> &Campaigns(); // The one of the game comes first
	extern float Health(); // Less than 0 if nobody knows
	extern bool IsDead();
	extern const Boss_t &Boss();
	extern int DeathsHere(); // On this map since the last save
	extern int EndingOf(const std::string &map); // 1 to 5, or 0
	extern std::string FavoriteWeapon(const Numbers_t &numbers);
	extern std::string HeldWeapon();

	// statistics_page.cpp

	extern void RegisterPage();
	extern bool InstallPage();
	extern bool IsPageHere(); // The entry of the main menu, or the page behind it
	extern bool PageInput(UINT msg, WPARAM key, LPARAM pos);
	extern void DrawPage();
}
