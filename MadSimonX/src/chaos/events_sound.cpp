#include "events.hpp"

#include "utils/ent_utils.hpp"

#include <algorithm>

using namespace Chaos;

template <size_t N>
static const char *Any(const char *const (&list)[N])
{
	return list[RandomInt(0, static_cast<int>(N) - 1)];
}

static Vector Around(float angle, float dist)
{
	const float a = (Yaw() + angle) / 57.2958f;
	const Vector eyes = Eyes();
	return Trace(eyes, eyes + Vector(cosf(a), sinf(a), 0.0f) * dist);
}

void Chaos::AddSoundEvents()
{
	auto add = [](Event_t &&e) { Events().push_back(std::move(e)); };

	// All sounds of the game

	add({ "helium", "Helium", CAT_SOUND, 30, USES_SOUND, { "A little", "Chipmunks", "Higher and higher" },
		[](Run_t &r) { gFrame.sound_pitch = r.v == 0 ? 1.35f : r.v == 1 ? 1.8f : 1.1f + 1.0f * r.t / r.duration; } });

	add({ "deepvoices", "Deep Voices", CAT_SOUND, 30, USES_SOUND | IS_NASTY, { "Tired", "Something huge", "The battery is low" },
		[](Run_t &r)
		{
			gFrame.sound_pitch = r.v == 0 ? 0.75f : r.v == 1 ? 0.5f : 1.0f - 0.58f * r.t / r.duration;
			if (r.v == 2)
				gFrame.sound_wobble = 0.05f;
		} });

	add({ "outoftune", "Out of Tune", CAT_SOUND, 28, USES_SOUND, { "Slightly off", "Completely off", "Up and down" },
		[](Run_t &r)
		{
			if (r.v == 2)
				gFrame.sound_pitch = 1.1f + 0.6f * sinf(r.t * 1.4f);
			else
				gFrame.sound_wobble = r.v ? 0.65f : 0.22f;
		} });

	add({ "wrongsounds", "Wrong Sounds", CAT_SOUND, 28, USES_SOUND, { "Shuffled", "Everything is a baby", "Office hours", "Everything screams" },
		[](Run_t &r)
		{
			static const int c_modes[] = { SOUND_SHUFFLED, SOUND_BABY, SOUND_OFFICE, SOUND_SCREAMS };
			gFrame.sound_mode = c_modes[r.v];
		} });

	add({ "swappedears", "Swapped Ears", CAT_SOUND, 30, USES_SOUND | IS_NASTY, { "Left is right", "Everything is behind you", "Everything is far away" },
		[](Run_t &r) { gFrame.sound_mode = SOUND_MIRRORED + r.v; } });

	add({ "stuckrecord", "Stuck Record", CAT_SOUND, 28, USES_SOUND, { "Everything twice", "Stuttering", "Long echo" },
		[](Run_t &r) { gFrame.sound_mode = SOUND_TWICE + r.v; } });

	add({ "softshoes", "Soft Shoes", CAT_SOUND, 28, USES_SOUND | IS_NASTY, { "Monsters make no sound", "You make no sound" },
		[](Run_t &r) { gFrame.sound_mode = r.v ? SOUND_NO_PLAYER : SOUND_NO_MONSTERS; } });

	// Things that are not there

	add({ "babycry", "Where Is That Baby?", CAT_SOUND, 24, USES_SOUND | IS_NASTY, { "In one corner", "Circling you", "Quiet when you come near" },
		[](Run_t &r)
		{
			if (r.first)
			{
				Vector spot;
				r.p[0] = FindSpot(spot, Where::Anywhere, 200.0f, 600.0f) ? spot : Around(180.0f, 300.0f);
			}

			static const char *const c_cries[] = { "baby/b_attack1.wav", "baby/b_attack2.wav", "ambience/babycryinroom.wav", "baby/b_alert2.wav" };
			if (r.v == 1)
				r.p[0] = Around(r.t * 60.0f, 160.0f);

			const float dist = (r.p[0] - Eyes()).Length();
			if (r.v == 2 && dist < 170.0f)
			{
				// Somewhere else, and for a moment nothing at all
				Vector spot;
				if (FindSpot(spot, Where::Anywhere, 250.0f, 700.0f))
					r.p[0] = spot;
				Sound("saker/babylaugh12.wav", 0.9f);
				r.next = r.t + 3.5f;
				return;
			}

			if (r.Every(r.v == 1 ? 2.6f : 3.7f))
				SoundAt(Any(c_cries), r.p[0]);
		} });

	add({ "doors", "Doors", CAT_SOUND, 22, USES_SOUND | IS_NASTY, { "Somebody came in", "All of them at once", "Open, close, open, close" },
		[](Run_t &r)
		{
			static const char *const c_open[] = { "doors/asy_door_open.wav", "doors/asy_door_open2.wav", "doors/asy_door_open3.wav", "ambience/asy_door_creak.wav" };
			static const char *const c_close[] = { "doors/asy_door_close.wav", "doors/asy_door_close2.wav", "doors/asy_door_close3.wav", "ambience/asy_door_slam.wav" };
			static const char *const c_steps[] = { "common/npc_step1.wav", "common/npc_step2.wav", "common/npc_step3.wav", "common/npc_step4.wav" };

			switch (r.v)
			{
			case 0:
			{
				// A door, then slow steps that end right behind you
				if (r.first)
				{
					r.p[0] = Around(180.0f, 700.0f);
					SoundAt("ambience/asy_door_creak.wav", r.p[0]);
				}
				const float walk = std::clamp((r.t - 4.0f) / 11.0f, 0.0f, 1.0f);
				if (r.t > 4.0f && walk < 1.0f && r.Every(0.75f))
					SoundAt(Any(c_steps), r.p[0] + (Around(180.0f, 60.0f) - r.p[0]) * walk);
				if (walk >= 1.0f && !r.i[0]++)
					SoundAt("cutscene/hellothar.wav", Around(180.0f, 50.0f));
				break;
			}
			case 1:
				if (r.Every(Random(0.25f, 0.9f)))
					SoundAt(RandomInt(0, 1) ? Any(c_open) : Any(c_close), Around(Random(0.0f, 360.0f), Random(100.0f, 500.0f)));
				break;
			case 2:
				if (r.first)
					r.p[0] = Around(180.0f, 200.0f);
				if (r.Every(max(2.2f - r.t * 0.09f, 0.45f)))
					SoundAt(r.i[0]++ % 2 ? Any(c_close) : Any(c_open), r.p[0]);
				break;
			}
		} });

	add({ "gunfight", "Gunfight Next Door", CAT_SOUND, 22, USES_SOUND, { "Two streets away", "It is getting closer", "You are in the middle" },
		[](Run_t &r)
		{
			static const char *const c_shots[] = { "weapons/glock/glock_fire.wav", "weapons/revolver/revolver_fire.wav", "weapons/shotgun/shoot.wav", "weapons/m16/m16_fire.wav", "weapons/p345/p345_fire.wav", "weapons/rifle/rifle_fire.wav" };
			static const char *const c_hits[] = { "weapons/ric1.wav", "weapons/ric2.wav", "weapons/ric3.wav", "weapons/ric4.wav", "weapons/ric5.wav", "debris/bustglass1.wav" };

			if (r.Every(1.4f))
			{
				// A burst from one place
				r.i[0] = RandomInt(1, 5);
				r.i[1] = RandomInt(0, 5);
				r.f[0] = r.t;
				r.p[0] = Around(Random(0.0f, 360.0f), 1500.0f);
			}

			if (r.i[0] <= 0 || r.t < r.f[0])
				return;

			r.i[0]--;
			r.f[0] = r.t + Random(0.11f, 0.25f);

			const float near_by = r.v == 0 ? 0.2f : r.v == 1 ? 0.2f + 0.7f * r.t / r.duration : 0.9f;
			SoundAt(c_shots[r.i[1]], r.p[0], near_by);
			Light(r.i[0], r.p[0], 180.0f + near_by * 150.0f, Color(255, 190, 110), 0.08f);

			if (near_by > 0.6f)
			{
				const Vector to = Around(Random(0.0f, 360.0f), 800.0f);
				Vector at = to + Vector(0.0f, 0.0f, Random(-30.0f, 30.0f));
				SoundAt(Any(c_hits), at, 0.6f);
				G::Engine.pEfxAPI->R_SparkShower(at);
				Beam(r.p[0], at, Color(255, 220, 150), 0.6f, 0.0f, 0.06f);
			}
		} });

	add({ "radio", "Police Radio", CAT_SOUND, 26, USES_SOUND, { "Only static", "All units", "They are looking for you" },
		[](Run_t &r)
		{
			static const char *const c_calls[] = { "All units: shots fired.", "Unit four does not answer.", "The whole street is dark.", "Nobody go in there alone.", "Who turned off the lights?" };
			static const char *const c_you[] = { "Suspect wears a hood.", "Suspect talks to himself.", "Suspect is right below us.", "He can hear us. Change the channel.", "Simon, please stay where you are." };

			Loop(r.v == 0 ? "ambience/tv_noise.wav" : "ambience/police_radio_city.wav", r.v == 0 ? 0.35f : 0.6f);
			if (r.v && r.Every(5.0f))
			{
				Sound("weapons/radio/radio_start.wav", 0.9f);
				const auto &list = r.v == 1 ? c_calls : c_you;
				Caption((std::string("\"") + list[(r.seed + r.i[0]++) % 5] + "\"").c_str(), 3.8f, 18);
			}
		} });

	add({ "traffic", "Invisible Traffic", CAT_SOUND, 22, USES_SOUND | IS_NASTY, { "Passing cars", "Near miss", "A train" },
		[](Run_t &r)
		{
			static const char *const c_cars[] = { "saker/cars4.wav", "ambience/bil1.wav", "saker/cars3.wav" };
			const float period = r.v == 2 ? 11.0f : r.v == 1 ? 4.5f : 5.5f;

			if (r.Every(period))
			{
				r.f[0] = r.t;
				r.f[1] = Random(0.0f, 360.0f);
				if (r.v == 2)
				{
					Sound("ambience/trainhorn2.wav", 0.7f);
					Sound("ambience/train_by_dc.wav", 1.0f);
					Shake(5.0f, 5.0f);
				}
				else
					Sound(Any(c_cars), 0.9f);
				if (r.v == 1)
				{
					Sound("aompa/carhorn7.wav", 0.8f);
					Sound("ambience/tiresqueak.wav", 0.8f);
				}
			}

			// Its headlights go past on the walls.
			const float part = (r.t - r.f[0]) / (r.v == 2 ? 4.0f : 2.2f);
			if (part < 1.0f)
			{
				const Vector at = Around(r.f[1] + 180.0f * part, 260.0f);
				Light(0, at, 420.0f, r.v == 2 ? Color(255, 240, 200) : Color(255, 250, 230));
				if (r.v == 1 && part > 0.45f && !(r.i[0] & 1))
				{
					r.i[0] |= 1;
					Push(Right() * 220.0f + Vector(0.0f, 0.0f, 120.0f));
					Punch(4.0f, 0.0f, 9.0f);
				}
			}
			else
				r.i[0] = 0;
		} });

	add({ "breathing", "Somebody Breathes", CAT_SOUND, 24, USES_SOUND | IS_NASTY, { "On your neck", "From one wall to the other", "You can not catch your breath" },
		[](Run_t &r)
		{
			if (r.v == 2)
			{
				static const char *const c_tired[] = { "player/sprint/sprint_breathe1.wav", "player/sprint/sprint_breathe2.wav", "player/sprint/sprint_breathe3.wav", "player/sprint/sprint_breathe4.wav", "player/sprint/sprint_breathe5.wav" };
				if (r.Every(1.6f))
				{
					Sound(Any(c_tired), 1.0f);
					Punch(0.8f, 0.0f, 0.0f);
				}
				return;
			}

			if (r.Every(r.v ? 2.5f : 15.0f))
				SoundAt(r.v ? "fear/breathing_end.wav" : "cutscene/slower_breathe.wav", r.v ? Around(r.i[0]++ % 2 ? 90.0f : -90.0f, 300.0f) : Around(180.0f, 30.0f));
			if (r.v == 0 && r.Left() < 1.0f && !r.i[1]++)
				SoundAt("slower/slower_alert10.wav", Around(180.0f, 60.0f));
		} });

	add({ "doctorspeaks", "The Doctor Is Talking", CAT_SOUND, 22, USES_SOUND, { "Through the wall", "Right next to you" },
		[](Run_t &r)
		{
			static const char *const c_lines[] = { "doc_ai/what_u_doin.wav", "doc_ai/stop_doing_that.wav", "doc_ai/simon_stop.wav", "doc_ai/dont_make_me_angry.wav", "doc_ai/be_careful_dont_make_me_angry.wav", "doc_ai/stop.wav" };
			if (r.Every(Random(3.2f, 5.0f)))
				SoundAt(c_lines[(r.seed + r.i[0]++) % 6], Around(Random(90.0f, 270.0f), r.v ? 45.0f : 450.0f), r.v ? 1.0f : 0.6f);
		} });

	add({ "talking", "Talking to Himself", CAT_SOUND, 26, USES_SOUND, { "Simon comments", "Everything hurts", "Feeling sick" },
		[](Run_t &r)
		{
			static const char *const c_talk[] = { "subtitles/hellokitty.wav", "subtitles/stillthere.wav", "subtitles/sub2.wav", "subtitles/whatthe.wav", "subtitles/shitmahbag.wav", "subtitles/ough.wav" };
			static const char *const c_pain[] = { "player/vocal/pain/pain1.wav", "player/vocal/pain/pain5.wav", "player/vocal/pain/pain9.wav", "player/vocal/pain/pain12.wav", "player/vocal/pain/pain15.wav" };

			if (!r.Every(r.v == 0 ? 5.5f : r.v == 1 ? Random(1.0f, 2.5f) : 4.5f))
				return;

			if (r.v == 0)
				Sound(c_talk[(r.seed + r.i[0]++) % 6], 1.0f);
			else if (r.v == 1)
			{
				Sound(Any(c_pain), 0.9f);
				Punch(Random(-3.0f, 3.0f), Random(-3.0f, 3.0f), Random(-3.0f, 3.0f));
			}
			else
			{
				Sound("player/vocal/vomit/vomit1.wav", 1.0f);
				Punch(14.0f, 0.0f, 3.0f);
			}
		} });

	add({ "wildlife", "Back to Nature", CAT_SOUND, 30, USES_SOUND | IS_NICE, { "Morning birds", "Summer night", "Crows" },
		[](Run_t &r)
		{
			static const char *const c_crows[] = { "ambience/crow1.wav", "ambience/crow2.wav" };
			if (r.v < 2)
				Loop(r.v ? "ambience/cricketsnight.wav" : "ambience/birdsmorning.wav", 1.0f);
			else if (r.Every(Random(0.4f, 1.6f)))
				SoundAt(Any(c_crows), Eyes() + Vector(Random(-200.0f, 200.0f), Random(-200.0f, 200.0f), 120.0f));

			// A bit of morning sun
			if (r.v == 0)
				Tint(1.15f, 1.05f, 0.85f);
		} });

	add({ "tooloud", "Too Loud", CAT_SOUND, 20, USES_SOUND | IS_NASTY, { "Ringing ears", "Alarm clock", "Everything in this town is broken" },
		[](Run_t &r)
		{
			static const char *const c_breaks[] = { "debris/bustglass1.wav", "debris/bustglass2.wav", "debris/bustmetal1.wav", "debris/bustcrate1.wav", "debris/bustconcrete1.wav", "saker/tavelfall.wav", "ambience/trainsmash.wav" };
			if (r.v == 0 && r.Every(11.0f))
				Sound("ec/ear_ringing.wav", 0.9f);
			if (r.v == 1 && r.Every(1.25f))
				Sound("ec/beeper.wav", 0.8f);
			if (r.v == 2 && r.Every(Random(0.3f, 1.1f)))
				SoundAt(Any(c_breaks), Around(Random(0.0f, 360.0f), Random(150.0f, 500.0f)));
		} });
}
