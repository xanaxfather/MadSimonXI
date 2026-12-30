#include "bots_internal.hpp"

#include <algorithm>
#include <cstring>

#include "picture/picture_internal.hpp"
#include "utils/ent_utils.hpp"

using namespace Bots;

//
// What they carry: a light where it is dark, and things for the player. Only players
// have pockets for puzzle items, so what a bot finds stays the item of the map, goes
// along in its hand, and is used by the player when it is handed over.
//

// Light

// Called while the picture is drawn: when a game is loaded, the server runs before
// the client has a map whose light it could look at.
void Bots::MeasureLight()
{
	for (auto &&bot : gBots)
	{
		auto ent = bot->Ent();
		if (!ent || (Now() < bot->dark_check && bot->dark_check < Now() + 1.0f))
			continue;
		bot->dark_check = Now() + 0.5f;
		float color[3] = {};
		G::Engine.pTriAPI->LightAtPoint(Middle(ent), color);
		const float bright = max(max(color[0], color[1]), color[2]);
		bot->is_dark = bright < (bot->is_dark ? 46.0f : 30.0f);
	}
}

void Bots::TendLight(Bot_t &bot)
{
	// Big guns need both hands.
	bot.has_light = gLight->value > 0.0f && IsBotUp(bot) && TalentOf(bot).wits && bot.is_dark && !(bot.target && HoldsBigGun(bot));
}

// The light of the game itself, as other players have it: a cone with the picture of the lamp.
// Picture::ImproveFlashlight() treats it like that of Simon.
void Bots::DrawLights()
{
	using Allocate_t = Picture::Light_t *(__cdecl *)(int);
	static const auto s_client = reinterpret_cast<BYTE *>(M::GetClient().Handle);
	static const bool s_is_known = s_client && !memcmp(s_client + 0x5C0F0, "\x55\x8B\xEC", 3);
	static cvar_t *const s_low = G::Engine.pfnGetCvarPointer("cl_lowflashlight");
	if (!s_is_known)
		return;
	int number = 0;
	for (auto &&bot : gBots)
	{
		number++;
		auto ent = bot->Ent();
		if (!bot->has_light || !ent)
			continue;
		const Vector dir = Forward(bot->view), side(dir.y, -dir.x, 0.0f), eyes = Eyes(ent);
		TraceResult tr;
		G::Server.pfnTraceLine(eyes, eyes + dir * 18.0f - side * 7.0f - Vector(0.0f, 0.0f, 10.0f), ignore_monsters, ent, &tr);

		auto light = reinterpret_cast<Allocate_t>(s_client + 0x5C0F0)(-600 - number);
		if (!light)
			return;
		light->origin = eyes + (tr.vecEndPos - eyes) * 0.9f;
		light->angles = Vector(bot->view.x, bot->view.y, 0.0f);
		light->radius = 700.0f;
		light->color = Vector(0.7f, 0.65f, 0.65f);
		light->die = G::Engine.GetClientTime() + 0.1f;
		light->cone[0] = light->cone[1] = 50.0f;
		strcpy_s(light->picture, s_low && s_low->value == 1.0f ? "gfx/low/flashlight2.tga" : "gfx/flashlight2.tga");
	}
}

// Things for the player

static bool IsGift(const Bot_t &bot, const edict_t *item)
{
	if (!item || item->v.owner || !item->v.model || (item->v.effects & EF_NODRAW) || item->v.solid == SOLID_NOT || (item->v.flags & FL_KILLME))
		return false;
	const char *name = U::Ent::Str(item->v.classname);
	if (!strcmp(name, "item_key"))
		return !(item->v.spawnflags & 3); // The tapes and the package are for the player alone
	// In co-op they need the rest for themselves.
	return !bot.is_client && (!strncmp(name, "ammo_", 5) || !strcmp(name, "weapon_syringe"));
}

static void Drop(Bot_t &bot, const Vector *there)
{
	auto item = bot.gift.Get();
	if (item && bot.carries)
	{
		item->v.solid = bot.gift_solid;
		item->v.movetype = bot.gift_movetype;
		item->v.velocity = Vector(0.0f, 0.0f, 0.0f);
		G::Server.pfnSetOrigin(item, there ? *there : bot.gift_home);
	}
	bot.carries = false;
}

void Bots::PutBack(Bot_t &bot)
{
	Drop(bot, nullptr);
	bot.gift = {};
}

