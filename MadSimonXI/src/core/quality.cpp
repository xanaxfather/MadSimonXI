#include "quality.hpp"
#include "menu/main_menu.hpp"
#include "menu/menu.hpp"
#include "stats/statistics.hpp"
#include "common/settings.hpp"
#include "picture/picture.hpp"
#include "picture/auto_quality.hpp"
#include "speed/frame_graph.hpp"
#include "speed/frame_pacing.hpp"
#include "log/stutter_log.hpp"
#include "speed/speed.hpp"
#include "utils/gfx.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include <Windows.h>
#include <gl/GL.h>

#include "global.hpp"

#include "utils/app_utils.hpp"
#include "utils/mem_utils.hpp"

//
// The engine has no antialiasing, and its window already exists when this DLL is
// loaded, so the window cannot ask for any. Instead the game draws into a picture
// of our own, which is twice as wide and high and has several samples in every
// pixel. It is scaled down to the size of the window when the frame is finished
// and whenever the game wants to read what it has drawn so far.
//
// The game must not notice this, so everything that has a size in pixels goes
// through a hook here.
//

// Newer than the header that comes with Windows.
constexpr GLenum GL_FRAMEBUFFER_ = 0x8D40;
constexpr GLenum GL_READ_FRAMEBUFFER_ = 0x8CA8;
constexpr GLenum GL_DRAW_FRAMEBUFFER_ = 0x8CA9;
constexpr GLenum GL_RENDERBUFFER_ = 0x8D41;
constexpr GLenum GL_COLOR_ATTACHMENT0_ = 0x8CE0;
constexpr GLenum GL_DEPTH_STENCIL_ATTACHMENT_ = 0x821A;
constexpr GLenum GL_DEPTH24_STENCIL8_ = 0x88F0;
constexpr GLenum GL_FRAMEBUFFER_COMPLETE_ = 0x8CD5;
constexpr GLenum GL_MAX_SAMPLES_ = 0x8D57;
constexpr GLenum GL_MAX_RENDERBUFFER_SIZE_ = 0x84E8;
constexpr GLenum GL_TEXTURE_MAX_ANISOTROPY_ = 0x84FE;
constexpr GLenum GL_MAX_TEXTURE_MAX_ANISOTROPY_ = 0x84FF;
constexpr GLenum GL_TEXTURE_DEPTH_SIZE_ = 0x884A;

#define GL_HOOKS(X) \
	X(Viewport) X(Scissor) X(GetIntegerv) X(CopyTexImage2D) X(CopyTexSubImage2D) X(ReadPixels) \
	X(DrawBuffer) X(ReadBuffer) X(TexParameteri) X(TexParameterf) X(LineWidth) X(PointSize)

// What the hooks have replaced.
static struct
{
#define X(name) decltype(&::gl##name) name;
	GL_HOOKS(X)
#undef X
	BOOL(WINAPI *SwapBuffers)(HDC);
	BOOL(WINAPI *MakeCurrent)(HDC, HGLRC);
} org;

static struct
{
	decltype(&::wglGetCurrentContext) GetCurrentContext;
	decltype(&::wglGetCurrentDC) GetCurrentDC;
	decltype(&::wglGetProcAddress) GetProcAddress;
	decltype(&::glPushMatrix) PushMatrix;
	decltype(&::glPopMatrix) PopMatrix;
	decltype(&::glLoadIdentity) LoadIdentity;
	decltype(&::glOrtho) Ortho;
	decltype(&::glEnable) Enable;
	decltype(&::glDisable) Disable;
	decltype(&::glIsEnabled) IsEnabled;
	decltype(&::glPushAttrib) PushAttrib;
	decltype(&::glPopAttrib) PopAttrib;
	decltype(&::glScissor) Scissor;
	decltype(&::glColorMask) ColorMask;
	decltype(&::glClear) Clear;
	decltype(&::glGetError) GetError;
	decltype(&::glGetTexLevelParameteriv) GetTexLevelParameteriv;
	decltype(&::glGetFloatv) GetFloatv;
	decltype(&::glViewport) Viewport;
	decltype(&::glPushClientAttrib) PushClientAttrib;
	decltype(&::glPopClientAttrib) PopClientAttrib;
	decltype(&::glPixelStorei) PixelStorei;
	decltype(&::glReadBuffer) ReadBuffer;
	decltype(&::glGetIntegerv) GetIntegerv;
	decltype(&::glIsTexture) IsTexture;
	decltype(&::glGetTexParameteriv) GetTexParameteriv;

