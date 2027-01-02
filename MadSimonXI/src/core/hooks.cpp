#include <algorithm>

#include "hooks.hpp"

#include "global.hpp"
#include "log/crash.hpp"
#include "graphics.hpp"
#include "quality.hpp"
#include "log/text_log.hpp"
#include "speed/frame_graph.hpp"
#include "speed/frame_pacing.hpp"

#include "common/simon.h"
#include "player/weapons.hpp"
#include "discord/presence.hpp"
#include "stats/statistics.hpp"
#include "bots/bots.hpp"
#include "npc/npc.hpp"
#include "picture/fire_light.hpp"
#include "picture/picture.hpp"
#include "skins/skins.hpp"
#include "common/console_commands.hpp"

#include "blood/blood.hpp"
#include "inventory/inventory.hpp"
#include "chaos/chaos.hpp"

#include "fixes/fixes.hpp"

#include "items/custom_items.hpp"

#include "utils/clock.hpp"
#include "utils/rendering.hpp"
#include "utils/gfx.hpp"
#include "picture/glowing_eyes.hpp"
#include "picture/sky_dome.hpp"
#include "picture/materials.hpp"
#include "picture/wet_ground.hpp"
#include "world/ghost_races.hpp"
#include "world/new_game_plus.hpp"
#include "speed/speed.hpp"
#include "world/world.hpp"
#include "utils/ent_utils.hpp"
#include "utils/app_utils.hpp"
#include "utils/catalog.hpp"
#include "utils/nprintf.hpp"
#include "utils/mem_utils.hpp"
#include "fixes/patch.hpp"
#include "feel/feel.hpp"
#include "feel/controller.hpp"

#include "utils/file_utils.hpp"
#include "utils/console_utils.hpp"

#include "entities/precache.hpp"
#include "player/raw_input.hpp"

#include "player/god_mode.hpp"
#include "player/locked_doors.hpp"
#include "player/save_reminder.hpp"
#include "log/session_log.hpp"
#include "common/comfort.hpp"
#include "common/hud_size.hpp"
#include "player/door_skip.hpp"
#include "entities/entity_editor.hpp"
#include "entities/own_entities.hpp"
#include "entities/entity_info.hpp"
#include "log/event_log.hpp"
#include "menu/game_options.hpp"
#include "menu/main_menu.hpp"
#include "menu/menu.hpp"
#include "player/movement.hpp"
#include "sync.hpp"
#include "log/black_box.hpp"
#include "log/problems.hpp"
#include "log/stutter_log.hpp"
#include "menu/outfits.hpp"
#include "common/settings.hpp"
#include "common/ui.hpp"
#include "entities/trigger_viewer.hpp"

extern void ApplyHooks();

static P::Internal::ViewPunch_t orgCBasePlayer_ViewPunch;
static P::Internal::WriteConfig_t orgWriteConfig;
static P::Internal::GetCursorPos_t orgGetCursorPos;
static P::Internal::FireTargets_t orgFireTargets;

// Utils

static bool IsInMainMenu()
{
	auto level = G::Engine.pfnGetLevelName();
	return level && !strncmp(level, "maps/c_game_menu", 16);
}

// Impl

#define MADSIMON_CONFIG "madsimon.cfg"

static void ExecuteMadSimonConfig()
{
	char path[MAX_PATH];
	const char *gameDir = G::Engine.pfnGetGameDirectory();

	if (!gameDir)
		return;

	snprintf(path, sizeof(path), "%s\\%s", gameDir, MADSIMON_CONFIG);
	path[sizeof(path) - 1] = '\0';

	if (U::File::FileExists(path))
	{
		char cmd[512];

		snprintf(cmd, sizeof(cmd), "exec \"%s\"\n", MADSIMON_CONFIG);
		cmd[sizeof(cmd) - 1] = '\0';

		G::Engine.pfnClientCmd(cmd);

		// A small hack to invoke Cbuf_Execute in order to run the above
		// 'exec' command within the current frame. This function calls only
		// Cbuf_Execute, so it is safe.
		G::Server.pfnServerExecute();
	}
}

static void hkHUD_Frame_Init(double time)
{
	if (U::Memory::IsDllLoaded("hw.dll") && U::Memory::IsDllLoaded("hl.dll") && U::Memory::IsDllLoaded("client.dll"))
	{
		if (!InitGlobals())
		{
			U::Memory::WritePointer(&P::Client->pHudFrame, G::Client.pHudFrame);
			G::Engine.Con_Printf("Mad Simon XI: unknown hl.dll or client.dll build, staying inactive.\n");
			return;
		}

		InitConCmds();
		ExecuteMadSimonConfig();

		ApplyHooks();
		Quality::OnGameLoaded();
		Graphics::OnGameLoaded();

		U::App::AppendWindowTag("Mad Simon XI");
		U::Console::Print({ 150, 0, 75}, "| Mad Simon XI successfully initialized.\n");
		Fixes::PrintProblems();
	}
}

// The engine has no vertical sync of its own. With one, a limit of frames per second below
// the refresh rate of the screen makes the game stutter: at 111 on a screen with 144 Hz some
// pictures stay for one refresh and others for two. So the screen sets the pace, every
// picture stays for the number of refreshes that comes closest to the limit, and the limit
// of the engine is only there in case the graphics card has other settings.
static float gFrameLimit = 100.0f;

