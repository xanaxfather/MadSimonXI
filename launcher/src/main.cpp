//
// The launcher of Mad Simon XI: shows where you saved, picks the picture and the window, and
// starts the game, right from there if you want.
//

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include <Windows.h>
#include <windowsx.h>
#include <dwmapi.h>

#include "draw.hpp"
#include "game.hpp"
#include "saves.hpp"
#include "unlocks.hpp"

using std::max;
using std::min;

constexpr float WIDTH = 1120.0f, HEIGHT = 640.0f, LEFT = 48.0f, FOOT = HEIGHT - 64.0f;
constexpr UINT WM_SAY = WM_APP + 1, WM_STARTED = WM_APP + 2, WM_DONE = WM_APP + 3;
constexpr unsigned WHITE = 0xFFF1F1F0, NORMAL = 0xFFB4B9B7, DIM = 0xFF9DA3A0, RED = 0xFFF2453B;

// What can be clicked. Rows of a kind follow each other.
enum { NONE, CONTINUE, MENU, SAVES = 10, LISTS = 20, OPTIONS = 30, RESET = 40, KEEP, LOCK };
enum { GRAPHICS, WINDOW, UNLOCKS, LIST_COUNT };
constexpr int MAXIMUM = 5, BORDERLESS = 1;

struct List_t
{
	const wchar_t *label;
	std::vector<const wchar_t *> values, help;
};

static const List_t c_lists[LIST_COUNT] =
{
	{ L"Graphics", { L"As in the game", L"Low", L"Medium", L"High", L"Ultra", L"Maximum" },
		{ L"Leaves your picture options alone. They are in the menu of the tool, under Setup.",
		L"For slow computers. No reflections, light shafts or shadows of the flashlight.",
		L"All of the light, water and fog, without antialiasing in hardware.",
		L"Medium with smooth edges, wet ground and shiny materials.",
		L"High, drawn twice as wide and high. For strong graphics cards.",
		L"Everything at its highest and borderless, for this session only. Your own options come back when you quit." } },
	{ L"Window", { L"As in the game", L"Borderless", L"Full screen", L"Window" },
		{ L"The size and the window that you had the last time.",
		L"Fills your main screen. Switching to other programs is quick.",
		L"The original full screen, at the size of your main screen.",
		L"A normal window with the last size." } },
	{ L"Unlockables", { L"Your progress", L"All, this session" },
		{ L"What you have unlocked yourself.",
		L"All 34 items and modes until you quit. Then your own progress comes back." } },
};

struct Spot_t
{
	int id;
	D2D1_RECT_F rect;
};

static HWND gWindow;
static float gScale = 1.0f;
static Choice_t gChoice;
static std::vector<Save_t> gSaves;
static std::wstring gOtherPicture; // Without a save
static int gSave, gOpen = NONE;    // The list that is open, as an id
static bool gIsAsking, gIsBusy, gIsError, gIsActive = true;
static std::wstring gStatus;

static std::vector<Spot_t> gSpots;
static int gHover, gFocus = CONTINUE;
static bool gHasKeys; // The keys are in use, so show where they are
static std::map<int, float> gHeat; // How far each thing is lit, 0 to 1

static bool gCanMove = true; // Windows can be told to leave animations away
static double gNow, gHeroSince = -10.0, gOpenSince = -10.0, gAskSince = -10.0;
static std::wstring gPicture, gLastPicture;

static int &Value(int list)
{
	return list == GRAPHICS ? gChoice.graphics : list == WINDOW ? gChoice.window : gChoice.unlocks;
}

static bool IsFixed(int list)
{
	return list == WINDOW && gChoice.graphics == MAXIMUM; // Always borderless
}

static int Shown(int list)
{
	return IsFixed(list) ? BORDERLESS : Value(list);
}

static double Seconds()
{
	LARGE_INTEGER now, rate;
	QueryPerformanceCounter(&now);
	QueryPerformanceFrequency(&rate);
	return static_cast<double>(now.QuadPart) / rate.QuadPart;
}