	void(APIENTRY *GenFramebuffers)(GLsizei, GLuint *);
	void(APIENTRY *DeleteFramebuffers)(GLsizei, const GLuint *);
	void(APIENTRY *BindFramebuffer)(GLenum, GLuint);
	GLenum(APIENTRY *CheckFramebufferStatus)(GLenum);
	void(APIENTRY *BlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
	void(APIENTRY *GenRenderbuffers)(GLsizei, GLuint *);
	void(APIENTRY *DeleteRenderbuffers)(GLsizei, const GLuint *);
	void(APIENTRY *BindRenderbuffer)(GLenum, GLuint);
	void(APIENTRY *RenderbufferStorageMultisample)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
	void(APIENTRY *FramebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint);
} gl;

struct Target_t
{
	GLuint fbo, color, depth;
};

static bool gIsOn; // Started with -maxquality
static bool gHasHooks;
static float gWantScale = 1.0f, gAnisotropy; // No anisotropy: as the game has it
static int gWantSamples;
static cvar_t *gScaleVar, *gSamplesVar, *gAnisotropyVar, *gBigTextures;

static HGLRC gContext; // The one of the window, null until there is a picture to draw into
static HDC gWindow;
static HGLRC gFailed; // Where it did not work, not to be tried on every frame
static int gWidth, gHeight, gSamples;
static float gFull = 1.0f; // What there is room for
static float gScale = 1.0f; // What is in use of it, less while the graphics card cannot keep up
static Target_t gScene; // Where the game draws
static Target_t gBig; // The same with one sample per pixel
static Target_t gSmall; // The same in the size of the window

static bool IsDrawingToUs()
{
	return gContext && gl.GetCurrentContext() == gContext && gl.GetCurrentDC() == gWindow;
}

// Pictures

static void DeleteTarget(Target_t &target)
{
	gl.DeleteFramebuffers(1, &target.fbo);
	gl.DeleteRenderbuffers(1, &target.color);
	gl.DeleteRenderbuffers(1, &target.depth);
	target = {};
}

static bool CreateTarget(Target_t &target, int w, int h, int samples)
{
	gl.GenFramebuffers(1, &target.fbo);
	gl.GenRenderbuffers(1, &target.color);
	gl.GenRenderbuffers(1, &target.depth);

	gl.BindRenderbuffer(GL_RENDERBUFFER_, target.color);
	gl.RenderbufferStorageMultisample(GL_RENDERBUFFER_, samples, GL_RGBA8, w, h);
	gl.BindRenderbuffer(GL_RENDERBUFFER_, target.depth);
	gl.RenderbufferStorageMultisample(GL_RENDERBUFFER_, samples, GL_DEPTH24_STENCIL8_, w, h);
	gl.BindRenderbuffer(GL_RENDERBUFFER_, 0);

	gl.BindFramebuffer(GL_FRAMEBUFFER_, target.fbo);
	gl.FramebufferRenderbuffer(GL_FRAMEBUFFER_, GL_COLOR_ATTACHMENT0_, GL_RENDERBUFFER_, target.color);
	gl.FramebufferRenderbuffer(GL_FRAMEBUFFER_, GL_DEPTH_STENCIL_ATTACHMENT_, GL_RENDERBUFFER_, target.depth);

	return gl.CheckFramebufferStatus(GL_FRAMEBUFFER_) == GL_FRAMEBUFFER_COMPLETE_;
}

static void DeleteTargets()
{
	DeleteTarget(gScene);
	DeleteTarget(gBig);
	DeleteTarget(gSmall);
}

// From the pixels of the window to the ones of the big picture
static int Big(int v)
{
	return static_cast<int>(lroundf(v * gScale));
}

static bool CreateTargets(int w, int h, float scale, int samples)
{
	while (gl.GetError() != GL_NO_ERROR)
		;

	const bool ok = CreateTarget(gScene, lroundf(w * scale), lroundf(h * scale), samples) && CreateTarget(gBig, lroundf(w * scale), lroundf(h * scale), 0) &&
		CreateTarget(gSmall, w, h, 0) && gl.GetError() == GL_NO_ERROR;

	if (!ok)
		DeleteTargets();

	return ok;
}

// Scales a part of what has been drawn down into gSmall.
static void Resolve(int x, int y, int w, int h, bool depth)
{
	const int x0 = std::clamp(x, 0, gWidth), y0 = std::clamp(y, 0, gHeight);
	const int x1 = std::clamp(x + w, 0, gWidth), y1 = std::clamp(y + h, 0, gHeight);
	const GLbitfield what = depth ? GL_DEPTH_BUFFER_BIT : GL_COLOR_BUFFER_BIT;

	if (x0 >= x1 || y0 >= y1)
		return;

	const bool has_scissor = gl.IsEnabled(GL_SCISSOR_TEST) != 0;
	if (has_scissor)
		gl.Disable(GL_SCISSOR_TEST);

	// Edge samples and another size need a step each. With one of them, one step is enough.
	gl.BindFramebuffer(GL_READ_FRAMEBUFFER_, gScene.fbo);
	if (gScale != 1.0f && gSamples)
	{
		gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER_, gBig.fbo);
		gl.BlitFramebuffer(Big(x0), Big(y0), Big(x1), Big(y1), Big(x0), Big(y0), Big(x1), Big(y1), what, GL_NEAREST);
		gl.BindFramebuffer(GL_READ_FRAMEBUFFER_, gBig.fbo);
	}

	gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER_, gSmall.fbo);
	gl.BlitFramebuffer(Big(x0), Big(y0), Big(x1), Big(y1), x0, y0, x1, y1, what, depth ? GL_NEAREST : GL_LINEAR);

	if (has_scissor)
		gl.Enable(GL_SCISSOR_TEST);
}

// Lets the game read from the small picture.
class Reading
{
public:
	Reading(int x, int y, int w, int h, bool depth)
	{
		Resolve(x, y, w, h, depth);
		gl.BindFramebuffer(GL_FRAMEBUFFER_, gSmall.fbo);
	}

	~Reading()
	{
		gl.BindFramebuffer(GL_FRAMEBUFFER_, gScene.fbo);
	}
};

