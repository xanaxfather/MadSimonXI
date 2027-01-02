#include "fixes.hpp"

#include <string>

#include "common/settings.hpp"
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
	Settings::Register("smn_fixed_files", "1"); // Counts from the next start, see InstallFiles
	InstallServer();
	InstallClient();
	InstallOptions();
	InstallCoop();
	InstallButtons();
	FreeProcessor();
}

std::string Fixes::Problems()
{
	return gFailed.empty() ? "" : gFailed.substr(1);
}

void Fixes::PrintProblems()
{
	if (!gFailed.empty())
		G::Engine.Con_Printf("Mad Simon XI: these of %i fixes do not fit this copy of the game:%s\n", gCount, gFailed.c_str());
}
