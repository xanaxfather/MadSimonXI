#include "bots_internal.hpp"

#include <algorithm>
#include <cstring>

#include "chaos/events.hpp"
#include "common/settings.hpp"
#include "entities/entity_editor.hpp"
#include "npc/npc.hpp"
#include "utils/ent_utils.hpp"

using namespace Bots;

std::vector<std::unique_ptr<Bot_t>> Bots::gBots;
cvar_t *Bots::gCount, *Bots::gStory, *Bots::gSkill, *Bots::gStyle, *Bots::gDistance, *Bots::gLoadout, *Bots::gLoot, *Bots::gRevive, *Bots::gMedic, *Bots::gDamage, *Bots::gImmortal,
	*Bots::gCatchUp, *Bots::gTalk, *Bots::gNames, *Bots::gHoldFire, *Bots::gHunted, *Bots::gRunnerHunts, *Bots::gCrazyHunts, *Bots::gHurtBots, *Bots::gHurtPlayer, *Bots::gLight, *Bots::gFetch, *Bots::gChaos, *Bots::gShare, *Bots::gSupplies, *Bots::gDual;

static int gNextId = 1;
static float gNow, gPassed, gNextAppear;
static bool gIsMapRunning;

static constexpr Talent_t c_talents[] = {
	//  name      reaction turn    error pause  sight    view    strafe heal  panic  head   tidy   wits
	{ "Noob",	  0.90f, 170.0f, 7.0f, 0.50f,  800.0f,  55.0f, 0.0f, 30.0f, 0.55f, false, false, 0 },
	{ "Rookie",	  0.50f, 270.0f, 3.0f, 0.25f, 1200.0f,  65.0f, 0.2f, 45.0f, 0.20f, false, false, 1 },
	{ "Regular",  0.24f, 540.0f, 1.0f, 0.08f, 2000.0f,  90.0f, 0.6f, 60.0f, 0.02f, true,  true,  2 },
	{ "Veteran",  0.08f, 1000.0f, 0.2f, 0.02f, 3200.0f, 140.0f, 0.9f, 70.0f, 0.00f, true, true,  3 },
	{ "Aimbot",	  0.00f, 9000.0f, 0.0f, 0.00f, 4096.0f, 181.0f, 1.0f, 75.0f, 0.00f, true, true,  4 },
};

// Small things

void Ref_t::Set(const edict_t *ent)
{
	index = ent ? U::Ent::IndexOf(ent) : 0;
	serial = ent ? ent->serialnumber : 0;
}

edict_t *Ref_t::Get() const
{
	auto ent = index > 0 ? U::Ent::Get(index) : nullptr;
	return ent && ent->serialnumber == serial && ent->pvPrivateData && !(ent->v.flags & FL_KILLME) ? ent : nullptr;
}

float Bots::Now() { return gNow; }
float Bots::Passed() { return gPassed; }
float Bots::Random(float low, float high) { return G::Server.pfnRandomFloat(low, high); }
bool Bots::IsCoop() { return *P::sv_edicts && (*P::gGlobals)->maxClients > 1; }
Vector Bots::Middle(const edict_t *ent) { return (ent->v.absmin + ent->v.absmax) * 0.5f; }
Vector Bots::Eyes(const edict_t *ent) { return ent->v.origin + ent->v.view_ofs; }
Vector Bots::Feet(const edict_t *ent) { return ent->v.origin + Vector(0.0f, 0.0f, ent->v.mins.z); }

Vector Bots::Forward(const Vector &angles)
{
	const float pitch = angles.x * static_cast<float>(M_PI) / 180.0f, yaw = angles.y * static_cast<float>(M_PI) / 180.0f;
	return Vector(cosf(pitch) * cosf(yaw), cosf(pitch) * sinf(yaw), -sinf(pitch));
}

Vector Bots::AnglesTo(const Vector &from, const Vector &to)
{
	const Vector way = to - from;
	const float flat = sqrtf(way.x * way.x + way.y * way.y);
	return Vector(atan2f(-way.z, flat) * 180.0f / static_cast<float>(M_PI), atan2f(way.y, way.x) * 180.0f / static_cast<float>(M_PI), 0.0f);
}

float Bots::Difference(float a, float b)
{
	return remainderf(a - b, 360.0f);
}

float Bots::TurnTo(float from, float to, float most)
{
	return remainderf(from + std::clamp(Difference(to, from), -most, most), 360.0f);
}

