#include "fun_internal.hpp"

#include "chaos_internal.hpp"

using namespace Chaos;
using namespace U::Gfx;
using namespace Chaos::Fun;

//
// Events about the other events. What they need from chaos mode itself is in chaos.cpp.
//

// Democracy

static int s_candidates[3], s_variants[3];
static float s_votes[3];

static void DrawPolls(const Run_t &r)
{
	constexpr float w = 440.0f, h = 142.0f;
	const float x = (Width() - w) / 2.0f, y = 250.0f;
	Panel(x, y, w, h);
	SmearText(x + 18.0f, y + 10.0f, "THE AUDIENCE DECIDES", 20, White);
	const std::string left = std::to_string(static_cast<int>(ceilf(r.Left())));
	Text(x + w - 18.0f - TextWidth(left.c_str(), 20), y + 12.0f, left.c_str(), 20, Red);

	const float all = max(s_votes[0] + s_votes[1] + s_votes[2], 1.0f);
	for (int i = 0; i < 3; i++)
	{
		const float part = s_votes[i] / all, top = y + 46.0f + i * 30.0f;
		Rect(x + 16.0f, top, w - 32.0f, 24.0f, Color(0, 0, 0), 0.5f);
		Rect(x + 16.0f, top, (w - 32.0f) * part, 24.0f, Color(130, 24, 18), 0.8f);
		Text(x + 24.0f, top + 4.0f, NameOf(s_candidates[i], s_variants[i]).c_str(), 14, White);
		const std::string share = std::to_string(static_cast<int>(part * 100.0f + 0.5f)) + " %";
		Text(x + w - 24.0f - TextWidth(share.c_str(), 14), top + 4.0f, share.c_str(), 14, Normal);
	}
}

static void Democracy(Run_t &r)
{
	if (r.last)
	{
		// Only if the vote was not cut off
		if (r.i[0] && r.Left() < 0.2f)
		{
			auto winner = r.v ? std::min_element(std::begin(s_votes), std::end(s_votes)) : std::max_element(std::begin(s_votes), std::end(s_votes));
			const auto i = winner - std::begin(s_votes);
			Queue(s_candidates[i], s_variants[i]);
			if (r.v)
				Caption("The votes were counted by the monsters.", 3.0f);
		}
		return;
	}

	if (r.first)
	{
		r.i[0] = PickThree(0, s_candidates, s_variants);
		for (int i = 0; i < 3; i++)
		{
			s_votes[i] = 1.0f;
			r.f[i] = Random(0.4f, 1.6f);
		}
	}
	if (!r.i[0])
		return;

	if (r.Every(0.12f))
		for (int i = 0; i < 3; i++)
			s_votes[i] += Random(0.0f, 9.0f) * r.f[i];
	Draw2D(DrawPolls, r);
}

// Karma

static void Karma(Run_t &r)
{
	const float health = Me()->v.health;
	if (r.first)
		r.f[0] = health;

	const bool is_ready = r.t > r.f[1];
	if (health < r.f[0] - 1.5f && is_ready)
	{
		r.f[1] = r.t + 3.0f;
		Caption("Bad karma.", 2.0f);
		QueueKind(IS_NASTY);
	}
	r.f[0] = health;

	if (r.v || !r.Every(0.2f))
		return;

	// Whoever was alive a moment ago and is dead now
	for (auto &&ref : r.refs)
	{
		const auto ent = ref.Get();
		if (ent && ent->v.deadflag != DEAD_NO && r.t > r.f[2])
		{
			r.f[2] = r.t + 3.0f;
			Caption("Good karma.", 2.0f);
			QueueKind(IS_NICE);
			break;
		}
	}
	r.refs.clear();
	for (auto ent : Monsters(1500.0f))
		if (ent->v.deadflag == DEAD_NO)
			r.refs.push_back(ent);
}

void Chaos::AddMetaEvents()
{
	auto add = [](const Event_t &event) { Events().push_back(event); };

	add({ "remix", "Remix", CAT_META, 16, 0, { "Everything changes its variation", "Again and again" },
		[](Run_t &r)
		{
			// Not once more after a level door
			if ((r.v ? r.Every(5.0f) : r.first) && !(r.first && r.gone > 0.0f))
				Remix();
			if (!r.v)
				r.duration = min(r.duration, 1.0f);
		} });

	add({ "flashback", "Previously on Chaos", CAT_META, 0, 0, { "The last three", "The last five" },
		[](Run_t &r) { Flashback(r.v ? 5 : 3); } });

	add({ "domino", "Chain Reaction", CAT_META, 35, IS_NASTY, { "Every end is a beginning", "Every end is two beginnings" },
		[](Run_t &r) { Domino(r.v + 1); } });

	add({ "hourglass", "Hourglass", CAT_META, 0, 0, { "Turned over", "Shared fairly" },
		[](Run_t &r) { TurnOver(r.v == 1); } });

	add({ "mystery", "Mystery Chaos", CAT_META, 40, 0, { "Nobody tells you", "Somebody lies to you" },
		[](Run_t &r) { Mystery(r.v + 1); } });

	add({ "democracy", "Democracy", CAT_META, 9, 0, { "A fair vote", "A strange count" }, Democracy });

	add({ "exchange", "Exchange", CAT_META, 0, 0, { "One for one", "Two for one" },
		[](Run_t &r) { Exchange(r.v + 1); } });

	add({ "themenight", "Theme Night", CAT_META, 45, 0, { "Cameras", "Sounds", "Monsters", "A broken game", "The world" },
		[](Run_t &r)
		{
			static const int c_themes[] = { CAT_CAMERA, CAT_SOUND, CAT_MONSTER, CAT_BROKEN, CAT_WORLD };
			OnlyFrom(c_themes[r.v]);
			Rush(1.6f);
		} });

	add({ "dam", "The Dam", CAT_META, 14, IS_NASTY | IS_BREAK, { "Three are waiting", "Five are waiting" },
		[](Run_t &r)
		{
			Rush(0.0f);
			const int count = r.v ? 5 : 3;
			if (r.last)
			{
				if (r.Left() < 0.2f)
					QueueRandom(count);
				return;
			}
			// One creak for each that has piled up
			if (r.i[0] < count && r.t > (r.i[0] + 0.5f) * r.duration / count)
			{
				r.i[0]++;
				Sound("ambience/asy_door_creak.wav", 0.4f + 0.1f * r.i[0], 100 - r.i[0] * 9);
				Shake(0.6f * r.i[0], 0.4f);
			}
		} });

	add({ "karma", "Karma", CAT_META, 45, 0, { "For wounds and kills", "Only for wounds" }, Karma });
}
