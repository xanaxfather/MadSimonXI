#include "fun_internal.hpp"

#include "utils/ent_utils.hpp"
#include "utils/rendering.hpp"

#include <format>

using namespace Chaos;
using namespace U::Gfx;
using namespace Chaos::Fun;

//
// Broken textures and broken sounds. The textures are done on the finished picture, see
// shaders.hpp, and the sounds in the finished mix, see sound_mix.cpp: the files of the
// game are never touched.
//

// Fades in and out at the ends of an event
static float Ease(const Run_t &r, float seconds = 0.8f)
{
	return Clamp01(min(r.t, r.Left()) / seconds);
}

static bool Place(const Vector &at, float &x, float &y)
{
	float screen[3] = {};
	if (!U::Draw::ToScreen(at, screen))
		return false;
	x = screen[0] / ScreenScale();
	y = screen[1] / ScreenScale();
	return x > -100.0f && x < Width() + 100.0f && y > 0.0f && y < Height;
}

// Debug build

static void DrawDebug(const Run_t &r)
{
	const Color green(120, 255, 120), yellow(255, 230, 90);

	if (r.v == 1)
	{
		SetOpacity(0.32f);
		for (int i = 0; i < 3; i++)
		{
			const float y = 150.0f + i * 130.0f;
			Text(Width() * (0.12f + 0.24f * i), y, "INTERNAL BUILD - NOT FOR SALE", 24, White);
			Text(Width() * (0.12f + 0.24f * i), y + 28.0f, std::format("copy {:06}", r.seed % 1000000).c_str(), 16, White);
		}
		SetOpacity(1.0f);
	}

	const auto &v = Me()->v;
	float y = 250.0f;
	auto line = [&](const std::string &text, const Color &color)
		{
			Text(24.0f, y, text.c_str(), 13, color);
			y += 17.0f;
		};
	line("build 0.0.3-alpha (debug)", yellow);
	line(std::format("pos {:.0f} {:.0f} {:.0f}  yaw {:.0f}", v.origin.x, v.origin.y, v.origin.z, Yaw()), green);
	line(std::format("speed {:.0f}  hp {:.0f}  fear {:.2f}", v.velocity.Length2D(), v.health, 0.5f + 0.5f * sinf(r.t * 0.7f)), green);
	line(std::format("todo: remove before release ({} left)", 412 + r.seed % 300), yellow);

	if (r.v == 1)
		return;

	for (auto &&ref : r.refs)
	{
		const auto ent = ref.Get();
		float x, top;
		if (!ent || !Place((ent->v.absmin + ent->v.absmax) * 0.5f, x, top))
			continue;

		const std::string name = std::format("#{} {}", ref.index, U::Ent::Str(ent->v.classname));
		const float w = TextWidth(name.c_str(), 13);
		Rect(x - w / 2.0f - 4.0f, top - 2.0f, w + 8.0f, ent->v.health > 0.0f ? 34.0f : 19.0f, Color(0, 0, 0), 0.55f);
		Text(x - w / 2.0f, top, name.c_str(), 13, IsMonster(ent) ? Color(255, 110, 100) : green);
		if (ent->v.health > 0.0f)
			Text(x - w / 2.0f, top + 15.0f, std::format("hp {:.0f}  {:.0f} u", ent->v.health, (ent->v.origin - v.origin).Length()).c_str(), 13, yellow);
	}
}

static void FindThings(Run_t &r)
{
	r.refs.clear();
	const Vector eyes = Eyes(), ahead = Forward();
	const int count = U::Ent::Count();
	for (int i = 2; i < count && r.refs.size() < 14; i++)
	{
		const auto ent = U::Ent::Get(i);
		if (!ent || ent->free || !ent->v.modelindex || !ent->v.classname || (ent->v.effects & EF_NODRAW))
			continue;
		const Vector to = (ent->v.absmin + ent->v.absmax) * 0.5f - eyes;
		if (const float dist = to.Length(); dist < 900.0f && dist > 20.0f && DotProduct(to, ahead) > dist * 0.4f)
			r.refs.push_back(ent);
	}
}

// Closed captions

