#include "events.hpp"

#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"

#include <algorithm>

using namespace Chaos;

static float Speed() { return Me()->v.velocity.Length2D(); }

static float YawTo(const Vector &from, const Vector &to)
{
	return atan2f(to.y - from.y, to.x - from.x) * 57.2958f;
}

// A place behind the player, on the same floor.
static Vector Behind(float dist)
{
	const Vector eyes = Eyes();
	return Trace(eyes, eyes - FlatForward() * dist);
}

template <size_t N>
static const char *Any(const char *const (&list)[N])
{
	return list[RandomInt(0, static_cast<int>(N) - 1)];
}

// HUD

static void DrawBlack(float a)
{
	U::Gfx::Rect(0.0f, 0.0f, U::Gfx::Width(), U::Gfx::Height, Color(0, 0, 0), std::clamp(a, 0.0f, 1.0f));
}

static void DrawDeath(const Run_t &r)
{
	using namespace U::Gfx;

	if (r.v == 0)
	{
		Rect(0.0f, 0.0f, Width(), Height, Color(70, 0, 0), std::clamp(r.t * 1.5f, 0.0f, 0.75f));
		DrawBlack((r.t - 0.8f) * 0.8f);
		if (r.t > 1.4f)
			SmearText(Width() / 2.0f - TextWidth("YOU DIED", 64) / 2.0f, 300.0f, "YOU DIED", 64, Red);
	}
	else
	{
		DrawBlack(1.0f);
		Text(60.0f, 610.0f, "LOADING...", 26, Normal);
		Rect(60.0f, 650.0f, Width() - 120.0f, 3.0f, Color(70, 68, 64), 1.0f);
		// Never quite gets there
		Rect(60.0f, 650.0f, (Width() - 120.0f) * (1.0f - expf(-r.t * 0.9f)) * 0.99f, 3.0f, Color(200, 196, 188), 1.0f);
	}
}

static void DrawCrash(const Run_t &r)
{
	using namespace U::Gfx;

	if (r.v == 2)
	{
		Rect(0.0f, 0.0f, Width(), Height, Color(0, 80, 160), 1.0f);
		Text(110.0f, 130.0f, ":(", 110, White);
		Text(110.0f, 310.0f, "Simon ran into a problem and needs to restart.", 28, White);
		Text(110.0f, 350.0f, "We are just collecting some memories, and then we will restart for you.", 20, White);
		const std::string part = std::to_string(static_cast<int>(min(r.t / r.duration * 110.0f, 100.0f))) + "% complete";
		Text(110.0f, 410.0f, part.c_str(), 24, White);
		Text(110.0f, 600.0f, "Stop code: YOU_SHOULD_NOT_HAVE_COME_HERE", 16, White);
		return;
	}

	if (r.v == 1 && r.t > 1.0f)
	{
		const float x = Width() / 2.0f - 230.0f, y = 270.0f;
		Rect(x, y, 460.0f, 160.0f, Color(240, 240, 240), 1.0f);
		Outline(x, y, 460.0f, 160.0f, Color(90, 90, 90), 1.0f);
		Text(x + 16.0f, y + 12.0f, "Cry of Fear has stopped working", 17, Color(0, 60, 140));
		Text(x + 16.0f, y + 48.0f, "A problem caused the program to stop working", 14, Color(30, 30, 30));
		Text(x + 16.0f, y + 68.0f, "correctly. It is standing right behind you.", 14, Color(30, 30, 30));
		Rect(x + 320.0f, y + 116.0f, 124.0f, 28.0f, Color(222, 222, 222), 1.0f);
		Outline(x + 320.0f, y + 116.0f, 124.0f, 28.0f, Color(120, 120, 120), 1.0f);
		Text(x + 332.0f, y + 121.0f, "Turn around", 14, Color(20, 20, 20));
	}
}

static const char *const c_useless[] = { "Walked three steps", "Looked at a wall", "Still alive", "Owns a phone", "Opened a door once", "Breathing", "Found the floor" };
static const char *const c_insulting[] = { "Missed every shot", "Scared of a door", "Ran from nothing", "Lost in a corridor", "Reloaded a full gun", "Screamed at a shadow" };

