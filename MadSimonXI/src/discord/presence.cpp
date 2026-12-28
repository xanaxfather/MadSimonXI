#include "presence.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <ctime>
#include <utility>
#include <vector>

#include "connection.hpp"
#include "chaos/chaos.hpp"
#include "common/settings.hpp"
#include "core/global.hpp"
#include "inventory/inventory.hpp"
#include "items/custom_items.hpp"
#include "npc/npc.hpp"
#include "utils/catalog.hpp"
#include "utils/ent_utils.hpp"
#include "utils/file_utils.hpp"
#include "world/new_game_plus.hpp"
#include "stats/statistics.hpp"
#include "world/world.hpp"

using namespace Presence;

const char *const Presence::c_pieceNames[PIECE_COUNT] = { "Nothing", "Map", "Chapter", "Game mode", "Health", "Damage taken", "Weapon", "Kills", "Deaths",
	"Distance walked", "Difficulty", "Chaos events", "Try at this part", "Playtime of all sessions", "Endings seen" };

// The cover of the game in Steam's shop, until Discord has told the icon of the application
static const char c_cover[] = "https://cdn.cloudflare.steamstatic.com/steam/apps/223710/header.jpg";
static const char c_shop[] = "https://store.steampowered.com/app/223710/";

static cvar_t *gOn, *gClock, *gPicture, *gBadge, *gTip, *gButton, *gHidePlaces, *gStatus, *gMoments;
static cvar_t *gPieces[4]; // Two for each line

enum Clock_t { CLOCK_OFF, CLOCK_SESSION, CLOCK_MAP };
enum Shown_t { PICTURE_NONE, PICTURE_MAP, PICTURE_COVER };
enum Badge_t { BADGE_NONE, BADGE_HEALTH, BADGE_MODE };

static long long gSessionStart, gMapStart; // In seconds since 1970

static Card_t gCard;

// What is on the card, and if it has arrived
static void Status_f()
{
	const auto problem = Discord::Problem(), confirmed = Discord::Confirmed();
	G::Engine.Con_Printf("%s\nCard: %s | %s\nOn the picture: %s\n", Presence::Status().c_str(), gCard.first.c_str(), gCard.second.c_str(), gCard.tip.c_str());
	G::Engine.Con_Printf("Discord shows: %s\n", confirmed.empty() ? "nothing yet" : confirmed.c_str());
	if (!problem.empty())
		G::Engine.Con_Printf("Discord says: %s\n", problem.c_str());
}

void Presence::Register()
{
	G::Engine.pfnAddCommand(const_cast<char *>("smn_presence_info"), Status_f);
	gOn = Settings::Register("smn_presence", "0");
	gPieces[0] = Settings::Register("smn_presence_line1", "1");
	gPieces[1] = Settings::Register("smn_presence_line1_more", "0");
	gPieces[2] = Settings::Register("smn_presence_line2", "4");
	gPieces[3] = Settings::Register("smn_presence_line2_more", "5");
	gClock = Settings::Register("smn_presence_time", "1");
	gPicture = Settings::Register("smn_presence_picture", "1");
	gBadge = Settings::Register("smn_presence_badge", "1");
	gTip = Settings::Register("smn_presence_tip", "2");
	gButton = Settings::Register("smn_presence_button", "0");
	gHidePlaces = Settings::Register("smn_presence_no_spoilers", "0");
	gStatus = Settings::Register("smn_presence_status", "0");
	gMoments = Settings::Register("smn_presence_moments", "1");
	gSessionStart = gMapStart = time(nullptr);
}

bool Presence::IsOn() { return gOn && gOn->value > 0.0f; }

void Presence::OnMapStart()
{
	gMapStart = time(nullptr);
}

//
// The pieces
//

static const char *PlaceOf(const std::string &map)
{
	for (auto &&known : World::Maps())
		if (known.name == map)
			return known.title.c_str();
	return "";
}

static std::string CampaignOf(const std::string &map)
{
	const auto story = World::StoryOf(map);
	return story ? story->campaign : "";
}

static std::string ReadableMap(const std::string &map)
{
	// The maps of a campaign have names like "c_ec9bc", which tell nobody anything
	if (const auto campaign = CampaignOf(map); !campaign.empty())
		return campaign;
	if (const std::string place = PlaceOf(map); !place.empty())
		return place;

	std::string name = map.starts_with("c_") ? map.substr(2) : map;
	std::replace(name.begin(), name.end(), '_', ' ');
	if (!name.empty())
		name[0] = static_cast<char>(toupper(name[0]));
	return name;
}

