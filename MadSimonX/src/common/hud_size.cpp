#include "hud_size.hpp"

#include <algorithm>
#include <cstring>

#include "chaos/chaos.hpp"
#include "comfort.hpp"
#include "core/global.hpp"
#include "fixes/patch.hpp"
#include "settings.hpp"
#include "utils/gfx.hpp"
#include "utils/rendering.hpp"

using Fixes::Member;

static cvar_t *gSize;
static BYTE *gClient;

static decltype(&::glTranslatef) pfnTranslate;
static decltype(&::glScalef) pfnScale;

void HudSize::Register()
{
	gSize = Settings::Register("smn_hud_size", "1");
}

static float Size()
{
	const float size = gSize->value > 0.0f ? gSize->value : U::Draw::ScreenHeight() / 1080.0f;
	return std::clamp(size, 1.0f, 4.0f);
}

static bool IsOriginal(float size)
{
	return size < 1.001f;
}

// The projection, larger around a point of the screen
static void Grow(float size, float x, float y)
{
	U::Gfx::gl.MatrixMode(GL_PROJECTION);
	pfnTranslate(x, y, 0.0f);
	pfnScale(size, size, 1.0f);
	pfnTranslate(-x, -y, 0.0f);
	U::Gfx::gl.MatrixMode(GL_MODELVIEW);
}

// Bars, hints, messages and timers are panels in one large panel. Each one grows from the
// edge or the middle of the screen where it is, so it stays there.

template <typename T, typename... Args>
static T Virtual(void *object, int index, Args... args)
{
	return reinterpret_cast<T(__thiscall *)(void *, Args...)>((*static_cast<void ***>(object))[index])(object, args...);
}

static float Anchor(int pos, int size, int full)
{
	if (pos <= 2 && pos + size >= full - 2)
		return full * 0.5f;
	if (pos + size >= full - 2 && pos < full / 3)
		return 0.0f;

	const float middle = pos + size * 0.5f;
	return middle < full / 3.0f ? 0.0f : middle > full * 2 / 3.0f ? static_cast<float>(full) : full * 0.5f;
}

static void(__fastcall *orgStartPanel)(void *, int, void *, bool);

static void __fastcall hkStartPanel(void *surface, int, void *panel, bool has_insets)
{
	constexpr int GET_POS = 1, GET_BOUNDS = 5, GET_PARENT = 8;
	constexpr uintptr_t HUD = 0x142C, BAR_TOP = 0x378, BAR_BOTTOM = 0x37C;

	orgStartPanel(surface, 0, panel, has_insets);

	const float size = Size();
	void *viewport = *reinterpret_cast<void **>(gClient + 0x1B2600);

	// The health of a boss still stood on the black screen of a fake crash.
	if (viewport && panel && Chaos::HidesHud() && !Comfort::IsScreenOpen())
	{
		for (void *part = panel; part; part = Virtual<void *>(part, GET_PARENT))
			if (part == viewport)
				return pfnTranslate(100000.0f, 0.0f, 0.0f);
	}

	if (IsOriginal(size) || !panel || !viewport)
		return;

	void *hud = Member<void *>(viewport, HUD);
	if (!hud)
		return;

	void *part = panel;
	for (void *parent; part != hud; part = parent)
	{
		parent = Virtual<void *>(part, GET_PARENT);
		if (!parent)
			return;
		if (parent == hud)
			break;
	}

	// The black bars of cutscenes keep their size.
	if (part == hud || part == Member<void *>(hud, BAR_TOP) || part == Member<void *>(hud, BAR_BOTTOM))
		return;

	int left = 0, top = 0, x = 0, y = 0, w = 0, h = 0;
	Virtual<void>(hud, GET_POS, &left, &top);
	Virtual<void>(part, GET_BOUNDS, &x, &y, &w, &h);
	x += left;
	y += top;

	// Neither does anything that covers the whole screen.
	const int width = U::Draw::ScreenWidth(), height = U::Draw::ScreenHeight();
	if (w < width * 9 / 10 || h < height * 9 / 10)
		Grow(size, Anchor(x, w, width), Anchor(y, h, height));
}

// The magazines and the list of weapons are sprites.

using DrawSprite_t = void(__cdecl *)(int, int, int, const wrect_t *);

static float gSpriteSize;
static DrawSprite_t orgSprites[3];

template <int N>
static void __cdecl DrawSprite(int frame, int x, int y, const wrect_t *part)
{
	const int width = U::Draw::ScreenWidth(), height = U::Draw::ScreenHeight();
	const float ax = x > width / 2 ? static_cast<float>(width) : 0.0f, ay = y > height / 2 ? static_cast<float>(height) : 0.0f;

	Grow(gSpriteSize, ax, ay);
	orgSprites[N](frame, x, y, part);
	Grow(1.0f / gSpriteSize, ax, ay);
}

static int(__fastcall *orgDrawAmmo)(void *, int, float);

static int __fastcall hkDrawAmmo(void *ammo, int, float time)
{
	gSpriteSize = Size();
	if (IsOriginal(gSpriteSize))
		return orgDrawAmmo(ammo, 0, time);

	static constexpr DrawSprite_t c_draw[] = { DrawSprite<0>, DrawSprite<1>, DrawSprite<2> };

	// pfnSPR_Draw, pfnSPR_DrawHoles and pfnSPR_DrawAdditive in the game's own copy of the functions
	const auto functions = reinterpret_cast<DrawSprite_t *>(gClient + 0x1B261C);
	std::copy_n(functions, 3, orgSprites);
	std::copy_n(c_draw, 3, functions);

	const int result = orgDrawAmmo(ammo, 0, time);

	std::copy_n(orgSprites, 3, functions);
	return result;
}

bool HudSize::HasBars()
{
	constexpr int GET_POS = 1, GET_SIZE = 3;
	constexpr uintptr_t HUD = 0x142C, BAR_TOP = 0x378;

	void *viewport = gClient ? *reinterpret_cast<void **>(gClient + 0x1B2600) : nullptr;
	void *hud = viewport ? Member<void *>(viewport, HUD) : nullptr;
	void *bar = hud ? Member<void *>(hud, BAR_TOP) : nullptr;
	if (!bar)
		return false;

	// They come in from above and wait there afterwards.
	int x = 0, y = 0, w = 0, h = 0;
	Virtual<void>(bar, GET_POS, &x, &y);
	Virtual<void>(bar, GET_SIZE, &w, &h);
	return h > 0 && y > -h / 2;
}

bool HudSize::Install()
{
	const Fixes::Module engine(M::GetEngine()), client(M::GetClient());
	gClient = client.At<BYTE>(0);

	const auto lib = GetModuleHandleA("opengl32.dll");
	pfnTranslate = reinterpret_cast<decltype(pfnTranslate)>(GetProcAddress(lib, "glTranslatef"));
	pfnScale = reinterpret_cast<decltype(pfnScale)>(GetProcAddress(lib, "glScalef"));

	if (!pfnTranslate || !pfnScale || !U::Gfx::Init() || memcmp(engine.At<BYTE>(0x103C85), "\x55\x8B\xEC\x83\xEC\x34\x89\x4D\xCC", 9)
		|| memcmp(gClient + 0x177C0, "\x55\x8B\xEC\x83\xEC\x4C\xF6\x05", 8))
		return false;

	return engine.Hook(0x103C85, hkStartPanel, &orgStartPanel) && client.Hook(0x177C0, hkDrawAmmo, &orgDrawAmmo);
}
