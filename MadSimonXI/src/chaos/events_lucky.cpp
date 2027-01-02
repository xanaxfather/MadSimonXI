#include "odd_internal.hpp"

#include "utils/ent_utils.hpp"

using namespace Chaos;
using namespace U::Gfx;
using namespace Chaos::Fun;
using namespace Chaos::Odd;

//
// Events that are on Simon's side: new moves, odd bullets and small gifts.
//

static const Color Gold(255, 205, 80), Mint(120, 235, 160), Ice(120, 200, 255), Rose(255, 110, 140);

// Guardian angel

static void DrawAngel(const Run_t &r)
{
	const float since = r.t - r.f[0];
	if (since < 0.8f)
		Rect(0.0f, 0.0f, Width(), Height, Color(255, 240, 200), 0.35f * (1.0f - since / 0.8f));
}

// Coffee

static void DrawCoffee(const Run_t &r)
{
	if (r.i[0] < 3)
		Bubble(r.p[0] + Vector(0.0f, 0.0f, 62.0f), r.v ? "Triple espresso" : "Free coffee");
	if (r.f[0] > r.t)
		Meter("CAFFEINE", (r.f[0] - r.t) / 10.0f, Color(190, 120, 60));
}

// Coins

constexpr int CoinCount = 10;
static Vector s_coins[CoinCount];
static int s_coin[CoinCount]; // 0 lies there, 1 has jumped away once, 2 is taken

static void DrawCoins(const Run_t &r)
{
	char text[32];
	snprintf(text, sizeof(text), "%d of %d coins", r.i[0], CoinCount);
	Meter("COINS", r.i[0] / static_cast<float>(CoinCount), Gold, text);
}

// Recycling: bullets for the gun in the hand

static const char *AmmoFor(const char *weapon)
{
	static const struct { const char *weapon, *ammo; } c_ammo[] =
	{
		{ "weapon_glock", "ammo_glock" }, { "weapon_shotgun", "ammo_shells" }, { "weapon_revolver", "ammo_revolver" }, { "weapon_tmp", "ammo_tmp" },
		{ "weapon_vp70", "ammo_vp70" }, { "weapon_p345", "ammo_p345" }, { "weapon_rifle", "ammo_rifle" }, { "weapon_g43", "ammo_g43" },
		{ "weapon_mp5", "ammo_mp5" }, { "weapon_m16", "ammo_m16" },
	};
	for (auto &&pair : c_ammo)
	{
		if (!strcmp(pair.weapon, weapon) && CanSpawn(pair.ammo))
			return pair.ammo;
	}
	return CanSpawn("ammo_glock") ? "ammo_glock" : "weapon_syringe";
}

static void DropInFront(const char *classname)
{
	const Vector eyes = Eyes(), dir = FlatForward() + Right() * Random(-0.5f, 0.5f);
	if (auto ent = SpawnAt(classname, Trace(eyes, eyes + dir * 75.0f) - dir * 20.0f))
		KeepSpawned(ent);
}

static void DrawRecycling(const Run_t &r)
{
	char text[48];
	snprintf(text, sizeof(text), "%d of 6 empty shells", r.i[0] % 6);
	Meter("RECYCLING", (r.i[0] % 6) / 6.0f, Color(90, 200, 90), text);
}

// Second wind, groundpound

static void DrawWind(const Run_t &r)
{
	if (r.i[0])
		Meter("SECOND WIND", Me()->v.health / 70.0f, Color(255, 150, 60));
}

// Freeze bullets

struct Timed_t
{
	Ref_t ref;
	float until;
};
static std::vector<Timed_t> s_frozen;

// Critical hits

static void DrawCrit(const Run_t &r)
{
	const float since = r.t - r.f[0];
	float x, y;
	if (since > 1.0f || !r.i[0] || !ToPage(r.p[0] + Vector(0.0f, 0.0f, 20.0f + since * 26.0f), x, y))
		return;
	char text[24];
	snprintf(text, sizeof(text), r.i[0] > 1 ? "CRITICAL! %d" : "%d", r.i[1]);
	const int size = r.i[0] > 1 ? 40 : 20;
	Text(x - TextWidth(text, size) / 2.0f, std::clamp(y, 90.0f, 480.0f), text, size, r.i[0] > 1 ? Color(255, 200, 40) : White);
}

// Power nap

static void DrawNap(const Run_t &r)
{
	const float shut = Clamp01(r.f[0]) * (Height * 0.5f - 60.0f);
	if (shut <= 0.0f)
		return;
	Rect(0.0f, 0.0f, Width(), shut, Color(4, 3, 3), 0.94f);
	Rect(0.0f, Height - shut, Width(), shut, Color(4, 3, 3), 0.94f);
	if (r.f[0] < 1.0f)
		return;
	for (int i = 0; i < 3; i++)
	{
		const float k = fmodf(r.t * 0.5f + i / 3.0f, 1.0f);
		Text(Width() * 0.56f + k * 90.0f + sinf(k * 9.0f) * 10.0f, Height * 0.5f - k * 110.0f, "Z", 18 + i * 8, Color(200, 210, 240));
	}
}

// Blood bank

static void DrawBank(const Run_t &r)
{
	const float in = r.f[1], out = in * 2.0f * Clamp01(r.t / (r.duration - 1.0f));
	char text[64];
	snprintf(text, sizeof(text), "Put in: %.0f. Worth now: %.0f", in, max(in, out));
	Meter("BLOOD BANK", r.t / r.duration, Color(200, 30, 30), text);
}

// Free hugs

static const char *const c_huggers[] = { "models/stranger.mdl", "models/crazywoman.mdl", "models/slower.mdl" };
static Vector s_huggers[3];

static void DrawHugs(const Run_t &r)
{
	for (int i = 0; i < (r.v ? 3 : 1); i++)
	{
		if (!(r.i[0] & 1 << i) && (s_huggers[i] - Feet()).Length() < 700.0f)
			Bubble(s_huggers[i] + Vector(0.0f, 0.0f, 84.0f), i == 2 ? "FREE HUGS (please)" : "Free hugs!");
	}
}

// Wishing well

static void DrawWell(const Run_t &r)
{
	const int left = (r.v ? 3 : 1) - r.i[0];
	if (left <= 0)
		return;
	char text[48];
	const bool is_close = FlatDistance(Feet(), r.p[0]) < 85.0f;
	snprintf(text, sizeof(text), is_close ? "Press E to make a wish" : left > 1 ? "%d wishes left" : "One wish left", left);
	Bubble(r.p[0] + Vector(0.0f, 0.0f, 34.0f), text);
}

// Naptime: who sleeps, and with how much health

struct Sleeper_t
{
	Ref_t ref;
	float health;
	bool is_awake;
};
static std::vector<Sleeper_t> s_sleepers;