static float RefreshRate(bool is_new)
{
	static HMONITOR last_monitor;
	static ULONGLONG next_look;
	static float rate;

	// Asking takes Windows a while, so only on another screen and now and then
	const auto monitor = MonitorFromWindow(P::game->GetMainWindow(), MONITOR_DEFAULTTONEAREST);
	const auto now = GetTickCount64();
	if (!is_new && monitor == last_monitor && now < next_look)
		return rate;

	MONITORINFOEXA info {};
	info.cbSize = sizeof(info);
	DEVMODEA mode {};
	mode.dmSize = sizeof(mode);
	rate = GetMonitorInfoA(monitor, &info) && EnumDisplaySettingsA(info.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 20
		? float(mode.dmDisplayFrequency) : 0.0f;
	last_monitor = monitor;
	next_look = now + 60000;
	return rate;
}

// If vertical sync really holds the frames back. The driver always says yes, and a full screen
// with G-Sync or a setting of its own may not. So the limit is lifted for a moment to see
// whether they stay at the refresh rate, and comes back once they do not.
//
// If the frames take too long for the screen, is_slow is true. The limit must stay lifted then:
// 111 on a screen with 144 Hz means that every frame just misses a refresh, and where the driver
// insists on vertical sync, 72 frames per second are left, although there was time for 144.
static bool HoldsFrames(float rate, bool is_new, bool &is_slow)
{
	enum { WAITING, TRYING, HELD, FREE };
	static bool was_slow;
	static int state, frames, slow;
	static double start, wait;
	const double now = U::Clock::Seconds();

	const auto enter = [&](int next) { state = next; start = now; frames = 0; };
	if (is_new)
	{
		enter(WAITING);
		wait = 1.0;
		was_slow = false;
		Sync::SetOff(false);
	}
	is_slow = was_slow;
	if (state == FREE)
		return false;

	// Behind another window the engine slows down by itself. That says nothing about the screen,
	// and judged by it, the game stuttered for seconds after coming back.
	static bool was_behind;
	const bool is_behind = GetForegroundWindow() != P::game->GetMainWindow();
	if (std::exchange(was_behind, is_behind) || is_behind)
	{
		start = now, frames = 0;
		return state != WAITING;
	}

	frames++;
	const double passed = now - start;
	if (state == WAITING)
	{
		if (passed >= wait)
			enter(TRYING);
		return false;
	}
	if (passed < 1.0)
		return true;

	const double share = (frames - 1) / passed / rate;
	if (share > 1.03)
	{
		enter(FREE);
		is_slow = was_slow = false;
		Sync::SetOff(true);
		return false;
	}
	slow = share < 0.95 ? slow + 1 : 0;
	if (state == TRYING ? slow > 0 : slow > 2)
	{
		// Too much to draw for the full rate
		wait = min(wait * 2.0, 12.0);
		slow = 0;
		is_slow = was_slow = true;
		enter(WAITING);
		return false;
	}
	if (state == HELD && !slow)
		wait = 1.0;
	enter(HELD);
	return true;
}

static void UpdateVSync()
{
	static HGLRC last_context;
	static int last_interval = -100;
	static bool can_be_late, was_strict, works, is_first = true;
	static cvar_t *limit = G::Engine.pfnGetCvarPointer("fps_max");

	// Looked up once, this runs every frame.
	static const auto lib = GetModuleHandleA("opengl32.dll");
	static const auto get_context = reinterpret_cast<HGLRC(WINAPI *)()>(GetProcAddress(lib, "wglGetCurrentContext"));
	static const auto get_func = reinterpret_cast<PROC(WINAPI *)(LPCSTR)>(GetProcAddress(lib, "wglGetProcAddress"));

	const float wanted = limit ? limit->value : 100.0f;
	gFrameLimit = wanted;
	if (!get_context || !get_func)
		return;

	const HGLRC context = get_context();
	const bool has_sync = C::vsync && C::vsync->value > 0.0f;
	const float screen = RefreshRate(context != last_context), rate = has_sync ? screen : 0.0f;
	int interval = has_sync ? 1 : 0;
	if (rate > 0.0f && wanted >= 20.0f && wanted < rate)
		interval = std::clamp(int(rate / wanted + 0.5f), 1, 4);

	// Once after the start: whether the settings of the graphics card let the game decide
	const bool is_looking = context && Sync::Look(screen, GetForegroundWindow() == P::game->GetMainWindow() && (*P::cstate == ca_active || IsInMainMenu()));
	if (is_looking)
		interval = 0;

	const bool is_same = context == last_context && interval == last_interval;
	bool is_slow = false;
	const bool is_held = interval && works && rate > 0.0f && wanted >= 20.0f && HoldsFrames(rate / interval, !is_same || std::exchange(is_first, false), is_slow);
	if (is_held || is_slow)
		gFrameLimit = max(wanted, rate / interval * 1.15f);
	if (is_looking)
		gFrameLimit = screen * 1.6f;
	Pace::SetGoal(interval && rate > 0.0f ? interval / rate : 1.0 / max(screen > 0.0f ? min(wanted, screen) : wanted, 20.0f), is_held);

	const bool is_strict = C::vsync && C::vsync->value >= 2.0f;
	if (!context || (context == last_context && interval == last_interval && is_strict == was_strict))
		return;

	if (context != last_context)
	{
		const auto names = reinterpret_cast<const char *(WINAPI *)()>(get_func("wglGetExtensionsStringEXT"));
		const char *all = names ? names() : nullptr;
		can_be_late = all && strstr(all, "WGL_EXT_swap_control_tear");
	}
	last_context = context;
	last_interval = interval;
	was_strict = is_strict;

	const auto set = reinterpret_cast<BOOL(WINAPI *)(int)>(get_func("wglSwapIntervalEXT"));
	const auto get = reinterpret_cast<int(WINAPI *)()>(get_func("wglGetSwapIntervalEXT"));

	// A picture that comes a moment too late shows at once instead of a whole refresh later,
	// where the frame rate would fall to the half.
	const bool may_be_late = can_be_late && interval == 1 && !is_strict;

	// The driver says yes even when its own settings win.
	works = set && set(may_be_late ? -interval : interval) && (!get || abs(get()) == interval);
	if (!works)
		U::Console::Print("Vertical sync is decided by the settings of your graphics card.\n");
}

static void hkHUD_Frame(double time)
{
	const Stutter::Span span(Stutter::TOOL);
	Crash::Update();
	Session::Frame();
	UpdateVSync();
	Settings::Update();
	Quality::Update();
	Graphics::Update(*P::cstate == ca_active && !IsInMainMenu());
	Skins::Frame();
	Pad::Update();

	Speed::CountFrame();
	Speed::UpdateStart();

	const bool is_playing = *P::cstate == ca_active && !IsInMainMenu();
	U::Catalog::Update(is_playing);
	Statistics::Update(is_playing);
	Presence::Update(is_playing);
	Bots::Frame(*P::cstate == ca_disconnected || (*P::cstate == ca_active && IsInMainMenu()));

	if (is_playing)
	{
		CSimon::Instance().Update();

		EntEdit::Update();
		EventLog::Update();
		Session::Update();
		BlackBox::Update();
		Camera::Update();
		World::Update();
		Chaos::Update();
		Inventory::UpdatePanel();
		Inventory::UpdateQuickHeal();
		SaveHint::Update();
		God::Update();
		LockedDoors::Update();
		Comfort::Update();
		Npc::Update();
		Skins::Update();
		OwnEntities::Update();
	}

	U::NPrintf::Reset();

	Quality::SteamFrame();
	G::Client.pHudFrame(time);
}

// The engine sleeps 20 ms before each frame while another window is in front
static cvar_t *gBackground;
static void(__fastcall *orgSleepUntilInput)(void *game, int, int time);

static void __fastcall hkSleepUntilInput(void *game, int edx, int time)
{
	if (gBackground && gBackground->value > 0.0f && *P::cstate == ca_active && !IsIconic(P::game->GetMainWindow()))
		return;
	orgSleepUntilInput(game, edx, time);
}

static bool InstallBackground(const Fixes::Module &engine)
{
	gBackground = Settings::Register("smn_background_speed", "0");
	return !memcmp(engine.At(0xF9243), "\x55\x8B\xEC\x51\x89\x4D\xFC\x6A\x01", 9) && engine.Hook(0xF9243, hkSleepUntilInput, &orgSleepUntilInput);
}

// The window still gets messages after this, when the menu is gone already. They only go to the game then.
static bool gIsClosing;

static void hkShutdown()
{
	gIsClosing = true;
	Crash::Closing();
	Quality::Shutdown();
	Statistics::Write();
	G::Client.pShutdown();
	Session::End();
	TextLog::Flush();
}

static int hkHUD_Redraw(float Time, int Intermission)
{
	const Stutter::Span span(Stutter::HUD);
	const bool is_playing = *P::cstate == ca_active && !IsInMainMenu();

	// The effects are for the world only, so they go before the HUD.
	if (is_playing)
	{
		{ Picture::Cost cost("polish"); Picture::DrawPolish(); }
		{ Picture::Cost cost("drops"); Wet::DrawDrops(); }
		Picture::DrawOcclusionView();
		Chaos::DrawPost();
		World::TakePicture();
	}

	int ret = !is_playing ? G::Client.pHudRedrawFunc(Time, Intermission) :
		Chaos::HidesHud() ? 1 : Items::DrawHud(Time, Intermission);

	if (!is_playing)
	{
		if (!Menu::IsOverMainMenu())
			Menu::Close();
		Outfits::Reset();
		Blood::Reset();
		Weapons::Reset();
		Comfort::Reset();
		SaveHint::Reset();
		return ret;
	}

	EntInfo::Draw();

	if (U::Gfx::IsReady())
	{
		U::Gfx::Begin();

		Viewer::DrawLabels();
		Highlight::DrawLabels();
		Camera::Draw();
		Npc::Draw();
		Bots::Draw();
		EventLog::Draw();
		EntEdit::DrawInspector();
		Chaos::DrawHud();
		Fixes::DrawChat();
		Comfort::Draw();
		SaveHint::Draw();
		Ghost::DrawHud();
		Session::Draw();
		Outfits::Draw();
		CoopScenes::Draw();
		Graph::Draw();
		if (!Graph::IsOn())
			Sync::Draw();
		Menu::Draw();

		U::Gfx::End();
	}

	return ret;
}

static void hkDrawTransparentTriangles()
{
	Fixes::ForgetTexture();

	// Only the left hand is drawn. The water went over the walls here, and the picture was
	// blurred as a whole, as nothing seemed to be in front of it.
	if (Picture::IsHandPass())
		return G::Client.pDrawTransparentTriangles();

	Picture::KeepDepth(true);
	{ Picture::Cost cost("ambient occlusion"); Picture::DrawOcclusion(); }
	{ Picture::Cost cost("wet ground"); Wet::Draw(); }
	{ Picture::Cost cost("ground"); Picture::DrawGround(); }
	{ Picture::Cost cost("wet blood"); Shine::DrawBlood(); }
	{ Picture::Cost cost("water"); Picture::DrawWaterFirst(); }
	G::Client.pDrawTransparentTriangles();
	Picture::AddWaterDepth();
	{ Picture::Cost cost("air"); Picture::DrawAir(); }

	if (*P::cstate == ca_active && !IsInMainMenu())
	{
		Viewer::DrawWorld();
		Highlight::DrawWorld();
		Chaos::DrawWorld();
		SaveHint::DrawWorld();
		Feel::DrawWorld();
		Eyes::DrawWorld();
	}

	{ Picture::Cost cost("lens"); Picture::DrawLens(); }
	Picture::KeepDepth(false);
}

static void MoveCamera(ref_params_t *params)
{
	// The left hand, a mask and the like are drawn as a second view, which starts with the camera
	// of the first one. Moved again, the hand was somewhere else, and the picture was cleared.
	if (Picture::IsHandPass())
	{
		Chaos::BeforeHandPass();
		return;
	}

	if (*P::cstate == ca_active && !IsInMainMenu())
	{
		Feel::OnCalcRefdef(params);
		Npc::OnCalcRefdef(params);
		Chaos::OnCalcRefdef(params);
		Camera::OnCalcRefdef(params);
	}
}

//
// Right after this function the renderer decides which walls are in view. A
// camera that is only moved later sees holes where they should be.
//
static void(__cdecl *orgCalcNormalRefdef)(ref_params_t *params);
static bool gHasMovedCamera;

static void __cdecl hkCalcNormalRefdef(ref_params_t *params)
{
	orgCalcNormalRefdef(params);
	MoveCamera(params);
	gHasMovedCamera = true;
}

static void hkCalcRefdef(ref_params_t *params)
{
	const float height = params->viewheight[2];
	if (!params->intermission && !params->spectator && params->health > 0 && params->viewentity == 1)
	{
		const float halfHull = height < 20 ? 18.f : 36.f;
		params->viewheight[2] += (height + halfHull) * (Movement::PlayerScale() - 1);
	}
	gHasMovedCamera = false;

	// The second view of the mask had nothing in it (B199)
	const bool is_first = !params->nextView;
	G::Client.pCalcRefdef(params);
	if (is_first && params->nextView && Fixes::IsMaskOn())
		params->nextView = 0;

	// The game leaves out the left hand with its own third person, but doesn't know of the other
	// cameras: an arm was floating in the air. 6 and 7 are menus.
	if (is_first && params->nextView && (Chaos::IsThirdPerson() || Npc::IsPossessing() || Camera::IsFree()))
	{
		const int kind = *reinterpret_cast<const int *>(reinterpret_cast<const BYTE *>(M::GetClient().Handle) + 0x5458B0);
		if (kind != 6 && kind != 7)
			params->nextView = 0;
	}
	params->viewheight[2] = height;
	if (*P::cstate == ca_active)
		Outfits::DressViewModel();

	if (is_first)
		SmoothMonsters::GlideView(params);

	if (!gHasMovedCamera)
		MoveCamera(params);

	if (*P::cstate == ca_active && !params->nextView && !Camera::IsFree() && !Npc::IsPossessing() && !Chaos::IsThirdPerson())
		Skins::SceneEffects(params);

	if (*P::cstate == ca_active && !params->nextView && !IsInMainMenu())
	{
		Speed::GetReady();
		NewGamePlus::Frame(params);
		Ghost::Frame(params);
	}

	Picture::BounceLight(params);
}

static float gFov = 90.0f;

// The renderer leaves out what is not in view, but always for a view of 120 degrees. With a wider
// one, walls and floors were missing at the edges.
static void(__fastcall *orgSetFrustum)(void *, int, Vector, Vector, float);

static void __fastcall hkSetFrustum(void *frustum, int, Vector angles, Vector origin, float size)
{
	const float half = tanf(std::clamp(gFov, 1.0f, 175.0f) * 0.5f * 0.0174533f), high = half * 0.75f;
	const float wide = max(half, high * U::Draw::ScreenWidth() / max(U::Draw::ScreenHeight(), 1));
	const float needed = max(atanf(wide), atanf(high) / 0.75f) * 2.0f * 57.29578f + 2.0f;
	orgSetFrustum(frustum, 0, angles, origin, max(size, needed));
}

static int hkUpdateClientData(client_data_t *data, float time)
{
	const int ret = G::Client.pHudUpdateClientDataFunc(data, time);
	Pad::OnFov(data->fov);

	if (*P::cstate == ca_active)
	{
		const bool is_changed = Chaos::OnUpdateClientData(data);
		Camera::OnUpdateClientData(data);
		const bool is_wider = Camera::WidenView(data);
		gFov = data->fov > 0.0f ? data->fov : 90.0f;
		if (is_wider || is_changed || Camera::IsFree())
			return 1;
	}

	return ret;
}

static int hkIsThirdPerson()
{
	return Chaos::IsThirdPerson() || Npc::IsPossessing() || Camera::IsFree() ? 1 : G::Client.pCL_IsThirdPerson();
}

static void hkCreateEntities()
{
	SmoothMonsters::PlaceDoors();
	G::Client.pCreateEntities();

	if (*P::cstate == ca_active)
	{
		Chaos::CreateEntities();
		Ghost::CreateEntities();
	}
	Flames::CreateEntities();
}

static int hkRestoreEntity(edict_t *ent, SAVERESTOREDATA *data, int global)
{
	// Simon and what comes along with him are restored on each map. The map itself, which has
	// the number 0, only if he was there before.
	if (!global && G::Server.pfnIndexOfEdict(ent) == 0)
		World::MarkRestored();
	return G::EntityInterface.pfnRestore(ent, data, global);
}

static void hkServerActivate(edict_t *edicts, int count, int max_clients)
{
	Session::OnMap(STRING((*P::gGlobals)->mapname), count);
	G::EntityInterface.pfnServerActivate(edicts, count, max_clients);

	NewGamePlus::OnMapStart();
	Ghost::OnMapStart();
	OwnEntities::OnMapStart(!World::IsRestored());
	Bots::OnMapStart();
	World::Place(edicts, count, max_clients);
	Chaos::OnServerActivate();
	Movement::OnMapStart();
	Blood::OnMapStart();
	Presence::OnMapStart();
	Statistics::OnMapStart();
}

static void __cdecl hkWriteConfig()
{
	// The player's settings go into the file, not what an event made of them.
	Chaos::PutVarsBack(true);
	Quality::PutVarsBack(true);
	orgWriteConfig();
	Quality::PutVarsBack(false);
	Chaos::PutVarsBack(false);
}

static void hkSave(edict_t *ent, SAVERESTOREDATA *data)
{
	// What was just removed is only gone on the next frame. If it ends up in the
	// saved game, the game crashes some time after loading it.
	if (ent && (ent->v.flags & FL_KILLME))
		return;

	// The partners are only there with this tool, and come back on their own.
	if (Bots::IsCompanion(ent))
		return;

	const Bots::AtHome_t home(ent);
	G::EntityInterface.pfnSave(ent, data);
}

static void hkParmsChangeLevel()
{
	// The game is about to be saved, with all that was changed in it.
	Session::OnLeave();
	Chaos::OnSave();
	Npc::OnSave();
	Statistics::OnSave();

	G::EntityInterface.pfnParmsChangeLevel();
}

static int hkAddToFullPack(entity_state_s *state, int e, edict_t *ent, edict_t *host, int flags, int player, unsigned char *set)
{
	if (!player && Npc::HidesEntity(ent))
		return 0;

	int is_sent = G::EntityInterface.pfnAddToFullPack(state, e, ent, host, flags, player, set);
	if (!is_sent && !player && Fixes::IsBodyInView(ent, set))
		is_sent = G::EntityInterface.pfnAddToFullPack(state, e, ent, host, flags, player, nullptr);
	if (is_sent && !player)
		state->body = Skins::BodyOf(e, state->body);

	return is_sent;
}

static void hkStartFrame()
{
	Bots::ServerFrame();
	G::EntityInterface.pfnStartFrame();
}

static void hkDispatchTouch(edict_t *pentTouched, edict_t *pentOther)
{
	EventLog::OnTouch(pentTouched, pentOther);

	G::EntityInterface.pfnTouch(pentTouched, pentOther);
}

static void __cdecl hkFireTargets(const char *targetName, CBaseEntity *pActivator, CBaseEntity *pCaller, int useType, float value)
{
	EventLog::OnFire(targetName, pActivator, pCaller, useType);

	orgFireTargets(targetName, pActivator, pCaller, useType, value);
}

static void hkServerDeactivate()
{
	NewGamePlus::OnMapEnd();
	Bots::OnMapEnd();
	Ghost::OnMapEnd();

	Items::ResetHud();
	Outfits::Reset();
	CSimon::Instance().Reset();

	Inventory::Reset();
	EntEdit::Reset();
	OwnEntities::Reset();
	EventLog::Reset();
	Chaos::Reset();
	Npc::Reset();
	Skins::Reset();
	Camera::Reset();
	World::Reset();
	SmoothMonsters::Reset();
	Feel::Reset();
	Speed::StopNextMaps();
	Eyes::Reset();
	SkyDome::Reset();
	Wet::Reset();
	Picture::ResetAround();
	Shine::Reset();

	G::EntityInterface.pfnServerDeactivate();
}

static void __fastcall hkCBasePlayer_ViewPunch(CBasePlayer *that, int, float p, float y, float r)
{
	if (C::noviewpunch && C::noviewpunch->value > 0.0)
		return;

	orgCBasePlayer_ViewPunch(that, 0, p, y, r);
}

static void __fastcall hkWorldPrecache(void *self)
{
	Precache();
	P::WorldPrecache(self);
}

static BOOL WINAPI hkGetCursorPos(LPPOINT lpPoint)
{
	if (!lpPoint)
		return FALSE;

	const bool is_client_lib = U::Memory::IsInBounds(_ReturnAddress(), M::GetClient().Handle, M::GetClient().LastByte);
	if (!is_client_lib)
		return orgGetCursorPos(lpPoint);

	// Behind another program the camera followed the mouse all the same.
	if (P::gameui->IsGameUIActive() || Ui::IsOpen() || GetForegroundWindow() != P::game->GetMainWindow())
	{
		//
		// The camera must stay still while the mouse is driving our menu.
		//
		// A quick fix for a bug that causes the protagonist's camera
		// to move after alt-tabbing while the game is paused.
		//

		const int cx = G::Engine.GetWindowCenterX();
		const int cy = G::Engine.GetWindowCenterY();

		lpPoint->x = cx;
		lpPoint->y = cy;
	}
	else if (RawInput::IsOn())
	{
		//
		// Just like in the case of the quick fix, it simply replaces the result
		// of GetCursorPos with its own.
		//
		// Returning the 'GetWindowCenter' data means that a pointer to the
		// center of the window will be returned, which is equivalent to the
		// cursor not having moved.
		//
		// All core logic for raw input movement is implemented through the
		// modification of the 'mx_accum' and 'my_accum' pointers.
		//

		const int cx = G::Engine.GetWindowCenterX();
		const int cy = G::Engine.GetWindowCenterY();

		lpPoint->x = cx;
		lpPoint->y = cy;
	}
	else
	{
		return orgGetCursorPos(lpPoint);
	}

	return TRUE;
}

static BOOL(WINAPI *orgSetCursorPos)(int, int);

// And the game pulled it into its window, away from the other program.
static BOOL WINAPI hkSetCursorPos(int x, int y)
{
	if (U::Memory::IsInBounds(_ReturnAddress(), M::GetClient().Handle, M::GetClient().LastByte) && GetForegroundWindow() != P::game->GetMainWindow())
		return TRUE;
	return orgSetCursorPos(x, y);
}

static DWORD CALLBACK hkWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	if (gIsClosing)
		return CallWindowProc(P::WndProc, hwnd, msg, wParam, lParam);

	if (Menu::UnlockInput(msg, wParam, lParam) || Statistics::PageInput(msg, wParam, lParam)) return 0;
	if (Outfits::ProcessInput(hwnd, msg, wParam, lParam) || Menu::ProcessInput(hwnd, msg, wParam, lParam))
		return 0;

	if (P::gameui->IsGameUIActive() && GameOptions::ProcessWheel(msg, wParam))
		return 0;

	if (*P::key_dest != 1 && !P::gameui->IsGameUIActive() && Comfort::ProcessInput(msg, wParam))
		return 0;

	if (*P::key_dest != 1 && !P::gameui->IsGameUIActive() && Inventory::ProcessInput(msg, wParam, lParam))
		return 0;

	if (*P::key_dest != 1 && !P::gameui->IsGameUIActive() && Camera::ProcessInput(msg, wParam))
		return 0;

	if (*P::key_dest != 1 && !P::gameui->IsGameUIActive() && !Menu::IsOpen() && CoopScenes::ProcessInput(msg, wParam))
		return 0;

	if (msg == WM_KEYDOWN && *P::key_dest != 1 && Chaos::OnKeyDown(wParam))
		return 0;

	RawInput::Process(msg, wParam, lParam);
	Pad::OnMessage(msg, wParam);

	return CallWindowProc(P::WndProc, hwnd, msg, wParam, lParam);
}