static bool LoadExtensions()
{
	bool ok = true;
	auto load = [&](auto &func, const char *name)
		{
			func = reinterpret_cast<std::remove_reference_t<decltype(func)>>(gl.GetProcAddress(name));
			ok = ok && func;
		};

	load(gl.GenFramebuffers, "glGenFramebuffers");
	load(gl.DeleteFramebuffers, "glDeleteFramebuffers");
	load(gl.BindFramebuffer, "glBindFramebuffer");
	load(gl.CheckFramebufferStatus, "glCheckFramebufferStatus");
	load(gl.BlitFramebuffer, "glBlitFramebuffer");
	load(gl.GenRenderbuffers, "glGenRenderbuffers");
	load(gl.DeleteRenderbuffers, "glDeleteRenderbuffers");
	load(gl.BindRenderbuffer, "glBindRenderbuffer");
	load(gl.RenderbufferStorageMultisample, "glRenderbufferStorageMultisample");
	load(gl.FramebufferRenderbuffer, "glFramebufferRenderbuffer");
	return ok;
}

// Between two frames, with the window's own picture bound.
static void Start(HDC dc, int w, int h)
{
	const HGLRC context = gl.GetCurrentContext();
	if (!context || context == gFailed || w <= 0 || h <= 0)
		return;

	gFailed = context;

	if (!LoadExtensions())
		return;

	GLint max_samples = 0, max_size = 0;
	GLint viewport[4] = {}, scissor[4] = {};
	org.GetIntegerv(GL_MAX_SAMPLES_, &max_samples);
	org.GetIntegerv(GL_MAX_RENDERBUFFER_SIZE_, &max_size);
	org.GetIntegerv(GL_VIEWPORT, viewport);
	org.GetIntegerv(GL_SCISSOR_BOX, scissor);

	const int samples = std::clamp(gWantSamples, 0, static_cast<int>(max_samples));

	// With less of it if the graphics card has no room for that much.
	struct { float scale; int samples; } const tries[] = { { gWantScale, samples }, { gWantScale, 0 }, { 1.0f, samples }, { 1.0f, min(samples, 4) } };

	for (auto &&now : tries)
	{
		if (now.scale * max(w, h) > max_size || !CreateTargets(w, h, now.scale, now.samples))
			continue;

		gFailed = nullptr;
		gContext = context;
		gWindow = dc;
		gWidth = w;
		gHeight = h;
		gScale = gFull = now.scale;
		gSamples = now.samples;

		gl.BindFramebuffer(GL_FRAMEBUFFER_, gScene.fbo);
		org.Viewport(Big(viewport[0]), Big(viewport[1]), Big(viewport[2]), Big(viewport[3]));
		org.Scissor(Big(scissor[0]), Big(scissor[1]), Big(scissor[2]), Big(scissor[3]));
		return;
	}

	gl.BindFramebuffer(GL_FRAMEBUFFER_, 0);
}

static void Stop()
{
	GLint viewport[4] = {}, scissor[4] = {};
	org.GetIntegerv(GL_VIEWPORT, viewport);
	org.GetIntegerv(GL_SCISSOR_BOX, scissor);

	gl.BindFramebuffer(GL_FRAMEBUFFER_, 0);
	DeleteTargets();

	const auto window = [](GLint v) { return static_cast<GLint>(lroundf(v / gScale)); };
	org.Viewport(window(viewport[0]), window(viewport[1]), window(viewport[2]), window(viewport[3]));
	org.Scissor(window(scissor[0]), window(scissor[1]), window(scissor[2]), window(scissor[3]));
	gContext = nullptr;
	gScale = gFull = 1.0f;
}

// The rest of a frame has the size of its start, so only between two of them
static void ChangeScale(float scale)
{
	if (scale == gScale)
		return;

	GLint viewport[4] = {}, scissor[4] = {};
	org.GetIntegerv(GL_VIEWPORT, viewport);
	org.GetIntegerv(GL_SCISSOR_BOX, scissor);
	const float before = std::exchange(gScale, scale);
	const auto change = [&](GLint v) { return Big(static_cast<int>(lroundf(v / before))); };
	org.Viewport(change(viewport[0]), change(viewport[1]), change(viewport[2]), change(viewport[3]));
	org.Scissor(change(scissor[0]), change(scissor[1]), change(scissor[2]), change(scissor[3]));
}

// Every texture again, as they only got it while loading.
static void SharpenAll();

// The options can change at any time. True if the pictures have to be made again.
static bool ReadOptions()
{
	if (!gScaleVar)
		return false;

	if (const float wanted = gAnisotropyVar->value < 1.0f ? 0.0f : min(gAnisotropyVar->value, 16.0f); wanted != gAnisotropy)
	{
		gAnisotropy = wanted;
		SharpenAll();
	}

	// Steps of an eighth
	const float scale = std::clamp(roundf(gScaleVar->value * 8.0f) / 8.0f, 1.0f, 2.0f);
	const int samples = std::clamp(static_cast<int>(gSamplesVar->value), 0, 16);
	if (scale == gWantScale && samples == gWantSamples)
		return false;

	gWantScale = scale;
	gWantSamples = samples;
	gFailed = nullptr;
	return true;
}

static bool IsWanted()
{
	return gWantScale > 1.0f || gWantSamples > 0;
}