bool Bots::Sees(const Vector &from, const Vector &to, const edict_t *skip)
{
	TraceResult tr;
	G::Server.pfnTraceLine(from, to, ignore_monsters, const_cast<edict_t *>(skip), &tr);
	return tr.flFraction > 0.98f && !tr.fStartSolid;
}

Bot_t *Bots::BotOf(const edict_t *ent)
{
	for (auto &&bot : gBots)
	{
		if (ent && bot->Ent() == ent)
			return bot.get();
	}
	return nullptr;
}

bool Bots::IsCompanion(const edict_t *ent)
{
	if (gBots.empty() || !ent)
		return false;
	auto bot = BotOf(ent);
	return bot && !bot->is_client;
}

static bool IsPlayerBot(const edict_t *ent)
{
	return ent && IsCoop() && (ent->v.flags & FL_FAKECLIENT);
}

bool Bots::MayHurt(const edict_t *victim, const edict_t *attacker)
{
	if (gBots.empty() || !attacker || attacker == victim)
		return true;
	if (AreSpared(attacker, victim))
		return false; // Not even by a blow that was meant for somebody else
	const bool from_bot = IsPlayerBot(attacker) || IsCompanion(attacker);
	if (!(victim->v.flags & FL_CLIENT) && !IsCompanion(victim))
		return true;
	if (IsPlayerBot(victim) || IsCompanion(victim))
		return from_bot ? false : !(attacker->v.flags & FL_CLIENT) || gHurtBots->value > 0.0f;
	return !from_bot || gHurtPlayer->value > 0.0f;
}

Bots::Hurt_t::Hurt_t(edict_t *victim, const edict_t *attacker)
{
	if (gBots.empty() || victim == attacker || IsPlayerBot(victim) || !IsPlayerBot(attacker))
		return;
	m_victim = victim;
	victim->v.flags |= FL_FAKECLIENT;
}

Bots::Hurt_t::~Hurt_t()
{
	if (m_victim)
		m_victim->v.flags &= ~FL_FAKECLIENT;
}

Bots::Kill_t::Kill_t(const edict_t *victim, const edict_t *attacker)
{
	if (gBots.empty() || !attacker || victim->v.deadflag != DEAD_NO || victim->v.health <= 0.0f || (!IsPlayerBot(attacker) && !IsCompanion(attacker)))
		return;
	m_victim = victim;
	m_attacker = attacker;
	m_takes = victim->v.takedamage;
}

Bots::Kill_t::~Kill_t()
{
	// A body gets new health at once, and is only marked as dead when it thinks again.
	if (!m_victim || (m_victim->v.takedamage == m_takes && m_victim->v.deadflag == DEAD_NO && m_victim->v.health > 0.0f))
		return;
	if (auto bot = BotOf(m_attacker))
	{
		bot->kills++;
		Say(*bot, SAY_KILL, 0.4f);
	}
}

bool Bots::IsPerson(const edict_t *ent)
{
	return ent && ent->pvPrivateData && (ent->v.flags & FL_CLIENT) && !(ent->v.flags & FL_FAKECLIENT) && ent->v.fuser4 == 0.0f;
}

bool Bots::IsUp(const edict_t *ent) { return ent->v.deadflag == DEAD_NO && ent->v.health > 0.0f; }

bool Bots::IsBotUp(const Bot_t &bot)
{
	auto ent = bot.Ent();
	return ent && (bot.is_client ? IsUp(ent) : !bot.is_down);
}

const Talent_t &Bots::TalentOf(const Bot_t &bot)
{
	int skill = bot.skill >= 0 ? bot.skill : static_cast<int>(gSkill->value);
	if (skill >= SKILL_MIXED)
		skill = bot.luck_skill;
	return c_talents[std::clamp(skill, 0, static_cast<int>(SKILL_AIMBOT))];
}

const char *Bots::SkillName(int skill)
{
	return skill < 0 ? "Like all" : skill >= SKILL_MIXED ? "Mixed" : c_talents[skill].name;
}

Style_t Bots::StyleOf(const Bot_t &bot)
{
	const int style = static_cast<int>(gStyle->value);
	return style >= STYLE_BALANCED && style <= STYLE_BOLD ? static_cast<Style_t>(style) : bot.style;
}

