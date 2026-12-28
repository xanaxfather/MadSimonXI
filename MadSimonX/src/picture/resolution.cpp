#include "picture_internal.hpp"
#include "auto_quality.hpp"

#include "chaos/events.hpp"
#include "core/global.hpp"
#include "speed/speed.hpp"
#include "log/stutter_log.hpp"
#include "utils/gfx.hpp"

using namespace Picture;

//
// Draws the world with fewer pixels while the graphics card cannot keep up, into a corner of
// the screen. The last pass of the picture, that every pixel goes through anyway, makes it as big
// as the screen again. The HUD and the texts come after that, so they always stay sharp.
//

static bool gIsPart, gIsDone;
static float gPart = 1.0f;
static int gWhole[4];
static ULONGLONG gFullUntil;

static void(__cdecl *orgRenderView)();
static void(__cdecl *orgSetupGL)();

// The viewfinder of the camera takes a piece out of the middle of the screen
static decltype(&::glCopyTexImage2D) orgCopyPiece;
static void APIENTRY hkCopyPiece(GLenum target, GLint level, GLenum format, GLint x, GLint y, GLsizei w, GLsizei h, GLint border)
{
	if (gIsPart)
		gFullUntil = GetTickCount64() + 1000;
	orgCopyPiece(target, level, format, x, y, w, h, border);
}

static void WatchCopies()
{
	static bool has_looked;
	if (has_looked)
		return;
	has_looked = true;

	constexpr int SLOTS = 114;
	const auto table = Fixes::Module(M::GetClient()).At<void *>(0x1BE640);
	const auto wanted = reinterpret_cast<void *>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glCopyTexImage2D"));
	for (int i = 0; i < SLOTS && wanted; i++)
	{
		if (table[i] != wanted)
			continue;
		orgCopyPiece = reinterpret_cast<decltype(orgCopyPiece)>(wanted);
		table[i] = reinterpret_cast<void *>(&hkCopyPiece);
	}
}

static float WantedPart()
{
	const float part = Thrift::Part();
	if (part >= 1.0f || *P::cstate != ca_active || !U::Gfx::IsReady() || !HasGl())
		return 1.0f;

	WatchCopies();

	// The water of the game and the pictures of the chaos mode want the whole screen
	if (GetTickCount64() < gFullUntil || !CanEnlarge() || !HasOwnWater() || Chaos::Fx::IsBusy())
		return 1.0f;
	return part;
}

static void __cdecl hkRenderView()
{
	const Stutter::Span span(Stutter::WORLD);
	gIsPart = gIsDone = false;
	gPart = WantedPart();
	Speed::StartLookups();
	orgRenderView();
	Speed::EndLookups();

	if (!gIsPart)
	{
		gPart = 1.0f;
		return;
	}
	{ Cost cost("polish"); DrawPolish(); }
	gIsPart = false;
	gIsDone = true;
	gl.Viewport(gWhole[0], gWhole[1], gWhole[2], gWhole[3]);
}

// Once for each view: the world, and the left hand
static void __cdecl hkSetupGL()
{
	orgSetupGL();
	if (gPart >= 1.0f)
		return;

	gl.GetIntegerv(GL_VIEWPORT, gWhole);
	gIsPart = true;
	gl.Viewport(gWhole[0], gWhole[1], static_cast<int>(gWhole[2] * gPart + 0.5f), static_cast<int>(gWhole[3] * gPart + 0.5f));
}

bool Picture::IsPart()
{
	return gIsPart || gPart < 1.0f;
}

const int *Picture::WholeBox()
{
	return gWhole;
}

bool Picture::IsPolished()
{
	return std::exchange(gIsDone, false);
}

bool Picture::InstallResolution(const Fixes::Module &engine)
{
	const auto view = engine.At<BYTE>(0x10A512), setup = engine.At<BYTE>(0x69CF7);
	return view[0] == 0x55 && view[1] == 0x8B && view[2] == 0xEC && setup[0] == 0x55 && setup[1] == 0x8B && setup[2] == 0xEC
		&& engine.Hook(0x10A512, hkRenderView, &orgRenderView) && engine.Hook(0x69CF7, hkSetupGL, &orgSetupGL);
}