// 0 to 1, quick at first
static float Ease(double since, double length)
{
	if (!gCanMove)
		return 1.0f;
	const double left = 1.0 - std::clamp((gNow - since) / length, 0.0, 1.0);
	return static_cast<float>(1.0 - left * left * left);
}

static unsigned Mix(unsigned a, unsigned b, float part)
{
	unsigned color = 0;
	for (int shift = 0; shift < 32; shift += 8)
	{
		const float from = static_cast<float>(a >> shift & 255), to = static_cast<float>(b >> shift & 255);
		color |= static_cast<unsigned>(from + (to - from) * part + 0.5f) << shift;
	}
	return color;
}

static D2D1_RECT_F Rect(float x, float y, float width, float height)
{
	return { x, y, x + width, y + height };
}

// Drawing

// Remembers a place for the mouse and the keys, and says how far it is lit.
static float Spot(int id, const D2D1_RECT_F &rect)
{
	gSpots.push_back({ id, rect });
	return gHeat[id];
}

static void Ring(int id, const D2D1_RECT_F &rect)
{
	if (gHasKeys && gFocus == id && !gIsBusy)
		Draw::Frame({ rect.left - 4.0f, rect.top - 4.0f, rect.right + 4.0f, rect.bottom + 4.0f }, 0xFFFF6A5F, 2.0f);
}

static void Button(int id, const D2D1_RECT_F &rect, const wchar_t *text, unsigned fill, unsigned lit, unsigned edge, float size = 17.0f)
{
	const float heat = Spot(id, rect);
	Draw::Fill(rect, Mix(fill, lit, heat));
	Draw::Frame(rect, edge);
	Draw::Text(text, rect.left, (rect.top + rect.bottom) * 0.5f - size * 0.62f,
		{ .size = size, .weight = Draw::BOLD, .color = gIsBusy ? 0xFF8D9190 : 0xFFFFFFFF, .width = rect.right - rect.left, .line = size * 1.25f, .is_centered = true });
	Ring(id, rect);
}

static const std::wstring &CurrentPicture()
{
	return gSaves.empty() ? gOtherPicture : gSaves[gSave].picture;
}

static void DrawBack()
{
	const auto all = Rect(0, 0, WIDTH, HEIGHT);

	// The camera drifts a little, there and back in 52 seconds.
	const float way = gCanMove ? static_cast<float>(0.5 - 0.5 * cos(gNow * 6.2831853 / 52.0)) : 0.0f;
	const float zoom = 1.02f + 0.07f * way, in = Ease(gHeroSince, 0.28);
	if (in < 1.0f)
		Draw::Picture(gLastPicture, all, 1.0f, zoom, -10.0f * way, -6.0f * way);
	if (!Draw::Picture(gPicture, all, in, zoom, -10.0f * way, -6.0f * way) && in < 1.0f)
		Draw::Fill(all, static_cast<unsigned>(in * 255.0f) << 24 | 0x050506);

	Draw::Shade(all, { 0, HEIGHT }, { 0, 0 }, { { 0.09f, D2D1::ColorF(0, 1.0f) }, { 0.22f, D2D1::ColorF(0, 0.72f) }, { 0.6f, D2D1::ColorF(0, 0.0f) } });
	Draw::Shade(all, { 0, 0 }, { WIDTH * 0.48f, 0 }, { { 0.0f, D2D1::ColorF(0, 0.5f) }, { 1.0f, D2D1::ColorF(0, 0.0f) } });
	Draw::Shade(all, { WIDTH, 0 }, { WIDTH * 0.7f, 0 }, { { 0.0f, D2D1::ColorF(0, 0.45f) }, { 1.0f, D2D1::ColorF(0, 0.0f) } });
	Draw::Grain(all);
}