// Steam's overlay saves the OpenGL rows upside down. Let Steam handle the
// shortcut and library, but supply the finished frame in top-down RGB.
namespace
{
	// The first four methods of Cry of Fear's ISteamScreenshots001.
	struct Screenshots
	{
		virtual unsigned WriteScreenshot(void *, unsigned, int, int) = 0;
		virtual unsigned AddScreenshotToLibrary(const char *, const char *, int, int) = 0;
		virtual void TriggerScreenshot() = 0;
		virtual void HookScreenshots(bool) = 0;
	};

	// CCallbackBase layout, for the empty ScreenshotRequested_t event.
	struct Request
	{
		virtual void Run(void *) { pending = true; }
		virtual void Run(void *, bool, unsigned long long) { pending = true; }
		virtual int GetCallbackSizeBytes() { return 1; }
		unsigned char flags = 0;
		int id = 2302;
		bool pending = false;
	};

	Request gRequest;
	Screenshots *gScreenshots;
	void (__cdecl *gUnregister)(Request *);
	void (__cdecl *gCallbacks)();

	void InitScreenshots()
	{
		// The engine consumes its own steam_api_c.dll events in CSteam3Client.
		// Use the separate client session so we don't steal overlay or server events.
		const auto steam = GetModuleHandleA("steam_api.dll");
		if (!steam || !org.SwapBuffers || !org.ReadPixels || gScreenshots)
			return;

		const auto screenshots = reinterpret_cast<Screenshots *(__cdecl *)()>(GetProcAddress(steam, "SteamScreenshots"));
		const auto listen = reinterpret_cast<void (__cdecl *)(Request *, int)>(GetProcAddress(steam, "SteamAPI_RegisterCallback"));
		gUnregister = reinterpret_cast<decltype(gUnregister)>(GetProcAddress(steam, "SteamAPI_UnregisterCallback"));
		gCallbacks = reinterpret_cast<decltype(gCallbacks)>(GetProcAddress(steam, "SteamAPI_RunCallbacks"));
		if (!screenshots || !listen || !gUnregister || !gCallbacks || !(gScreenshots = screenshots()))
			return;

		listen(&gRequest, gRequest.id);
		gScreenshots->HookScreenshots(true);
	}

	void CaptureScreenshot(HDC dc)
	{
		if (!gScreenshots || !gRequest.pending || WindowFromDC(dc) != P::game->GetMainWindow() || gl.GetCurrentDC() != dc)
			return;
		RECT rect = {};
		if (!GetClientRect(P::game->GetMainWindow(), &rect) || rect.right <= 0 || rect.bottom <= 0)
			return;

		gRequest.pending = false;
		const int w = rect.right, h = rect.bottom;
		if (w > INT_MAX / 3 / h)
			return;
		const size_t stride = w * 3;
		auto pixels = std::unique_ptr<BYTE[]>(new (std::nothrow) BYTE[stride * h]{});
		if (!pixels)
			return;

		// The engine's snapshot command still needs bottom-up rows and its own padding.
		GLint buffer;
		gl.GetIntegerv(GL_READ_BUFFER, &buffer);
		const auto read_buffer = org.ReadBuffer ? org.ReadBuffer : gl.ReadBuffer;
		read_buffer(GL_BACK);
		gl.PushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
		gl.PixelStorei(GL_PACK_ALIGNMENT, 1);
		gl.PixelStorei(GL_PACK_ROW_LENGTH, 0);
		gl.PixelStorei(GL_PACK_SKIP_ROWS, 0);
		gl.PixelStorei(GL_PACK_SKIP_PIXELS, 0);
		org.ReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels.get());
		gl.PopClientAttrib();
		read_buffer(buffer);

		for (int y = 0; y < h / 2; y++)
		{
			auto row = pixels.get() + stride * y;
			std::swap_ranges(row, row + stride, pixels.get() + stride * (h - 1 - y));
		}
		gScreenshots->WriteScreenshot(pixels.get(), stride * h, w, h);
	}
}

void Quality::SteamFrame()
{
	// Retail initializes Steam but doesn't dispatch its client callbacks.
	if (gScreenshots)
		gCallbacks();
}

void Quality::Shutdown()
{
	if (gScreenshots)
	{
		// The Steam session owns the hook. Its interface may already be gone
		// when HUD_Shutdown runs, so only unregister our local callback.
		gUnregister(&gRequest);
		gScreenshots = nullptr;
		gRequest.pending = false;
	}
}

// Hooks

// VGUI paints the main menu and the original Unlockables panel over the HUD. Composite the
// companion controls after VGUI, before the final supersampling resolve.
static void FinishUnlocks()
{
	MainMenu::Frame();
	if (!U::Gfx::IsReady() || (!Menu::UnlockScreen() && !Statistics::IsPageHere() && !Menu::IsOverMainMenu()) || !gl.GetCurrentContext()) return;
	auto &draw = U::Gfx::gl;
	U::Gfx::Begin();
	gl.Disable(GL_SCISSOR_TEST);
	draw.MatrixMode(GL_PROJECTION);
	gl.PushMatrix();
	gl.LoadIdentity();
	gl.Ortho(0, U::Gfx::Width()*U::Gfx::Scale(), U::Gfx::Height*U::Gfx::Scale(), 0, -1, 1);
	draw.MatrixMode(GL_MODELVIEW);
	gl.PushMatrix();
	gl.LoadIdentity();
	Menu::DrawUnlocks();
	Statistics::DrawPage();
	if (Menu::IsOverMainMenu())
		Menu::Draw();
	gl.PopMatrix();
	draw.MatrixMode(GL_PROJECTION);
	gl.PopMatrix();
	U::Gfx::End();
}

