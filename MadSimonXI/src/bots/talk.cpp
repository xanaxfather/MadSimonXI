#include "bots_internal.hpp"

#include <algorithm>
#include <fstream>

#include "utils/ent_utils.hpp"
#include "utils/file_utils.hpp"
#include "utils/gfx.hpp"
#include "utils/rendering.hpp"
#include "world/world.hpp"

#include "hlsdk/engine/studio.h"

using namespace Bots;

// Names

// Used when the file is missing
static const char *const c_names[] = { "Erik", "Johan", "Lena", "Sven", "Astrid", "Mikael", "Karin", "Oskar" };

std::string Bots::NewName()
{
	std::vector<std::string> names;
	std::ifstream file(U::File::InMod("madsimon/bot_names.txt"));
	for (std::string line; std::getline(file, line);)
	{
		// Characters that would break the list of players of the engine
		std::erase_if(line, [](unsigned char c) { return c < 32 || c == '\\' || c == '"' || c == ';' || c == '%'; });
		while (!line.empty() && line.back() == ' ')
			line.pop_back();
		if (!line.empty() && line[0] != '/' && line[0] != '#')
			names.push_back(line.substr(0, 28));
	}
	if (names.empty())
		names.assign(std::begin(c_names), std::end(c_names));

	auto is_taken = [](const std::string &name) { return std::any_of(gBots.begin(), gBots.end(), [&](auto &&bot) { return bot->name == name; }); };
	for (int i = 0; i < 40; i++)
	{
		const auto &name = names[static_cast<size_t>(Random(0.0f, names.size() - 0.01f))];
		if (!is_taken(name))
			return name;
	}
	return names[0] + " " + std::to_string(gBots.size() + 1);
}

// Talking

static const std::vector<const char *> c_lines[SAY_COUNT] = {
	{ "I'm with you.", "Glad to see somebody alive.", "Okay. Let's get this over with.", "Lead the way." },
	{ "Contact!", "There's one!", "Something is moving over there.", "Watch out!", "In front of us!" },
	{ "It's down.", "Got it.", "That one won't get up again.", "Clear, for now." },
	{ "I'm hurt!", "I can't take much more of this.", "I'm bleeding..." },
	{ "I'm down! Help me!", "I can't get up...", "Don't leave me here!" },
	{ "Stay with me.", "Come on, get up.", "You're all right. Keep breathing." },
	{ "Thank you.", "I owe you one.", "That was close." },
	{ "Right behind you.", "Following.", "Okay, let's go." },
	{ "I'll wait here.", "Holding this spot.", "Don't be long." },
	{ "I don't like this place.", "Did you hear that?", "How far is it?", "It's too quiet.", "Keep your light on." },
	{ "Which way are we going?", "Is this thing loaded?", "Can we go home now?", "I think I dropped something.", "Was that you?" },
	{ "Hold still. This will help.", "Morphine. Take it easy for a moment." },
	{ "Oh no. No no no!", "Get it away from me!", "What IS that?!" },
	{ "Here, I found this.", "You left this behind.", "This looks important. Take it." },
	{ "Hey! Over here!", "Follow me, you freak!", "I'll lead it away. Help them!", "Come on, catch me!" },
};

struct Line_t
{
	std::string who, text;
	float until;
};
static std::vector<Line_t> gLines;
static float gNextLine;

void Bots::ForgetTalk()
{
	gLines.clear();
	gNextLine = 0.0f;
}

void Bots::Say(Bot_t &bot, Say_t what, float chance)
{
	const int mode = static_cast<int>(gTalk->value);
	auto ent = bot.Ent();
	const bool is_important = what == SAY_DOWN || what == SAY_THANKS || what == SAY_MEDIC || what == SAY_FOLLOW || what == SAY_WAIT || what == SAY_GIFT;
	if (mode <= 0 || !ent || (!is_important && (Now() < gNextLine || Now() < bot.next_say)) || Random(0.0f, 1.0f) > chance * (mode > 1 ? 2.0f : 1.0f))
		return;
	bot.next_say = Now() + (mode > 1 ? 6.0f : 14.0f);
	gNextLine = Now() + 2.5f;

	// The officers have voice lines for three things.
	const int voice = what == SAY_DOWN || what == SAY_PANIC || what == SAY_HURT ? 1 : what == SAY_FOLLOW || what == SAY_HELLO ? 0 : what == SAY_SPOT || what == SAY_IDLE ? 2 : -1;
	const auto &lines = c_lines[what];
	const std::string text = lines[static_cast<size_t>(Random(0.0f, lines.size() - 0.01f))];

	if (bot.is_client)
	{
		if (IsInLobby())
			return;
		Speak(ent, "say \"" + text + "\"");
		if (voice >= 0 && IsUp(ent))
			Speak(ent, "adlib " + std::to_string(voice));
		return;
	}

	gLines.push_back({ bot.name, text, Now() + 4.5f });
	if (gLines.size() > 3)
		gLines.erase(gLines.begin());
	if (voice >= 0)
	{
		static constexpr const char *c_voices[] = { "follow", "help", "something" };
		static constexpr float c_counts[] = { 7.0f, 5.0f, 9.0f };
		const std::string sound = std::string("player/police/adlib/") + c_voices[voice] + "_" + std::to_string(1 + static_cast<int>(Random(0.0f, c_counts[voice] - 0.01f))) + ".wav";
		G::Server.pfnEmitSound(ent, CHAN_VOICE, U::Ent::KeepName(sound.c_str()), 1.0f, ATTN_NORM, 0, 100);
	}
}