static void DrawHero()
{
	Draw::Text(L"Mad Simon XI", LEFT, 34.0f, { .size = 17.0f, .weight = Draw::BOLD, .color = RED, .is_exact = true });
	if (!Draw::Logo(LEFT, 62.0f, 268.0f))
		Draw::Text(L"CRY OF FEAR", LEFT, 62.0f, { .size = 27.0f, .weight = Draw::HEADING, .color = WHITE, .is_exact = true, .is_smeared = true });

	std::wstring title = gSaves.empty() ? L"New game" : gSaves[gSave].place;
	CharUpperW(title.data());

	// Names of places can be long: smaller, and in two lines if it has to be
	Draw::Text_t how = { .size = 92.0f, .weight = Draw::HEADING, .color = WHITE, .width = 2000.0f, .is_exact = true, .is_smeared = true };
	constexpr float ROOM = 780.0f;
	while (how.size > 54.0f && Draw::Measure(title, how).width > ROOM)
		how.size -= 2.0f;
	how.width = ROOM;
	how.line = how.size * 0.98f;
	while (how.size > 30.0f && Draw::Measure(title, how).height > how.line * 2.5f)
	{
		how.size -= 2.0f;
		how.line = how.size * 0.98f;
	}

	const float in = Ease(gHeroSince, 0.26), height = Draw::Measure(title, how).height;
	Draw::Fade(in);
	Draw::Move(1.0f, 0, 0, 0, 8.0f * (1.0f - in));
	Draw::Text(title, LEFT, 426.0f - height, how);
	Draw::Text(gSaves.empty() ? L"Nothing is saved yet" : gSaves[gSave].slot + L" \u00B7 " + gSaves[gSave].when, LEFT, 432.0f, { .size = 15.0f, .color = NORMAL, .is_exact = true });
	Draw::Fade(1.0f);
	Draw::Move(1.0f, 0, 0, 0, 0);

	if (gSaves.empty())
		Button(MENU, Rect(LEFT, 474.0f, 168.0f, 50.0f), L"Play", 0xFF9C1C16, 0xFFB8241D, 0xFFC9352C);
	else
	{
		Button(CONTINUE, Rect(LEFT, 474.0f, 168.0f, 50.0f), L"Continue", 0xFF9C1C16, 0xFFB8241D, 0xFFC9352C);
		Button(MENU, Rect(LEFT + 178.0f, 474.0f, 150.0f, 50.0f), L"Main menu", 0x24FFFFFF, 0x40FFFFFF, 0x2BFFFFFF);
	}
}

static void DrawSaves()
{
	if (gSaves.empty())
		return;
	constexpr float X = WIDTH - 230.0f, TOP = 64.0f, GAP = 12.0f;
	const float height = min(102.0f, (FOOT - 22.0f - TOP + GAP) / gSaves.size() - GAP);
	Draw::Text(L"Saved games", X, 36.0f, { .size = 13.0f, .color = NORMAL });
	for (int i = 0; i < int(gSaves.size()); i++)
	{
		const auto &save = gSaves[i];
		const auto place = Rect(X, TOP + i * (height + GAP), 190.0f, height);
		const bool is_on = i == gSave;
		const float light = max(Spot(SAVES + i, place), is_on ? 1.0f : 0.0f);
		Draw::Fill(place, 0xFF101112);
		Draw::Picture(save.picture, place);
		Draw::Fill(place, static_cast<unsigned>((1.0f - light) * 90.0f) << 24);
		Draw::Shade(place, { 0, place.bottom }, { 0, place.bottom - 50.0f }, { { 0.0f, D2D1::ColorF(0, 0.9f) }, { 1.0f, D2D1::ColorF(0, 0.0f) } });
		const float day = Draw::Measure(save.slot, { .size = 12.0f }).width;
		Draw::Text(save.place, X + 9.0f, place.bottom - 24.0f, { .size = 13.0f, .color = 0xFFFFFFFF, .width = 190.0f - day - 26.0f, .is_one_line = true });
		Draw::Text(save.slot, X + 9.0f, place.bottom - 23.0f, { .size = 12.0f, .color = 0xFFB6BAB8, .width = 172.0f, .is_right = true });
		Draw::Frame(place, is_on ? 0xFFE23A30 : 0x26FFFFFF, is_on ? 2.0f : 1.0f);
		Ring(SAVES + i, place);
	}
}

static D2D1_RECT_F gListPlaces[LIST_COUNT];

