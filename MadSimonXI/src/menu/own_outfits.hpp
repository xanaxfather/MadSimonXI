#pragma once

#include <string>
#include <vector>

//
// Outfits of the player. The game has one single place for a hoodie of one's own. Here
// everything in models\costumes\custom is one: a picture, or a folder with pictures for the
// hoodie, the sleeves, the jeans and the face.
//
namespace OwnOutfits
{
	constexpr int Number = 12; // Of the custom one, for the command "setclothes"

	enum Part_t
	{
		PART_HOODIE,
		PART_SLEEVES,
		PART_JEANS,
		PART_FACE,

		PART_COUNT
	};

	struct Own_t
	{
		std::string name, help;
		std::string file;		// What the game remembers: "custom/Purple_Camo.tga" or "custom/My suit"
		std::string problem;	// Why it cannot be worn
		std::string parts[PART_COUNT]; // From the folder of the game, empty where the normal clothes stay
	};

	extern bool Install();

	extern std::vector<Own_t> Find(); // Looks at the disk
	extern void Renew(); // Another one is worn now, or its pictures have changed
}