edict_t *Bots::LeaderOf(const Bot_t &bot)
{
	auto ent = bot.Ent();
	auto now = U::Ent::Get(bot.trail);
	if (ent && bot.trail > 0 && IsPerson(now) && IsUp(now) && (now->v.origin - ent->v.origin).Length() < 1200.0f)
		return now;

	edict_t *best = nullptr;
	float best_dist = 1e9f;
	for (int i = 1; i <= (*P::gGlobals)->maxClients; i++)
	{
		auto other = U::Ent::Get(i);
		if (!IsPerson(other))
			continue;
		const float dist = (ent ? (other->v.origin - ent->v.origin).Length() : 0.0f) + (IsUp(other) ? 0.0f : 1e6f);
		if (dist < best_dist)
		{
			best = other;
			best_dist = dist;
		}
	}
	return best;
}

// The hands in the water of the co-op campaign, which the game does not count as monsters. They
// can only be hurt when they are out. The one of Simon's story can not be killed.
static bool IsWatroOut(const edict_t *ent)
{
	return IsCoop() && ent->v.iuser1 && !ent->v.iuser2 && !strcmp(U::Ent::Str(ent->v.classname), "monster_watro");
}

bool Bots::IsFoe(const edict_t *ent)
{
	if (!ent || !ent->pvPrivateData || (!(ent->v.flags & FL_MONSTER) && !IsWatroOut(ent)) || (ent->v.flags & (FL_CLIENT | FL_KILLME | FL_GODMODE)) || ent->v.deadflag != DEAD_NO || ent->v.health <= 0.0f
		|| ent->v.takedamage == DAMAGE_NO || (ent->v.effects & EF_NODRAW) || (ent->v.rendermode != kRenderNormal && ent->v.renderamt < 10.0f) 
		|| (!Chaos::IsMonsterName(U::Ent::Str(ent->v.classname)) && strcmp(U::Ent::Str(ent->v.classname), "roofboss_head") && strcmp(U::Ent::Str(ent->v.classname), "monster_nerd")))
		return false; // The last one is the bed that flies
	if (IsCoop())
		return true;
	const char *side = Npc::SideName(ent);
	return strcmp(side, "Allied") && strcmp(side, "Passive") && !Npc::IsFrozen(ent);
}

// Who is there

Bot_t &Bots::NewBot()
{
	auto bot = std::make_unique<Bot_t>();
	bot->id = gNextId++;
	bot->name = NewName();
	bot->luck_skill = static_cast<int>(Random(0.0f, 3.99f));
	bot->style = static_cast<Style_t>(1 + static_cast<int>(Random(0.0f, 2.99f)));

	// Not the same officer twice
	const int first = static_cast<int>(Random(0.0f, 3.99f));
	for (int i = 0; i < 4; i++)
	{
		bot->look = 1 + (first + i) % 4;
		if (std::none_of(gBots.begin(), gBots.end(), [&](auto &&other) { return other->look == bot->look; }))
			break;
	}
	return *gBots.emplace_back(std::move(bot));
}

// Only who it is stays the same on the next map.
void Bots::Forget(Bot_t &bot)
{
	Bot_t fresh;
	fresh.id = bot.id;
	fresh.name = bot.name;
	fresh.skill = bot.skill;
	fresh.luck_skill = bot.luck_skill;
	fresh.style = bot.style;
	fresh.look = bot.look;
	fresh.kills = bot.kills;
	fresh.weapon = bot.weapon;
	fresh.health = max(bot.health, 40.0f);
	bot = std::move(fresh);
}

void Bots::OnMapStart()
{
	ResetTrails();
	ForgetTalk();
	ForgetDangers();
	for (auto &&bot : gBots)
		Forget(*bot);
	std::erase_if(gBots, [](auto &&bot) { return bot->is_leaving; });
	gIsMapRunning = true;
	gNextAppear = 0.0f;
	gNow = 0.0f;
	if (!IsCoop())
		Wanted() = 0;
}

void Bots::OnMapEnd()
{
	gIsMapRunning = false;
	for (auto &&bot : gBots)
		bot->body = {};
}

static bool IsMenuMap()
{
	const char *map = STRING((*P::gGlobals)->mapname);
	return !strncmp(map, "c_game_menu", 11) || !strcmp(map, "c_difficulty_settings") || !strcmp(map, "c_unlockables") || !strcmp(map, "c_server_settings");
}

// Simon comes home alone. All five endings start in his house.
static bool IsEnding() { return !strncmp(STRING((*P::gGlobals)->mapname), "c_ending", 8); }