static void DrawFoot()
{
	Draw::Fill({ 0, FOOT, WIDTH, HEIGHT }, 0xB8000000);
	Draw::Fill({ 0, FOOT, WIDTH, FOOT + 1.0f }, 0x14FFFFFF);

	float x = LEFT - 14.0f;
	for (int i = 0; i < LIST_COUNT; i++)
	{
		const auto &list = c_lists[i];
		const wchar_t *const value = list.values[Shown(i)];
		const float label = Draw::Measure(list.label, { .size = 14.0f }).width, width = Draw::Measure(value, { .size = 14.0f, .weight = Draw::BOLD }).width;
		const auto place = Rect(x, FOOT + 12.0f, label + width + 53.0f, 40.0f);
		gListPlaces[i] = place;
		const float heat = max(Spot(LISTS + i, place), gOpen == LISTS + i ? 1.0f : 0.0f);
		Draw::Fill(place, static_cast<unsigned>(heat * 20.0f) << 24 | 0xFFFFFF);
		Draw::Text(list.label, x + 14.0f, place.top + 11.0f, { .size = 14.0f, .color = DIM });
		Draw::Text(value, x + 21.0f + label, place.top + 11.0f, { .size = 14.0f, .weight = Draw::BOLD, .color = gIsBusy ? DIM : 0xFFF0F0EF });
		Draw::Arrow(place.right - 18.0f, place.top + 20.0f, DIM);
		Ring(LISTS + i, place);
		x = place.right + 4.0f;
	}

	if (!gStatus.empty())
	{
		const Draw::Text_t how = { .size = 13.0f, .color = gIsError ? 0xFFFF6A5F : 0xFFD8DAD9, .width = WIDTH - 40.0f - x - 20.0f, .line = 17.0f, .is_right = true };
		Draw::Text(gStatus, x + 20.0f, FOOT + 32.0f - Draw::Measure(gStatus, how).height * 0.5f, how);
	}
}

static void DrawList()
{
	if (gOpen == NONE)
		return;
	const int list = gOpen - LISTS;
	const auto &rows = c_lists[list];
	constexpr float WIDE = 390.0f, TEXT = WIDE - 58.0f;
	const Draw::Text_t help = { .size = 12.5f, .color = DIM, .width = TEXT, .line = 17.0f };

	std::vector<float> heights;
	float height = list == UNLOCKS ? 16.0f + 47.0f : 16.0f;
	for (const auto text : rows.help)
	{
		heights.push_back(31.0f + Draw::Measure(text, help).height + 9.0f);
		height += heights.back();
	}

	const float x = gListPlaces[list].left, bottom = FOOT + 6.0f, in = Ease(gOpenSince, 0.16);
	const auto box = D2D1::RectF(x, bottom - height, x + WIDE, bottom);
	gSpots.clear(); // What is behind it only closes it.
	for (int i = 0; i < LIST_COUNT; i++)
		gSpots.push_back({ LISTS + i, gListPlaces[i] });

	Draw::Fade(in);
	Draw::Move(0.97f + 0.03f * in, x + 40.0f, bottom, 0, 0);
	for (int i = 1; i <= 6; i++)
		Draw::Fill({ box.left - i * 3.0f, box.top - i * 2.0f, box.right + i * 3.0f, box.bottom + i * 3.0f }, 0x16000000);
	Draw::Fill(box, 0xF90D0E0F);
	Draw::Frame(box, 0x24FFFFFF);
	float y = box.top + 8.0f;
	for (int i = 0; i < int(heights.size()); i++)
	{
		const auto place = Rect(x + 8.0f, y, WIDE - 16.0f, heights[i]);
		const float heat = Spot(OPTIONS + i, place);
		const bool is_on = i == Shown(list), is_off = IsFixed(list) && !is_on;
		Draw::Fill(place, is_on ? 0x597C1511 : static_cast<unsigned>(heat * 15.0f) << 24 | 0xFFFFFF);
		if (is_on)
			Draw::Fill(Rect(x + 21.0f, y + 16.0f, 7.0f, 7.0f), RED);
		Draw::Fade(is_off ? in * 0.4f : in);
		Draw::Text(rows.values[i], x + 38.0f, y + 9.0f, { .size = 15.0f, .color = 0xFFE5E6E5 });
		Draw::Text(rows.help[i], x + 38.0f, y + 31.0f, help);
		Draw::Fade(in);
		Ring(OPTIONS + i, Rect(place.left + 4.0f, place.top + 4.0f, WIDE - 24.0f, heights[i] - 8.0f));
		y += heights[i];
	}
	if (list == UNLOCKS)
	{
		const auto place = Rect(x + 8.0f, y + 6.0f, WIDE - 16.0f, 41.0f);
		Draw::Fill({ place.left, place.top, place.right, place.top + 1.0f }, 0x1CFFFFFF);
		Draw::Fill(place, static_cast<unsigned>(Spot(RESET, place) * 15.0f) << 24 | 0xFFFFFF);
		Draw::Text(L"Reset unlockables", x + 38.0f, place.top + 11.0f, { .size = 14.0f, .color = 0xFFFF867D });
		Ring(RESET, Rect(place.left + 4.0f, place.top + 5.0f, WIDE - 24.0f, 32.0f));
	}
	Draw::Fade(1.0f);
	Draw::Move(1.0f, 0, 0, 0, 0);
}