static std::string Described(const std::string &name, int kind)
{
	if (kind == 0)
		return name;

	if (kind == 2)
	{
		static const char *const c_wrong[] = { "[audience laughs]", "[birds singing]", "[romantic music]", "[someone eats a sandwich]", "[smooth jazz]", "[applause]", "[Simon thinks about lunch]",
			"[a cow, far away]", "[wedding bells]", "[narrator clears his throat]", "[tiny footsteps, surprisingly polite]", "[microwave is done]" };
		unsigned sum = 0;
		for (char c : name)
			sum = sum * 31 + static_cast<unsigned char>(c);
		return c_wrong[sum % std::size(c_wrong)];
	}

	struct Part_t { const char *part, *text; };
	static const Part_t c_parts[] = { { "step", "[footsteps]" }, { "scream", "[screaming]" }, { "breath", "[heavy breathing]" }, { "laugh", "[laughter]" }, { "door", "[a door]" }, { "pain", "[groans in pain]" }, { "die", "[dies loudly]" },
		{ "death", "[dies loudly]" }, { "alert", "[something has seen you]" }, { "attack", "[something attacks]" }, { "idle", "[something is here]" }, { "weapons/", "[weapon noises]" }, { "explode", "[boom]" },
		{ "phone", "[phone]" }, { "button", "[click]" }, { "ui/", "[click]" }, { "inventory", "[rummages in bag]" }, { "thunder", "[thunder]" }, { "rain", "[rain]" }, { "wind", "[wind howls]" }, { "drip", "[dripping]" },
		{ "debris", "[something breaks]" }, { "ambience", "[ominous noises]" }, { "player", "[Simon noises]" }, { "slower", "[shuffling]" } };
	for (auto &&[part, text] : c_parts)
		if (name.find(part) != std::string::npos)
			return text;
	return "[unknown noise]";
}

static void DrawCaptions(const Run_t &r)
{
	const float now = G::Engine.GetClientTime();
	float y = 470.0f;
	auto &&heard = SoundFx::Heard();
	for (auto it = heard.rbegin(); it != heard.rend(); ++it)
	{
		const float age = now - it->at;
		if (age < 0.0f || age > 4.0f)
			continue;
		const std::string text = Described(it->name, r.v);
		const float w = TextWidth(text.c_str(), 17);
		SetOpacity(Clamp01((4.0f - age) * 2.0f));
		Rect((Width() - w) / 2.0f - 10.0f, y - 3.0f, w + 20.0f, 25.0f, Color(0, 0, 0), 0.75f);
		Text((Width() - w) / 2.0f, y, text.c_str(), 17, r.v ? White : Color(255, 235, 120));
		y -= 28.0f;
	}
	SetOpacity(1.0f);
}