static void Hand(Bot_t &bot, edict_t *leader)
{
	auto item = bot.gift.Get();
	const Vector feet = Feet(bot.Ent()) + Vector(0.0f, 0.0f, 4.0f);
	Drop(bot, &feet);
	bot.gift = {};
	bot.gift_look = Now() + 5.0f;
	Say(bot, SAY_GIFT);

	U::Ent::PickUp(item, leader);

	// His pockets are full. It stays in front of him, and nobody touches it again.
	bot.old_gift.Set(item->free || (item->v.flags & FL_KILLME) ? nullptr : item);
}

void Bots::BringThis(Bot_t &bot, edict_t *item)
{
	PutBack(bot);
	bot.gift.Set(item);
	bot.gift_since = Now();
}

bool Bots::CanBring(const Bot_t &bot, const edict_t *item) { return IsGift(bot, item); }

static edict_t *FindGift(const Bot_t &bot, const edict_t *leader)
{
	const int mode = static_cast<int>(gFetch->value);
	auto ent = bot.Ent();
	edict_t *best = nullptr;
	float best_dist = 500.0f;
	for (int i = (*P::gGlobals)->maxClients + 1; i < U::Ent::Count(); i++)
	{
		auto item = U::Ent::Get(i);
		if (!item || item == bot.old_gift.Get() || !IsGift(bot, item))
			continue;
		const float dist = (item->v.origin - Middle(ent)).Length();
		// What the player has not taken, he leaves behind.
		if (dist > best_dist || (mode == 1 && (item->v.origin - Middle(leader)).Length() < 300.0f)
			|| std::any_of(gBots.begin(), gBots.end(), [&](auto &&other) { return other->gift.Get() == item; }))
			continue;
		if (!Sees(Eyes(ent), item->v.origin + Vector(0.0f, 0.0f, 6.0f), ent))
			continue;
		best = item;
		best_dist = dist;
	}
	return best;
}

bool Bots::Fetch(Bot_t &bot, edict_t *leader, Command_t &command)
{
	if (!leader || !IsUp(leader))
		return false;
	auto item = bot.gift.Get();
	if (!item)
	{
		bot.carries = false;
		if (gFetch->value <= 0.0f || Now() < bot.gift_look)
			return false;
		bot.gift_look = Now() + 1.0f;
		item = FindGift(bot, leader);
		if (!item)
			return false;
		BringThis(bot, item);
	}

	auto ent = bot.Ent();
	if (bot.carries)
	{
		if ((Middle(leader) - Middle(ent)).Length() < 84.0f && !(leader->v.flags & FL_FROZEN))
			Hand(bot, leader);
		else
			Follow(bot, leader, 60.0f, command);
		return bot.carries;
	}

	// Taken by somebody else, or there is no way to it
	if (!IsGift(bot, item) || Now() - bot.gift_since > 9.0f)
	{
		bot.old_gift.Set(item);
		bot.gift = {};
		return false;
	}
	const Vector way = item->v.origin - Middle(ent);
	if (Vector(way.x, way.y, 0.0f).Length() < 50.0f && fabsf(way.z) < 70.0f)
	{
		bot.carries = true;
		bot.gift_home = item->v.origin;
		bot.gift_solid = item->v.solid;
		bot.gift_movetype = item->v.movetype;
		item->v.solid = SOLID_NOT;
		item->v.movetype = MOVETYPE_NONE;
		bot.lost_since = 0.0f;
	}
	else
	{
		WalkTo(bot, item->v.origin, 30.0f, command);
	}
	return true;
}

void Bots::CarryGift(Bot_t &bot)
{
	auto item = bot.carries ? bot.gift.Get() : nullptr;
	if (!item)
		return;
	if (!IsBotUp(bot))
		return PutBack(bot);
	const Vector ahead = Forward(Vector(0.0f, bot.view.y, 0.0f));
	G::Server.pfnSetOrigin(item, Middle(bot.Ent()) + ahead * 17.0f + Vector(-ahead.y, ahead.x, 0.0f) * 7.0f);
}

// A saved game must not know that somebody had it in his hand.
Bots::AtHome_t::AtHome_t(edict_t *item)
{
	for (auto &&bot : gBots)
	{
		if (!bot->carries || bot->gift.Get() != item)
			continue;
		m_item = item;
		m_origin = item->v.origin;
		m_solid = std::exchange(item->v.solid, bot->gift_solid);
		m_movetype = std::exchange(item->v.movetype, bot->gift_movetype);
		G::Server.pfnSetOrigin(item, bot->gift_home);
	}
}

Bots::AtHome_t::~AtHome_t()
{
	if (!m_item)
		return;
	m_item->v.solid = m_solid;
	m_item->v.movetype = m_movetype;
	G::Server.pfnSetOrigin(m_item, m_origin);
}
