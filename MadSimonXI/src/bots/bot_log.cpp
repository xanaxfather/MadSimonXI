#include "bots_internal.hpp"

#include <map>

#include "log/black_box.hpp"
#include "log/problems.hpp"
#include "log/session_log.hpp"
#include "utils/ent_utils.hpp"
#include "utils/text_utils.hpp"

//
// What the bots do, and why. Looked at once in a second, and only what has changed is written.
//

using namespace Bots;
using U::Text::Format;

static std::string NameOf(edict_t *ent) { return Format("%s #%d", U::Ent::Str(ent->v.classname), U::Ent::IndexOf(ent)); }

static const char *HeldBy(const Bot_t &bot)
{
	if (!bot.is_client)
		return HandsOf(bot);
	const auto ent = const_cast<Bot_t &>(bot).Ent();
	const auto held = ent ? U::Ent::HeldItem(ent) : nullptr;
	return held && held->pev ? U::Ent::Str(held->pev->classname) : "nothing";
}

static std::string Doing(Bot_t &bot)
{
	if (!bot.Ent())
		return *bot.why ? std::string("is not here: ") + bot.why : "is not here";
	if (!IsBotUp(bot))
		return "is down";
	if (bot.is_reviving)
		return bot.is_helping ? "helps somebody up" : "is on the way to somebody who is down";
	if (bot.lure_since > 0.0f && bot.flight > 0.0f)
		return "lures an enemy away";
	if (const auto foe = bot.target.Get())
		return "fights " + NameOf(foe) + (bot.can_hit ? "" : ", no free line of fire");
	if (const auto item = bot.item.Get())
		return "gets " + NameOf(item);
	if (bot.carries)
		return "brings something";
	if (Now() < bot.heal_until)
		return "heals itself";
	if (bot.is_ashore)
		return "waits on land, the player dives";
	return bot.order == ORDER_WAIT ? "waits, as ordered" : "follows";
}

void Bots::NoteWarp(const Bot_t &bot, const Vector &from, const Vector &to, const char *reason)
{
	Session::Detail(Session::BOT, "%s jumps %.0f units to the one it follows: %s. From %.0f %.0f %.0f", bot.name.c_str(), (to - from).Length(), reason, from.x, from.y, from.z);
}

std::string Bots::Report()
{
	std::string text;
	for (auto &&bot : gBots)
	{
		const auto ent = bot->Ent();
		const auto leader = LeaderOf(*bot);
		text += Format("  %s: %s, holds %s", bot->name.c_str(), Doing(*bot).c_str(), HeldBy(*bot));
		if (ent)
			text += Format(", #%d, health %.0f, %.0f away from the one it follows, stuck for %.1f s, %d steps of a way left%s%s%s", U::Ent::IndexOf(ent), bot->is_client ? ent->v.health : static_cast<float>(bot->health),
				leader ? (leader->v.origin - ent->v.origin).Length() : -1.0f, bot->stuck_total, static_cast<int>(bot->path.size()) - static_cast<int>(min(bot->path_step, bot->path.size())),
				bot->lost_since ? Format(", lost for %.1f s", Now() - bot->lost_since).c_str() : "", bot->has_light ? ", with a light" : "", bot->is_client ? ", a player" : ", an ally of the story");
		text += "\n";
	}
	return text;
}

void Bots::Watch()
{
	struct Seen_t
	{
		std::string doing, held;
		int stuck = 0;
		float stuck_told = -100.0f, warp = 0.0f;
		int warps = 0, looks = 0;
	};
	static std::map<int, Seen_t> s_seen;
	if (gBots.empty())
		return s_seen.clear();

	for (auto &&bot : gBots)
	{
		auto &seen = s_seen[bot->id];
		if (auto doing = Doing(*bot); doing != seen.doing)
		{
			const bool is_important = doing == "is down" || seen.doing == "is down" || seen.doing.empty() || doing.starts_with("is not here");
			const auto ent = bot->Ent();
			const auto text = Format("%s %s%s", bot->name.c_str(), doing.c_str(), ent ? Format(", at %.0f %.0f %.0f, health %.0f", ent->v.origin.x, ent->v.origin.y, ent->v.origin.z, bot->is_client ? ent->v.health : static_cast<float>(bot->health)).c_str() : "");
			if (is_important)
				Session::Note(Session::BOT, "%s", text.c_str());
			else
				Session::Detail(Session::BOT, "%s", text.c_str());
			seen.doing = std::move(doing);
		}
		if (const std::string held = HeldBy(*bot); held != seen.held)
		{
			Session::Detail(Session::BOT, "%s holds %s", bot->name.c_str(), held.c_str());
			seen.held = held;
		}

		// Jumping to the player again and again helps nobody.
		if (bot->last_warp != seen.warp && Now() - bot->last_warp < 1.5f)
			seen.warps++;
		seen.warp = bot->last_warp;
		if (++seen.looks % 60 == 0)
			seen.warps = 0;
		const auto leader = LeaderOf(*bot);
		const bool is_away = leader && bot->Ent() && (leader->v.origin - bot->Ent()->v.origin).Length() > 250.0f; // Close to him they only push each other around
		const bool is_stuck = is_away && bot->Ent() && IsBotUp(*bot) && bot->order != ORDER_WAIT && (bot->stuck_total > 8.0f || (bot->lost_since && Now() - bot->lost_since > 15.0f));
		seen.stuck = is_stuck || seen.warps > 8 ? seen.stuck + 1 : 0;
		if (seen.stuck == 3 && (Now() - seen.stuck_told > 120.0f || Now() < seen.stuck_told))
		{
			seen.stuck_told = Now();
			Problems::Report(("bot " + bot->name).c_str(), Format("The bot %s can not get to the one it follows. It %s, stuck for %.0f s, %d jumps in a minute", bot->name.c_str(), seen.doing.c_str(), bot->stuck_total, seen.warps));
		}
	}
}
