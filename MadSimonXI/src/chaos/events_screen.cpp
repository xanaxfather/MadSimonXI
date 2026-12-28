#include "events.hpp"

#include "utils/gfx.hpp"

#include <algorithm>

using namespace Chaos;

static float V(const Run_t &r) { return static_cast<float>(r.v); }

// From 0 to 1 at the start and back at the end.
static float Ease(const Run_t &r, float speed = 2.0f)
{
	const float k = std::clamp(min(r.t, r.Left()) * speed, 0.0f, 1.0f);
	return k * k * (3.0f - 2.0f * k);
}

static void DrawCamera(const Run_t &r)
{
	using namespace U::Gfx;

	char time[32];
	const int s = static_cast<int>(Now());
	snprintf(time, sizeof(time), "%02d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);

	if (fmodf(r.t, 1.0f) < 0.6f)
		Rect(40.0f, 44.0f, 12.0f, 12.0f, Red, 1.0f);
	Text(58.0f, 40.0f, "REC", 18, White);
	Text(Width() / 2.0f - TextWidth(time, 18) / 2.0f, 660.0f, time, 18, White);
	Text(Width() - 130.0f, 660.0f, "CAM 04", 18, White);
}

static void DrawTape(const Run_t &r)
{
	static const char *c_text[] = { "PLAY  >", "PAUSE  ||", "REW  <<" };
	U::Gfx::Text(60.0f, 70.0f, c_text[r.v], 26, U::Gfx::White);
	U::Gfx::Text(60.0f, 600.0f, "SP  0:13:37", 20, U::Gfx::White);
}

void Chaos::AddScreenEvents()
{
	auto add = [](Event_t e) { Events().push_back(std::move(e)); };

	// Screen

	add({ "mirror", "Mirror World", CAT_SCREEN, 25, USES_SCREEN, { "Flipped", "Two halves", "Four mirrors" },
		[](Run_t &r) { UseShader("mirror", V(r)); } });

	add({ "oldfilm", "Old Film", CAT_SCREEN, 30, USES_SCREEN, { "Black and white", "Sepia", "Silent movie" },
		[](Run_t &r) { UseShader("oldfilm", V(r)); } });

	add({ "negative", "Negative", CAT_SCREEN, 20, USES_SCREEN, { "Photo negative", "Acid", "Wrong colors" },
		[](Run_t &r) { UseShader("negative", V(r)); } });

	add({ "drunk", "Drunk", CAT_SCREEN, 25, USES_SCREEN, { "Tipsy", "Seeing double", "Should not be driving" },
		[](Run_t &r)
		{
			UseShader("drunk", V(r));
			if (r.v == 2)
				gFrame.add_side = sinf(r.t * 1.3f) * 90.0f;
		} });

	add({ "pixels", "Pixelated", CAT_SCREEN, 25, USES_SCREEN, { "16-bit", "8-bit", "What am I looking at" },
		[](Run_t &r)
		{
			static const float c_size[] = { 5, 10, 22 }, c_colors[] = { 10, 6, 5 };
			UseShader("pixels", V(r), c_size[r.v] * ScreenScale(), c_colors[r.v]);
		} });

	add({ "vhs", "VHS Tape", CAT_SCREEN, 30, USES_SCREEN, { "Worn out", "Paused", "Rewinding" },
		[](Run_t &r) { UseShader("vhs", V(r)); Draw2D(DrawTape, r); } });

	add({ "thermal", "Special Goggles", CAT_SCREEN, 25, USES_SCREEN, { "Heat vision", "Night vision", "Cold vision" },
		[](Run_t &r)
		{
			if (r.first)
				Sound("unlockables/nv_on.wav");
			if (r.last)
				Sound("unlockables/nv_off.wav");
			UseShader("thermal", V(r));
		} });

	add({ "kaleidoscope", "Kaleidoscope", CAT_SCREEN, 18, USES_SCREEN, { "Triangle", "Snowflake", "Flower" },
		[](Run_t &r)
		{
			static const float c_sides[] = { 3, 6, 10 };
			UseShader("kaleidoscope", V(r), c_sides[r.v]);
		} });

	add({ "ink", "Drawn World", CAT_SCREEN, 25, USES_SCREEN, { "Ink on paper", "Neon lines", "Blueprint" },
		[](Run_t &r) { UseShader("ink", V(r)); } });

	add({ "fisheye", "Bent Lens", CAT_SCREEN, 25, USES_SCREEN, { "Bulge", "Pinch", "Crystal ball" },
		[](Run_t &r) { UseShader("fisheye", V(r)); } });

	add({ "tunnel", "Narrow View", CAT_SCREEN, 20, USES_SCREEN | IS_NASTY, { "Tunnel vision", "Keyhole", "Binoculars" },
		[](Run_t &r) { UseShader("tunnel", V(r)); } });

	add({ "onecolor", "One Color Left", CAT_SCREEN, 30, USES_SCREEN, { "Red", "Green", "Blue" },
		[](Run_t &r) { UseShader("onecolor", V(r)); } });

	add({ "split", "Split Colors", CAT_SCREEN, 22, USES_SCREEN, { "3D without glasses", "Broken signal", "Orbiting" },
		[](Run_t &r)
		{
			UseShader("split", V(r));
			if (r.v == 1 && r.Every(Random(1.5f, 4.0f)))
				Sound("ambience/elec1.wav", 0.5f, RandomInt(80, 140));
		} });

	add({ "blur", "Blurry", CAT_SCREEN, 20, USES_SCREEN | IS_NASTY, { "Lost your glasses", "Only the middle", "Short-sighted" },
		[](Run_t &r) { UseShader("blur", V(r)); } });

	add({ "trails", "Ghost Trails", CAT_SCREEN, 25, USES_SCREEN, { "Motion blur", "Falling in", "Long exposure" },
		[](Run_t &r) { UseShader("trails", V(r)); } });

	add({ "rainbow", "Rainbow", CAT_SCREEN, 25, USES_SCREEN, { "Changing color", "Waves", "Oil" },
		[](Run_t &r) { UseShader("rainbow", V(r)); } });

	add({ "oldpc", "Old Computer", CAT_SCREEN, 30, USES_SCREEN, { "Green screen", "Amber screen", "Handheld", "Four colors" },
		[](Run_t &r) { UseShader("oldpc", V(r)); } });

	add({ "liquid", "Looking Through", CAT_SCREEN, 25, USES_SCREEN, { "Water", "Hot air", "Frosted glass" },
		[](Run_t &r)
		{
			UseShader("liquid", V(r));
			if (r.v == 0 && r.Every(3.0f))
				Sound("player/player_swim.wav", 0.3f, 80);
		} });

	add({ "bouncing", "Small Screen", CAT_SCREEN, 20, USES_SCREEN | IS_NASTY, { "Screensaver", "In and out", "Screen in a screen" },
		[](Run_t &r) { UseShader("bouncing", V(r)); } });

	add({ "cctv", "Security Camera", CAT_SCREEN, 30, USES_SCREEN, { "Four screens", "Camera 04" },
		[](Run_t &r) { UseShader("cctv", V(r)); Draw2D(DrawCamera, r); } });

	add({ "jigsaw", "Jigsaw", CAT_SCREEN, 18, USES_SCREEN | IS_NASTY, { "Shuffled", "Turned pieces", "Sliding strips" },
		[](Run_t &r)
		{
			static const float c_pieces[] = { 4, 8, 16 };
			UseShader("jigsaw", V(r), c_pieces[r.v], 4.0f);
		} });

	add({ "slideshow", "Slideshow", CAT_SCREEN, 18, USES_SCREEN | IS_NASTY, { "8 frames a second", "3 frames a second", "Bad connection" },
		[](Run_t &r)
		{
			static const float c_hold[] = { 0.125f, 0.33f, 0.0f };
			UseShader("slideshow", c_hold[r.v]);
		} });

	add({ "static", "Bad Reception", CAT_SCREEN, 22, USES_SCREEN, { "Rolling picture", "Losing the channel", "Snow" },
		[](Run_t &r)
		{
			UseShader("static", V(r));
			if (r.Every(8.0f))
				Sound("ambience/tv_noise.wav", 0.25f);
		} });

	add({ "painting", "Work of Art", CAT_SCREEN, 30, USES_SCREEN, { "Oil painting", "Comic book", "Pencil sketch" },
		[](Run_t &r) { UseShader("painting", V(r)); } });

	add({ "whirlpool", "Whirlpool", CAT_SCREEN, 18, USES_SCREEN, { "Back and forth", "Black hole" },
		[](Run_t &r) { UseShader("whirlpool", V(r)); } });

	add({ "letterbox", "Wrong Format", CAT_SCREEN, 25, USES_SCREEN, { "Ultra wide movie", "Filmed on a phone", "Moving slit" },
		[](Run_t &r) { UseShader("letterbox", V(r)); } });

	add({ "cracked", "Cracked Glass", CAT_SCREEN, 30, USES_SCREEN, { "Right in the middle", "From the side" },
		[](Run_t &r)
		{
			if (r.first)
			{
				Sound("debris/bustglass1.wav");
				Punch(-6.0f, 3.0f, 4.0f);
			}
			UseShader("cracked", V(r));
		} });

	add({ "ripples", "Ripples", CAT_SCREEN, 20, USES_SCREEN, { "From the center", "Raindrops" },
		[](Run_t &r) { UseShader("ripples", V(r)); } });

	add({ "coderain", "Digital Rain", CAT_SCREEN, 25, USES_SCREEN, { "Falling code", "Everything is code" },
		[](Run_t &r) { UseShader("coderain", V(r)); } });

	add({ "frost", "Edges Closing In", CAT_SCREEN, 25, USES_SCREEN, { "Frostbite", "Blood in your eyes" },
		[](Run_t &r)
		{
			UseShader("frost", V(r));
			if (r.v == 1 && r.Every(1.26f))
				Sound("player/heartbeat1.wav", 0.8f);
		} });

	add({ "eyelids", "Sleepy", CAT_SCREEN, 25, USES_SCREEN | IS_NASTY, { "Blinking", "Can not stay awake" },
		[](Run_t &r) { UseShader("eyelids", V(r)); } });

	add({ "speedlines", "Dramatic Moment", CAT_SCREEN, 15, USES_SCREEN, { "Speed lines", "Warp" },
		[](Run_t &r) { UseShader("speedlines", V(r)); } });

	add({ "hologram", "Hologram", CAT_SCREEN, 25, USES_SCREEN, { "Blue", "Red" },
		[](Run_t &r) { UseShader("hologram", V(r)); } });

	add({ "deepfried", "Deep Fried", CAT_SCREEN, 18, USES_SCREEN, { "Crispy", "Burnt" },
		[](Run_t &r) { UseShader("deepfried", V(r)); } });

	// Camera

	add({ "flip", "Upside Down", CAT_CAMERA, 20, USES_VIEW, { "On the ceiling", "Lying on the left", "Lying on the right", "Slightly wrong" },
		[](Run_t &r)
		{
			static const float c_roll[] = { 180, -90, 90, 25 };
			gFrame.roll = c_roll[r.v] * Ease(r);
		} });

	add({ "barrelroll", "Barrel Roll", CAT_CAMERA, 15, USES_VIEW, { "Slow", "Fast", "Pendulum", "One big one" },
		[](Run_t &r)
		{
			if (r.v == 0)
				gFrame.roll = r.t * 360.0f / r.duration;
			else if (r.v == 1)
				gFrame.roll = r.t / r.duration * 360.0f * floorf(r.duration / 3.0f);
			else if (r.v == 2)
				gFrame.roll = sinf(r.t * 1.6f) * 50.0f * Ease(r, 1.0f);
			else
			{
				const float part = std::clamp(fmodf(r.t, 5.0f) / 1.2f, 0.0f, 1.0f);
				gFrame.roll = part * part * (3.0f - 2.0f * part) * 360.0f;
			}
		} });

	add({ "thirdperson", "Out of Body", CAT_CAMERA, 25, USES_VIEW, { "From behind", "From above", "Face to face", "Circling" },
		[](Run_t &r)
		{
			gFrame.thirdperson = true;
			gFrame.distance = 130.0f * std::clamp(r.t * 2.0f, 0.1f, 1.0f);
			if (r.v == 1)
			{
				gFrame.tilt = 60.0f;
				gFrame.distance *= 1.6f;
			}
			else if (r.v == 2)
				gFrame.orbit = 180.0f;
			else if (r.v == 3)
				gFrame.orbit = r.t * 40.0f;
		} });

	add({ "fov", "Wrong Lens", CAT_CAMERA, 25, USES_FOV, { "Very wide", "Extremely wide", "Sniper scope", "Slow zoom" },
		[](Run_t &r)
		{
			static const float c_fov[] = { 120, 150, 35 };
			const float target = r.v == 3 ? 90.0f - 70.0f * r.t / r.duration : c_fov[r.v];
			gFrame.fov = 90.0f + (target - 90.0f) * Ease(r);
		} });

	add({ "vertigo", "Vertigo", CAT_CAMERA, 20, USES_FOV | USES_VIEW, { "Breathing walls", "Seasick" },
		[](Run_t &r)
		{
			const float in = Ease(r, 1.0f);
			gFrame.fov = 90.0f + sinf(r.t * (r.v ? 1.1f : 2.2f)) * 38.0f * in;
			gFrame.roll = r.v ? sinf(r.t * 0.8f) * 16.0f * in : 0.0f;
			gFrame.pitch = r.v ? sinf(r.t * 1.2f) * 7.0f * in : 0.0f;
		} });

	add({ "height", "Wrong Size", CAT_CAMERA, 25, USES_VIEW, { "As small as a rat", "Giant", "Growing and shrinking" },
		[](Run_t &r) { gFrame.height = (r.v == 0 ? -52.0f : r.v == 1 ? 75.0f : sinf(r.t * 1.2f) * 48.0f) * Ease(r, 1.0f); } });

	add({ "shaky", "Shaky Hands", CAT_CAMERA, 20, USES_VIEW, { "Nervous", "Found footage", "Too much coffee" },
		[](Run_t &r)
		{
			const float t = r.t, k = r.v == 0 ? 1.0f : r.v == 1 ? 2.6f : 1.6f, s = r.v == 2 ? 5.0f : 1.0f;
			gFrame.pitch = (sinf(t * 5.1f * s) + sinf(t * 8.3f * s)) * k;
			gFrame.yaw = (sinf(t * 4.3f * s) + sinf(t * 7.1f * s)) * k;
			gFrame.roll = (sinf(t * 3.7f * s) + sinf(t * 2.3f)) * k * 1.5f;
		} });

	add({ "backeyes", "Eyes in the Back", CAT_CAMERA, 15, USES_VIEW | IS_NASTY, { "Looking behind", "Looking left", "Looking right" },
		[](Run_t &r)
		{
			static const float c_yaw[] = { 180, 90, -90 };
			gFrame.yaw = c_yaw[r.v];
		} });

	add({ "zoompunch", "Crash Zoom", CAT_CAMERA, 18, USES_FOV, { "Every few seconds", "Heartbeat" },
		[](Run_t &r)
		{
			const float period = r.v ? 0.9f : 3.0f, k = fmodf(r.t, period) / period;
			if (r.Every(period))
				Sound(r.v ? "player/heartbeat1.wav" : "cutscene/car_smack1.wav", 0.6f);
			gFrame.fov = r.v ? 90.0f - 14.0f * expf(-k * 5.0f) : 90.0f - 62.0f * expf(-k * 3.5f);
		} });
}