static void DrawAchievement(const Run_t &r)
{
	using namespace U::Gfx;

	const float part = fmodf(r.t, 5.5f);
	const float in = std::clamp(min(part, 5.0f - part) * 3.0f, 0.0f, 1.0f);
	const int i = (r.seed + static_cast<int>(r.t / 5.5f)) & 0xFFFF;
	const char *name = r.v ? c_insulting[i % std::size(c_insulting)] : c_useless[i % std::size(c_useless)];

	const float x = Width() - 320.0f, y = Height - 78.0f * in;
	Panel(x, y, 300.0f, 64.0f);
	Rect(x + 10.0f, y + 10.0f, 44.0f, 44.0f, Color(120, 20, 16), 0.9f);
	SmearText(x + 22.0f, y + 12.0f, "!", 34, White);
	Text(x + 66.0f, y + 12.0f, "Achievement unlocked!", 13, Dim);
	Text(x + 66.0f, y + 32.0f, name, 16, White);
}

static const char *const c_unknown[] = { "I can see you.", "Do not turn around.", "You left the door open.", "It is in the next room.", "Who is standing behind you?", "Wake up." };
static const char *const c_mom[] = { "Simon, when are you coming home?", "Dinner is getting cold.", "Did you take your medicine?", "Who is that boy next to you?", "Please call me back." };

static void DrawMessage(const Run_t &r)
{
	using namespace U::Gfx;

	const float part = fmodf(r.t, 7.0f), in = std::clamp(min(part * 4.0f, (6.5f - part) * 4.0f), 0.0f, 1.0f);
	const int i = (r.seed + static_cast<int>(r.t / 7.0f)) & 0xFFFF;
	const char *text = r.v ? c_mom[i % std::size(c_mom)] : c_unknown[i % std::size(c_unknown)];

	const float w = 300.0f, x = -w - 10.0f + (w + 40.0f) * in, y = 470.0f;
	Panel(x, y, w, 84.0f);
	Text(x + 14.0f, y + 10.0f, "New message", 13, Dim);
	Text(x + 14.0f, y + 28.0f, r.v ? "Mom" : "Unknown number", 16, r.v ? Normal : Red);
	Text(x + 14.0f, y + 54.0f, text, 14, White);
}

struct Popup_t { const char *title, *text, *button; };

static const Popup_t c_popups[] =
{
	{ "Congratulations!", "You are the 1,000,000th visitor of this alley.", "Claim prize" },
	{ "Low health", "Have you tried not getting hit?", "I will try" },
	{ "Monsters in your area", "3 single monsters want to meet you.", "No thanks" },
	{ "Update available", "Your fear is out of date. Update now?", "Later" },
	{ "Warning", "Something is behind you.", "I know" },
	{ "Survey", "How afraid are you, from 9 to 10?", "Yes" },
	{ "Free syringe", "Just walk into the dark room.", "Seems safe" },
	{ "Error", "The operation completed successfully.", "What" },
};

static void DrawPopups(const Run_t &r)
{
	using namespace U::Gfx;

	const int count = min(static_cast<int>(r.t * (r.v ? 1.6f : 0.35f)) + 1, r.v ? 22 : 5);
	for (int i = 0; i < count; i++)
	{
		const unsigned h = (r.seed + i) * 2654435761u;
		const auto &p = c_popups[(h >> 8) % std::size(c_popups)];
		const float w = 310.0f, high = 116.0f;
		const float x = (h >> 12) % 1000 / 1000.0f * (Width() - w), y = 40.0f + (h >> 20) % 1000 / 1000.0f * (Height - high - 120.0f);

		Panel(x, y, w, high);
		Rect(x, y, w, 24.0f, Color(96, 14, 10), 0.9f);
		Text(x + 8.0f, y + 4.0f, p.title, 14, White);
		Text(x + w - 18.0f, y + 4.0f, "x", 14, White);
		Text(x + 12.0f, y + 40.0f, p.text, 13, Normal);
		Slot(x + w - 124.0f, y + 78.0f, 112.0f, 26.0f);
		Text(x + w - 112.0f, y + 83.0f, p.button, 13, White);
	}
}

