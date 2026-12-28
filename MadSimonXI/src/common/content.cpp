#include "content.hpp"

#include <Windows.h>
#include <shellapi.h>

#include "core/global.hpp"

#include "entities/own_entities.hpp"
#include "menu/outfits.hpp"
#include "menu/own_outfits.hpp"
#include "skins/own_sounds.hpp"
#include "skins/packs.hpp"
#include "skins/skins.hpp"

#include "utils/file_utils.hpp"
#include "utils/text_utils.hpp"

void Content::Reload()
{
	Skins::ReloadPacks();
	OwnSounds::Reload();
	OwnEntities::Reload();
	if (const auto worn = Outfits::NowWorn(); worn.find('.') != std::string::npos || worn.find('/') != std::string::npos)
		Outfits::WearOwn(worn);
}

void Content::OpenFolder(const std::string &name)
{
	const auto path = U::File::InMod(name);
	for (size_t slash = path.find_first_of("/\\", U::File::InMod("").size()); slash != std::string::npos; slash = path.find_first_of("/\\", slash + 1))
		CreateDirectoryA(path.substr(0, slash).c_str(), nullptr);
	CreateDirectoryA(path.c_str(), nullptr);

	char full[MAX_PATH];
	if (GetFullPathNameA(path.c_str(), sizeof(full), full, nullptr))
		ShellExecuteA(nullptr, "open", full, nullptr, nullptr, SW_SHOWNORMAL);
}

std::vector<std::string> Content::Problems()
{
	auto all = OwnSounds::Problems();
	all.insert(all.end(), OwnEntities::Problems().begin(), OwnEntities::Problems().end());
	return all;
}

static void Content_f()
{
	const std::string what = G::Engine.Cmd_Argc() > 1 ? U::Text::Lower(G::Engine.Cmd_Argv(1)) : "";
	if (what == "open")
		return Content::OpenFolder("madsimon");
	if (what == "reload")
		Content::Reload();
	else if (!what.empty())
		G::Engine.Con_Printf("smn_content [reload] [open]\n");

	G::Engine.Con_Printf("%d packs (smn_skins), %d own sounds (smn_sounds), %d outfits (smn_outfit), %d entities (smn_entities).\n", static_cast<int>(Skins::Packs().size()),
		static_cast<int>(OwnSounds::Files().size()), static_cast<int>(OwnOutfits::Find().size()), static_cast<int>(OwnEntities::All().size()));
	for (const auto &problem : Content::Problems())
		G::Engine.Con_Printf("  %s\n", problem.c_str());
}

void Content::Register() { G::Engine.pfnAddCommand("smn_content", Content_f); }
