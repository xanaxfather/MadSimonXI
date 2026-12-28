#pragma once

#include <string>

//
// Pictures in the formats people have, made into what the game reads: a TGA with 24 bits and
// sides of 16, 32, 64, 128, 256 or 512. A bigger one would make it write over other memory.
//
namespace U::PictureFile
{
	extern bool IsPicture(const std::string &name); // By its ending

	// What is wrong with it, or nothing. Quick, it only looks at the beginning.
	extern std::string FindProblem(const std::string &path);

	// Whether the game reads it as it is
	extern bool IsReady(const std::string &path);

	extern bool Convert(const std::string &from, const std::string &to);
}
