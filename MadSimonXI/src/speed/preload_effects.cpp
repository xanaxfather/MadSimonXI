#include "speed_internal.hpp"

#include <map>
#include <set>
#include <string>

#include "blood/blood.hpp"
#include "picture/picture.hpp"

//
// The first shot and the first hit of a game made it stutter: in that frame it read its
// whole list of decals and the sprites of smoke and blood, and the graphics card got new
// shaders. All of it is needed in every game, so it is done while a map fades in.
//

static bool gIsReady;

void Speed::ForgetReady() { gIsReady = false; }

// The sprites that an effect names. The game keeps them, and finds them by their name.
static void LoadSprites(const char *effect)
{
	static std::set<std::string> s_done;

	int length = 0;
	const auto file = reinterpret_cast<char *>(Speed::ReadEffect((std::string("aurora/") + effect + ".aur").c_str(), &length));
	if (!file || length <= 0)
		return;

	const std::string text(file, static_cast<size_t>(length));
	for (size_t at = 0; (at = text.find("sprites/", at)) != text.npos;)
	{
		const std::string name = text.substr(at, text.find_first_of("\" \t\r\n", at) - at);
		at += name.size();
		if (name.size() > 12 && name.size() < 64 && name.ends_with(".spr") && s_done.insert(name).second)
			G::Engine.pfnSPR_Load(name.c_str());
	}
}

void Speed::GetReady()
{
	if (gIsReady)
		return;
	gIsReady = true;


	Blood::ReadyDecals();
	Picture::ReadyPrograms();
	for (auto effect : { "gunsmoke", "muzzleflash", "bullet_impact", "blood_shot", "blood_effect", "blood_effect2", "blood_drops", "blood_spray", "blood_spray2", "cof_bloodfade", "cof_sparks", "head_explode" })
		LoadSprites(effect);
}
