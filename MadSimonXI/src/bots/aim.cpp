#include "bots_internal.hpp"

#include <algorithm>
#include <cstring>

#include "utils/ent_utils.hpp"

using namespace Bots;

//
// Where a bullet has to go, and whether it would get there. The box around a monster
// says little about its body: many of them stoop, and the flying one lies under a bed
// of iron. So this looks at the boxes of its bones, which are what bullets hit, too.
//

constexpr int Head = 1, Armor = 8; // Groups of the game. Nothing gets through the second one.

// What each skill makes of a gun, from Noob to Aimbot
static constexpr float c_spread[] = { 1.0f, 0.7f, 0.35f, 0.15f, 0.0f };	// Of what the gun spreads
static constexpr float c_steady[] = { 0.0f, 0.6f, 0.95f, 1.0f, 1.0f };	// How much of the kick it holds against
static constexpr float c_patience[] = { 0.0f, 0.0f, 0.5f, 0.9f, 1.5f };	// Seconds it waits for the head

using Bone_t = float[3][4];

// The engine works out the whole bone, but only tells where it begins.
static const Bone_t *BoneNow(edict_t *ent, int bone)
{
	static const Bone_t *const s_bones = []() -> const Bone_t *
		{
			const auto code = reinterpret_cast<const BYTE *>(G::Server.pfnGetBonePosition);
			return code && code[0x90] == 0x8B && code[0x91] == 0x8A ? reinterpret_cast<const Bone_t *>(*reinterpret_cast<BYTE *const *>(code + 0x92) - 12) : nullptr;
		}();
	static Bone_t s_plain;
	Vector origin, angles;
	G::Server.pfnGetBonePosition(ent, bone, origin, angles);
	if (s_bones)
		return s_bones + bone;
	for (int i = 0; i < 3; i++)
	{
		for (int j = 0; j < 3; j++)
			s_plain[i][j] = 0.0f; // Then the beginning has to do
		s_plain[i][3] = origin[i];
	}
	return &s_plain;
}

struct Body_t
{
	const mstudiobbox_t *boxes = nullptr;
	const mstudiobone_t *bones = nullptr;
	int count = 0;
	bool has_group = false; // Hits on the head count more

	explicit Body_t(edict_t *ent)
	{
		auto header = static_cast<const studiohdr_t *>(G::Server.pfnGetModelPtr(ent));
		if (!header || header->numhitboxes <= 0 || header->numhitboxes > 128)
			return;
		boxes = reinterpret_cast<const mstudiobbox_t *>(reinterpret_cast<const BYTE *>(header) + header->hitboxindex);
		bones = reinterpret_cast<const mstudiobone_t *>(reinterpret_cast<const BYTE *>(header) + header->boneindex);
		count = header->numhitboxes;
		has_group = std::any_of(boxes, boxes + count, [](auto &&box) { return box.group == Head; });
	}

	// Only some models say what their head is. The bones of the flying one have no names.
	bool IsHead(const mstudiobbox_t &box) const
	{
		if (has_group)
			return box.group == Head;
		const char *name = bones[box.bone].name;
		return strstr(name, "Head") || !strcmp(name, "head") || !strcmp(name, "joint11");
	}

	static float SizeOf(const mstudiobbox_t &box) { return (box.bbmax[0] - box.bbmin[0]) * (box.bbmax[1] - box.bbmin[1]) * (box.bbmax[2] - box.bbmin[2]); }
};

static Vector CenterOf(edict_t *ent, const mstudiobbox_t &box)
{
	const auto &bone = *BoneNow(ent, box.bone);
	Vector at;
	for (int i = 0; i < 3; i++)
	{
		at[i] = bone[i][3];
		for (int j = 0; j < 3; j++)
			at[i] += bone[i][j] * (box.bbmin[j] + box.bbmax[j]) * 0.5f;
	}
	return at;
}

// Whether any large part of it can be seen. The box of one that climbs through a window lies mostly
// inside the wall above, and the one of a dog in the stairs.
bool Bots::SeesPart(const Vector &eyes, edict_t *foe, const edict_t *skip, Vector &at)
{
	const Body_t body(foe);
	int best[4] = { -1, -1, -1, -1 };
	float sizes[4] = {};
	for (int i = 0; i < body.count; i++)
	{
		const float size = body.boxes[i].group == Armor ? 0.0f : Body_t::SizeOf(body.boxes[i]);
		const auto least = std::min_element(std::begin(sizes), std::end(sizes)) - std::begin(sizes);
		if (size > sizes[least])
			sizes[least] = size, best[least] = i;
	}
	for (int box : best)
	{
		if (box < 0)
			continue;
		at = CenterOf(foe, body.boxes[box]);
		if (Sees(eyes, at, skip))
			return true;
	}
	return false;
}