static void UpdateStory()
{
	const int wanted = IsEnding() ? 0 : std::clamp(static_cast<int>(gStory->value), 0, MaxBots);
	while (static_cast<int>(gBots.size()) > wanted)
	{
		Vanish(*gBots.back());
		gBots.pop_back();
	}
	if (!wanted)
		return;
	while (static_cast<int>(gBots.size()) < wanted)
		NewBot();

	auto me = U::Ent::Get(1);
	if (!IsPerson(me) || !IsUp(me) || me->v.movetype == MOVETYPE_NOCLIP || Now() < 1.0f || Now() < gNextAppear)
		return;

	// Whatever happened to it, a scene, a script or another map: it comes back.
	for (auto &&bot : gBots)
	{
		if (bot->Ent())
			continue;
		gNextAppear = Now() + 0.4f;
		if (!(me->v.flags & FL_ONGROUND))
			return;
		const bool is_new = bot->born == 0.0f && bot->kills == 0;
		if (Appear(*bot, me) && is_new)
			Say(*bot, SAY_HELLO, 0.7f);
		return;
	}
}

// Whoever got lost comes to the player
static void StayTogether(Bot_t &bot)
{
	if (bot.order == ORDER_WAIT || Now() - bot.last_warp < 1.0f || bot.is_reviving)
		return;
	auto ent = bot.Ent();
	auto leader = LeaderOf(bot);
	if (!leader || !IsUp(leader) || !IsBotUp(bot) || leader->v.movetype == MOVETYPE_NOCLIP)
		return;

	const float dist = (Middle(leader) - Middle(ent)).Length();
	if (IsSwimming(leader))
	{
		// He dives. They stay on land until he is back, wherever that is.
		bot.is_ashore = true;
		bot.closer_at = Now();
		bot.stuck_total = bot.lost_since = 0.0f;
		return;
	}
	if (bot.is_ashore && (leader->v.flags & FL_ONGROUND))
	{
		bot.is_ashore = false;
		if (dist > 250.0f || !Sees(Eyes(ent), Eyes(leader), ent))
		{
			if (!CatchUp(bot))
				bot.is_ashore = true;
			return;
		}
	}
	const int mode = static_cast<int>(gCatchUp->value);
	const float patience = mode >= 2 ? 0.4f : 1.0f;
	const bool is_far = dist > (mode >= 2 ? 900.0f : 1500.0f);
	const bool is_stuck = mode > 0 && dist > 150.0f && bot.stuck_total > 4.0f * patience;
	const bool is_lost = mode > 0 && dist > 150.0f && bot.lost_since && Now() - bot.lost_since > 4.0f * patience;
	const bool is_in_wall = !Fits(Feet(ent), true) || (IsDeep(Feet(ent)) && !IsDeep(Feet(leader)));

	// Jumping and stepping aside in front of something is no way ahead.
	if (dist < max(150.0f, gDistance->value * 1.3f) || dist < bot.closest - 32.0f || dist > bot.closest + 200.0f || bot.target || bot.item)
	{
		bot.closest = dist;
		bot.closer_at = Now();
	}
	const bool is_no_closer = mode > 0 && Now() - bot.closer_at > 5.0f * patience;
	if (is_far || is_stuck || is_lost || is_in_wall || is_no_closer)
	{
		if (!CatchUp(bot, nullptr, is_far ? "too far away" : is_in_wall ? "it is in a wall" : is_stuck ? "it is stuck" : is_lost ? "it finds no way" : "it gets no closer"))
			bot.last_warp = Now() - 0.5f; // No room there, soon again
	}
}

// Chaos

void Bots::PushAll(const Vector &velocity)
{
	if (gChaos->value <= 0.0f)
		return;
	for (auto &&bot : gBots)
	{
		auto ent = bot->Ent();
		if (!ent || !IsBotUp(*bot))
			continue;
		if (bot->is_client)
		{
			ent->v.velocity = ent->v.velocity + velocity;
			if (velocity.z > 0.0f)
				ent->v.flags &= ~FL_ONGROUND;
			continue;
		}
		bot->speed = bot->speed + Vector(velocity.x, velocity.y, 0.0f);
		if (velocity.z != 0.0f)
		{
			bot->fall += velocity.z;
			bot->on_ground &= velocity.z < 0.0f;
		}
	}
}