static void DrawQuestion()
{
	if (!gIsAsking)
		return;
	gSpots.clear();
	const float in = Ease(gAskSince, 0.2), x = (WIDTH - 430.0f) * 0.5f, y = (HEIGHT - 176.0f) * 0.5f;
	Draw::Fade(in);
	Draw::Fill({ 0, 0, WIDTH, HEIGHT }, 0xAA000000);
	Draw::Move(0.97f + 0.03f * in, WIDTH * 0.5f, HEIGHT * 0.5f, 0, 0);
	Draw::Fill(Rect(x, y, 430.0f, 176.0f), 0xFF131415);
	Draw::Frame(Rect(x, y, 430.0f, 176.0f), 0x26FFFFFF);
	Draw::Text(L"Lock all items and modes again?", x + 28.0f, y + 26.0f, { .size = 19.0f, .weight = Draw::BOLD });
	Draw::Text(L"A copy of the file is kept in the folder cryoffear.", x + 28.0f, y + 60.0f, { .size = 15.0f, .color = 0xFFDDDDDD });
	Button(KEEP, Rect(x + 28.0f, y + 106.0f, 118.0f, 42.0f), L"Keep them", 0x00FFFFFF, 0x1FFFFFFF, 0x80FFFFFF, 15.0f);
	Button(LOCK, Rect(x + 156.0f, y + 106.0f, 118.0f, 42.0f), L"Lock them", 0xFF8D1A15, 0xFFB8241D, 0xFFB8241D, 15.0f);
	Draw::Fade(1.0f);
	Draw::Move(1.0f, 0, 0, 0, 0);
}

static void DrawAll()
{
	gSpots.clear();
	DrawBack();
	DrawHero();
	DrawSaves();
	DrawFoot();
	DrawList();
	DrawQuestion();
}

// Lights what the mouse is on. True while something still changes.
static bool Animate(double passed)
{
	bool is_busy = false;
	for (auto &[id, heat] : gHeat)
	{
		const float goal = id == gHover && !gIsBusy ? 1.0f : 0.0f;
		const float step = gCanMove ? static_cast<float>(passed / 0.13) : 1.0f;
		heat = heat < goal ? min(goal, heat + step) : max(goal, heat - step);
		is_busy |= heat != goal;
	}
	return gCanMove && (is_busy || gNow - gHeroSince < 0.3 || gNow - gOpenSince < 0.2 || gNow - gAskSince < 0.25);
}

static void Paint()
{
	PAINTSTRUCT paint;
	BeginPaint(gWindow, &paint);
	EndPaint(gWindow, &paint);

	static double last;
	gNow = Seconds();
	const bool is_changing = Animate(min(gNow - last, 0.05));
	last = gNow;
	if (Draw::Begin(gWindow, gScale))
	{
		DrawAll();
		Draw::End();
	}

	// The slow drift needs fewer pictures, and none while another window is in front.
	if (is_changing)
		SetTimer(gWindow, 1, 10, nullptr);
	else if (gCanMove && gIsActive && Draw::IsHardware())
		SetTimer(gWindow, 1, 30, nullptr);
	else
		KillTimer(gWindow, 1);
}