static void ProcessBunnyHop(usercmd_t *cmd)
{
	if (!C::bhop || C::bhop->value <= 0.0f)
		return;

	if (*P::key_dest == 1)
		return;

	if (!(P::in_jump->state & 1))
		return;

	const CSimon &me = CSimon::Instance();

	if ((me.GetHeight() >= 2.0f || !me.IsOnGround()) && !me.IsSwimming())
	{
		cmd->buttons &= ~IN_JUMP;
	}
	else
	{
		cmd->buttons |= IN_JUMP;
	}
}

// The engine reads the buttons of the mouse on its own, past the window messages.
static void hkIN_MouseEvent(int mstate)
{
	G::Client.pIN_MouseEvent(Ui::IsOpen() ? 0 : mstate);
}

//
// The engine cuts the time of every move down to whole milliseconds. At 144
// frames per second that is 6 instead of 6.9, and the player walks slower. The
// rest goes to the next move here. Up to 100 everything stays as it was.
//
static double gMoveTime;

static void UpdateMoveTime(float frametime)
{
	static double rest;

	if (frametime >= 0.0099f)
	{
		gMoveTime = frametime;
		rest = 0.0;
		return;
	}

	const double ms = frametime * 1000.0 + rest;
	const double whole = floor(ms);

	rest = ms - whole;
	gMoveTime = (whole + 0.5) / 1000.0; // cut down again by the engine
}