void Bots::HurtAll(float damage, bool may_kill)
{
	if (gChaos->value <= 0.0f)
		return;
	for (auto &&bot : gBots)
	{
		auto ent = bot->Ent();
		if (!ent || !IsBotUp(*bot))
			continue;
		const float health = bot->is_client ? ent->v.health : bot->health;
		const float taken = may_kill && !bot->is_client ? damage : min(damage, health - 1.0f); // Players of a co-op game only die by the rules of the game
		if (taken > 0.0f)
			ent->v.health -= taken;
	}
}

void Bots::HealAll(float amount)
{
	if (gChaos->value <= 0.0f)
		return;
	for (auto &&bot : gBots)
	{
		auto ent = bot->Ent();
		if (!ent || !IsBotUp(*bot))
			continue;
		auto &health = bot->is_client ? ent->v.health : bot->health;
		health = std::clamp(health + amount, 1.0f, max(health, 100.0f));
	}
}

// The events that take over the keys and the mouse of the player
static void Confuse(Bot_t &bot, Command_t &command)
{
	if (gChaos->value <= 0.0f || command.climb != 0.0f || !Chaos::IsSteering())
		return;
	const Vector ahead = Forward(Vector(0.0f, bot.view.y, 0.0f)), right(ahead.y, -ahead.x, 0.0f);
	float forward = DotProduct(command.move, ahead) * command.speed, side = DotProduct(command.move, right) * command.speed;
	int buttons = (command.attack ? IN_ATTACK : 0) | (command.jump ? IN_JUMP : 0) | (command.duck ? IN_DUCK : 0) | (command.reload ? IN_RELOAD : 0);
	Chaos::Steer(forward, side, buttons);
	Chaos::Turn(bot.view);

	const Vector way = ahead * forward + right * side;
	command.speed = min(way.Length(), 330.0f);
	command.move = command.speed > 1.0f ? way.Normalize() : Vector(0.0f, 0.0f, 0.0f);
	command.attack = (buttons & IN_ATTACK) != 0;
	command.jump = (buttons & IN_JUMP) != 0;
	command.duck = (buttons & IN_DUCK) != 0;
	command.reload = (buttons & IN_RELOAD) != 0;
}

// Without a game there is no server frame, and those of the last one stayed in the menu.
void Bots::Frame(bool is_menu)
{
	static float s_over;
	static ULONGLONG s_last;
	const ULONGLONG now = GetTickCount64();
	// Not at once: a co-op game starts with a disconnect. A slow load is only one picture.
	s_over = is_menu ? s_over + min(now - s_last, 100ull) * 0.001f : 0.0f;
	s_last = now;
	if (s_over < 1.5f)
		return;
	gBots.clear();
	Wanted() = 0;
}

void Bots::ServerFrame()
{
	if (!*P::sv_edicts)
		return;
	if (IsMenuMap())
	{
		gBots.clear(); // The game is over, and so is their part in it
		return;
	}
	gIsMapRunning = true; // The first map can be older than this tool
	const float now = (*P::gGlobals)->time;
	gPassed = std::clamp(now - gNow, 0.0f, 0.1f);
	gNow = now;

	// The skill for all is for all. One that was changed by itself long ago is not kept in secret.
	static int s_skill = -100;
	if (const int skill = static_cast<int>(gSkill->value); skill != s_skill)
	{
		if (s_skill != -100)
			for (auto &&bot : gBots)
				bot->skill = -1;
		s_skill = skill;
	}

	if (IsCoop())
		UpdateParty();
	else
		UpdateStory();
	if (gBots.empty() || gPassed <= 0.0f)
		return;

	LeaveTrails();
	Search();
	LookAtDangers();
	TellLobby();

	for (size_t i = 0; i < gBots.size(); i++)
	{
		auto &bot = *gBots[i];
		if (!bot.Ent())
			continue;
		TendLight(bot);
		CarryGift(bot);

		Command_t command;
		if (bot.is_client)
		{
			auto ent = bot.Ent();
			if (IsInLobby())
			{
				auto rules = *reinterpret_cast<BYTE **>(reinterpret_cast<BYTE *>(M::GetModLib().Handle) + 0x222EE4);
				if (!bot.is_leaving && Now() - bot.born > 1.0f && !rules[0xA9 + U::Ent::IndexOf(ent)])
					Speak(ent, "readylobby");
			}
			else if (IsUp(ent))
			{
				if (std::exchange(bot.down_since, 0.0f) && !HasGun(ent))
				{
					// It had to give up, and has lost everything.
					bot.was_armed = false;
					bot.born = Now();
				}
				StayTogether(bot);
				Think(bot, command);
				Unstick(bot, command);
				Confuse(bot, command);
				if (ent->v.health < bot.last_health && ent->v.health < 40.0f && ent->v.health > 0.0f)
					Say(bot, SAY_HURT, 0.5f);
				if (Now() > bot.heal_until)
					bot.last_health = ent->v.health;
			}
			else
			{
				// Keys mean that it gives up, and then nobody can help it any more. So it
				// waits, as long as there is somebody who could.
				if (!bot.down_since)
				{
					bot.down_since = Now();
					Say(bot, SAY_DOWN);
				}
				command.jump = Now() - bot.down_since > 75.0f && static_cast<int>(Now() * 2.0f) % 2;
				bot.patient = {};
				bot.is_reviving = false;
			}
			Move(bot, command);
			continue;
		}

		UpdateCompanion(bot);
		if (!bot.is_down)
		{
			StayTogether(bot);
			auto leader = LeaderOf(bot);
			if (leader && (leader->v.flags & FL_FROZEN))
				bot.target = {}; // A scene. They stay, and do not shoot into it.
			else
				Think(bot, command);
			Unstick(bot, command);
			Confuse(bot, command);
		}
		else if (auto leader = LeaderOf(bot); leader && (Middle(leader) - Middle(bot.Ent())).Length() > 600.0f && Now() - bot.down_since > 8.0f)
		{
			// Left behind in another place
			bot.down_since = Now() - 100.0f;
			CatchUp(bot, nullptr, "it was left behind, down");
		}
		MoveCompanion(bot, command);
	}
}

