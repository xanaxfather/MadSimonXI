#include "file_utils.hpp"

#include <Windows.h>

#include "hlsdk/public/FileSystem.h"

#include "core/global.hpp"

#define NAMESPACE_BEGIN namespace U::File {
#define NAMESPACE_END }

NAMESPACE_BEGIN

bool FileExists(const char *path)
{
	if (!path || !*path)
		return false;

	return P::filesystem->FileExists(path);
}

std::string InMod(const std::string &name)
{
	return std::string(G::Engine.pfnGetGameDirectory()) + "\\" + name;
}

std::string MapName()
{
	const char *level = G::Engine.pfnGetLevelName();
	std::string name = level ? level : "";
	name.erase(0, name.find_last_of("/\\") + 1);
	return name.substr(0, name.rfind('.'));
}

NAMESPACE_END