static void DrawSleepers(const Run_t &r)
{
	int n = 0;
	for (auto &&s : s_sleepers)
	{
		auto ent = s.ref.Get();
		if (!ent || s.is_awake || n >= 6 || !IsSeen(ent))
			continue;
		static const char *const c_snores[] = { "Z", "Zz", "Zzz", "Zzz..." };
		Bubble(Head(ent), c_snores[static_cast<int>(r.t * 2.0f + n++) % 4]);
	}
}

// Level up

static const char *const c_skills[] = { "+1 luck", "+2 walking", "+1 charisma, nobody will notice", "+3 opening doors", "+1 screaming", "+5 reading notes in the dark", "+1 courage, sold separately" };

static void DrawLevel(const Run_t &r)
{
	char title[24];
	snprintf(title, sizeof(title), "LEVEL %d", r.i[0] + 1);
	Meter(title, r.f[0] / (r.v ? 220.0f : 110.0f), Color(90, 150, 255), "Walk and fight to learn");
}

// Echo hits

struct Wound_t
{
	Ref_t ref;
	float damage, due;
	int left;
};
struct Seen_t
{
	Ref_t ref;
	float health;
};
static std::vector<Wound_t> s_echoes;
static std::vector<Seen_t> s_seen;

// Focus, dash

static void DrawFocus(const Run_t &r)
{
	Meter("FOCUS", r.f[0], Ice, "Crouch to slow down time");
}

// Lazy bullets

struct Lazy_t
{
	Vector at, dir;
	float until;
};
static std::vector<Lazy_t> s_lazy;

// Fitness watch

static void DrawFitness(const Run_t &r)
{
	char text[48];
	if (r.v)
		snprintf(text, sizeof(text), "Sat still for %.0f of 12 seconds", r.f[0]);
	else
		snprintf(text, sizeof(text), "%.0f of 80 metres", r.f[0]);
	Meter(r.v ? "COUCH GOAL" : "FITNESS GOAL", r.f[0] / (r.v ? 12.0f : 80.0f), Mint, r.i[0] ? "Goal reached!" : text);
}

// Cheat code

static const int c_codes[][10] =
{
	{ IN_FORWARD, IN_FORWARD, IN_BACK, IN_BACK, IN_MOVELEFT, IN_MOVERIGHT, IN_MOVELEFT, IN_MOVERIGHT, 0, 0 },
	{ IN_BACK, IN_BACK, IN_FORWARD, IN_MOVERIGHT, IN_MOVERIGHT, IN_MOVELEFT, IN_JUMP, IN_MOVELEFT, IN_DUCK, IN_JUMP },
};

static const char *KeyName(int key)
{
	return key == IN_FORWARD ? "W" : key == IN_BACK ? "S" : key == IN_MOVELEFT ? "A" : key == IN_MOVERIGHT ? "D" : key == IN_JUMP ? "JUMP" : "CROUCH";
}

static void DrawCheat(const Run_t &r)
{
	const int count = r.v ? 10 : 8;
	float w = 0.0f;
	for (int i = 0; i < count; i++)
		w += TextWidth(KeyName(c_codes[r.v][i]), 18) + 26.0f;

	float x = (Width() - w) / 2.0f;
	const float y = 168.0f;
	Rect(x - 16.0f, y - 34.0f, w + 32.0f, 84.0f, Color(12, 12, 16), 0.82f);
	Centered(r.i[2] ? "CHEAT ACTIVATED" : "ENTER THE SECRET CODE WITH YOUR KEYS", y - 26.0f, 14, r.i[2] ? Mint : Dim);
	for (int i = 0; i < count; i++)
	{
		const char *name = KeyName(c_codes[r.v][i]);
		const float wide = TextWidth(name, 18) + 18.0f;
		const bool is_done = i < r.i[0], is_next = i == r.i[0];
		const bool is_wrong = is_next && r.t - r.f[0] < 0.4f && r.f[0] > 0.0f;
		Rect(x, y, wide, 32.0f, is_done ? Color(40, 130, 60) : is_wrong ? Color(160, 30, 20) : Color(40, 40, 46), 0.95f);
		Outline(x, y, wide, 32.0f, is_next ? White : Color(90, 90, 96), is_next ? 1.0f : 0.6f);
		Text(x + 9.0f, y + 6.0f, name, 18, White);
		x += wide + 8.0f;
	}
}