void Bots::Draw()
{
	if (gBots.empty() || !*P::sv_edicts || !gIsMapRunning)
		return;
	MeasureLight();
	DrawLights();
	DrawTalk();
}

// For the menu and the console

std::vector<Info_t> Bots::List()
{
	std::vector<Info_t> list;
	for (auto &&bot : gBots)
	{
		std::string state = *bot->why ? bot->why : "Not here";
		if (auto ent = bot->Ent())
		{
			const float health = bot->is_client ? ent->v.health : bot->health;
			state = !IsBotUp(*bot) ? "Down" : std::to_string(static_cast<int>(health)) + " health, " + (bot->order == ORDER_WAIT ? "waiting" : bot->target ? "fighting" : "following");
		}
		list.push_back({ bot->id, bot->name, state, bot->skill, bot->kills });
	}
	return list;
}

static void Order(const std::string &what)
{
	auto me = U::Ent::Get(1);
	if (!me || gBots.empty())
	{
		G::Engine.Con_Printf("There are no bots here.\n");
		return;
	}

	Vector at;
	edict_t *target = nullptr;
	if (what == "go" || what == "attack")
	{
		TraceResult tr;
		const Vector eyes = Eyes(me);
		G::Server.pfnTraceLine(eyes, eyes + Forward(me->v.v_angle) * 4000.0f, dont_ignore_monsters, me, &tr);
		if (BotOf(tr.pHit))
			G::Server.pfnTraceLine(eyes, eyes + Forward(me->v.v_angle) * 4000.0f, ignore_monsters, me, &tr); // One of them is in the way
		target = IsFoe(tr.pHit) ? tr.pHit : IsFoe(EntEdit::GetTarget()) ? EntEdit::GetTarget() : nullptr;
		TraceResult down;
		const Vector back = tr.vecEndPos + tr.vecPlaneNormal * 20.0f;
		G::Server.pfnTraceLine(back, back - Vector(0.0f, 0.0f, 400.0f), ignore_monsters, me, &down);
		at = down.vecEndPos;
		if (what == "attack" && !target)
		{
			G::Engine.Con_Printf("Look at an enemy.\n");
			return;
		}
	}

	if (what == "fetch")
	{
		// The nearest one goes for it.
		TraceResult tr;
		const Vector eyes = Eyes(me), dir = Forward(me->v.v_angle);
		G::Server.pfnTraceLine(eyes, eyes + dir * 1500.0f, dont_ignore_monsters, me, &tr);
		edict_t *item = nullptr;
		float best = 60.0f;
		for (int i = (*P::gGlobals)->maxClients + 1; i < U::Ent::Count(); i++)
		{
			auto other = U::Ent::Get(i);
			if (!other || !other->pvPrivateData || !CanBring(*gBots[0], other) || (other->v.origin - tr.vecEndPos).Length() > best)
				continue;
			item = other;
			best = (other->v.origin - tr.vecEndPos).Length();
		}
		Bot_t *who = nullptr;
		for (auto &&bot : gBots)
		{
			if (item && IsBotUp(*bot) && (!who || (Middle(bot->Ent()) - item->v.origin).Length() < (Middle(who->Ent()) - item->v.origin).Length()))
				who = bot.get();
		}
		if (!who)
		{
			G::Engine.Con_Printf("Look at a puzzle item, ammunition or morphine.\n");
			return;
		}
		who->order = ORDER_FOLLOW;
		BringThis(*who, item);
		Say(*who, SAY_FOLLOW);
		return;
	}

	bool has_answered = false;
	for (auto &&bot : gBots)
	{
		auto ent = bot->Ent();
		if (!ent)
			continue;
		if (what == "follow" || what == "come")
		{
			bot->order = ORDER_FOLLOW;
			bot->ordered = {};
			if (what == "come" && IsBotUp(*bot))
				CatchUp(*bot, nullptr, "it was called");
		}
		else if (what == "wait" || what == "go")
		{
			bot->order = ORDER_WAIT;
			bot->place = what == "go" ? at : Feet(ent);
			if (what == "go" && bot != gBots[0])
			{
				// Side by side, not all in one place
				const Vector ahead = Forward(Vector(0.0f, me->v.v_angle.y, 0.0f)), side = Vector(-ahead.y, ahead.x, 0.0f) * (bot == gBots[1] ? 44.0f : -44.0f);
				Vector end;
				if (StepTo(at, at + side * 0.5f, end) && StepTo(end, end + side * 0.5f, end))
					bot->place = end;
			}
			bot->path.clear();
		}
		else if (what == "attack")
		{
			bot->ordered.Set(target);
			bot->look_again = 0.0f;
		}
		if (!std::exchange(has_answered, true))
			Say(*bot, what == "wait" ? SAY_WAIT : SAY_FOLLOW);
	}
}