// One pixel in the corner, that the game draws over
void Quality::TouchWindow()
{
	if (!gl.Clear)
		return;
	const bool is_ours = IsDrawingToUs();
	if (is_ours)
		gl.BindFramebuffer(GL_FRAMEBUFFER_, 0);
	gl.PushAttrib(GL_SCISSOR_BIT | GL_COLOR_BUFFER_BIT);
	gl.Enable(GL_SCISSOR_TEST);
	gl.Scissor(0, 0, 1, 1);
	gl.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	gl.Clear(GL_COLOR_BUFFER_BIT);
	gl.PopAttrib();
	if (is_ours)
		gl.BindFramebuffer(GL_FRAMEBUFFER_, gScene.fbo);
}

// The picture is on its way, so the next one begins.
static void StartFrame(bool is_game)
{
	{ const Stutter::Span span(Stutter::PACE); Pace::AfterSwap(is_game); }
	Stutter::EndFrame(is_game);
	Graph::AddFrame();
	Thrift::Update(is_game);
	Picture::StartFrame(is_game);
}

static BOOL Swap(HDC dc)
{
	const Stutter::Span span(Stutter::SCREEN);
	return org.SwapBuffers(dc);
}

static BOOL WINAPI hkSwapBuffers(HDC dc)
{
	Speed::CloseStartScreen();
	FinishUnlocks();
	RECT rc = {};
	const HWND window = WindowFromDC(dc);
	if (window)
		GetClientRect(window, &rc);
	const bool is_game = window && P::game && P::cstate && window == P::game->GetMainWindow() && gl.GetCurrentContext() && *P::cstate == ca_active;
	const bool is_new = ReadOptions();

	if (IsDrawingToUs())
	{
		Resolve(0, 0, gWidth, gHeight, false);

		const bool has_scissor = gl.IsEnabled(GL_SCISSOR_TEST) != 0;
		if (has_scissor)
			gl.Disable(GL_SCISSOR_TEST);

		gl.BindFramebuffer(GL_READ_FRAMEBUFFER_, gSmall.fbo);
		gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER_, 0);
		gl.BlitFramebuffer(0, 0, gWidth, gHeight, 0, 0, gWidth, gHeight, GL_COLOR_BUFFER_BIT, GL_NEAREST);
		Picture::EndFrame();

		if (has_scissor)
			gl.Enable(GL_SCISSOR_TEST);

		// The Steam overlay draws now, straight into the window.
		gl.BindFramebuffer(GL_FRAMEBUFFER_, 0);
		CaptureScreenshot(dc);

		const BOOL ok = Swap(dc);

		// Zero while the window is minimized.
		if (rc.right > 0 && rc.bottom > 0 && (is_new || rc.right != gWidth || rc.bottom != gHeight))
		{
			Stop();
			if (IsWanted())
				Start(dc, rc.right, rc.bottom);
		}
		else
		{
			gl.BindFramebuffer(GL_FRAMEBUFFER_, gScene.fbo);

			// In steps of an eighth, and not all the time
			static ULONGLONG next;
			const float scale = gFull - ceilf((gFull - 1.0f) * Thrift::Saving() * 8.0f - 0.01f) / 8.0f;
			if (const auto now = GetTickCount64(); scale != gScale && (now >= next || scale < gScale))
			{
				next = now + 1000;
				ChangeScale(max(scale, 1.0f));
			}
		}

		StartFrame(is_game);
		return ok;
	}

	Picture::EndFrame();
	CaptureScreenshot(dc);
	const BOOL ok = Swap(dc);

	// Also if the game has made a new window: the old pictures went with the old one.
	if (gHasHooks && IsWanted() && gl.GetCurrentContext() && gl.GetCurrentContext() != gContext && gl.GetCurrentDC() == dc)
	{
		gContext = nullptr;
		gScale = gFull = 1.0f;
		Start(dc, rc.right, rc.bottom);
	}

	StartFrame(is_game);
	return ok;
}

static BOOL WINAPI hkMakeCurrent(HDC dc, HGLRC context)
{
	const BOOL ok = org.MakeCurrent(dc, context);

	// The game can also draw into a hidden picture with the same context.
	if (ok && gContext && context == gContext)
		gl.BindFramebuffer(GL_FRAMEBUFFER_, dc == gWindow ? gScene.fbo : 0);

	return ok;
}

static void APIENTRY hkViewport(GLint x, GLint y, GLsizei w, GLsizei h)
{
	if (gContext && IsDrawingToUs())
		org.Viewport(Big(x), Big(y), Big(w), Big(h));
	else
		org.Viewport(x, y, w, h);
}

static void APIENTRY hkScissor(GLint x, GLint y, GLsizei w, GLsizei h)
{
	if (gContext && IsDrawingToUs())
		org.Scissor(Big(x), Big(y), Big(w), Big(h));
	else
		org.Scissor(x, y, w, h);
}