static void AddHelp()
{
	auto add = [](Event_t event) { Events().push_back(std::move(event)); };

	add({ "guardianangel", "Guardian Angel", CAT_HEALTH, 45.0f, USES_HEALTH | IS_NICE, { "One miracle", "Three small miracles" },
		[](Run_t &r)
		{
			// i[0] counts the miracles, f[0] is when the last one was
			if (r.first)
			{
				r.f[0] = -9.0f;
				Caption("Somebody is watching over you", 2.5f);
			}
			const int most = r.v ? 3 : 1;
			const float health = Me()->v.health;
			if (!r.last && health > 0.0f && health < 30.0f && r.i[0] < most && r.t - r.f[0] > 3.0f)
			{
				r.i[0]++;
				r.f[0] = r.t;
				Heal(r.v ? 30.0f : 70.0f);
				for (auto ent : KnownMonsters(280.0f))
				{
					if (!IsBoss(ent))
						Toss(ent, Away(ent) * 420.0f + Up * 170.0f);
				}
				Sound("common/survival_timeplus.wav", 1.0f, 70);
				Caption(r.i[0] == most ? "That was the last one. Be careful" : "Not today", 2.5f);
				Light(1, Me()->v.origin, 420.0f, Color(255, 235, 180), 1.5f);
			}
			if (r.i[0] < most)
			{
				Ring(Eyes() + Up * 15.0f, Up, 8.0f, 1.6f, Color(255, 232, 150), 0.9f);
				Light(0, Eyes() + Up * 16.0f, 110.0f, Color(255, 225, 150));
			}
			Draw2D(DrawAngel, r);
		} });

	add({ "secondwind", "Second Wind", CAT_HEALTH, 40.0f, USES_STAMINA | USES_SPEED | IS_NICE, { "When it gets bad", "Right now" },
		[](Run_t &r)
		{
			if (r.first && !r.v)
				Caption("Your second wind waits until you need it", 3.0f);
			const float health = Me()->v.health;
			if (!r.i[0] && (r.v || health < 40.0f))
			{
				r.i[0] = 1;
				Sound("player/breathe1.wav", 1.0f, 120);
				Caption("You are not done yet", 2.0f);
			}
			if (r.i[0])
			{
				HoldVar("smn_infinite_stamina", 1.0f);
				RunAt(r, 290.0f);
				if (health < 70.0f && r.Every(1.0f))
					Heal(2.0f);
				Tint(1.06f, 1.0f, 0.92f);
			}
			Draw2D(DrawWind, r);
		} });

	add({ "powernap", "Power Nap", CAT_HEALTH, 30.0f, USES_HEALTH | IS_NICE, { "Sweet dreams", "Bad dreams" },
		[](Run_t &r)
		{
			// f[0] is how deep he sleeps
			if (r.first)
				Caption("Crouch and keep still for a quick nap", 3.5f);
			const bool is_resting = (Me()->v.flags & FL_DUCKING) && Speed() < 12.0f && !IsHeld(IN_ATTACK);
			r.f[0] = is_resting ? min(r.f[0] + r.dt * 0.9f, 1.0f) : max(r.f[0] - r.dt * 3.0f, 0.0f);
			if (r.f[0] >= 1.0f)
			{
				if (r.Every(1.0f))
				{
					Heal(r.v ? 6.0f : 4.0f);
					if (r.v && RandomInt(0, 3) == 0)
					{
						Sound("ambience/asy_sobbing.wav", 0.5f, RandomInt(70, 95));
						Punch(Random(-3.0f, 3.0f), Random(-4.0f, 4.0f), 0.0f);
					}
				}
				Loop("player/breathe1.wav", 0.35f, 62);
				if (r.v)
					Tint(1.1f, 0.8f, 0.8f);
			}
			else
				SoundFx::StopLoops(r.event);
			Draw2D(DrawNap, r);
		} });

	add({ "bloodbank", "Blood Bank", CAT_HEALTH, 20.6f, 0, { "A small deposit", "All your savings" },
		[](Run_t &r)
		{
			// f[1] is what lies in the bank. It is given back early if the event has to end.
			if (r.first)
			{
				// What cannot be taken, as in god mode, is not in the bank either.
				const float before = Me()->v.health;
				Hurt(floorf(std::clamp(before - 10.0f, 0.0f, r.v ? 30.0f : 15.0f)));
				r.f[1] = max(before - Me()->v.health, 0.0f);
				if (r.gone == 0.0f)
					Caption("Thank you for your deposit. It doubles in twenty seconds", 3.5f);
			}
			if (!r.i[0] && (r.last || r.Left() < 0.6f))
			{
				r.i[0] = 1;
				Heal(r.last ? r.f[1] : max(r.f[1] * 2.0f, 5.0f));
				if (!r.last)
				{
					Sound("player/go_to_heal.wav", 0.8f);
					Caption("Paid out with 100% interest", 3.0f);
				}
			}
			Draw2D(DrawBank, r);
		} });

	add({ "levelup", "Level Up", CAT_HEALTH, 50.0f, IS_NICE, { "Fast learner", "The long grind" },
		[](Run_t &r)
		{
			// f[0] is the experience, i[0] the level
			r.f[0] += min(Speed(), 300.0f) * r.dt * 0.12f + Kills(r) * 60.0f;
			const float need = r.v ? 220.0f : 110.0f;
			if (r.f[0] >= need && !r.last)
			{
				r.f[0] -= need;
				r.i[0]++;
				Heal(r.v ? 18.0f : 8.0f);
				Sound("common/survival_timeplus.wav", 0.8f, min(100 + r.i[0] * 8, 160));
				Light(0, Me()->v.origin, 300.0f, Gold, 1.0f);
				Sparkle(Feet() + FlatForward() * 40.0f, Gold, 24, 110.0f);
				char text[96];
				snprintf(text, sizeof(text), "LEVEL %d!  %s", r.i[0] + 1, Pick(c_skills, Hash(r.seed, r.i[0])));
				Caption(text, 2.8f, 26);
			}
			Draw2D(DrawLevel, r);
		} });

	add({ "thorns", "Thorns", CAT_HEALTH, 35.0f, USES_HEALTH | NEEDS_MONSTER | IS_NICE, { "The nearest one pays", "Everyone near pays" },
		[](Run_t &r)
		{
			const float health = Me()->v.health;
			const float lost = r.f[0] - health;
			r.f[0] = health;
			if (r.first || lost < 1.0f || health <= 0.0f)
				return;
			for (auto ent : KnownMonsters(r.v ? 400.0f : 900.0f))
			{
				const Vector at = Middle(ent);
				Beam(Eyes() - Up * 12.0f, at, Color(255, 40, 40), 4.0f, 8.0f, 0.35f);
				Sparkle(at, Color(200, 20, 20), 12);
				HurtMonster(ent, max(lost * 3.0f, 15.0f));
				if (!r.v)
					break;
			}
			Sound("debris/flesh2.wav", 0.7f, 120);
		} });

	add({ "fitness", "Fitness Watch", CAT_HEALTH, 45.0f, IS_NICE, { "80 metres", "For the couch" },
		[](Run_t &r)
		{
			if (r.first)
				Caption(r.v ? "Today's goal: sit still" : "Today's goal: take a walk", 3.0f);
			if (!r.i[0])
			{
				if (r.v)
					r.f[0] += Speed() < 12.0f ? r.dt : 0.0f;
				else if (OnGround())
					r.f[0] += min(Speed(), 500.0f) * r.dt / 39.0f;
				if (r.f[0] >= (r.v ? 12.0f : 80.0f))
				{
					r.i[0] = 1;
					r.duration = r.t + 3.0f;
					Heal(30.0f);
					Sound("common/survival_timeplus.wav", 0.9f);
					Caption(r.v ? "You did nothing. Well done! +30 health" : "Goal reached! +30 health", 3.0f);
				}
			}
			Draw2D(DrawFitness, r);
		} });

	add({ "compliments", "Compliment Generator", CAT_SCARE, 26.0f, IS_NICE, { "Kind words", "Almost kind words" },
		[](Run_t &r)
		{
			static const char *const c_kind[] = { "You hold that flashlight beautifully", "Your jacket is doing great work today", "You are somebody's favourite patient", "Nobody opens doors like you do",
				"You have the footsteps of a winner", "Even the fog looks at you twice", "You are braver than the last one", "Your inventory is very tidy" };
			static const char *const c_almost[] = { "You are not the worst Simon I have seen", "You scream quieter than most", "You nearly looked confident there", "You missed, but with style",
				"Your hair hides a lot of your face. Good", "You would make a fine second place", "You die less often than expected", "That was almost the right way" };
			if (r.Every(4.0f) && r.Left() > 2.0f)
			{
				Caption(r.v ? Pick(c_almost, r.seed + r.i[0]) : Pick(c_kind, r.seed + r.i[0]), 3.2f, 24);
				r.i[0]++;
				Heal(4.0f);
				Sound("weapons/item_get.wav", 0.5f, 130);
			}
		} });

	add({ "cheatcode", "Cheat Code", CAT_BROKEN, 32.0f, IS_NICE, { "The one everybody knows", "The long one" },
		[](Run_t &r)
		{
			// i[0] keys are right, i[1] are the buttons, i[2] says that it is done, f[0] is the last mistake
			if (r.first)
				r.i[1] = Buttons();
			const int pressed = Pressed(r.i[1]) & (IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT | (r.v ? IN_JUMP | IN_DUCK : 0));
			const int count = r.v ? 10 : 8;
			if (pressed && !r.i[2] && !r.last)
			{
				if (pressed & c_codes[r.v][r.i[0]])
				{
					Sound("ui/buttonclick.wav", 0.7f, 90 + r.i[0] * 8);
					r.i[0]++;
				}
				else
				{
					if (r.i[0])
					{
						r.f[0] = r.t;
						Sound("common/wpn_denyselect.wav", 0.5f);
					}
					r.i[0] = (pressed & c_codes[r.v][0]) != 0;
				}
				if (r.i[0] == count)
				{
					r.i[2] = 1;
					r.duration = r.t + 3.0f;
					Heal(r.v ? 100.0f : 50.0f);
					DropInFront(AmmoFor(Gun() ? U::Ent::Str(Gun()->pev->classname) : ""));
					DropInFront("weapon_syringe");
					Sound("common/survival_timeplus.wav", 1.0f);
				}
			}
			Draw2D(DrawCheat, r);
		} });
}