static void hkCL_CreateMove(float frametime, usercmd_t *cmd, bool active)
{
	Pace::ReadsMouse();
	Picture::BeginWork();
	UpdateMoveTime(frametime);

	Chaos::BeforeCreateMove();

	RawInput::Move();
	Pad::BeforeCreateMove(frametime);
	Feel::BeforeCreateMove();
	G::Client.pCL_CreateMove(frametime, cmd, active);
	BlackBox::OnButtons(cmd->buttons);
	Feel::AfterCreateMove(cmd);
	Pad::AfterCreateMove(cmd);
	RawInput::AfterMove();
	Movement::AfterCreateMove(cmd);

	// Nothing may be fired, swung or used while one of our screens has the keys.
	if (Ui::IsOpen())
		cmd->buttons = 0;

	if (active)
		Chaos::AfterCreateMove(frametime, cmd);

	ProcessBunnyHop(cmd);
	Npc::AfterCreateMove(cmd);
	Camera::AfterCreateMove(cmd);
}

void BackupOriginalCode()
{
	U::Memory::CreateMemoryBackup(P::Engine, sizeof(*P::Engine));
	U::Memory::CreateMemoryBackup(P::Server, sizeof(*P::Server));
	U::Memory::CreateMemoryBackup(P::EntityInterface, sizeof(*P::EntityInterface));

	U::Memory::CreateMemoryBackup(P::NPrintfDelayFix1, sizeof(uint8_t));
	U::Memory::CreateMemoryBackup(P::NPrintfDelayFix2, sizeof(float));
	U::Memory::CreateMemoryBackup(P::UnlockGodmodeFunc, 6);
	U::Memory::CreateMemoryBackup(P::FpsLimitJump, 1);
	U::Memory::CreateMemoryBackup(P::MoveTimePtr, 4);
	U::Memory::CreateMemoryBackup(P::UnlockNoclipFunc, 10);
	U::Memory::CreateMemoryBackup(P::WorldPrecacheCall, sizeof(void *));
}