static void Redraw()
{
	InvalidateRect(gWindow, nullptr, FALSE);
}

// What happens

static void Say(const std::wstring &text, bool is_error)
{
	gStatus = text;
	gIsError = is_error;
	Redraw();
}

static void ShowPicture()
{
	if (const auto &picture = CurrentPicture(); picture != gPicture)
	{
		gLastPicture = gPicture;
		gPicture = picture;
	}
	gHeroSince = Seconds();
}

static void Open(int id)
{
	gOpen = gOpen == id ? NONE : id;
	gOpenSince = Seconds();
}

static void Play(bool from_save)
{
	gOpen = NONE;
	gChoice.load = from_save && !gSaves.empty() ? gSaves[gSave].name : "";
	Game::Save(gChoice);
	gIsBusy = true;
	Say(L"Starting...", false);

	std::thread([choice = gChoice]
	{
		std::wstring error;
		Game::Play(choice, [](const wchar_t *text) { SendMessageW(gWindow, WM_SAY, 0, reinterpret_cast<LPARAM>(text)); },
			[] { PostMessageW(gWindow, WM_STARTED, 0, 0); }, error);
		SendMessageW(gWindow, WM_DONE, 0, reinterpret_cast<LPARAM>(error.c_str()));
	}).detach();
}

static void Set(int list, int value)
{
	if (IsFixed(list))
		return Say(L"Maximum is always borderless.", false);
	Value(list) = value;
	gStatus.clear();
}

static void LockAll()
{
	std::wstring error;
	if (Game::IsRunning())
		Say(L"Close Cry of Fear first.", true);
	else if (Unlocks::Restore(error) && Unlocks::Clear(error))
		Say(L"All items and modes are locked again.", false);
	else
		Say(error, true);
}

static void Use(int id)
{
	if (id == CONTINUE || id == MENU)
		return Play(id == CONTINUE);
	if (id == RESET)
	{
		gOpen = NONE;
		gIsAsking = true;
		gAskSince = Seconds();
		gFocus = KEEP;
	}
	else if (id == KEEP || id == LOCK)
	{
		gIsAsking = false;
		gFocus = LISTS + UNLOCKS;
		if (id == LOCK)
			LockAll();
	}
	else if (id >= OPTIONS && gOpen != NONE)
	{
		Set(gOpen - LISTS, id - OPTIONS);
		gFocus = gOpen;
		gOpen = NONE;
	}
	else if (id >= LISTS)
	{
		Open(id);
		gFocus = gOpen != NONE && gHasKeys ? OPTIONS + Shown(id - LISTS) : id;
	}
	else if (id >= SAVES && id - SAVES < int(gSaves.size()) && id - SAVES != gSave)
	{
		gSave = id - SAVES;
		gStatus.clear();
		ShowPicture();
	}
}

static int SpotAt(LPARAM where)
{
	const float x = GET_X_LPARAM(where) / gScale, y = GET_Y_LPARAM(where) / gScale;
	for (auto it = gSpots.rbegin(); it != gSpots.rend(); ++it)
		if (x >= it->rect.left && x < it->rect.right && y >= it->rect.top && y < it->rect.bottom)
			return it->id;
	return NONE;
}

// To the next thing, in the order of the drawing. An open list and the question keep the keys to themselves.
static void Step(int way)
{
	std::vector<int> order;
	for (const auto &spot : gSpots)
		if (gOpen == NONE || spot.id >= OPTIONS)
			order.push_back(spot.id);
	if (order.empty())
		return;
	const auto it = std::find(order.begin(), order.end(), gFocus);
	const int count = static_cast<int>(order.size()), at = it == order.end() ? (way > 0 ? -1 : 0) : static_cast<int>(it - order.begin());
	gFocus = order[(at + way + count) % count];
}