static void AddGifts()
{
	auto add = [](Event_t event) { Events().push_back(std::move(event)); };

	add({ "coffee", "Coffee Break", CAT_ENTITY, 35.0f, USES_SPEED | IS_NICE, { "Fresh", "Triple espresso" },
		[](Run_t &r)
		{
			// i[0] cups, f[0] is when it wears off, f[1] when the next cup is ready
			const char *machine = "models/outofit/props/coffee_machine.mdl";
			if (r.first)
			{
				r.p[0] = FloorAt(0.0f, 130.0f);
				r.f[2] = YawTo(r.p[0], Eyes());
			}
			Phantom(0, machine, r.p[0] + Lift(machine), Vector(0.0f, r.f[2], 0.0f));
			if (r.i[0] < 3)
				Light(0, r.p[0] + Up * 40.0f, 110.0f, Color(255, 190, 120));
			if (r.i[0] < 3 && r.t > 1.0f && r.t > r.f[1] && FlatDistance(Feet(), r.p[0]) < 62.0f)
			{
				static const char *const c_cups[] = { "Ahh. Coffee", "One more will not hurt", "You can hear colors now" };
				Caption(c_cups[r.i[0]++], 2.2f);
				r.f[1] = r.t + 2.5f;
				r.f[0] = r.t + 10.0f;
				Heal(8.0f);
				Sound("player/pl_slosh2.wav", 0.8f, 130);
			}
			if (r.f[0] > r.t)
			{
				RunAt(r, r.v ? 460.0f : 310.0f);
				if (r.v)
				{
					gFrame.roll = sinf(r.t * 41.0f) * 0.5f;
					gFrame.pitch = sinf(r.t * 53.0f) * 0.4f;
				}
			}
			Draw2D(DrawCoffee, r);
		} });

	add({ "coins", "Coin Collector", CAT_WORLD, 38.0f, IS_NICE, { "In a row", "In a circle", "They do not want to be caught" },
		[](Run_t &r)
		{
			if (r.first)
			{
				for (int i = 0; i < CoinCount; i++)
				{
					const float angle = r.v == 0 ? sinf(i * 0.7f) * 14.0f : i * 36.0f;
					s_coins[i] = FloorAt(angle, r.v == 0 ? 70.0f + i * 42.0f : r.v == 1 ? 150.0f : Random(140.0f, 320.0f)) + Up * 26.0f;
					s_coin[i] = 0;
				}
			}
			const Vector me = Feet();
			for (int i = 0; i < CoinCount; i++)
			{
				if (s_coin[i] == 2)
					continue;
				const float turn = r.t * 3.5f + i;
				const Vector normal(cosf(turn), sinf(turn), 0.0f);
				const Vector at = s_coins[i] + Up * (sinf(r.t * 2.5f + i) * 3.0f);
				Disc(at, normal, 9.0f, Color(255, 225, 110), Color(215, 150, 30), 1.0f);
				Ring(at, normal, 9.0f, 1.6f, Color(255, 240, 170), 0.9f);

				if (r.t < 0.5f || fabsf(s_coins[i].z - me.z) > 90.0f || FlatDistance(s_coins[i], me) > (r.v == 2 && !s_coin[i] ? 75.0f : 42.0f))
					continue;
				if (r.v == 2 && !s_coin[i])
				{
					s_coins[i] = FloorAt(Random(0.0f, 360.0f), Random(120.0f, 260.0f)) + Up * 26.0f;
					s_coin[i] = 1;
					Sound("ui/buttonrollover.wav", 0.6f, 150);
					continue;
				}
				s_coin[i] = 2;
				r.i[0]++;
				Heal(2.0f);
				Sound("weapons/item_get.wav", 0.7f, 100 + r.i[0] * 7);
				Sparkle(at, Gold, 10);
				if (r.i[0] == CoinCount)
				{
					Heal(20.0f);
					Sound("common/survival_timeplus.wav", 0.9f, 120);
					Caption("All of them! +20 health", 3.0f);
					r.duration = r.t + 2.5f;
				}
			}
			Draw2D(DrawCoins, r);
		} });

	add({ "freehugs", "Free Hugs", CAT_ENTITY, 35.0f, IS_NICE, { "From a stranger", "From three of them" },
		[](Run_t &r)
		{
			const int count = r.v ? 3 : 1;
			if (r.first)
			{
				for (int i = 0; i < count; i++)
					s_huggers[i] = r.v ? FloorAt(i * 120.0f + 15.0f, 190.0f) : FloorAt(0.0f, 200.0f);
			}
			for (int i = 0; i < count; i++)
			{
				if (r.i[0] & 1 << i)
					continue;
				Phantom(i, c_huggers[i], s_huggers[i], Vector(0.0f, YawTo(s_huggers[i], Eyes()), 0.0f));
				Light(i, s_huggers[i] + Up * 60.0f, 110.0f, Rose);
				if (r.t > 1.0f && FlatDistance(Feet(), s_huggers[i]) < 46.0f)
				{
					r.i[0] |= 1 << i;
					Heal(r.v ? 10.0f : 20.0f);
					Caption(i == 2 ? "It was a cold hug, but it counts" : "You needed that", 2.5f);
					Sound("player/pl_carpet3.wav", 1.0f, 70);
					Sparkle(s_huggers[i] + Up * 50.0f, Rose, 30, 90.0f);
					if (r.i[0] == (1 << count) - 1)
						r.duration = r.t + 2.5f;
				}
			}
			Draw2D(DrawHugs, r);
		} });

	add({ "wishingwell", "Wishing Well", CAT_ENTITY, 35.0f, 0, { "One wish", "Three wishes" },
		[](Run_t &r)
		{
			const char *bucket = "models/props/fpsc/dirty_bucket.mdl";
			if (r.first)
			{
				r.p[0] = FloorAt(0.0f, 110.0f);
				r.i[1] = Buttons();
				Caption("It is a bucket. It still grants wishes", 3.0f);
			}
			Phantom(0, bucket, r.p[0] + Lift(bucket), Vector(0.0f, 30.0f, 0.0f));
			const int most = r.v ? 3 : 1;
			const int pressed = Pressed(r.i[1]);
			if (r.i[0] >= most || r.last)
				return;

			Light(0, r.p[0] + Up * 24.0f, 120.0f + sinf(r.t * 3.0f) * 15.0f, Ice);
			if ((pressed & IN_USE) && FlatDistance(Feet(), r.p[0]) < 85.0f)
			{
				r.i[0]++;
				Sound("player/water_small_splash.wav", 1.0f);
				Sparkle(r.p[0] + Up * 20.0f, Ice, 24, 90.0f);
				switch ((Seed(r) + r.i[0] * 3) % 5)
				{
				case 0: Heal(35.0f); Caption("You wished to feel better. Granted", 3.0f); break;
				case 1: DropInFront(AmmoFor(Gun() ? U::Ent::Str(Gun()->pev->classname) : "")); Caption("You wished for bullets. Granted", 3.0f); break;
				case 2: DropInFront("weapon_syringe"); Caption("You wished for medicine. Granted", 3.0f); break;
				case 3: QueueKind(IS_NICE); Caption("You wished for something nice. Granted", 3.0f); break;
				default: QueueKind(IS_NASTY); Caption("You wished for an adventure. Granted", 3.0f); break;
				}
				if (r.i[0] == most)
					r.duration = r.t + 3.0f;
			}
			Draw2D(DrawWell, r);
		} });

	add({ "bodyguard", "Bodyguard", CAT_ENTITY, 35.0f, NEEDS_MONSTER | IS_NICE, { "Another Simon", "A tired stranger" },
		[](Run_t &r)
		{
			// p[0] is where he stands, f[0] the last hit, f[1] when he talks again
			const char *model = r.v ? "models/stranger.mdl" : "models/player.mdl";
			const Vector side = Feet() + Right() * 52.0f - FlatForward() * 6.0f;
			if (r.first)
			{
				r.p[0] = side;
				r.f[0] = -9.0f;
				Caption("He is paid by the hour", 2.5f);
			}
			Vector to = side;
			float yaw = Yaw();
			for (auto ent : KnownMonsters(260.0f))
			{
				if (!CanReach(ent))
					continue;
				to = ent->v.origin - Away(ent) * 34.0f;
				yaw = YawTo(r.p[0], ent->v.origin);
				if (r.t - r.f[0] > 0.9f && FlatDistance(r.p[0], ent->v.origin) < 62.0f)
				{
					r.f[0] = r.t;
					SoundAt("weapons/melee_hit.wav", r.p[0]);
					Sparkle(Middle(ent), Color(170, 20, 10), 12);
					if (!IsBoss(ent))
						Toss(ent, Away(ent) * 300.0f + Up * 130.0f);
					HurtMonster(ent, 22.0f);
				}
				break;
			}
			r.p[0] = r.p[0] + (to - r.p[0]) * min(r.dt * 7.0f, 1.0f);
			const float lunge = Clamp01(1.0f - (r.t - r.f[0]) * 4.0f) * 20.0f;
			const float rad = yaw / 57.29578f;
			const Vector at = Vector(r.p[0].x, r.p[0].y, FloorBelow(r.p[0] + Up * 30.0f)) + Vector(cosf(rad), sinf(rad), 0.0f) * lunge;
			Phantom(0, model, at, Vector(0.0f, yaw, 0.0f));
			Light(0, at + Up * 50.0f, 100.0f, Gold);
		} });
}