void RestoreHooks()
{
	Crash::Remove();

	// There is no window procedure to restore if the game was closed (or turned
	// out to be an unknown build) before the hooks were installed.
	if (P::WndProc && U::Memory::IsDllLoaded("hw.dll"))
	{
		// If hw.dll is unloaded, then P::game is no longer valid,
		// and there is no point in trying to modify the game window in any way.

		SetWindowLongPtr(P::game->GetMainWindow(), GWL_WNDPROC, (LONG)P::WndProc);
		RawInput::Listen(P::game->GetMainWindow(), false);
	}

	U::Memory::RestoreMemoryBackups();
	Skins::Remove();
	Fixes::Remove();
	Items::Remove();
	Outfits::Remove();

	U::Memory::Unsplice(orgCBasePlayer_ViewPunch);
	U::Memory::Unsplice(orgWriteConfig);
	U::Memory::Unsplice(orgGetCursorPos);
	U::Memory::Unsplice(orgSetCursorPos);
	U::Memory::Unsplice(orgFireTargets);
	Chaos::Remove();
}

void ApplyCoreHooks()
{
	U::Memory::CreateMemoryBackup(P::Client, sizeof(*P::Client));

	U::Memory::WritePointer(&P::Client->pHudFrame, hkHUD_Frame_Init);

	Crash::Install();
	Fixes::Check("files", Fixes::InstallFiles());
	Fixes::InstallEngine();
	Fixes::InstallLimits();
	Fixes::Check("loading", Speed::InstallLoading(Fixes::Module(M::GetEngine())));
	Fixes::InstallClientEarly();
}