static void DrawCountdown(const Run_t &r)
{
	const std::string left = std::to_string(static_cast<int>(ceilf(r.Left())));
	const int size = 76 + static_cast<int>(24.0f * (1.0f - fmodf(r.t, 1.0f)));
	U::Gfx::SmearText(U::Gfx::Width() / 2.0f - U::Gfx::TextWidth(left.c_str(), size) / 2.0f, 260.0f, left.c_str(), size, r.Left() < 4.0f ? U::Gfx::Red : U::Gfx::White);
}

static void DrawPong(const Run_t &r)
{
	using namespace U::Gfx;

	// f: ball x, y, player's bat, the other bat
	const float x0 = Width() / 2.0f - 200.0f, y0 = 200.0f, w = 400.0f, h = 260.0f;
	Rect(x0, y0, w, h, Color(0, 0, 0), 0.55f);
	Outline(x0, y0, w, h, White, 0.7f);
	for (float y = 4.0f; y < h; y += 18.0f)
		Rect(x0 + w / 2.0f - 1.0f, y0 + y, 2.0f, 9.0f, White, 0.5f);

	Rect(x0 + 8.0f, y0 + r.f[2] * h - 24.0f, 6.0f, 48.0f, White, 1.0f);
	Rect(x0 + w - 14.0f, y0 + r.f[3] * h - 24.0f, 6.0f, 48.0f, White, 1.0f);
	Rect(x0 + r.f[0] * w - 4.0f, y0 + r.f[1] * h - 4.0f, 8.0f, 8.0f, White, 1.0f);

	const std::string score = std::to_string(r.i[0]) + "   " + std::to_string(r.i[1]);
	Text(x0 + w / 2.0f - TextWidth(score.c_str(), 28) / 2.0f, y0 + 8.0f, score.c_str(), 28, White);
	Text(x0, y0 + h + 6.0f, "Look up and down to move the left bat", 13, Normal);
}

static const char *const c_whispers[] = { "Don't look behind you", "Simon", "It was your fault", "You left the door open", "Why are you still here", "They can hear you",
	"Wake up", "Nobody is coming", "Run", "It sees you", "You have been here before", "Count your fingers", "Close your eyes", "He is not dead" };

static const char *Narrate(const Run_t &r)
{
	static const char *const c_moves[][3] =
	{
		{ "Simon kept walking, pretending to know the way.", "He walked as if somebody was watching. Somebody was.", "One foot, then the other. Impressive." },
		{ "He goes the wrong way again.", "Walking. The only thing he is good at.", "The other player would have found it by now." },
	};
	static const char *const c_stands[][3] =
	{
		{ "He stopped. The silence did not.", "Simon stood still and listened to his own heart.", "And then, for a while, nothing happened." },
		{ "He just stands there. Again.", "Is he even playing?", "Take your time. The monsters do not mind." },
	};
	static const char *const c_shoots[][3] =
	{
		{ "The shot echoed. Everything heard it.", "A loud answer to a question nobody asked.", "He fired, and felt better for a moment." },
		{ "Those bullets were expensive.", "The wall had it coming.", "He aims like he sleeps." },
	};
	static const char *const c_hurt[][3] =
	{
		{ "It hurt. It always does.", "He was bleeding, but not from the wound.", "Simon wished for a syringe." },
		{ "Nearly dead. How surprising.", "Maybe put down the controller.", "I have already written the last chapter." },
	};

	const int i = RandomInt(0, 2);
	if (Me()->v.health < 35.0f && RandomInt(0, 1))
		return c_hurt[r.v][i];
	if (Me()->v.button & IN_ATTACK)
		return c_shoots[r.v][i];
	return Speed() > 40.0f ? c_moves[r.v][i] : c_stands[r.v][i];
}

