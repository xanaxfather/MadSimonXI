#include "fixes.hpp"

#include <string>

#include "core/global.hpp"

static int gCount;
static std::string gFailed;

void Fixes::Check(const char *name, bool is_installed)
{
	gCount++;

	if (!is_installed)
	{
		gFailed += ' ';
		gFailed += name;
	}
}

void Fixes::Install()
{
	InstallServer();
	InstallClient();
	InstallOptions();
	InstallCoop();
	InstallButtons();
	FreeProcessor();
}

void Fixes::PrintProblems()
{
	if (!gFailed.empty())
		G::Engine.Con_Printf("MadSimonX: these of %i fixes do not fit this copy of the game:%s\n", gCount, gFailed.c_str());
}