static void AddMoves()
{
	auto add = [](Event_t event) { Events().push_back(std::move(event)); };

	add({ "groundpound", "Ground Pound", CAT_MOVE, 32.0f, IS_NICE, { "Strong legs", "Boots full of concrete" },
		[](Run_t &r)
		{
			// i[0] says that he is in the air, f[0] is how high he was, f[1] the last landing
			if (r.first)
			{
				r.f[1] = -9.0f;
				Caption("Jump, and land hard", 2.5f);
			}
			if (!OnGround())
			{
				r.f[0] = r.i[0] ? max(r.f[0], Me()->v.origin.z) : Me()->v.origin.z;
				r.i[0] = 1;
			}
			else if (r.i[0])
			{
				r.i[0] = 0;
				if (r.f[0] - Me()->v.origin.z > 14.0f)
				{
					r.f[1] = r.t;
					r.p[0] = Feet();
					Shake(r.v ? 9.0f : 5.0f, 0.5f);
					Sound("debris/concrete2.wav", 1.0f, r.v ? 70 : 90);
					for (auto ent : KnownMonsters(r.v ? 330.0f : 230.0f))
					{
						if (!IsBoss(ent))
							Toss(ent, Away(ent) * 190.0f + Up * 240.0f);
						HurtMonster(ent, r.v ? 30.0f : 16.0f);
					}
				}
			}
			if (const float k = (r.t - r.f[1]) / 0.45f; k < 1.0f)
				Ring(r.p[0] + Up * 3.0f, Up, 20.0f + k * (r.v ? 310.0f : 210.0f), 16.0f, Color(220, 190, 140), 0.8f * (1.0f - k));
		} });

	add({ "moonwalk", "Moonwalk", CAT_MOVE, 30.0f, USES_SPEED | IS_NICE, { "Smooth", "Too smooth" },
		[](Run_t &r)
		{
			if (r.first)
				Caption("Walk backwards. Trust me", 3.0f);
			if (IsHeld(IN_BACK) && !IsHeld(IN_FORWARD))
			{
				RunAt(r, r.v ? 560.0f : 340.0f);
				if (Speed() > 60.0f && r.Every(0.5f))
				{
					Heal(1.0f);
					Sparkle(Feet() + Up * 4.0f, Hue(r.t * 0.4f), 5, 40.0f);
					Sound("player/pl_tile3.wav", 0.35f, 140);
				}
			}
			else
				gFrame.forward_scale = 0.7f;
		} });

	add({ "doublejump", "Double Jump", CAT_MOVE, 32.0f, USES_GRAVITY | IS_NICE, { "Twice", "Three times", "As often as you like" },
		[](Run_t &r)
		{
			// i[0] are the jumps left, i[1] the buttons, f[0] the last one
			if (r.first)
			{
				r.i[1] = Buttons();
				r.f[0] = -9.0f;
				Caption("Jump once more in the air", 2.5f);
			}
			// The press that leaves the ground is the usual jump.
			const int pressed = Pressed(r.i[1]);
			const bool was_down = std::exchange(r.i[2], OnGround()) != 0;
			if (OnGround())
				r.i[0] = r.v == 0 ? 1 : r.v == 1 ? 2 : 99;
			else if ((pressed & IN_JUMP) && r.i[0] > 0 && !was_down && !r.last)
			{
				r.i[0]--;
				r.f[0] = r.t;
				r.p[0] = Feet();
				Me()->v.velocity.z = 275.0f;
				Sound("player/water_jump.wav", 0.5f, 140);
				Sparkle(r.p[0], Color(235, 240, 255), 14, 70.0f);
			}
			// A cloud can be very far up.
			Me()->v.flFallVelocity = min(Me()->v.flFallVelocity, 400.0f);
			if (const float k = (r.t - r.f[0]) / 0.5f; k < 1.0f)
				Ring(r.p[0], Up, 10.0f + k * 34.0f, 7.0f, Color(235, 240, 255), 0.8f * (1.0f - k));
		} });

	add({ "walljump", "Wall Jump", CAT_MOVE, 32.0f, USES_GRAVITY | IS_NICE, { "Light push", "Pinball" },
		[](Run_t &r)
		{
			if (r.first)
			{
				r.i[1] = Buttons();
				r.f[0] = -9.0f;
				Caption("Jump against a wall, then jump again", 3.0f);
			}
			const int pressed = Pressed(r.i[1]);
			const bool was_down = std::exchange(r.i[2], OnGround()) != 0;
			if (!OnGround() && !was_down && (pressed & IN_JUMP) && !r.last)
			{
				for (int i = 0; i < 8; i++)
				{
					TraceResult tr;
					const Vector me = Me()->v.origin;
					G::Server.pfnTraceLine(me, me + Direction(i * 45.0f) * 40.0f, ignore_monsters, Me(), &tr);
					if (tr.flFraction >= 1.0f || tr.fStartSolid || fabsf(tr.vecPlaneNormal.z) > 0.5f)
						continue;
					const Vector away = tr.vecPlaneNormal * (r.v ? 460.0f : 240.0f);
					Me()->v.velocity = Vector(away.x, away.y, r.v ? 330.0f : 285.0f);
					r.f[0] = r.t;
					r.f[1] = i < 4 ? -1.0f : 1.0f;
					Sound("player/pl_concrete4.wav", 1.0f, r.v ? 130 : 100);
					Sparkle(tr.vecEndPos, Color(200, 195, 185), 12);
					break;
				}
			}
			Me()->v.flFallVelocity = min(Me()->v.flFallVelocity, 400.0f);
			gFrame.roll = max(0.0f, 1.0f - (r.t - r.f[0]) * 2.5f) * 9.0f * r.f[1];
		} });

	add({ "dash", "Dash", CAT_MOVE, 32.0f, USES_SPEED | IS_NICE, { "Quick feet", "Bowling ball" },
		[](Run_t &r)
		{
			// i[1] the buttons, i[2] the last key, f[0] when it was pressed, f[1] when the dash ends
			constexpr int Keys = IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT;
			if (r.first)
			{
				r.i[1] = Buttons();
				r.f[1] = -9.0f;
				Caption("Tap a direction twice to dash", 3.0f);
			}
			if (const int pressed = Pressed(r.i[1]) & Keys)
			{
				if (pressed == r.i[2] && r.t - r.f[0] < 0.32f && r.t > r.f[1] + 0.35f)
				{
					r.f[1] = r.t + 0.2f;
					r.p[0] = Wish();
					r.refs.clear();
					Sound("weapons/ric1.wav", 0.4f, 60);
				}
				r.i[2] = pressed;
				r.f[0] = r.t;
			}
			if (r.t < r.f[1] && !r.last)
			{
				HoldVar("sv_maxspeed", 2000.0f);
				Me()->v.velocity.x = r.p[0].x * 760.0f;
				Me()->v.velocity.y = r.p[0].y * 760.0f;
				gFrame.fov = 102.0f;
				if (r.v && r.refs.size() < 4)
				{
					for (auto ent : KnownMonsters(72.0f))
					{
						if (std::any_of(r.refs.begin(), r.refs.end(), [&](auto &&ref) { return ref.Get() == ent; }))
							continue;
						r.refs.push_back(ent);
						if (!IsBoss(ent))
							Toss(ent, r.p[0] * 420.0f + Up * 190.0f);
						HurtMonster(ent, 30.0f);
						Sound("weapons/melee_hit.wav", 0.9f);
						break;
					}
				}
			}
		} });

	add({ "glide", "Umbrella Glide", CAT_MOVE, 32.0f, USES_GRAVITY | IS_NICE, { "Umbrella", "Cape" },
		[](Run_t &r)
		{
			if (r.first)
				Caption("Hold jump in the air to glide", 3.0f);
			auto &&v = Me()->v;
			if (OnGround() || !IsHeld(IN_JUMP) || v.velocity.z > 0.0f || r.last)
				return;
			const float fast = r.v ? 430.0f : 210.0f;
			const Vector dir = FlatForward();
			v.velocity.z = max(v.velocity.z, r.v ? -95.0f : -45.0f);
			v.velocity.x += (dir.x * fast - v.velocity.x) * min(r.dt * 3.0f, 1.0f);
			v.velocity.y += (dir.y * fast - v.velocity.y) * min(r.dt * 3.0f, 1.0f);
			v.flFallVelocity = 0.0f;
			gFrame.roll = sinf(r.t * 2.0f) * 2.5f;

			// It is above him, seen when he looks up.
			if (r.v == 0)
			{
				const Vector top = Eyes() + Up * 46.0f;
				Strand(Eyes() + Right() * 9.0f - Up * 14.0f, top, 1.2f, Color(60, 40, 30));
				Disc(top, Up, 42.0f, Color(200, 30, 30), Color(120, 10, 10), 0.95f);
			}
		} });

	add({ "focus", "Focus", CAT_MOVE, 35.0f, USES_TIME | IS_NICE, { "A short breath", "A long breath" },
		[](Run_t &r)
		{
			if (r.first)
				r.f[0] = 1.0f;
			const bool is_on = IsHeld(IN_DUCK) && r.f[0] > 0.0f && !r.i[0];
			r.f[0] = std::clamp(r.f[0] + r.dt * (is_on ? (r.v ? -0.14f : -0.28f) : 0.12f), 0.0f, 1.0f);
			if (r.f[0] <= 0.0f)
				r.i[0] = 1; // Out of breath until he stands up
			else if (!IsHeld(IN_DUCK))
				r.i[0] = 0;
			if (is_on)
			{
				gFrame.timescale = 0.35f;
				gFrame.has_tint = true;
				gFrame.saturation = 0.55f;
				Loop("player/heartbeat1.wav", 0.6f, 70);
			}
			else
				SoundFx::StopLoops(r.event);
			Draw2D(DrawFocus, r);
		} });
}

