#include "details.hpp"

#include <algorithm>
#include <vector>

#include "bots/bots.hpp"
#include "core/global.hpp"
#include "picture/picture.hpp"
#include "utils/ent_utils.hpp"
#include "utils/text_utils.hpp"
#include "world/world.hpp"

using U::Text::Format;

constexpr float REACH = 1000.0f;
constexpr size_t MOST = 70;

bool Details::IsGuest() { return !*P::sv_edicts; }

bool Details::IsSent(int index)
{
	const auto me = G::Engine.GetLocalPlayer(), ent = G::Engine.GetEntityByIndex(index);
	return me && ent && ent->curstate.messagenum == me->curstate.messagenum;
}

static std::string Spot(const Vector &v) { return Format("%.0f %.0f %.0f", v.x, v.y, v.z); }

static std::string NameOf(const edict_t *ent)
{
	return ent && !ent->free ? Format("%s #%d", U::Ent::Str(ent->v.classname), U::Ent::IndexOf(ent)) : "nothing";
}

static std::string Drawn(int mode, float amount, int effect, int effects, int body, int skin, float scale)
{
	auto text = Format("mode %d, %.0f of 255, parts %d, skin %d", mode, amount, body, skin);
	if (effect)
		text += Format(", effect %d", effect);
	if (effects)
		text += Format(", flags %d%s", effects, effects & 128 ? " (hidden)" : "");
	if (scale != 0.0f && scale != 1.0f)
		text += Format(", scale %.2f", scale);
	return text;
}

// What the player sees can differ from what the game believes.
static std::string Seen(int index)
{
	const auto ent = G::Engine.GetEntityByIndex(index);
	if (!ent)
		return "not known";
	if (!Details::IsSent(index))
		return "NOT SENT TO THE PICTURE";
	const auto &now = ent->curstate;
	return Format("%s at ", ent->model ? ent->model->name : "NO MODEL") + Spot(ent->origin) + Format(", animation %d at %.0f, ", now.sequence, now.frame)
		+ Drawn(now.rendermode, static_cast<float>(now.renderamt), now.renderfx, now.effects, now.body, now.skin, now.scale);
}

static std::string OfServer(const edict_t *ent, int index, float away)
{
	const auto &v = ent->v;
	const auto str = [](string_t text) { return U::Ent::Str(text); };
	std::string text = Format("#%d %s", index, str(v.classname));
	if (*str(v.targetname))
		text += Format(" \"%s\"", str(v.targetname));
	if (*str(v.target))
		text += Format(" -> \"%s\"", str(v.target));
	text += Format(", %.0f away\n", away);
	text += "      game:    " + Format("%s at ", *str(v.model) ? str(v.model) : "no model") + Spot(v.origin) + ", turned " + Spot(v.angles) + Format(", animation %d at %.0f x%.1f", v.sequence, v.frame, v.framerate)
		+ Format(", health %.0f%s, %s, %s", v.health, v.deadflag ? ", dead" : "", U::Ent::MoveTypeName(v.movetype), U::Ent::SolidName(v.solid))
		+ (v.velocity.Length() > 1.0f ? ", speed " + Spot(v.velocity) : "") + (v.owner ? ", owner " + NameOf(v.owner) : "") + (v.aiment ? ", held by " + NameOf(v.aiment) : "")
		+ (v.enemy ? ", enemy " + NameOf(v.enemy) : "") + (v.groundentity && U::Ent::IndexOf(v.groundentity) > 0 ? ", stands on " + NameOf(v.groundentity) : "") + "\n";
	if (v.modelindex)
		text += "      drawn:   " + Drawn(v.rendermode, v.renderamt, v.renderfx, v.effects, v.body, v.skin, v.scale) + "\n      picture: " + Seen(index) + "\n";
	return text;
}