static void Key(WPARAM key)
{
	const bool was_hidden = !gHasKeys;
	gHasKeys = true;
	const bool is_list = gOpen == NONE && !gIsAsking && gFocus >= LISTS && gFocus < LISTS + LIST_COUNT;
	if (key == VK_ESCAPE)
	{
		if (gIsAsking)
			Use(KEEP);
		else if (gOpen != NONE)
		{
			gFocus = gOpen;
			gOpen = NONE;
		}
		else
			PostMessageW(gWindow, WM_CLOSE, 0, 0);
	}
	else if (key == VK_RETURN || key == VK_SPACE)
		Use(gFocus);
	else if (is_list && (key == VK_LEFT || key == VK_RIGHT))
	{
		const int list = gFocus - LISTS, count = static_cast<int>(c_lists[list].values.size());
		Set(list, (Value(list) + (key == VK_LEFT ? count - 1 : 1)) % count);
	}
	else if (key == VK_TAB ? GetKeyState(VK_SHIFT) < 0 : key == VK_UP || key == VK_LEFT)
		Step(-1);
	else if (key == VK_TAB || key == VK_DOWN || key == VK_RIGHT)
		Step(1);
	else
		gHasKeys = !was_hidden;

	// A save is chosen by going to it.
	if (gFocus >= SAVES && gFocus < SAVES + int(gSaves.size()))
		Use(gFocus);
}