void Chaos::AddScareEvents()
{
	auto add = [](Event_t e) { Events().push_back(std::move(e)); };

	// Sounds

	add({ "noises", "Strange Noises", CAT_SOUND, 25, USES_SOUND, { "Somewhere near", "Right behind you", "In your head" },
		[](Run_t &r)
		{
			static const char *const c_sounds[] = { "slower/scream1.wav", "ambience/asy_crying.wav", "ambience/b_screamdistance4.wav", "ambience/laugh1.wav", "ambience/asy_door_creak.wav",
				"ambience/babycryinroom.wav", "crazylady/lady_alert10.wav", "children/child_alert10.wav", "faster/faster_alert1.wav", "ambience/sickscream.wav" };
			if (!r.Every(Random(2.5f, 5.0f)))
				return;

			const char *sound = Any(c_sounds);
			const float a = Random(0.0f, 6.283f);
			const Vector eyes = Eyes();
			if (r.v == 2)
				Sound(sound, 0.35f, RandomInt(55, 90));
			else
				SoundAt(sound, r.v ? Behind(90.0f) : eyes + Vector(cosf(a), sinf(a), 0.0f) * 350.0f, 0.9f);
		} });

	add({ "footsteps", "Not Alone", CAT_SOUND, 28, USES_SOUND | IS_NASTY, { "Walks behind you", "Runs behind you", "Stops when you stop" },
		[](Run_t &r)
		{
			static const char *const c_steps[] = { "common/npc_step1.wav", "common/npc_step2.wav", "common/npc_step3.wav", "common/npc_step4.wav" };
			if (r.v == 2 && Speed() < 30.0f)
			{
				// One step too many
				if (r.i[0] && r.t > r.f[0])
				{
					r.i[0] = 0;
					SoundAt(Any(c_steps), Behind(80.0f));
				}
				return;
			}
			r.i[0] = 1;
			r.f[0] = r.t + 0.45f;
			if (r.Every(r.v == 1 ? 0.24f : 0.5f))
				SoundAt(Any(c_steps), Behind(r.v == 1 ? 300.0f - 220.0f * fmodf(r.t, 7.0f) / 7.0f : 100.0f));
		} });

	add({ "chainsawnear", "You Hear a Chainsaw", CAT_SOUND, 18, USES_SOUND | IS_NASTY, { "In the distance", "Closer and closer", "All around" },
		[](Run_t &r)
		{
			if (r.first)
				SoundAt("sawrunner/sawrunner_alert20.wav", Behind(300.0f));
			if (!r.Every(1.0f) || r.last)
				return;

			const float a = r.t * 1.2f, dist = r.v == 0 ? 500.0f : r.v == 1 ? 520.0f * (1.0f - r.t / r.duration) + 25.0f : 160.0f;
			SoundAt("boss/sawer/chainsaw_attack.wav", r.v == 2 ? Eyes() + Vector(cosf(a), sinf(a), 0.0f) * dist : Behind(dist), r.v == 0 ? 0.5f : 1.0f);
		} });

	add({ "phone", "Answer the Phone", CAT_SOUND, 16, USES_SOUND, { "Old telephone", "Ringtone", "On silent" },
		[](Run_t &r)
		{
			static const char *c_sounds[] = { "phone/phone_ringing.wav", "phone/phone_ringtone.wav", "phone/phone_vibrate.wav" };
			if (r.Every(r.v == 0 ? 5.0f : r.v == 1 ? 8.0f : 2.5f))
				Sound(c_sounds[r.v], 0.8f);
		} });

	add({ "knocking", "Somebody Knocks", CAT_SOUND, 18, USES_SOUND, { "At the door", "On every wall", "Angry" },
		[](Run_t &r)
		{
			static const char *const c_knocks[] = { "ambience/knack_door.wav", "ambience/knack_door2.wav" };
			if (r.Every(r.v == 2 ? 2.2f : 3.5f))
			{
				SoundAt(r.v == 2 ? "ambience/asy_door_pound.wav" : Any(c_knocks), r.v == 1 ? OnWall(400.0f) : Behind(200.0f));
				if (r.v == 2)
					Shake(2.0f, 0.3f);
			}
		} });

	add({ "laughing", "Who Is Laughing?", CAT_SOUND, 16, USES_SOUND, { "Children", "A madman", "Everybody" },
		[](Run_t &r)
		{
			static const char *const c_children[] = { "ambience/laugh1.wav", "ambience/laugh2.wav", "ambience/laugh3.wav" };
			if (r.Every(r.v == 2 ? 1.2f : 3.5f))
				SoundAt(r.v == 1 || (r.v == 2 && RandomInt(0, 2) == 0) ? "ambience/crazy_guy_laugh.wav" : Any(c_children), OnWall(300.0f));
		} });

	add({ "music", "Wrong Music", CAT_SOUND, 24, USES_SOUND, { "Church bells", "Hunted", "Chapter music", "Radio" },
		[](Run_t &r)
		{
			static const char *c_sounds[] = { "ambience/kyrkklockor.wav", "fear/fear_music.wav", "ambience/new_chapter.wav", "ambience/radioscare.wav" };
			if (r.Every(r.v == 2 ? 7.0f : 12.0f) && r.Left() > 4.0f)
				Sound(c_sounds[r.v], 0.8f);
		} });

	add({ "echo", "Strange Echo", CAT_SOUND, 30, USES_SOUND, { "Cave", "Underwater", "Cathedral", "Tin can" },
		[](Run_t &r)
		{
			static const float c_rooms[] = { 23, 15, 18, 2 };
			HoldVar("room_type", c_rooms[r.v]);
		} });

	add({ "silence", "Silence", CAT_SOUND, 14, USES_SOUND | IS_ALONE | IS_NASTY, { "Not a sound", "Cotton in your ears" },
		[](Run_t &r) { HoldVar("volume", r.v ? 0.12f : 0.0f); } });

	add({ "heartbeat", "Heartbeat", CAT_SOUND, 22, USES_SOUND | USES_FOV, { "Yours", "Faster and faster", "Not yours" },
		[](Run_t &r)
		{
			const float period = r.v == 1 ? 1.3f - 0.9f * r.t / r.duration : 1.1f;
			r.f[0] -= r.dt;
			if (r.f[0] <= 0.0f)
			{
				r.f[0] = period;
				if (r.v == 2)
					SoundAt("player/heartbeat1.wav", Behind(40.0f));
				else
					Sound("player/heartbeat1.wav", 1.0f, r.v ? static_cast<int>(100 + 40 * r.t / r.duration) : 100);
			}
			gFrame.fov = 90.0f - (r.v == 2 ? 0.0f : 4.0f * powf(r.f[0] / period, 3.0f));
			if (r.v != 2)
				Tint(1.0f + 0.25f * r.f[0] / period, 1.0f - 0.1f * r.f[0] / period, 1.0f - 0.1f * r.f[0] / period);
		} });

	// Visions

	add({ "jumpscare", "Boo", CAT_SCARE, 12, IS_NASTY, { "Right away", "Wait for it", "Just the scream" },
		[](Run_t &r)
		{
			struct Face_t { const char *model; float height, dist; };
			static const Face_t c_faces[] =
			{
				{ "models/crazywoman.mdl", 70.0f, 24.0f },
				{ "models/Facehead.mdl", 6.0f, 66.0f },
				{ "models/sawrunner.mdl", 69.0f, 28.0f },
				{ "models/hookedhead.mdl", 2.0f, 15.0f },
				{ "models/slower.mdl", 64.0f, 24.0f },
				{ "models/psycho.mdl", 72.0f, 26.0f },
				{ "models/children.mdl", 50.0f, 22.0f },
			};
			static int s_next = RandomInt(0, 6);
			static const char *const c_screams[] = { "ambience/screamloud.wav", "ambience/dreamer_scream.wav", "ambience/b_screamclose1.wav" };

			if (r.first)
				r.f[0] = r.v == 1 ? Random(3.0f, 9.0f) : 0.6f;

			const float since = r.t - r.f[0];
			if (since < 0.0f)
				return;

			if (!r.i[0])
			{
				r.i[0] = 1;
				r.i[1] = s_next++ % static_cast<int>(std::size(c_faces));
				Sound(Any(c_screams));
				Shake(8.0f, 0.8f);
			}

			if (r.v != 2 && since < 0.85f)
			{
				const Vector eyes = Eyes(), forward = Forward();
				const Face_t &face = c_faces[r.i[1]];
				const float dist = face.dist * (1.8f - 0.8f * min(since * 5.0f, 1.0f));
				const Vector at = eyes + forward * dist - Vector(0.0f, 0.0f, face.height) + RandomDir() * 0.8f;
				Phantom(0, face.model, at, Vector(0.0f, Yaw() + 180.0f, 0.0f), "attack", 255, 2.0f);
				Light(25, eyes + forward * 14.0f, 140.0f, Color(255, 240, 230));
				gFrame.roll = Random(-4.0f, 4.0f);
			}
		} });

	add({ "watcher", "Somebody Is Watching", CAT_ENTITY, 32, IS_NASTY, { "Far away", "Closer each time", "More and more" },
		[](Run_t &r)
		{
			// f[0] is until when nobody stands there, the rest of them use refs-free slots
			static Vector s_spots[8];
			static const char *const c_models[] = { "models/stranger.mdl", "models/hangingman.mdl", "models/taller.mdl", "models/player_sick.mdl" };

			if (r.first)
				r.i[0] = 0;

			const int wanted = r.v == 2 ? min(1 + static_cast<int>(r.t / 4.0f), 8) : 1;
			if (r.i[0] < wanted && r.t >= r.f[0])
			{
				const float far_dist = r.v == 1 ? max(700.0f - r.i[1] * 110.0f, 170.0f) : 750.0f;
				Vector spot;
				if (FindSpot(spot, r.v == 0 && RandomInt(0, 1) ? Where::Front : Where::Anywhere, far_dist * 0.5f, far_dist))
				{
					s_spots[r.i[0]++] = Vector(spot.x, spot.y, FloorBelow(spot));
					r.i[1]++;
				}
				r.f[0] = r.t + 0.5f;
			}

			const float a = std::clamp(min(r.t, r.Left()), 0.0f, 1.0f);
			for (int i = 0; i < r.i[0]; i++)
			{
				const Vector to = Eyes() - s_spots[i];
				Phantom(1 + i, c_models[(r.seed + (r.v == 2 ? i : 0)) % 4], s_spots[i], Vector(0.0f, YawTo(s_spots[i], Eyes()), 0.0f), "idle", static_cast<int>(a * 254.0f), 0.2f);

				// Gone as soon as somebody comes near.
				const bool seen = DotProduct((Vector(0.0f, 0.0f, 0.0f) - to).Normalize(), Forward()) > 0.9f;
				r.f[1] = seen && r.v == 1 ? r.f[1] + r.dt : r.f[1];
				if (to.Length2D() < 130.0f || r.f[1] > 1.6f)
				{
					r.f[1] = 0.0f;
					Sound("ambience/asy_startle.wav", 0.4f, RandomInt(80, 110));
					s_spots[i] = s_spots[--r.i[0]];
					r.f[0] = r.t + 1.5f;
					break;
				}
			}
		} });

	add({ "ghosts", "Ghosts", CAT_ENTITY, 26, 0, { "Walking past", "Circling you", "Simon" },
		[](Run_t &r)
		{
			static const char *const c_models[] = { "models/slower.mdl", "models/crazywoman.mdl", "models/children.mdl", "models/faceless3.mdl" };
			if (r.first || (r.v == 0 && r.Every(6.5f)))
				r.p[0] = Me()->v.origin + FlatForward() * 180.0f, r.p[1] = Right(), r.f[0] = r.t;

			const Vector me = Me()->v.origin;
			const float a = std::clamp(min(r.t, r.Left()), 0.0f, 1.0f);
			Tint(0.88f, 0.96f, 1.1f);

			if (r.v == 0)
			{
				const float k = (r.t - r.f[0]) / 6.5f;
				for (int i = 0; i < 4; i++)
				{
					const Vector at = r.p[0] + r.p[1] * (330.0f - 660.0f * k + i * 55.0f) + Vector(0.0f, 0.0f, -36.0f);
					Phantom(9 + i, c_models[i], at, Vector(0.0f, YawTo(G::ZeroVec, r.p[1] * -1.0f), 0.0f), "walk", static_cast<int>(150.0f * a * sinf(std::clamp(k, 0.0f, 1.0f) * 3.14f)));
					Light(150 + i, at + Vector(0.0f, 0.0f, 45.0f), 130.0f * a, Color(90, 130, 190));
				}
				return;
			}

			for (int i = 0; i < (r.v == 1 ? 5 : 1); i++)
			{
				const float turn = r.t * 0.8f + i * 1.257f;
				const Vector at = r.v == 1 ? me + Vector(cosf(turn) * 130.0f, sinf(turn) * 130.0f, -36.0f) : Trace(me, me + FlatForward() * 95.0f);
				Phantom(9 + i, r.v == 1 ? c_models[i % 4] : "models/player.mdl", at, Vector(0.0f, r.v == 1 ? turn * 57.2958f + 90.0f : Yaw() + 180.0f, 0.0f), r.v == 1 ? "walk" : "idle", static_cast<int>(130.0f * a));
				Light(150 + i, at + Vector(0.0f, 0.0f, r.v == 1 ? 45.0f : 10.0f), 130.0f * a, Color(90, 130, 190));
			}
		} });

	add({ "whispers", "Whispers", CAT_SCARE, 24, 0, { "One at a time", "All at once" },
		[](Run_t &r)
		{
			if (r.Every(r.v ? 0.45f : 2.4f) && r.Left() > 0.5f)
			{
				Caption(Any(c_whispers), r.v ? 1.6f : 2.2f, RandomInt(16, r.v ? 40 : 30), Random(0.18f, 0.82f), Random(0.2f, 0.8f));
				if (r.v == 0)
					Sound("fear/breathing_slow.wav", 0.5f, RandomInt(80, 110));
			}
		} });

	// Tricks

	add({ "fakedeath", "Game Over", CAT_BROKEN, 5, USES_HUD | IS_NASTY | IS_PRANK | IS_SOLO, { "You died", "Loading" },
		[](Run_t &r)
		{
			if (r.first)
				Sound(r.v ? "inventory/server_click.wav" : "player/heartbeat_death.wav");
			gFrame.hide_hud = true;
			Draw2D(DrawDeath, r);
			if (r.last)
				Caption("Just kidding", 2.5f, 30);
		} });

	add({ "fakecrash", "It Is Not a Bug", CAT_BROKEN, 5, USES_SCREEN | USES_HUD | IS_NASTY | IS_PRANK | IS_SOLO, { "Frozen", "Stopped working", "Blue screen" },
		[](Run_t &r)
		{
			UseShader("slideshow", 60.0f);
			gFrame.hide_hud = r.v == 2;
			Draw2D(DrawCrash, r);
			if (r.last)
				Caption("Gotcha", 2.0f, 30);
		} });

	add({ "achievements", "Achievement Unlocked", CAT_SCARE, 22, 0, { "Useless", "Insulting" },
		[](Run_t &r)
		{
			if (r.Every(5.5f))
				Sound("weapons/item_get.wav", 0.6f);
			Draw2D(DrawAchievement, r);
		} });

	add({ "messages", "New Message", CAT_SCARE, 21, 0, { "Unknown number", "Mom" },
		[](Run_t &r)
		{
			if (r.Every(7.0f))
				Sound("phone/phone_vibrate.wav", 0.8f);
			Draw2D(DrawMessage, r);
		} });

	add({ "popups", "Pop-ups", CAT_SCARE, 18, USES_HUD | IS_NASTY, { "A few", "No ad blocker" },
		[](Run_t &r)
		{
			if (r.Every(r.v ? 0.62f : 2.8f))
				Sound("inventory/inventory_click.wav", 0.6f);
			Draw2D(DrawPopups, r);
		} });

	add({ "narrator", "Narrator", CAT_SCARE, 35, 0, { "A poet", "A critic", "The doctor" },
		[](Run_t &r)
		{
			static const char *const c_doctor[] = { "doc_ai/what_u_doin.wav", "doc_ai/stop_doing_that.wav", "doc_ai/be_careful_dont_make_me_angry.wav", "doc_ai/dont_make_me_angry.wav", "doc_ai/simon_stop.wav", "doc_ai/stop.wav" };
			if (!r.Every(r.v == 2 ? 4.5f : 5.0f))
				return;
			if (r.v == 2)
				Sound(Any(c_doctor));
			else
				Caption(Narrate(r), 4.2f, 20, -1.0f, 0.8f);
		} });

	add({ "countdown", "Countdown", CAT_SCARE, 10, USES_HUD, { "To nothing", "To something" },
		[](Run_t &r)
		{
			if (r.Every(1.0f))
				Sound("phone/tone_one.wav", 0.7f, r.Left() < 4.0f ? 130 : 100);
			Draw2D(DrawCountdown, r);
			if (!r.last)
				return;

			if (r.v == 0)
				Caption("Nothing", 2.5f, 40);
			else
			{
				Explosion(Eyes() + FlatForward() * 120.0f, 3.0f);
				Push(FlatForward() * -420.0f + Vector(0.0f, 0.0f, 260.0f));
				Shake(12.0f, 1.2f);
			}
		} });

	add({ "nohud", "Nothing on the Screen", CAT_SCARE, 35, USES_HUD, { "No HUD at all" },
		[](Run_t &) { gFrame.hide_hud = true; } });

	add({ "pong", "Minigame", CAT_SCARE, 25, USES_HUD, { "Slow ball", "Fast ball" },
		[](Run_t &r)
		{
			// p[0] is the ball's speed
			if (r.first)
			{
				r.f[0] = r.f[1] = 0.5f;
				r.f[2] = r.f[3] = 0.5f;
				r.p[0] = Vector(r.v ? 0.75f : 0.42f, 0.3f, 0.0f);
			}

			Vector angles;
			G::Engine.GetViewAngles(angles);
			r.f[2] = std::clamp(0.5f + angles.x / 50.0f, 0.1f, 0.9f);
			r.f[3] += std::clamp(r.f[1] - r.f[3], -0.42f * r.dt, 0.42f * r.dt);

			auto &&v = r.p[0];
			r.f[0] += v.x * r.dt;
			r.f[1] += v.y * r.dt;
			if ((r.f[1] < 0.02f && v.y < 0.0f) || (r.f[1] > 0.98f && v.y > 0.0f))
				v.y = -v.y;

			const bool left = r.f[0] < 0.04f && v.x < 0.0f, right = r.f[0] > 0.96f && v.x > 0.0f;
			if (left || right)
			{
				const float off = r.f[1] - r.f[left ? 2 : 3];
				if (fabsf(off) < 0.12f)
				{
					v.x = -v.x * 1.06f;
					v.y = off * 5.0f;
					Sound("phone/tone_five.wav", 0.4f, 150);
				}
				else
				{
					r.i[left ? 1 : 0]++;
					if (left)
						Hurt(3.0f);
					else
						Heal(5.0f);
					r.f[0] = r.f[1] = 0.5f;
					v = Vector(left ? 0.42f : -0.42f, Random(-0.4f, 0.4f), 0.0f) * (r.v ? 1.7f : 1.0f);
				}
			}
			Draw2D(DrawPong, r);
		} });

	// Chaos itself

	add({ "double", "More Chaos", CAT_META, 0, IS_NASTY, { "Two events", "Three events" },
		[](Run_t &r) { QueueRandom(2 + r.v); } });

	add({ "rush", "Rush Hour", CAT_META, 35, IS_NASTY, { "Events come twice as fast", "Four times as fast" },
		[](Run_t &r) { Rush(r.v ? 4.0f : 2.0f); } });

	add({ "again", "Once Again", CAT_META, 0, 0, { "The last event" },
		[](Run_t &) { Repeat(); } });

	add({ "vote", "Your Choice", CAT_META, 0, 0, { "Three gifts", "Three evils" },
		[](Run_t &r) { Vote(r.v == 0); } });

	add({ "peace", "A Moment of Peace", CAT_META, 18, IS_NICE | IS_BREAK, { "Everything stops", "And heals you" },
		[](Run_t &r)
		{
			if (r.first && r.gone == 0.0f) // Not once more after a level door
				StopOthers(r);
			Rush(0.0f);
			if (r.v && r.Every(0.5f))
				Heal(1.0f);
		} });

	add({ "overtime", "Overtime", CAT_META, 30, 0, { "Events last twice as long", "Events do not want to end" },
		[](Run_t &r) { Extend(r.v ? 5.0f : 2.0f); } });

	add({ "nothing", "Nothing Happens", CAT_META, 0, 0, { "Really", "Or does it?", "You wish" },
		[](Run_t &r)
		{
			if (r.v == 2)
				QueueRandom(1);
			else if (r.v == 1)
				SoundAt("ambience/asy_door_creak.wav", Behind(120.0f));
		} });

	add({ "quick", "Fast Forward Through Chaos", CAT_META, 25, 0, { "Short events", "Very short events" },
		[](Run_t &r)
		{
			Rush(r.v ? 3.0f : 1.7f);
			Extend(r.v ? 0.3f : 0.6f);
		} });
}