void Chaos::AddGlitchEvents()
{
	auto add = [](const Event_t &event) { Events().push_back(event); };

	// Weird textures

	add({ "textureslip", "Loose Textures", CAT_BROKEN, 24, USES_SCREEN | IS_PRANK, { "They slide off the walls", "They float around", "Put on the wrong way" },
		[](Run_t &r)
		{
			UseShader("slip", static_cast<float>(r.v), min(r.t, r.Left() * 3.0f) * 9.0f);
			if (r.v == 0 && r.Every(5.0f))
				Sound("debris/pushbox2.wav", 0.4f, 70);
		} });

	add({ "lowtextures", "Texture Quality: Lowest", CAT_BROKEN, 24, USES_SCREEN | IS_PRANK, { "Blocks", "Big blocks", "One color each" },
		[](Run_t &r)
		{
			static const float c_size[] = { 3.0f, 9.0f, 40.0f };
			UseShader("lowtex", static_cast<float>(r.v), c_size[r.v]);
		} });

	add({ "devtextures", "Developer Textures", CAT_BROKEN, 24, USES_SCREEN | IS_PRANK, { "Orange", "Grey", "Coordinates" },
		[](Run_t &r) { UseShader("devgrid", static_cast<float>(r.v)); } });

	add({ "zfighting", "Two Walls in One Place", CAT_BROKEN, 20, USES_SCREEN | IS_PRANK | IS_FLASHING, { "Here and there", "Everywhere" },
		[](Run_t &r) { UseShader("zfight", static_cast<float>(r.v)); } });

	add({ "mirrorhall", "Hall of Mirrors", CAT_BROKEN, 20, USES_SCREEN | IS_PRANK, { "Everything far away is gone", "The floor is gone", "Holes in the walls" },
		[](Run_t &r) { UseShader("mirrorhall", static_cast<float>(r.v)); } });

	add({ "wrongpalette", "Wrong Palette", CAT_BROKEN, 22, USES_SCREEN | IS_PRANK, { "Every color is another one", "Channels mixed up", "Overflow" },
		[](Run_t &r) { UseShader("palette", static_cast<float>(r.v)); } });

	add({ "debugbuild", "Debug Build", CAT_BROKEN, 26, IS_PRANK, { "Names on everything", "Internal copy" },
		[](Run_t &r)
		{
			if (r.v == 0 && r.Every(0.4f))
				FindThings(r);
			Draw2D(DrawDebug, r);
		} });

	// Broken sounds

	add({ "soundstuck", "Broken Sound Buffer", CAT_BROKEN, 22, USES_SOUND | IS_PRANK, { "Skips like a scratched disc", "Hangs", "Falls apart" },
		[](Run_t &r) { gFrame.mix.stuck = r.v + 1; } });

	add({ "bitcrush", "Out of Bits", CAT_BROKEN, 24, USES_SOUND | IS_PRANK, { "Six bits", "Three bits", "One bit" },
		[](Run_t &r)
		{
			static const float c_bits[] = { 6.0f, 3.0f, 1.0f };
			gFrame.mix.bits = c_bits[r.v];
		} });

	add({ "soundnames", "Closed Captions", CAT_BROKEN, 28, IS_PRANK, { "File names", "For the hard of hearing", "Of another game" },
		[](Run_t &r) { Draw2D(DrawCaptions, r); } });

	// Sounds

	add({ "waterears", "Water in Your Ears", CAT_SOUND, 24, USES_SOUND, { "A little", "Deep down", "In waves" },
		[](Run_t &r)
		{
			gFrame.mix.muffle = (r.v == 0 ? 0.55f : r.v == 1 ? 1.0f : 0.5f + 0.5f * sinf(r.t * 1.3f)) * max(Ease(r), 0.05f);
			if (r.first)
				Sound("player/pl_slosh2.wav", 0.7f);
		} });

	add({ "backwardsound", "Played Backwards", CAT_SOUND, 24, USES_SOUND, { "Short pieces", "Long pieces" },
		[](Run_t &r) { gFrame.mix.reverse = r.v ? 0.55f : 0.22f; } });

	add({ "robotsound", "Everyone Is a Robot", CAT_SOUND, 24, USES_SOUND, { "Friendly robot", "Angry robot", "Through a tin can" },
		[](Run_t &r)
		{
			if (r.v == 2)
				gFrame.mix.radio = 1.0f;
			else
				gFrame.mix.robot = r.v ? 47.0f : 240.0f;
		} });

	add({ "carousel", "Sound Carousel", CAT_SOUND, 24, USES_SOUND, { "Slowly around your head", "Dizzy", "Changes its mind" },
		[](Run_t &r)
		{
			gFrame.mix.around = r.v == 0 ? 0.22f : r.v == 1 ? 1.4f : 0.9f * sinf(r.t * 0.5f) + 0.05f;
		} });

	add({ "geiger", "Geiger Counter", CAT_SOUND, 32, USES_SOUND | IS_NICE, { "Finds monsters", "Finds what you look at" },
		[](Run_t &r)
		{
			if (r.Every(0.15f))
			{
				float nearest = 2000.0f;
				for (auto ent : Monsters(1600.0f))
				{
					const Vector to = ent->v.origin - Eyes();
					// The second one is a directional one.
					const float off = r.v ? 1.0f + 6.0f * (1.0f - DotProduct(to.Normalize(), Forward())) : 1.0f;
					nearest = min(nearest, to.Length() * off);
				}
				r.f[0] = 1.2f + 55.0f * powf(Clamp01(1.0f - nearest / 1300.0f), 2.5f);
			}
			gFrame.mix.ticks = r.f[0];
		} });
}