static void Order_f()
{
	const std::string what = G::Engine.Cmd_Argc() > 1 ? G::Engine.Cmd_Argv(1) : "";
	if (what != "follow" && what != "come" && what != "wait" && what != "go" && what != "attack" && what != "fetch" && what != "toggle")
	{
		G::Engine.Con_Printf("Syntax: smn_bots_order <follow|come|wait|go|attack|fetch|toggle>\n");
		return;
	}
	if (what == "toggle")
		return Order(std::any_of(gBots.begin(), gBots.end(), [](auto &&bot) { return bot->order == ORDER_WAIT; }) ? "follow" : "wait");
	Order(what);
}

static void Change(int by)
{
	if (IsCoop())
		Wanted() = std::clamp(Wanted() + by, 0, MaxBots);
	else
		G::Engine.Cvar_SetValue(const_cast<char *>("smn_bots_story"), static_cast<float>(std::clamp(static_cast<int>(gStory->value) + by, 0, MaxBots)));
}

static void Bot_f()
{
	const std::string what = G::Engine.Cmd_Argc() > 1 ? G::Engine.Cmd_Argv(1) : "";
	if (what == "add")
		return Change(1);
	if (what == "remove")
		return Change(-1);
	if (what == "names")
	{
		// Others for everybody. In co-op they have to come in again for that.
		const auto count = static_cast<int>(gBots.size());
		if (IsCoop())
		{
			for (auto &&bot : gBots)
				Leave(*bot);
			return;
		}
		for (auto &&bot : gBots)
			bot->name.clear();
		for (int i = 0; i < count; i++)
			gBots[i]->name = NewName();
		return;
	}
	if (what == "weapons")
	{
		for (auto &&bot : gBots)
		{
			if (!bot->is_client && bot->Ent())
				ChooseWeapon(*bot);
			bot->was_armed = false;
		}
		return;
	}
	if (what == "skill" && G::Engine.Cmd_Argc() > 3)
	{
		const int id = atoi(G::Engine.Cmd_Argv(2));
		for (auto &&bot : gBots)
		{
			if (bot->id == id)
				bot->skill = std::clamp(atoi(G::Engine.Cmd_Argv(3)), -1, static_cast<int>(SKILL_AIMBOT));
		}
		return;
	}
	if (what == "list")
	{
		for (auto &&bot : gBots)
		{
			auto ent = bot->Ent();
			const Vector at = ent ? ent->v.origin : G::ZeroVec;
			auto leader = LeaderOf(*bot);
			auto held = ent && bot->is_client ? U::Ent::HeldItem(ent) : nullptr;
			auto foe = bot->target.Get();
			G::Engine.Con_Printf("%d %s: %s, %s, %d, %d kills, at %.0f %.0f %.0f, %.0f away, %s%s, target %s%s\n", bot->id, bot->name.c_str(), TalentOf(*bot).name,
				!ent ? "not here" : IsBotUp(*bot) ? "up" : "down", ent ? static_cast<int>(bot->is_client ? ent->v.health : bot->health) : 0, bot->kills, at.x, at.y, at.z,
				ent && leader ? (leader->v.origin - at).Length() : -1.0f, held && held->pev ? U::Ent::Str(held->pev->classname) : bot->is_client ? "no weapon" : HandsOf(*bot),
				bot->carries ? " with something for you" : bot->has_light ? " with a light" : "",
				foe ? U::Ent::Str(foe->v.classname) : "none", bot->is_reviving ? ", helping" : bot->order == ORDER_WAIT ? ", waiting" : "");
		}
		for (auto &&bot : gBots)
		{
			if (!bot->Ent() && *bot->why)
				G::Engine.Con_Printf("%s: %s.\n", bot->name.c_str(), bot->why);
		}
		G::Engine.Con_Printf("%d bots%s.\n", static_cast<int>(gBots.size()), IsCoop() ? IsInLobby() ? ", in the lobby" : ", co-op" : "");
		return;
	}
	G::Engine.Con_Printf("Syntax: smn_bot <add|remove|names|weapons|list|skill <number> <0 to 4, or -1>>\n");
}