static std::string Chapter(const std::string &map)
{
	static std::string last_map, title;
	const auto story = World::StoryOf(map);
	if (!story)
		return "";

	if (map != last_map)
	{
		// Some maps are in more than one chapter. Who walks into one is still in the same.
		const auto last = World::StoryOf(last_map);
		const bool is_walked = last && std::find(last->leads_to.begin(), last->leads_to.end(), map) != last->leads_to.end();
		if (story->begins_chapter || !is_walked || title.empty())
			title = story->chapter;
		last_map = map;
	}
	if (title.empty())
		return story->campaign.empty() && map.starts_with("c_doc_") ? "Doctor mode" : "";

	// The name of the campaign, unless the card has it already
	const bool has_place = std::any_of(std::begin(gPieces), std::end(gPieces), [](auto piece) { return static_cast<int>(piece->value) == PIECE_PLACE; });
	return story->campaign.empty() || has_place ? title : story->campaign + ", " + title;
}

static std::string Mode(const std::string &map)
{
	if (G::Engine.GetMaxClients() > 1)
		return map.starts_with("cof_manhunt") ? "Manhunt" : map.starts_with("cof_suicide") ? "Suicide mode" : "Co-op";
	if (Camera::IsPhoto())
		return "Taking pictures";
	if (G::Engine.pfnGetCvarFloat(const_cast<char *>("smn_chaos")) > 0.0f)
		return "Chaos mode";
	if (const int level = NewGamePlus::Level())
		return level > 1 ? "New Game Plus " + std::to_string(level) : "New Game Plus";
	if (G::Engine.pfnGetCvarFloat(const_cast<char *>("smn_ghost")) > 0.0f)
		return "Racing a ghost";
	if (!CampaignOf(map).empty())
		return "Custom campaign";
	if (map.starts_with("c_doc_"))
		return "Doctor mode";
	const auto story = World::StoryOf(map);
	return story && !story->is_known && !*PlaceOf(map) ? "Custom map" : "Story";
}

static std::string Counted(int count, const char *one, const char *many)
{
	return std::to_string(count) + " " + (count == 1 ? one : many);
}

static std::string Text(int piece, const std::string &map)
{
	const bool is_hidden = gHidePlaces->value > 0.0f;
	const auto &stats = Statistics::Session();
	const float health = Statistics::Health();
	switch (piece)
	{
	case PIECE_PLACE: return is_hidden ? "Somewhere in the dark" : ReadableMap(map);
	case PIECE_CHAPTER: { const auto chapter = is_hidden ? "" : Chapter(map); return chapter.empty() ? Mode(map) : chapter; } // Not every map tells it
	case PIECE_MODE: return Mode(map);
	case PIECE_HEALTH: return health < 0.0f ? "" : Statistics::IsDead() ? "Dead" : "Health " + std::to_string(static_cast<int>(ceilf(health))) + "%";
	case PIECE_DAMAGE: return static_cast<int>(stats.damage) > 0 ? std::to_string(static_cast<int>(stats.damage)) + " damage taken" : "Unhurt";
	case PIECE_WEAPON: { const auto weapon = Statistics::HeldWeapon(); return weapon.empty() ? "Unarmed" : weapon; }
	case PIECE_KILLS: return Counted(stats.kills, "kill", "kills");
	case PIECE_DEATHS: return Counted(stats.deaths, "death", "deaths");
	case PIECE_DISTANCE:
	{
		// 40 units are a meter. Steps of 50 meters, or the card would change all the time.
		const int meters = static_cast<int>(stats.distance / 40.0f) / 50 * 50;
		char text[40];
		meters < 1000 ? sprintf_s(text, "%d m walked", meters) : sprintf_s(text, "%.1f km walked", meters / 1000.0f);
		return text;
	}
	case PIECE_DIFFICULTY:
	{
		static const char *const c_names[] = { "", "Easy", "Medium", "Difficult", "Nightmare" };
		const int level = static_cast<int>(G::Server.pfnCVarGetFloat("difficulty"));
		return level > 0 && level < 5 ? c_names[level] : "";
	}
	case PIECE_EVENTS: return Counted(stats.events, "chaos event", "chaos events");
	case PIECE_TRY:
	{
		const int number = Statistics::DeathsHere() + 1, last = number % 10;
		if (number == 1)
			return "First try";
		return std::to_string(number) + (number % 100 / 10 == 1 ? "th" : last == 1 ? "st" : last == 2 ? "nd" : last == 3 ? "rd" : "th") + " try at this part";
	}
	case PIECE_PLAYED:
	{
		double seconds = 0.0;
		for (const auto &campaign : Statistics::Campaigns())
			seconds += campaign.numbers.seconds;
		const int minutes = static_cast<int>(seconds / 60.0);
		return minutes < 60 ? std::to_string(minutes) + " min survived" : std::to_string(minutes / 60) + " h survived";
	}
	case PIECE_ENDINGS: return std::to_string(std::popcount(Statistics::Campaigns().front().numbers.endings)) + " of 5 endings seen";
	}
	return "";
}