static void APIENTRY hkGetIntegerv(GLenum name, GLint *out)
{
	org.GetIntegerv(name, out);

	if ((name == GL_VIEWPORT || name == GL_SCISSOR_BOX) && gScale > 1.0f && IsDrawingToUs())
	{
		for (int i = 0; i < 4; i++)
			out[i] = static_cast<GLint>(lroundf(out[i] / gScale));
	}
}

static void APIENTRY hkLineWidth(GLfloat width)
{
	org.LineWidth(IsDrawingToUs() ? width * gScale : width);
}

static void APIENTRY hkPointSize(GLfloat size)
{
	org.PointSize(IsDrawingToUs() ? size * gScale : size);
}

// Our picture has no front and no back. It is always both.
static void APIENTRY hkDrawBuffer(GLenum mode)
{
	if (!IsDrawingToUs())
		org.DrawBuffer(mode);
	else
		org.DrawBuffer(mode == GL_NONE ? GL_NONE : GL_COLOR_ATTACHMENT0_);
}

static void APIENTRY hkReadBuffer(GLenum mode)
{
	if (!IsDrawingToUs())
		org.ReadBuffer(mode);
}

static void APIENTRY hkCopyTexImage2D(GLenum target, GLint level, GLenum format, GLint x, GLint y, GLsizei w, GLsizei h, GLint border)
{
	if (!IsDrawingToUs())
		return org.CopyTexImage2D(target, level, format, x, y, w, h, border);

	const bool depth = format == GL_DEPTH_COMPONENT || (format >= 0x81A5 && format <= 0x81A7);
	Reading reading(x, y, w, h, depth);
	org.CopyTexImage2D(target, level, format, x, y, w, h, border);
}

static void APIENTRY hkCopyTexSubImage2D(GLenum target, GLint level, GLint to_x, GLint to_y, GLint x, GLint y, GLsizei w, GLsizei h)
{
	if (!IsDrawingToUs())
		return org.CopyTexSubImage2D(target, level, to_x, to_y, x, y, w, h);

	GLint depth = 0;
	gl.GetTexLevelParameteriv(target, level, GL_TEXTURE_DEPTH_SIZE_, &depth);

	Reading reading(x, y, w, h, depth > 0);
	org.CopyTexSubImage2D(target, level, to_x, to_y, x, y, w, h);
}

static void APIENTRY hkReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, void *out)
{
	if (x == 0 && y == 0 && w >= 640 && h >= 480 && (format == GL_RGB || format == GL_RGBA))
		FinishUnlocks();
	if (!IsDrawingToUs())
		return org.ReadPixels(x, y, w, h, format, type, out);

	Reading reading(x, y, w, h, format == GL_DEPTH_COMPONENT);
	org.ReadPixels(x, y, w, h, format, type, out);
}

// Textures with smaller versions of themselves are the ones that get blurred when
// seen from the side.
static void Sharpen(GLenum target, GLenum name, int value)
{
	if (name != GL_TEXTURE_MIN_FILTER || value < GL_NEAREST_MIPMAP_NEAREST || value > GL_LINEAR_MIPMAP_LINEAR || gAnisotropy < 1.0f)
		return;

	static float max_value = 0.0f;
	if (max_value == 0.0f)
		gl.GetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_, &max_value);

	if (max_value > 1.0f)
		org.TexParameterf(target, GL_TEXTURE_MAX_ANISOTROPY_, min(gAnisotropy, max_value));
}

static void SharpenAll()
{
	if (gAnisotropy < 1.0f || !gHasHooks || !gl.GetCurrentContext())
		return;

	const auto &draw = U::Gfx::gl;
	if (!draw.BindTexture)
		return;

	GLint before = 0;
	gl.GetIntegerv(GL_TEXTURE_BINDING_2D, &before);
	while (gl.GetError() != GL_NO_ERROR)
		;

	// The engine counts its names up from 1.
	for (GLuint name = 1; name < 16384; name++)
	{
		if (!gl.IsTexture(name))
			continue;
		draw.BindTexture(GL_TEXTURE_2D, name);
		if (gl.GetError() != GL_NO_ERROR) // Another kind of texture
			continue;
		GLint filter = 0;
		gl.GetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &filter);
		Sharpen(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
	}
	draw.BindTexture(GL_TEXTURE_2D, before);
}

static void APIENTRY hkTexParameteri(GLenum target, GLenum name, GLint value)
{
	org.TexParameteri(target, name, value);
	Sharpen(target, name, value);
}

static void APIENTRY hkTexParameterf(GLenum target, GLenum name, GLfloat value)
{
	if (name == GL_TEXTURE_MAX_ANISOTROPY_ && gAnisotropy >= 1.0f)
		value = gAnisotropy;
	org.TexParameterf(target, name, value);
	Sharpen(target, name, static_cast<int>(value));
}

// Textures

//
// The engine shrinks textures to 512 pixels, and one with more than 512x1024 ends
// the game with "GL_LoadTexture: too big", because they all go through a buffer of
// that size. With a bigger buffer the biggest ones in the game (1024x1024) fit.
// The functions around it can take 1024 pixels at most.
//
constexpr int MaxTexture = 1024;