static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM w, LPARAM l)
{
	switch (message)
	{
	case WM_ERASEBKGND:
		return 1;

	case WM_PAINT:
		Paint();
		return 0;

	case WM_TIMER:
		Redraw();
		return 0;

	case WM_SIZE:
		if (w != SIZE_MINIMIZED)
			Draw::Resize(LOWORD(l), HIWORD(l));
		return 0;

	case WM_ACTIVATE:
		gIsActive = LOWORD(w) != WA_INACTIVE;
		Redraw();
		break;

	case WM_MOUSEMOVE:
	{
		TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, window };
		TrackMouseEvent(&track);
		if (const int id = SpotAt(l); id != gHover)
		{
			gHover = id;
			Redraw();
		}
		return 0;
	}

	case WM_MOUSELEAVE:
		gHover = NONE;
		Redraw();
		return 0;

	case WM_SETCURSOR:
		if (LOWORD(l) != HTCLIENT)
			break;
		SetCursor(LoadCursorW(nullptr, gHover != NONE && !gIsBusy ? IDC_HAND : IDC_ARROW));
		return TRUE;

	case WM_LBUTTONDOWN:
		if (gIsBusy)
			return 0;
		gHasKeys = false;
		if (const int id = SpotAt(l); id != NONE)
		{
			if (id < OPTIONS)
				gFocus = id;
			Use(id);
		}
		else
			gOpen = NONE;
		gHover = NONE;
		if (gOpen == NONE)
			gHover = SpotAt(l);
		Redraw();
		return 0;

	case WM_MOUSEWHEEL:
		if (gHover >= LISTS && gHover < LISTS + LIST_COUNT && gOpen == NONE && !gIsBusy && !gIsAsking)
		{
			const int list = gHover - LISTS, count = static_cast<int>(c_lists[list].values.size());
			Set(list, (Value(list) + (GET_WHEEL_DELTA_WPARAM(w) > 0 ? 1 : count - 1)) % count);
			Redraw();
		}
		return 0;

	case WM_KEYDOWN:
		if (!gIsBusy)
			Key(w);
		Redraw();
		return 0;

	case WM_SAY:
		Say(reinterpret_cast<const wchar_t *>(l), false);
		return 0;

	case WM_STARTED:
		// It stays in the background, as it puts things back when the game closes.
		KillTimer(window, 1);
		ShowWindow(window, SW_HIDE);
		return 0;

	case WM_DONE:
		gIsBusy = false;
		if (const std::wstring error = reinterpret_cast<const wchar_t *>(l); error.empty())
			DestroyWindow(window);
		else
		{
			Say(error, true);
			ShowWindow(window, SW_SHOW);
		}
		return 0;

	case WM_CLOSE:
		if (!gIsBusy)
			DestroyWindow(window);
		return 0;

	case WM_DESTROY:
		PostQuitMessage(0);
		return 0;
	}
	return DefWindowProcW(window, message, w, l);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR line, int)
{
	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);

	// A second one shows the first one.
	const HANDLE only = CreateMutexW(nullptr, FALSE, L"MadSimonXI launcher");
	const bool is_second = GetLastError() == ERROR_ALREADY_EXISTS;
	const std::wstring options = line;
	const auto picture = options.find(L"-picture ");
	if (is_second && picture == std::wstring::npos)
	{
		if (const HWND other = FindWindowW(L"MadSimonXILauncher", nullptr); other && IsWindowVisible(other))
			SetForegroundWindow(other);
		else
			MessageBoxW(nullptr, L"The launcher is already running, it waits until you quit Cry of Fear.", L"Cry of Fear", MB_ICONINFORMATION);
		return 0;
	}

	std::wstring error;
	const bool has_game = Game::Find(error);
	if (!Draw::Create())
	{
		MessageBoxW(nullptr, L"Windows can not draw the launcher. Start cof.exe instead, the options are in the menu of the tool.", L"Cry of Fear", MB_ICONERROR);
		return 1;
	}
	gChoice = Game::Load();
	gSaves = Saves::Find();
	gOtherPicture = Saves::AnyPicture();
	gPicture = CurrentPicture();
	if (gSaves.empty())
		gFocus = MENU;

	// "-save 2 -open 1 -ask -picture file.png" draws the window into a file, for the documentation and the tests.
	if (picture != std::wstring::npos)
	{
		const auto number = [&](const wchar_t *name) { const auto at = options.find(name); return at == std::wstring::npos ? 0 : _wtoi(options.c_str() + at + wcslen(name)); };
		gCanMove = false;
		if (const int save = number(L"-save "); save > 0 && save <= int(gSaves.size()))
			Use(SAVES + save - 1);
		if (const int list = number(L"-open "); list > 0 && list <= LIST_COUNT)
			Open(LISTS + list - 1);
		gIsAsking = options.find(L"-ask") != std::wstring::npos;
		return Draw::SavePicture(options.substr(picture + 9), static_cast<int>(WIDTH), static_cast<int>(HEIGHT), DrawAll) ? 0 : 1;
	}

	// After a crash or a power cut
	if (has_game && Unlocks::HasSession() && !Game::IsRunning())
		Unlocks::Restore(error);

	WNDCLASSEXW info = { sizeof(info) };
	info.lpfnWndProc = WindowProc;
	info.hInstance = instance;
	info.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
	info.lpszClassName = L"MadSimonXILauncher";
	RegisterClassExW(&info);

	BOOL can_move = TRUE;
	SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &can_move, 0);
	gCanMove = can_move;

	const UINT dpi = GetDpiForSystem();
	constexpr DWORD STYLE = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
	RECT work, border = {};
	SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
	AdjustWindowRectExForDpi(&border, STYLE, FALSE, 0, dpi);
	const int extra_w = border.right - border.left, extra_h = border.bottom - border.top;
	gScale = min(dpi / 96.0f, min((work.right - work.left - extra_w) / WIDTH, (work.bottom - work.top - extra_h) / HEIGHT)); // Small screens
	const int w = static_cast<int>(WIDTH * gScale) + extra_w, h = static_cast<int>(HEIGHT * gScale) + extra_h;
	gWindow = CreateWindowExW(0, info.lpszClassName, L"Cry of Fear - Mad Simon XI", STYLE,
		(work.left + work.right - w) / 2, (work.top + work.bottom - h) / 2, w, h, nullptr, nullptr, instance, nullptr);
	const BOOL is_dark = TRUE;
	DwmSetWindowAttribute(gWindow, 20, &is_dark, sizeof(is_dark)); // USE_IMMERSIVE_DARK_MODE

	if (!error.empty())
		Say(error, true);
	const bool plays_at_once = has_game && options.find(L"-play") != std::wstring::npos;
	ShowWindow(gWindow, SW_SHOW);
	if (!has_game)
		gIsBusy = true;
	else if (plays_at_once)
		Play(options.find(L"-continue") != std::wstring::npos);

	MSG message;
	while (GetMessageW(&message, nullptr, 0, 0) > 0)
	{
		TranslateMessage(&message);
		DispatchMessageW(&message);
	}
	CloseHandle(only);
	return 0;
}