// Picks what to aim at: the head if it can be hit, or else the largest part that can.
bool Bots::FindSpot(Bot_t &bot, edict_t *foe)
{
	auto ent = bot.Ent();
	const Vector eyes = Eyes(ent);
	const Body_t body(foe);
	const bool wants_head = TalentOf(bot).head;
	bot.spot = -1;
	bot.spot_up = 0.0f;
	bot.is_head = false;

	auto can_hit = [&](const Vector &at, bool is_head)
		{
			TraceResult tr;
			G::Server.pfnTraceLine(eyes, eyes + (at - eyes) * 1.2f, dont_ignore_monsters, ent, &tr);
			return tr.pHit == foe && tr.iHitgroup != Armor && (!is_head || !body.has_group || tr.iHitgroup == Head);
		};
	if (!body.count)
		return can_hit(Middle(foe), false);

	struct Try_t { int box; float score; bool is_head; };
	Try_t tries[128];
	int count = 0;
	for (int i = 0; i < body.count; i++)
	{
		const auto &box = body.boxes[i];
		if (box.group == Armor)
			continue;
		const bool is_head = body.IsHead(box);
		if (is_head && !wants_head)
			continue;
		// Chest and stomach are easier to hit than arms and legs
		tries[count++] = { i, Body_t::SizeOf(box) * (box.group == 2 || box.group == 3 ? 3.0f : 1.0f) + (is_head ? 1e9f : 0.0f), is_head };
	}
	std::sort(tries, tries + count, [](auto &&a, auto &&b) { return a.score > b.score; });
	for (int i = 0; i < min(count, 6); i++)
	{
		const Vector at = CenterOf(foe, body.boxes[tries[i].box]);
		// A head behind something often looks over it.
		for (float up : { 0.0f, 3.0f })
		{
			if ((up && !tries[i].is_head) || !can_hit(at + Vector(0.0f, 0.0f, up), tries[i].is_head))
				continue;
			bot.spot = tries[i].box;
			bot.spot_up = up;
			bot.is_head = tries[i].is_head;
			return true;
		}
	}
	return false;
}

// Where it is in this very moment, as the bones move all the time
Vector Bots::SpotNow(const Bot_t &bot, edict_t *foe)
{
	const Body_t body(foe);
	if (bot.spot < 0 || bot.spot >= body.count)
		return Middle(foe);
	return CenterOf(foe, body.boxes[bot.spot]) + Vector(0.0f, 0.0f, bot.spot_up);
}

// A bullet is only worth it if it hits somebody. The good ones wait a moment for the head.
bool Bots::IsWorthIt(Bot_t &bot, edict_t *foe)
{
	auto ent = bot.Ent();
	const Vector eyes = Eyes(ent), dir = Forward(bot.view);
	TraceResult tr;
	G::Server.pfnTraceLine(eyes, eyes + dir * 4096.0f, dont_ignore_monsters, ent, &tr);
	bot.shot_at = tr.vecEndPos;
	bot.shot_time = Now();

	const bool is_hit = tr.pHit && tr.iHitgroup != Armor && (tr.pHit == foe || (IsFoe(tr.pHit) && MayFight(tr.pHit)));
	if (!is_hit)
	{
		bot.body_since = 0.0f;
		return false;
	}
	if (!bot.is_head || tr.pHit != foe || tr.iHitgroup == Head || !Body_t(foe).has_group)
		return true;
	if (!bot.body_since)
		bot.body_since = Now();
	const bool is_urgent = (Middle(foe) - eyes).Length() < 110.0f;
	return Now() - bot.body_since > c_patience[TalentOf(bot).wits] * (is_urgent ? 0.3f : 1.0f);
}

float Bots::SpreadOf(const Bot_t &bot) { return c_spread[TalentOf(bot).wits]; }

// A player of the game has just pulled the trigger, and his gun kicks. A good one holds against it.
void Bots::SteadyShot(const void *player, unsigned shots, const Vector &from, Vector &aim, Vector &spread)
{
	const auto it = std::find_if(gBots.begin(), gBots.end(), [=](auto &&bot) { auto ent = bot->is_client ? bot->Ent() : nullptr; return ent && ent->pvPrivateData == player; });
	if (it == gBots.end())
		return;
	const auto &bot = **it;
	// It has made a step since it aimed.
	const Vector meant = Now() - bot.shot_time < 0.1f && (bot.shot_at - from).Length() > 1.0f ? (bot.shot_at - from).Normalize() : Forward(bot.view);
	aim = (aim + (meant - aim) * c_steady[TalentOf(bot).wits]).Normalize();
	spread = spread * (shots > 1 ? 0.5f + 0.5f * SpreadOf(bot) : SpreadOf(bot));
}
