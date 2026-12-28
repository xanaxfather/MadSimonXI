#include "graphics.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "common/settings.hpp"
#include "global.hpp"
#include "quality.hpp"
#include "picture/picture.hpp"
#include "picture/auto_quality.hpp"
#include "speed/frame_pacing.hpp"
#include "utils/app_utils.hpp"

enum { LOW, MEDIUM, HIGH, ULTRA, COUNT };
static const char *const c_names[COUNT] = { "Low", "Medium", "High", "Ultra" };

struct Option_t
{
	const char *name;
	float values[COUNT];
	bool is_switch; // Any strength above 0 is on, so the player's own stays
};

static const Option_t c_options[] =
{
	{ "smn_supersample", { 1, 1, 1, 2 } },
	{ "smn_samples", { 0, 0, 4, 4 } },
	{ "smn_anisotropy", { 4, 8, 16, 16 } },
	{ "smn_big_textures", { 0, 1, 1, 1 } },
	{ "smn_ambient_occlusion", { 0, 100, 100, 100 }, true },
	{ "smn_better_light", { 1, 1, 1, 1 }, true },
	{ "smn_better_flashlight", { 1, 1, 1, 1 }, true },
	{ "smn_flashlight_shadows", { 0, 1, 1, 1 }, true },
	{ "smn_lamp_shadows", { 0, 0, 1, 1 }, true },
	{ "smn_better_water", { 0, 1, 1, 1 }, true },
	{ "smn_soft_smoke", { 0, 1, 1, 1 }, true },
	{ "smn_antialiasing", { 1, 1, 1, 1 }, true },
	{ "smn_bloom", { 0, 1, 1, 1 }, true },
	{ "smn_contrast", { 1, 1, 1, 1 }, true },
	{ "smn_light_shafts", { 0, 1, 1, 1 }, true },
	{ "smn_better_fog", { 0, 1, 1, 1 }, true },
	{ "smn_better_fire", { 1, 1, 1, 1 }, true },
	{ "smn_smooth_gradients", { 1, 1, 1, 1 }, true },
	{ "smn_wet_surfaces", { 0, 0, 1, 1 }, true },
	{ "smn_better_rain", { 1, 1, 1, 1 }, true },
	{ "smn_rain_drops", { 0, 1, 1, 1 }, true },
	{ "smn_eyes", { 1, 1, 1, 1 }, true },
	{ "smn_shiny_materials", { 0, 0, 1, 1 }, true },
};

static float Value(const char *name)
{
	return G::Engine.pfnGetCvarFloat(const_cast<char *>(name));
}

static void Set(const char *name, float value)
{
	if (Value(name) != value)
		G::Engine.Cvar_SetValue(const_cast<char *>(name), value);
}

static bool IsSame(const Option_t &option, int preset)
{
	const float now = Value(option.name), wanted = option.values[preset];
	return option.is_switch ? (now > 0.0f) == (wanted > 0.0f) : now == wanted;
}

static void Use(int preset)
{
	static float own[std::size(c_options)]; // How strong it was before a preset turned it off

	for (size_t i = 0; i < std::size(c_options); i++)
	{
		const auto &option = c_options[i];
		if (IsSame(option, preset))
			continue;

		float wanted = option.values[preset];
		if (option.is_switch && wanted <= 0.0f)
			own[i] = Value(option.name);
		else if (option.is_switch && own[i] > 0.0f)
			wanted = own[i];
		Set(option.name, wanted);
	}
}

// Measuring

static int gTrying = -1, gFrames, gLast;
static float gGpu, gCpu;
static ULONGLONG gStarted;
static std::vector<float> gBefore;

static void PutBack()
{
	for (size_t i = 0; i < gBefore.size(); i++)
		Set(c_options[i].name, gBefore[i]);
}

static void Try(int preset)
{
	gTrying = preset;
	gFrames = 0;
	gGpu = gCpu = 0.0f;
	gStarted = GetTickCount64();
	Use(preset);
}

static void End()
{
	gTrying = -1;
	Thrift::Pause(false);
}

bool Graphics::IsMeasuring()
{
	return gTrying >= 0;
}

void Graphics::Update(bool is_playing)
{
	if (gTrying < 0)
		return;

	const auto passed = GetTickCount64() - gStarted;
	if (!is_playing || passed > 15000)
	{
		// Left in the middle of it
		PutBack();
		End();
		G::Engine.Con_Printf("Graphics: not measured, everything is as it was.\n");
		return;
	}

	// The first moments make shaders and pictures.
	const auto &costs = Picture::Costs();
	if (passed < 700 || costs.number == gLast)
		return;
	gLast = costs.number;
	gGpu += costs.gpu;
	gCpu += costs.cpu;
	if (++gFrames < 60 && passed < 2500)
		return;

	// Other places need more than this one, so a quarter stays free.
	const float goal = static_cast<float>(Pace::Goal() * 1000.0), gpu = gGpu / gFrames;
	G::Engine.Con_Printf("Graphics: %s needs %.1f of %.1f ms on the graphics card.\n", c_names[gTrying], gpu, goal);
	if (gpu > goal * 0.75f && gTrying > LOW)
		return Try(gTrying - 1);

	G::Engine.Con_Printf("Graphics: %s fits this computer.\n", c_names[gTrying]);
	End();
}

// Commands

static void Graphics_f()
{
	const char *wanted = G::Engine.Cmd_Argc() > 1 ? G::Engine.Cmd_Argv(1) : "";

	if (!_stricmp(wanted, "auto"))
	{
		if (*P::cstate != ca_active || Graphics::IsMeasuring())
			return;
		gBefore.clear();
		for (const auto &option : c_options)
			gBefore.push_back(Value(option.name));
		Thrift::Pause(true);
		Try(ULTRA);
		return;
	}

	for (int i = 0; i < COUNT; i++)
	{
		if (_stricmp(wanted, c_names[i]))
			continue;
		if (Graphics::IsMeasuring())
			End();
		Use(i);
	}
	G::Engine.Con_Printf("Graphics: %s. smn_graphics low, medium, high, ultra or auto\n", Graphics::Name());
}

// One step up or down, for the menu
static void Next_f()
{
	const int way = G::Engine.Cmd_Argc() > 1 ? atoi(G::Engine.Cmd_Argv(1)) : 1;
	int now = way > 0 ? -1 : COUNT;
	for (int i = 0; i < COUNT; i++)
		if (!strcmp(Graphics::Name(), c_names[i]))
			now = i;
	if (now < 0 || now == COUNT)
		return Use(MEDIUM);
	Use((now + way + COUNT) % COUNT);
}

const char *Graphics::Name()
{
	if (IsMeasuring())
		return "Measuring...";
	for (int i = 0; i < COUNT; i++)
		if (std::ranges::all_of(c_options, [&](const Option_t &option) { return IsSame(option, i); }))
			return c_names[i];
	return "Custom";
}

void Graphics::Register()
{
	G::Engine.pfnAddCommand("smn_graphics", Graphics_f);
	G::Engine.pfnAddCommand("smn_graphics_next", Next_f);
}

void Graphics::OnGameLoaded()
{
	const char *at = strstr(GetCommandLineA(), "-graphics ");
	if (!at)
		return;
	at += strlen("-graphics ");
	for (int i = 0; i < COUNT; i++)
		if (!_strnicmp(at, c_names[i], strlen(c_names[i])))
			Use(i);
}