static void Coop_f()
{
	const std::string map = G::Engine.Cmd_Argc() > 1 ? G::Engine.Cmd_Argv(1) : "cof_campaign_01";
	if (map.find_first_of(";\"/\\. ") != std::string::npos)
		return;
	StartCoop(map, G::Engine.Cmd_Argc() > 2 ? atoi(G::Engine.Cmd_Argv(2)) : static_cast<int>(gCount->value));
}

void Bots::Register()
{
	gCount = Settings::Register("smn_bots_count", "3");
	gStory = Settings::Register("smn_bots_story", "0");
	gSkill = Settings::Register("smn_bots_skill", "2");
	gShare = Settings::Register("smn_bots_share", "1");
	gSupplies = Settings::Register("smn_bots_supplies", "1");
	gDual = Settings::Register("smn_bots_dual", "1");
	Settings::Register("smn_coop_dual", "1"); // See fixes/coop.cpp
	gStyle = Settings::Register("smn_bots_style", "0");
	gDistance = Settings::Register("smn_bots_distance", "140");
	gLoadout = Settings::Register("smn_bots_weapons", "0");
	gLoot = Settings::Register("smn_bots_loot", "1");
	gRevive = Settings::Register("smn_bots_revive", "1");
	gMedic = Settings::Register("smn_bots_medic", "1");
	gDamage = Settings::Register("smn_bots_damage", "1");
	gImmortal = Settings::Register("smn_bots_immortal", "0");
	gCatchUp = Settings::Register("smn_bots_catch_up", "1");
	gTalk = Settings::Register("smn_bots_talk", "1");
	gNames = Settings::Register("smn_bots_names", "1");
	gHoldFire = Settings::Register("smn_bots_hold_fire", "0");
	gHunted = Settings::Register("smn_bots_hunted", "1");
	gRunnerHunts = Settings::Register("smn_bots_hunted_sawrunner", "1");
	gCrazyHunts = Settings::Register("smn_bots_hunted_sawcrazy", "1");
	gHurtBots = Settings::Register("smn_bots_hurt_by_you", "0");
	gHurtPlayer = Settings::Register("smn_bots_hurt_you", "0");
	gLight = Settings::Register("smn_bots_light", "1");
	gFetch = Settings::Register("smn_bots_fetch", "1");
	gChaos = Settings::Register("smn_bots_chaos", "1");

	G::Engine.pfnAddCommand("smn_bot", Bot_f);
	G::Engine.pfnAddCommand("smn_bots_order", Order_f);
	G::Engine.pfnAddCommand("smn_coop_start", Coop_f);
}