static bool MakeRoomForTextures()
{
	static constexpr size_t c_pushes[] = { 0x601D7, 0x601F4, 0x60217, 0x60250, 0x602A2, 0x60302 };
	constexpr size_t Check = 0x600D2; // cmp ecx, 80000h
	constexpr size_t Buffer = 0x37B428;

	auto base = reinterpret_cast<BYTE *>(GetModuleHandleA("hw.dll"));
	if (!base)
		return false;

	const auto old_buffer = reinterpret_cast<DWORD>(base + Buffer);

	if (base[Check] != 0x81 || base[Check + 1] != 0xF9 || *reinterpret_cast<DWORD *>(base + Check + 2) != 0x80000)
		return false;

	for (auto offset : c_pushes)
	{
		if (base[offset] != 0x68 || *reinterpret_cast<DWORD *>(base + offset + 1) != old_buffer)
			return false;
	}

	auto buffer = VirtualAlloc(nullptr, MaxTexture * MaxTexture * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
	if (!buffer)
		return false;

	for (auto offset : c_pushes)
		U::Memory::WritePointer(base + offset + 1, buffer);

	U::Memory::WriteU32(base + Check + 2, MaxTexture * MaxTexture);
	return true;
}

// Settings

struct Var_t
{
	const char *name;
	const char *value;
	cvar_t *var;
	std::string old;
	bool is_ours;
};

static bool gHasRoom;
static std::vector<Var_t> gVars =
{
	{ "gl_max_size", "1024" },
	{ "gl_round_down", "0" }, // Never shrinks one to fit
	{ "gl_picmip", "0" },
	{ "gl_playermip", "0" },
	{ "gl_renderer", "1" },
	{ "gl_modelrenderer", "1" },
	{ "gl_noshaders", "0" },
	{ "gl_nocombs", "0" },
	{ "gl_bump", "1" },
	{ "gl_specular", "1" },
	{ "gl_highspecular", "1" },
	{ "gl_detailtex", "1" },
	{ "gl_dynlight", "1" },
	{ "gl_glows", "1" },
	{ "gl_posteffects", "1" },
	{ "cg_water", "1" },
	{ "cl_ripples", "1" },
	{ "r_weather", "2" },
	{ "cl_cheapweaponsmoke", "0" },
	{ "cl_smokeparticlelimit", "20" },
	{ "cl_lowflashlight", "0" },
	{ "cl_propdistance", "0" }, // Things in the distance do not fade out
	{ "r_decals", "4096" },
	{ "mp_decals", "4096" },
};

static void SetVars()
{
	for (auto &&v : gVars)
	{
		if (!gHasRoom && !strcmp(v.name, "gl_max_size"))
			continue;

		v.var = G::Engine.pfnGetCvarPointer(v.name);
		if (!v.var || v.var->value == strtof(v.value, nullptr))
			continue;

		v.old = v.var->string;
		v.is_ours = true;
		G::Engine.Cvar_Set(const_cast<char *>(v.name), const_cast<char *>(v.value));
	}

	G::Engine.pfnClientCmd("gl_texturemode GL_LINEAR_MIPMAP_LINEAR\n");

	// Our own effects. Motion blur and depth of field are a matter of taste.
	Settings::Lend("smn_ambient_occlusion", 300.0f);
	for (auto name : { "smn_better_light", "smn_better_flashlight", "smn_flashlight_shadows", "smn_lamp_shadows", "smn_better_water", "smn_soft_smoke", "smn_smooth_monsters", "smn_antialiasing", "smn_bloom", "smn_contrast", "smn_light_shafts", "smn_better_fog", "smn_better_fire", "smn_smooth_gradients", "smn_wet_surfaces", "smn_better_rain", "smn_rain_drops", "smn_eyes", "smn_shiny_materials" })
		Settings::Lend(name, 1.0f);
}

void Quality::PutVarsBack(bool before)
{
	for (auto &&v : gVars)
	{
		if (!v.is_ours)
			continue;

		// Changed in the menu since then, so the player wants it that way.
		if (before && v.var->value != strtof(v.value, nullptr))
		{
			v.is_ours = false;
			continue;
		}

		G::Engine.Cvar_Set(const_cast<char *>(v.name), const_cast<char *>(before ? v.old.c_str() : v.value));
	}
}

// Interface

static int ReadNumber(const char *param, int value, int low, int high)
{
	auto at = strstr(GetCommandLineA(), param);
	return at ? std::clamp(atoi(at + strlen(param)), low, high) : value;
}

void Quality::Init()
{
	const bool quality = U::App::HasCommandLineParam("-maxquality");

	// The game has an opengl32.dll of its own, next to its exe.
	char path[MAX_PATH] = {};
	GetModuleFileNameA(nullptr, path, sizeof(path) - 1);

	auto lib = GetModuleHandleA((std::string(path).substr(0, std::string(path).find_last_of('\\') + 1) + "opengl32.dll").c_str());
	if (!lib)
		lib = GetModuleHandleA("opengl32.dll");
	if (!lib)
		return;

	if (quality)
	{
		gWantScale = static_cast<float>(ReadNumber("-supersample ", 2, 1, 2));
		gWantSamples = ReadNumber("-samples ", 4, 0, 16);
		gAnisotropy = static_cast<float>(ReadNumber("-anisotropy ", 16, 1, 16));
	}

	bool ok = true;
	auto load = [&](auto &func, const char *name)
		{
			func = reinterpret_cast<std::remove_reference_t<decltype(func)>>(GetProcAddress(lib, name));
			ok = ok && func;
		};

	load(gl.GetCurrentContext, "wglGetCurrentContext");
	load(gl.GetCurrentDC, "wglGetCurrentDC");
	load(gl.GetProcAddress, "wglGetProcAddress");
	load(gl.PushMatrix, "glPushMatrix");
	load(gl.PopMatrix, "glPopMatrix");
	load(gl.LoadIdentity, "glLoadIdentity");
	load(gl.Ortho, "glOrtho");
	load(gl.Enable, "glEnable");
	load(gl.PushAttrib, "glPushAttrib");
	load(gl.PopAttrib, "glPopAttrib");
	load(gl.Scissor, "glScissor");
	load(gl.ColorMask, "glColorMask");
	load(gl.Clear, "glClear");
	load(gl.Disable, "glDisable");
	load(gl.IsEnabled, "glIsEnabled");
	load(gl.GetError, "glGetError");
	load(gl.GetTexLevelParameteriv, "glGetTexLevelParameteriv");
	load(gl.GetFloatv, "glGetFloatv");
	load(gl.Viewport, "glViewport");
	load(gl.PushClientAttrib, "glPushClientAttrib");
	load(gl.PopClientAttrib, "glPopClientAttrib");
	load(gl.PixelStorei, "glPixelStorei");
	load(gl.ReadBuffer, "glReadBuffer");
	load(gl.GetIntegerv, "glGetIntegerv");
	load(gl.IsTexture, "glIsTexture");
	load(gl.GetTexParameteriv, "glGetTexParameteriv");
	if (!ok)
		return;

	auto hook = [&](const char *name, auto *to, auto &from)
		{
			auto at = reinterpret_cast<void *>(GetProcAddress(lib, name));
			ok = ok && at && U::Memory::Splice(at, reinterpret_cast<void *>(to), &from, false);
		};

	// The options can turn supersampling on at any time. Until then they only pass everything on.
#define X(name) hook("gl" #name, hk##name, org.name);
	GL_HOOKS(X)
#undef X
	hook("wglMakeCurrent", hkMakeCurrent, org.MakeCurrent);

	// The last one, because nothing starts without it.
	gHasHooks = ok;
	hook("wglSwapBuffers", hkSwapBuffers, org.SwapBuffers);

	gHasRoom = MakeRoomForTextures();
	gIsOn = quality && gHasHooks;
}

bool Quality::IsOn()
{
	return gIsOn;
}

// Offscreen textures have their own size, independent of supersampling.
void Quality::TextureViewport(int width, int height)
{
	(org.Viewport ? org.Viewport : gl.Viewport)(0, 0, width, height);
}

void Quality::Register()
{
	gScaleVar = Settings::Register("smn_supersample", "1");
	gSamplesVar = Settings::Register("smn_samples", "0");
	gAnisotropyVar = Settings::Register("smn_anisotropy", "0");
	gBigTextures = Settings::Register("smn_big_textures", "0");
	if (!gIsOn)
		return;

	// What the start options ask for, until the game closes
	Settings::Borrow("smn_supersample", gWantScale);
	Settings::Borrow("smn_samples", static_cast<float>(gWantSamples));
	Settings::Borrow("smn_anisotropy", gAnisotropy);
}

float Quality::Scale()
{
	return IsDrawingToUs() ? gScale : 1.0f;
}

// The engine shrinks textures while a map loads, and does not remember this one.
void Quality::Update()
{
	static cvar_t *size = G::Engine.pfnGetCvarPointer("gl_max_size");
	static std::string before;
	if (gIsOn || !gHasRoom || !size)
		return;

	if (gBigTextures->value > 0.0f && size->value < MaxTexture)
	{
		before = size->string;
		G::Engine.Cvar_SetValue("gl_max_size", static_cast<float>(MaxTexture));
	}
	else if (gBigTextures->value <= 0.0f && !before.empty())
	{
		G::Engine.Cvar_Set(const_cast<char *>("gl_max_size"), before.data());
		before.clear();
	}
}

void Quality::OnGameLoaded()
{
	InitScreenshots();
	if (!gIsOn)
		return;

	SetVars();

	// A window as big as the screen needs no frame.
	const HWND window = P::game->GetMainWindow();
	const LONG style = GetWindowLongA(window, GWL_STYLE);

	MONITORINFO info = { sizeof(info) };
	RECT rc = {};

	if ((style & WS_CAPTION) && GetMonitorInfoA(MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY), &info) && GetClientRect(window, &rc))
	{
		const RECT &all = info.rcMonitor;
		const int w = all.right - all.left, h = all.bottom - all.top;

		if (ReadNumber("-w ", 0, 0, 32768) == w && ReadNumber("-h ", 0, 0, 32768) == h)
		{
			SetWindowLongA(window, GWL_STYLE, (style & ~(WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX)) | WS_POPUP);
			SetWindowPos(window, nullptr, all.left, all.top, w, h, SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOACTIVATE);
		}
	}

	if (gContext)
		G::Engine.Con_Printf("Max quality: %dx%d drawn at %dx%d with %d samples, textures up to %d.\n", gWidth, gHeight, Big(gWidth),
			Big(gHeight), max(gSamples, 1), gHasRoom ? MaxTexture : 512);
	else
		G::Engine.Con_Printf("Max quality: no antialiasing on this graphics card.\n");
}