void ApplyHooks()
{
	BackupOriginalCode();
	Fixes::Check("crash report", Crash::InstallGame(Fixes::Module(M::GetEngine())));
	Fixes::Install();
	Fixes::InstallRainLimit();
	Items::Install();
	Outfits::Install();
	Fixes::Check("movement", Movement::Install());
	Fixes::Check("doors", Doors::Install());
	Fixes::Check("game options", GameOptions::Install());
	Fixes::Check("comfort", Comfort::Install());
	Fixes::Check("HUD size", HudSize::Install());
	Fixes::Check("save reminder", SaveHint::Install());
	Fixes::Check("god mode against kill moves", God::Install());
	Fixes::Check("locked doors", LockedDoors::Install());
	Fixes::Check("blood", Blood::Install());
	Fixes::Check("more blood", Blood::InstallDecals());
	Fixes::Check("inventory", Inventory::Install());
	Fixes::Check("weapon controls", Weapons::Install());
	Fixes::Check("enemy control", Npc::Install());
	Fixes::Check("bots", Bots::Install());
	Fixes::Check("monster skins", Skins::Install());
	Fixes::Check("world", World::Install());
	Fixes::Check("New Game+", NewGamePlus::Install(Fixes::Module(M::GetClient())));
	Fixes::Check("smooth monsters", SmoothMonsters::Install());
	Fixes::Check("hit feedback", Feel::Install());
	Pad::Install();
	Fixes::Check("statistics", Statistics::Install());
	Fixes::Check("statistics in the main menu", Statistics::InstallPage());
	Fixes::Check("main menu", MainMenu::Install());
	Fixes::Check("speed", Speed::Install());
	Fixes::Check("hidden warnings", Problems::Install(Fixes::Module(M::GetEngine())));
	Fixes::Check("stutter log", Stutter::Install(Fixes::Module(M::GetEngine())));
	Fixes::Check("speed in the background", InstallBackground(Fixes::Module(M::GetEngine())));
	Fixes::Check("picture", Picture::Install());
	Fixes::Check("screen", Camera::Install());
	Fixes::Check("camera", Fixes::Module(M::GetClient()).Hook(0xAF790, hkCalcNormalRefdef, &orgCalcNormalRefdef));
	Fixes::Check("wide view", Fixes::Module(M::GetClient()).Hook(0x84C30, hkSetFrustum, &orgSetFrustum));

	U::Memory::WritePointer(&P::Client->pHudFrame, hkHUD_Frame);
	U::Memory::WritePointer(&P::Client->pShutdown, hkShutdown);
	U::Memory::WritePointer(&P::Client->pHudRedrawFunc, hkHUD_Redraw);
	U::Memory::WritePointer(&P::Client->pCL_CreateMove, hkCL_CreateMove);
	U::Memory::WritePointer(&P::Client->pIN_MouseEvent, hkIN_MouseEvent);
	U::Memory::WritePointer(&P::Client->pDrawTransparentTriangles, hkDrawTransparentTriangles);
	U::Memory::WritePointer(&P::Client->pCalcRefdef, hkCalcRefdef);
	U::Memory::WritePointer(&P::Client->pHudUpdateClientDataFunc, hkUpdateClientData);
	U::Memory::WritePointer(&P::Client->pCL_IsThirdPerson, hkIsThirdPerson);
	U::Memory::WritePointer(&P::Client->pCreateEntities, hkCreateEntities);

	U::Memory::WritePointer(&P::EntityInterface->pfnRestore, hkRestoreEntity);
	U::Memory::WritePointer(&P::EntityInterface->pfnServerActivate, hkServerActivate);
	U::Memory::WritePointer(&P::EntityInterface->pfnSave, hkSave);
	U::Memory::WritePointer(&P::EntityInterface->pfnParmsChangeLevel, hkParmsChangeLevel);
	U::Memory::WritePointer(&P::EntityInterface->pfnServerDeactivate, hkServerDeactivate);
	U::Memory::WritePointer(&P::EntityInterface->pfnTouch, hkDispatchTouch);
	U::Memory::WritePointer(&P::EntityInterface->pfnStartFrame, hkStartFrame);
	U::Memory::WritePointer(&P::EntityInterface->pfnAddToFullPack, hkAddToFullPack);

	U::Memory::Splice(P::ViewPunch, hkCBasePlayer_ViewPunch, &orgCBasePlayer_ViewPunch, false);
	U::Memory::Splice(P::FireTargets, hkFireTargets, &orgFireTargets, false);
	U::Memory::Splice(P::WriteConfig, hkWriteConfig, &orgWriteConfig, false);

	U::Memory::WriteU8(P::NPrintfDelayFix1, 0xD8); // double -> float
	U::Memory::WritePointer(P::NPrintfDelayFix2, &C::nprintf_time->value);

	// Remove CBasePlayer::PostThink FL_GODMODE flag reset for 'god' cmd
	U::Memory::FillNops(P::UnlockGodmodeFunc, 6);

	// Remove CBasePlayer::PostThink MOVETYPE_NOCLIP reset for 'noclip' cmd
	U::Memory::FillNops(P::UnlockNoclipFunc, 10);

	// The engine holds 'fps_max' at 100 unless 'developer' is on: je -> jmp
	if (*P::FpsLimitJump == 0x74)
		U::Memory::WriteU8(P::FpsLimitJump, 0xEB);

	// What the engine reads as 'fps_max' in its frame limiter, see UpdateVSync
	{
		const Fixes::Module engine(M::GetEngine());
		Fixes::Check("frame limit", engine.Address(0x7EABF, 0x1BC8EC, &gFrameLimit));
	}

	U::Memory::WritePointer(P::MoveTimePtr, &gMoveTime);

	U::Ent::OpenDonatorWeapons();

	U::Memory::WritePointer(P::WorldPrecacheCall, hkWorldPrecache);

	// Raw Input

	P::WndProc = (WNDPROC)SetWindowLongPtr(P::game->GetMainWindow(), GWL_WNDPROC, (LONG)hkWndProc);
	U::Memory::SpliceAPI("USER32.dll", "GetCursorPos", hkGetCursorPos, &orgGetCursorPos, false);
	U::Memory::SpliceAPI("USER32.dll", "SetCursorPos", hkSetCursorPos, &orgSetCursorPos, false);
	RawInput::Listen(P::game->GetMainWindow(), true);
}