static void AddBullets()
{
	auto add = [](Event_t event) { Events().push_back(std::move(event)); };

	add({ "recycling", "Recycling", CAT_WEAPON, 40.0f, USES_WEAPON | NEEDS_GUN | IS_NICE, { "New bullets", "A better planet" },
		[](Run_t &r)
		{
			const int shots = Shots();
			if (shots && !r.last)
			{
				const int before = r.i[0] / 6;
				r.i[0] += shots;
				Sound("player/pl_shell2.wav", 0.6f, 110);
				if (r.i[0] / 6 > before)
				{
					if (r.v)
						Heal(8.0f);
					else
						DropInFront(AmmoFor(Gun() ? U::Ent::Str(Gun()->pev->classname) : ""));
					Sound("weapons/item_get.wav", 0.8f);
					Caption(r.v ? "The planet thanks you. +8 health" : "Six old shells make a new pack", 2.5f);
				}
			}
			Draw2D(DrawRecycling, r);
		} });

	add({ "freezebullets", "Freeze Bullets", CAT_WEAPON, 28.0f, USES_WEAPON | USES_AI | NEEDS_GUN | IS_NICE, { "Chilled", "Deep-frozen" },
		[](Run_t &r)
		{
			if (r.first)
				s_frozen.clear();
			TraceResult tr;
			if (Shots() && !r.last && Aim(&tr) && IsMonster(tr.pHit) && !IsBoss(tr.pHit))
			{
				std::erase_if(s_frozen, [&](auto &&f) { return f.ref.Get() == tr.pHit; });
				s_frozen.push_back({ tr.pHit, Now() + (r.v ? 8.0f : 3.0f) });
				SoundAt("debris/zap1.wav", Middle(tr.pHit), 0.6f);
				Sparkle(tr.vecEndPos, Ice, 20, 80.0f);
			}
			std::erase_if(s_frozen, [&](auto &&f)
				{
					auto ent = f.ref.Get();
					if (!ent || !IsMonster(ent))
						return true;
					if (r.last || Now() > f.until)
					{
						Release(ent);
						Sparkle(Middle(ent), Color(220, 240, 255), 20, 90.0f);
						return true;
					}
					HoldStill(ent);
					Ball(Middle(ent), 40.0f, Ice, 0.35f, true);
					return false;
				});
			for (size_t i = 0; i < min(s_frozen.size(), size_t(3)); i++)
			{
				if (auto ent = s_frozen[i].ref.Get())
					Light(static_cast<int>(i), Middle(ent), 130.0f, Ice);
			}
		} });

	add({ "lastbullet", "The Last Bullet", CAT_WEAPON, 35.0f, USES_WEAPON | NEEDS_GUN | IS_NICE, { "A loud goodbye", "A very loud goodbye" },
		[](Run_t &r)
		{
			if (r.first)
				Caption("The last bullet in every magazine is special", 3.0f);
			int left = 0;
			for (auto clip : Clips())
				left += *clip;
			if (left == 1 && r.i[0] != 1)
				Caption("Last one. Make it count", 1.5f, 20);
			r.i[0] = left;

			TraceResult tr;
			if (left == 0 && Shots() && !r.last && Aim(&tr))
			{
				const Vector at = tr.vecEndPos + tr.vecPlaneNormal * 6.0f;
				Explosion(at, r.v ? 3.0f : 1.6f);
				HurtMonstersAround(at, r.v ? 330.0f : 200.0f, r.v ? 220.0f : 110.0f);
				Beam(Muzzle(), at, Gold, 6.0f, 0.0f, 0.4f);
				Shake(r.v ? 10.0f : 5.0f, 0.6f);
			}
		} });

	add({ "crits", "Critical Hits", CAT_WEAPON, 32.0f, USES_WEAPON | NEEDS_GUN | IS_NICE, { "One in four", "One in ten, but what a hit" },
		[](Run_t &r)
		{
			// i[0] is 1 for a normal hit and 2 for a critical one, i[1] the number
			TraceResult tr;
			if (Shots() && !r.last && Aim(&tr) && IsMonster(tr.pHit))
			{
				const bool is_big = RandomInt(1, r.v ? 10 : 4) == 1;
				r.i[0] = is_big ? 2 : 1;
				r.i[1] = is_big ? (r.v ? 400 : 60) + RandomInt(0, 9) : RandomInt(4, 9);
				r.f[0] = r.t;
				r.p[0] = tr.vecEndPos;
				if (is_big)
				{
					Sound("weapons/melee_hit.wav", 1.0f, 70);
					Sparkle(tr.vecEndPos, Gold, 30, 140.0f);
					Shake(4.0f, 0.3f);
				}
				HurtMonster(tr.pHit, static_cast<float>(r.i[1]));
			}
			Draw2D(DrawCrit, r);
		} });

	add({ "ricochet", "Ricochet", CAT_WEAPON, 30.0f, USES_WEAPON | NEEDS_GUN | IS_NICE, { "One bounce", "Three bounces" },
		[](Run_t &r)
		{
			TraceResult tr;
			if (!Shots() || r.last || !Aim(&tr) || IsMonster(tr.pHit))
				return;

			// From a wall it finds its own way to somebody, or flies on.
			Vector at = tr.vecEndPos + tr.vecPlaneNormal * 4.0f, normal = tr.vecPlaneNormal, dir = Forward();
			std::vector<edict_t *> hit;
			for (int i = 0; i < (r.v ? 3 : 1); i++)
			{
				SoundAt("weapons/ric1.wav", at, 0.8f);
				Sparkle(at, Color(255, 210, 120), 8, 90.0f);
				edict_t *target = nullptr;
				for (auto ent : KnownMonsters(1400.0f))
				{
					if (std::find(hit.begin(), hit.end(), ent) != hit.end() || (Trace(at, Middle(ent)) - Middle(ent)).Length() > 4.0f)
						continue;
					target = ent;
					break;
				}
				if (target)
				{
					const Vector middle = Middle(target);
					Beam(at, middle, Color(255, 220, 140), 2.0f, 0.0f, 0.25f);
					HurtMonster(target, 20.0f);
					hit.push_back(target);
					at = middle;
					continue;
				}
				if (!hit.empty())
					break;
				dir = dir - normal * (2.0f * DotProduct(dir, normal));
				TraceResult next;
				G::Server.pfnTraceLine(at, at + dir * 2000.0f, ignore_monsters, Me(), &next);
				Beam(at, next.vecEndPos, Color(255, 220, 140), 2.0f, 0.0f, 0.25f);
				normal = next.vecPlaneNormal;
				at = next.vecEndPos + normal * 4.0f;
			}
		} });

	add({ "echohits", "Echo Hits", CAT_WEAPON, 35.0f, USES_WEAPON | NEEDS_MONSTER | IS_NICE, { "Once more", "Three more times" },
		[](Run_t &r)
		{
			if (r.first)
			{
				s_echoes.clear();
				s_seen.clear();
				Caption("Every wound comes back to them", 2.5f);
			}
			if (r.last)
				return;

			std::erase_if(s_echoes, [&](auto &&e)
				{
					auto ent = e.ref.Get();
					if (!ent || !IsMonster(ent))
						return true;
					if (r.t < e.due)
						return false;
					const Vector at = Middle(ent);
					SoundAt("debris/flesh2.wav", at, 0.7f);
					Sparkle(at, Color(190, 120, 255), 14, 90.0f);
					HurtMonster(ent, e.damage);
					e.due = r.t + 0.7f;
					for (auto &&s : s_seen)
					{
						if (s.ref.Get() == ent)
							s.health = ent->v.health; // Its own echo is not a new wound
					}
					return --e.left <= 0;
				});

			auto monsters = KnownMonsters(1800.0f);
			for (auto ent : monsters)
			{
				auto it = std::find_if(s_seen.begin(), s_seen.end(), [&](auto &&s) { return s.ref.Get() == ent; });
				if (it == s_seen.end())
				{
					s_seen.push_back({ ent, ent->v.health });
					continue;
				}
				if (const float lost = it->health - ent->v.health; lost >= 1.0f && s_echoes.size() < 24)
					s_echoes.push_back({ ent, lost, r.t + 0.7f, r.v ? 3 : 1 });
				it->health = ent->v.health;
			}
			std::erase_if(s_seen, [](auto &&s) { return !s.ref.Get(); });
		} });

	add({ "lazybullets", "Lazy Bullets", CAT_WEAPON, 32.0f, USES_WEAPON | NEEDS_GUN | IS_NICE, { "In no hurry", "Nearly asleep" },
		[](Run_t &r)
		{
			if (r.first)
				s_lazy.clear();
			if (Shots() && s_lazy.size() < 20)
				s_lazy.push_back({ Muzzle(), Forward(), r.t + 7.0f });

			const float speed = r.v ? 130.0f : 300.0f;
			std::erase_if(s_lazy, [&](auto &&b)
				{
					const Vector to = b.at + b.dir * (speed * r.dt);
					TraceResult tr;
					G::Server.pfnTraceLine(b.at, to + b.dir * 6.0f, dont_ignore_monsters, Me(), &tr);
					if (IsMonster(tr.pHit))
					{
						Sparkle(tr.vecEndPos, Gold, 16, 120.0f);
						SoundAt("weapons/melee_hit.wav", tr.vecEndPos, 0.9f);
						if (!IsBoss(tr.pHit))
							Toss(tr.pHit, b.dir * 150.0f + Up * 110.0f);
						HurtMonster(tr.pHit, r.v ? 70.0f : 35.0f);
						return true;
					}
					if (tr.flFraction < 1.0f || r.t > b.until)
						return true;
					b.at = to;
					Ball(b.at, 4.0f, Gold, 1.0f);
					Ball(b.at, 11.0f, Gold, 0.35f, true);
					return false;
				});
			for (size_t i = 0; i < min(s_lazy.size(), size_t(4)); i++)
				Light(static_cast<int>(i), s_lazy[i].at, 90.0f, Gold);
		} });
}

