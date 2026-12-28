#pragma once

#include <string>

struct edict_s;

//
// What friends see on Discord while the player is in the game. The player chooses
// what is on the card, the menu shows it before anybody else does.
//
namespace Presence
{
	// Everything that a line can say
	enum Piece_t
	{
		PIECE_NONE,
		PIECE_PLACE,
		PIECE_CHAPTER,
		PIECE_MODE,
		PIECE_HEALTH,
		PIECE_DAMAGE,
		PIECE_WEAPON,
		PIECE_KILLS,
		PIECE_DEATHS,
		PIECE_DISTANCE,
		PIECE_DIFFICULTY,
		PIECE_EVENTS,
		PIECE_TRY, // The numbers are in the settings: new ones only at the end
		PIECE_PLAYED,
		PIECE_ENDINGS,

		PIECE_COUNT
	};

	extern const char *const c_pieceNames[PIECE_COUNT];

	struct Card_t
	{
		std::string app = "Cry of Fear"; // The name of the application on Discord
		std::string first, second; // The two lines
		std::string tip; // Shown when the mouse is on the picture
		std::string picture, badge; // Files of the game, for the preview
		std::string picture_name, badge_name; // The same ones on Discord
		std::string button;
		long long since = 0; // In seconds since 1970, 0 without a clock
		float health = -1.0f; // From 0 to 1, or less than 0 if nobody knows

		bool operator==(const Card_t &) const = default;
	};

	extern void Register();
	extern void Update(bool is_playing); // Every frame, also in the main menu
	extern void OnMapStart();

	extern bool IsOn();
	extern const Card_t &Card();
	extern std::string Status(); // Of the connection, for the menu
	extern std::string PictureNote(); // Why Discord shows another picture, or empty

	// Ready-made cards. The number of the one that is set, or 0.
	extern int Layout();
	extern void UseLayout(int layout);
	extern const char *LayoutName(int layout);
	inline constexpr int LayoutCount = 6; // With "Your own", which is 0
}