static std::string Line(int line, const std::string &map)
{
	std::string text;
	for (int i = 0; i < 2; i++)
	{
		const int piece = static_cast<int>(gPieces[line * 2 + i]->value);
		if (i && piece == static_cast<int>(gPieces[line * 2]->value))
			break;
		const auto part = Text(piece, map);
		if (!part.empty())
			text += (text.empty() ? "" : " \xB7 ") + part;
	}
	return text;
}

// What is more interesting than the second line for as long as it lasts
static std::string Moment(const std::string &map)
{
	const bool is_hidden = gHidePlaces->value > 0.0f;
	if (const auto &boss = Statistics::Boss(); !boss.name.empty())
	{
		// In steps, or the card would change with each hit
		const int left = static_cast<int>(ceilf(boss.part * 10.0f)) * 10;
		return is_hidden ? "In a boss fight" : "Fighting " + boss.name + ", " + std::to_string(left) + "% left";
	}
	if (const int ending = Statistics::EndingOf(map))
		return is_hidden ? "Reached an ending" : "Reached ending " + std::to_string(ending) + " of 5";
	return "";
}

static Card_t MakeCard(bool is_playing)
{
	Card_t card;
	if (const auto name = Discord::Name(); !name.empty())
		card.app = name;
	const std::string map = is_playing ? U::File::MapName() : "";

	if (map.empty())
		card.first = "In the main menu";
	else
	{
		card.first = Line(0, map);
		card.second = Line(1, map);
		if (const auto moment = gMoments->value > 0.0f ? Moment(map) : ""; !moment.empty())
			card.second = moment;
		if (card.first.empty())
			std::swap(card.first, card.second);
		if (const float health = Statistics::Health(); health >= 0.0f)
			card.health = std::clamp(health / 100.0f, 0.0f, 1.0f);
	}

	const int clock = static_cast<int>(gClock->value);
	card.since = clock == CLOCK_SESSION ? gSessionStart : clock == CLOCK_MAP && !map.empty() ? gMapStart : 0;

	const int picture = static_cast<int>(gPicture->value);
	if (picture != PICTURE_NONE)
	{
		card.picture = "madsimon/discord/cover.png";
		card.picture_name = "cover";
		if (picture == PICTURE_MAP && !map.empty() && gHidePlaces->value <= 0.0f)
		{
			if (const auto file = World::PictureOf(map); file.ends_with(".jpg"))
			{
				card.picture = file;
				card.picture_name = map; // Discord knows only small letters
				std::transform(card.picture_name.begin(), card.picture_name.end(), card.picture_name.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
			}
		}
		if (!map.empty())
			card.tip = Text(static_cast<int>(gTip->value), map);
	}

	if (const int badge = static_cast<int>(gBadge->value); badge != BADGE_NONE && picture != PICTURE_NONE && !map.empty())
	{
		if (badge == BADGE_HEALTH && card.health >= 0.0f)
			card.badge_name = card.health > 0.6f ? "health_good" : card.health > 0.3f ? "health_hurt" : "health_bad";
		else if (badge == BADGE_MODE)
		{
			const auto mode = Mode(map);
			card.badge_name = mode == "Chaos mode" ? "mode_chaos" : mode.starts_with("New Game") ? "mode_plus" : mode == "Co-op" ? "mode_coop"
				: mode == "Racing a ghost" ? "mode_ghost" : "mode_story";
		}
		if (!card.badge_name.empty())
			card.badge = "madsimon/discord/" + card.badge_name + ".png";
	}
	if (gButton->value > 0.0f)
		card.button = "Cry of Fear on Steam";
	return card;
}

// Discord refuses texts of a single letter, and cuts nothing by itself.
static std::string Fit(const std::string &text)
{
	return Discord::Quote(text.size() < 2 ? text + "  " : text.substr(0, 120));
}

static std::string Json(const Card_t &card)
{
	std::string out = "{\"type\":0,\"status_display_type\":" + std::to_string(gStatus->value > 0.0f && !card.first.empty() ? 2 : 0);
	if (!card.first.empty())
		out += ",\"details\":" + Fit(card.first);
	if (!card.second.empty())
		out += ",\"state\":" + Fit(card.second);
	if (card.since)
		out += ",\"timestamps\":{\"start\":" + std::to_string(card.since * 1000) + "}";
	if (!card.picture_name.empty())
	{
		// One that nobody has uploaded would be a question mark.
		const auto icon = Discord::Icon();
		out += ",\"assets\":{\"large_image\":" + Discord::Quote(Discord::HasPicture(card.picture_name) ? card.picture_name
			: Discord::HasPicture("cover") ? "cover" : icon.empty() ? c_cover : icon);
		if (!card.tip.empty())
			out += ",\"large_text\":" + Fit(card.tip);
		if (!card.badge_name.empty() && Discord::HasPicture(card.badge_name))
			out += ",\"small_image\":" + Discord::Quote(card.badge_name);
		out += "}";
	}
	if (!card.button.empty())
		out += ",\"buttons\":[{\"label\":" + Fit(card.button) + ",\"url\":\"" + c_shop + "\"}]";
	return out + ",\"instance\":false}";
}

void Presence::Update(bool is_playing)
{
	static DWORD last;
	const DWORD now = GetTickCount();
	if (now - last < 250)
		return;
	last = now;

	// While a map loads, everything stays as it was.
	if (!is_playing && *P::cstate != ca_disconnected && !gCard.first.empty() && gCard.first != "In the main menu" && U::File::MapName().empty() == false)
		return;
	gCard = MakeCard(is_playing);
	Discord::Show(IsOn() ? Json(gCard) : "");
}

const Card_t &Presence::Card() { return gCard; }

std::string Presence::Status()
{
	if (!IsOn())
		return "Off";
	switch (Discord::State())
	{
	case Discord::STATE_CONNECTED: { const auto user = Discord::User(); return user.empty() ? "Connected" : "Connected as " + user; }
	case Discord::STATE_REFUSED: return "Refused by Discord";
	case Discord::STATE_NOT_RUNNING: return "Discord is not open";
	default: return "Connecting...";
	}
}

std::string Presence::PictureNote()
{
	if (!IsOn() || gCard.picture_name.empty() || gCard.picture_name == "cover" || !Discord::KnowsPictures() || Discord::HasPicture(gCard.picture_name))
		return "";
	return "This picture is not uploaded, so Discord shows the cover instead.";
}

//
// Layouts
//

struct Layout_t
{
	const char *name;
	int pieces[4], clock, picture, badge, tip;
};

static const Layout_t c_layouts[LayoutCount] =
{
	{ "Your own" },
	{ "Explorer", { PIECE_PLACE, PIECE_NONE, PIECE_CHAPTER, PIECE_NONE }, CLOCK_SESSION, PICTURE_MAP, BADGE_MODE, PIECE_DISTANCE },
	{ "Survivor", { PIECE_PLACE, PIECE_NONE, PIECE_HEALTH, PIECE_DAMAGE }, CLOCK_SESSION, PICTURE_MAP, BADGE_HEALTH, PIECE_CHAPTER },
	{ "Fighter", { PIECE_WEAPON, PIECE_PLACE, PIECE_KILLS, PIECE_DEATHS }, CLOCK_MAP, PICTURE_MAP, BADGE_HEALTH, PIECE_DIFFICULTY },
	{ "Chaos", { PIECE_MODE, PIECE_EVENTS, PIECE_PLACE, PIECE_HEALTH }, CLOCK_SESSION, PICTURE_MAP, BADGE_MODE, PIECE_DEATHS },
	{ "Quiet", { PIECE_MODE, PIECE_NONE, PIECE_NONE, PIECE_NONE }, CLOCK_SESSION, PICTURE_COVER, BADGE_NONE, PIECE_NONE },
};

static std::vector<std::pair<cvar_t *, int>> ValuesOf(const Layout_t &layout)
{
	return { { gPieces[0], layout.pieces[0] }, { gPieces[1], layout.pieces[1] }, { gPieces[2], layout.pieces[2] }, { gPieces[3], layout.pieces[3] },
		{ gClock, layout.clock }, { gPicture, layout.picture }, { gBadge, layout.badge }, { gTip, layout.tip } };
}

int Presence::Layout()
{
	for (int i = 1; i < LayoutCount; i++)
	{
		const auto values = ValuesOf(c_layouts[i]);
		if (std::all_of(values.begin(), values.end(), [](auto &&v) { return static_cast<int>(v.first->value) == v.second; }))
			return i;
	}
	return 0;
}

void Presence::UseLayout(int layout)
{
	if (layout > 0 && layout < LayoutCount)
		for (auto &&[cvar, value] : ValuesOf(c_layouts[layout]))
			G::Engine.Cvar_SetValue(const_cast<char *>(cvar->name), static_cast<float>(value));
}

const char *Presence::LayoutName(int layout) { return c_layouts[std::clamp(layout, 0, LayoutCount - 1)].name; }