static void AddTameMonsters()
{
	auto add = [](Event_t event) { Events().push_back(std::move(event)); };

	add({ "naptime", "Naptime", CAT_MONSTER, 28.0f, USES_AI | NEEDS_MONSTER | IS_NICE, { "Fast asleep", "Light sleepers" },
		[](Run_t &r)
		{
			if (r.first)
			{
				s_sleepers.clear();
				Caption(r.v ? "Shh. Walk, do not run" : "Shh. They are asleep", 3.0f);
			}
			if (r.last)
			{
				for (auto &&s : s_sleepers)
				{
					if (auto ent = s.ref.Get())
						Release(ent);
				}
				return;
			}
			for (auto ent : KnownMonsters(1800.0f))
			{
				if (IsBoss(ent))
					continue;
				auto it = std::find_if(s_sleepers.begin(), s_sleepers.end(), [&](auto &&s) { return s.ref.Get() == ent; });
				if (it == s_sleepers.end())
				{
					s_sleepers.push_back({ ent, ent->v.health, false });
					continue;
				}
				if (it->is_awake)
					continue;
				const bool is_loud = r.v && Speed() > 170.0f && (ent->v.origin - Me()->v.origin).Length() < 260.0f;
				if (is_loud || ent->v.health < it->health)
				{
					it->is_awake = true;
					Release(ent);
					SoundAt("slower/slower_alert10.wav", Middle(ent), 0.7f);
				}
				else
					HoldStill(ent);
			}
			std::erase_if(s_sleepers, [](auto &&s) { return !s.ref.Get(); });
			Draw2D(DrawSleepers, r);
		} });

	add({ "leash", "Walkies", CAT_MONSTER, 30.0f, USES_AI | NEEDS_MONSTER | IS_NICE, { "A good boy", "The whole pack" },
		[](Run_t &r)
		{
			// Never closer than an arm's length, never further than the leash
			if (r.first)
			{
				for (auto ent : Monsters(900.0f))
				{
					if (!IsBoss(ent) && r.refs.size() < (r.v ? 5u : 1u))
						r.refs.push_back(ent);
				}
				Caption(r.v ? "They all want to go out" : "Time for a walk", 2.5f);
			}
			if (r.last)
				return;
			const Vector hand = Eyes() + Forward() * 14.0f + Right() * 9.0f - Up * 12.0f;
			for (auto &&ref : r.refs)
			{
				auto ent = ref.Get();
				if (!ent || !IsMonster(ent))
					continue;
				const float dist = FlatDistance(ent->v.origin, Me()->v.origin);
				if (dist < 105.0f)
					Slide(ent, Away(ent) * 230.0f);
				else if (dist > 190.0f)
					Slide(ent, Away(ent) * -min(dist * 1.6f, 700.0f));
				const Vector neck = Head(ent) - Up * 16.0f, sag = (hand + neck) * 0.5f - Up * max(0.0f, 24.0f - dist * 0.1f);
				Strand(hand, sag, 1.0f, Color(150, 30, 25));
				Strand(sag, neck, 1.0f, Color(150, 30, 25));
			}
			if (r.Every(5.0f) && !r.refs.empty())
			{
				static const char *const c_words[] = { "Heel!", "Good boy", "Leave it. LEAVE IT", "No biting", "Who is a good monster?" };
				Caption(Pick(c_words, r.i[0]++ + r.seed), 1.6f, 18);
			}
		} });
}

void Chaos::AddLuckyEvents()
{
	AddHelp();
	AddGifts();
	AddMoves();
	AddBullets();
	AddTameMonsters();
}