// In the scenes of co-op the players are played by dolls, one for each, and the real ones stand
// somewhere else. So the names go to the heads of those.
struct Head_t
{
	Vector at;
	float time;
};
static Head_t gHeads[5];

static bool IsScene()
{
	const auto client = reinterpret_cast<BYTE *>(M::GetClient().Handle);
	return CoopScenes::IsOn() || Camera::ViewEntity() > 1 || (client && !memcmp(client + 0x72710, "\xFF\x15", 2) && reinterpret_cast<bool(*)()>(client + 0x72710)());
}

void Bots::SeenActor(const cl_entity_s *entity, const studiohdr_t *header, const float (*bones)[3][4])
{
	constexpr const char *Players = "models/player/police";
	if (gBots.empty() || !entity || !entity->model || !header || !bones || entity->player || entity->index <= 4 || !IsCoop())
		return;
	if (_strnicmp(entity->model->name, Players, 20))
		return;
	const int number = entity->model->name[20] - '0';
	if (number < 1 || number > 4)
		return;
	const auto names = reinterpret_cast<const mstudiobone_t *>(reinterpret_cast<const BYTE *>(header) + header->boneindex);
	for (int i = 0; i < header->numbones; i++)
	{
		if (strcmp(names[i].name, "Bip01 Head"))
			continue;
		gHeads[number] = { Vector(bones[i][0][3], bones[i][1][3], bones[i][2][3]), G::Engine.GetClientTime() };
		return;
	}
}

static void DrawNamesOfScene()
{
	const float now = G::Engine.GetClientTime(), seen = 0.85f * (1.0f - CoopScenes::Fade());
	if (seen < 0.02f)
		return;
	for (auto &&bot : gBots)
	{
		const int number = bot->body.index;
		if (!bot->is_client || number < 1 || number > 4 || now < gHeads[number].time || now - gHeads[number].time > 0.1f)
			continue;
		Vector2D screen;
		if (!U::Draw::ToScreen(gHeads[number].at + Vector(0.0f, 0.0f, 14.0f), &screen.x))
			continue;
		const float x = screen.x / U::Gfx::Scale(), y = screen.y / U::Gfx::Scale();
		U::Gfx::SetOpacity(seen);
		U::Gfx::Text(x - U::Gfx::TextWidth(bot->name.c_str(), 14) / 2.0f, y - 18.0f, bot->name.c_str(), 14, U::Gfx::White);
	}
	U::Gfx::SetOpacity(1.0f);
}

void Bots::DrawTalk()
{
	std::erase_if(gLines, [](auto &&line) { return Now() > line.until || Now() < line.until - 10.0f; });

	// Above the health in the corner
	float y = 440.0f - gLines.size() * 22.0f;
	for (auto &&line : gLines)
	{
		const float left = std::clamp((line.until - Now()) * 2.0f, 0.0f, 1.0f);
		U::Gfx::SetOpacity(left);
		const std::string who = line.who + ": ";
		U::Gfx::Text(24.0f, y, who.c_str(), 16, Color(190, 60, 52));
		U::Gfx::Text(24.0f + U::Gfx::TextWidth(who.c_str(), 16), y, line.text.c_str(), 16, U::Gfx::White);
		y += 22.0f;
	}
	U::Gfx::SetOpacity(1.0f);

	if (gNames->value <= 0.0f)
		return;
	if (IsCoop() && IsScene())
		return DrawNamesOfScene();
	auto me = U::Ent::Get(1);
	for (auto &&bot : gBots)
	{
		auto ent = bot->Ent();
		if (!ent || !me || me->v.health <= 0.0f)
			continue;
		const bool is_down = bot->is_client ? !IsUp(ent) : bot->is_down;
		const Vector head = Middle(ent) + Vector(0.0f, 0.0f, is_down ? 4.0f : 46.0f), eyes = Eyes(me);
		const float dist = (head - eyes).Length();
		Vector2D screen;
		if (dist > 1100.0f || dist < 24.0f || !U::Draw::ToScreen(head, &screen.x) || !Sees(eyes, head, me))
			continue;

		const float x = screen.x / U::Gfx::Scale(), y = screen.y / U::Gfx::Scale();
		U::Gfx::SetOpacity(std::clamp(1.4f - dist / 900.0f, 0.25f, 0.85f));
		std::string text = bot->name;
		if (is_down)
			text += bot->is_client ? " is down" : bot->help > 0.0f ? " is getting up" : " is down, hold use to help";
		const float w = U::Gfx::TextWidth(text.c_str(), 14);
		U::Gfx::Text(x - w / 2.0f, y - 18.0f, text.c_str(), 14, is_down ? Color(210, 70, 60) : U::Gfx::White);
		const float health = is_down ? bot->help / 3.0f * 100.0f : bot->is_client ? ent->v.health : bot->health;
		U::Gfx::Rect(x - 25.0f, y - 1.0f, 50.0f, 4.0f, Color(0, 0, 0), 0.6f);
		U::Gfx::Rect(x - 25.0f, y - 1.0f, std::clamp(health, 0.0f, 100.0f) / 2.0f, 4.0f, Color(96, 138, 84), 0.9f);
	}
	U::Gfx::SetOpacity(1.0f);
}
