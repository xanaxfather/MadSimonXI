#include "entity_info.hpp"

#include "common/settings.hpp"

#include <format>
#include <string>

#include "core/global.hpp"

#include "utils/ent_utils.hpp"
#include "utils/rendering.hpp"

static cvar_t *gEnabled;
static cvar_t *gType; // 255 and more shows all of them
static cvar_t *gFilter;

static bool IsPickableItem(const char *name)
{
	return !_strnicmp(name, "item_", 5) || !_strnicmp(name, "weapon_", 7) || !_strnicmp(name, "ammo_", 5);
}

void EntInfo::Draw()
{
	if (gEnabled->value == 0.0f || !*P::sv_edicts)
		return;

	const size_t filter_length = strlen(gFilter->string);

	for (int i = 0; i < *P::sv_numedicts; i++)
	{
		auto &&ent = (*P::sv_edicts)[i];
		auto &&v = ent.v;

		if (ent.free || (gType->value < 255.0f && v.movetype != gType->value))
			continue;

		const char *name = U::Ent::Str(v.classname);
		if (strncmp(name, gFilter->string, filter_length))
			continue;

		Vector2D screen;
		if (!U::Draw::ToScreen(v.origin, &screen.x))
			continue;

		auto line = [&](const char *text, float r, float g, float b)
			{
				G::Engine.pfnDrawSetTextColor(r, g, b);
				G::Engine.pfnDrawConsoleString(static_cast<int>(screen.x), static_cast<int>(screen.y), const_cast<char *>(text));
				screen.y += 20.0f;
			};

		if (IsPickableItem(name))
			line(name, 0.9f, 0.9f, 0.0f);
		else if (!strncmp(name, "statue_", 7))
			line(name, 0.9f, 0.1f, 0.1f);
		else
			line(name, 0.5f, 0.5f, 0.5f);

		line(std::format("movetype: {} ({})", U::Ent::MoveTypeName(v.movetype), v.movetype).c_str(), 0.5f, 0.5f, 0.5f);

		if (v.model)
			line(std::format("model: {}", U::Ent::Str(v.model)).c_str(), 0.5f, 0.5f, 0.5f);

		if ((v.movetype == MOVETYPE_STEP || v.movetype == MOVETYPE_FLY) && v.max_health != 0.0f)
			U::Draw::HealthBar(screen.x, screen.y, v.health, v.max_health);
	}
}

void EntInfo::Register()
{
	gEnabled = Settings::Register("ent_info", "0");
	gFilter = G::Engine.pfnRegisterVariable("ent_info_filter", "", 0);
	gType = Settings::Register("ent_info_type", "0");
}