static std::string Simon()
{
	std::string text;
	if (const auto simon = Details::IsGuest() ? nullptr : U::Ent::Get(1))
	{
		const auto &v = simon->v;
		text += Format("Simon: health %.0f%s, %s, %s, flags %d, fastest %.0f, speed ", v.health, v.deadflag ? ", dead" : "", U::Ent::MoveTypeName(v.movetype), U::Ent::SolidName(v.solid), v.flags, v.maxspeed)
			+ Spot(v.velocity) + Format(", water %d, stands on ", v.waterlevel) + NameOf(v.groundentity) + "\n";
		const auto held = U::Ent::HeldItem();
		text += Format("In the hand: %s, seen in the first person %s, by others %s\n", held && held->pev ? U::Ent::Str(held->pev->classname) : "nothing", U::Ent::Str(v.viewmodel), U::Ent::Str(v.weaponmodel));
		if (v.flags & FL_FROZEN)
			text += "He is held still by the game.\n";
	}
	if (const auto view = G::Engine.GetViewModel(); view && view->model)
		text += Format("The hands in the picture: %s, animation %d at %.0f, ", view->model->name, view->curstate.sequence, view->curstate.frame)
			+ Drawn(view->curstate.rendermode, static_cast<float>(view->curstate.renderamt), view->curstate.renderfx, view->curstate.effects, view->curstate.body, view->curstate.skin, view->curstate.scale) + "\n";

	screenfade_t fade {};
	G::Engine.pfnGetScreenFade(&fade);
	text += Format("Screen: %.0f%% faded, color %d %d %d, flags %d\n", CoopScenes::Fade() * 100.0f, fade.fader, fade.fadeg, fade.fadeb, fade.fadeFlags);

	const auto &costs = Picture::Costs();
	text += Format("Graphics card %.1f ms, processor %.1f ms:", costs.gpu, costs.cpu);
	for (const auto &part : costs.parts)
		if (part.ms >= 0.05f)
			text += Format(" %s %.2f,", part.name.c_str(), part.ms);
	text.back() = '\n';
	return text;
}

std::string Details::Everything()
{
	const auto me = G::Engine.GetLocalPlayer();
	if (!me)
		return "Not in a map.\n";
	const Vector eyes = me->origin;
	std::string text = Simon();

	if (const auto bots = Bots::Report(); !bots.empty())
		text += "\nBots\n" + bots;

	std::vector<std::pair<float, int>> found;
	const bool is_guest = IsGuest();
	const int most = is_guest ? 1024 : min(G::Server.pfnNumberOfEntities() + 64, (*P::gGlobals)->maxEntities);
	for (int i = 1; i < most; i++)
	{
		Vector at;
		if (is_guest)
		{
			const auto ent = G::Engine.GetEntityByIndex(i);
			if (!ent || ent == me || !ent->model || !IsSent(i))
				continue;
			at = ent->origin;
		}
		else
		{
			const auto ent = *P::sv_edicts + i;
			if (i == 1 || ent->free || !ent->pvPrivateData || (!ent->v.modelindex && !ent->v.targetname))
				continue;
			at = ent->v.solid == SOLID_BSP || ent->v.solid == SOLID_TRIGGER ? (ent->v.absmin + ent->v.absmax) * 0.5f : ent->v.origin; // Doors have their place in the corners
		}
		if (const float away = (at - eyes).Length(); away < REACH)
			found.emplace_back(away, i);
	}
	const size_t all = found.size();
	const size_t shown = min(all, MOST);
	std::partial_sort(found.begin(), found.begin() + shown, found.end());

	text += Format("\nThings within %.0f units: %d%s\n", REACH, static_cast<int>(all), all > shown ? Format(", the %d closest", static_cast<int>(shown)).c_str() : "");
	for (size_t i = 0; i < shown; i++)
	{
		const auto &[away, index] = found[i];
		text += "  ";
		text += is_guest ? Format("#%d, %.0f away: ", index, away) + Seen(index) + "\n" : OfServer(*P::sv_edicts + index, index, away);
	}
	return text;
}
