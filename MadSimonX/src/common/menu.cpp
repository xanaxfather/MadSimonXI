#include "menu.hpp"
#include "menu_internal.hpp"
#include "concmds.hpp"

#include <algorithm>
#include <map>

#include "common/outfits.hpp"
#include "common/settings.hpp"
#include "common/ui.hpp"

#include "utils/gfx.hpp"

using namespace Menu;

cvar_t *Menu::gKey;
cvar_t *Menu::gInfoKey;

cvar_t *Menu::gBinding;
bool Menu::gWasRefused;

int Menu::gTab;
int Menu::gRow;
int Menu::gScroll;
static int gWheel;

std::string Menu::gSearch;
int Menu::gPage = -1;

static bool gIsOpen;
static std::map<int, std::string> gPageRows; // The rows that have opened the pages

// State

static void ShowPage(int page)
{
	gPage = page;
	gSearch.clear();
	gRow = 0;
	gScroll = 0;
	gWheel = 0;
	Invalidate();
}

void Menu::OpenPage(int page)
{
	if (gRow < static_cast<int>(gRows.size()))
		gPageRows[page] = gRows[gRow].label;

	ShowPage(page);
}

void Menu::SetTab(int tab)
{
	gBinding = nullptr;

	tab = (tab + TAB_COUNT) % TAB_COUNT;
	if (tab != gTab)
	{
		Ui::PlaySound("inventory/inventory_toggle.wav");
		gSearch.clear();
		gPage = -1;
	}

	gTab = tab;
	gRow = 0;
	gScroll = 0;
	gWheel = 0;
	Invalidate();
}

void Menu::SetRow(int row)
{
	const int count = static_cast<int>(gRows.size());

	gRow = count ? (row + count) % count : 0;
	gScroll = Ui::ScrollTo(gRow, gScroll, VisibleRows);
}

static void Toggle()
{
	if (gIsOpen)
	{
		Menu::Close();
		return;
	}

	if (*P::cstate != ca_active || P::gameui->IsGameUIActive() || Outfits::IsOpen())
		return;

	gIsOpen = true;
	Invalidate();

	Ui::OnOpen();
	Ui::PlaySound("inventory/inventory_open.wav");
}

void Menu::Close()
{
	if (gIsOpen)
		Ui::PlaySound("inventory/inventory_close.wav");

	gIsOpen = false;
	gBinding = nullptr;
}

bool Menu::IsOpen()
{
	return gIsOpen && !P::gameui->IsGameUIActive();
}

// Input

void Menu::Use(int dir)
{
	RefreshRows();
	if (gRow >= static_cast<int>(gRows.size()))
		return;

	// A copy, as the list is made again when a tab is changed.
	const Row_t row = gRows[gRow];

	if (dir && !row.adjust)
		return;

	Ui::PlaySound("inventory/inventory_click.wav");

	if (dir)
		row.adjust(dir);
	else
		row.activate();

	Invalidate();
}

void Menu::LeavePage()
{
	const int old = gPage;

	Ui::PlaySound("inventory/inventory_toggle.wav");

	// A search on a page goes first, the page stays.
	if (!gSearch.empty())
	{
		ShowPage(gPage);
		return;
	}

	ShowPage(ParentOf(gPage));

	// Back to the row that has opened it
	BuildRows();
	for (int i = 0; old >= 0 && i < static_cast<int>(gRows.size()); i++)
	{
		if (gRows[i].label == gPageRows[old])
			SetRow(i);
	}
}

static void OnKey(WPARAM key)
{
	switch (key)
	{
	case VK_ESCAPE:
		if (gPage >= 0 || !gSearch.empty())
			LeavePage();
		else
			Menu::Close();
		break;

	case VK_UP: SetRow(gRow - 1); break;
	case VK_DOWN: SetRow(gRow + 1); break;
	case VK_PRIOR: SetRow(max(gRow - VisibleRows, 0)); break;
	case VK_NEXT: SetRow(min(gRow + VisibleRows, static_cast<int>(gRows.size()) - 1)); break;

	case VK_TAB:
		SetTab(gTab + ((GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1));
		break;

	case VK_LEFT: Use(-1); break;
	case VK_RIGHT: Use(1); break;
	case VK_RETURN: Use(0); break;

	case VK_BACK:
		if (!gSearch.empty())
		{
			gSearch.pop_back();
			SetTab(gTab);
		}
		else if (gPage >= 0)
			LeavePage();
		break;
	}
}

bool Menu::ProcessInput(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	const bool is_repeat = (lParam & (1 << 30)) != 0;

	if (msg == WM_KEYDOWN && gBinding && IsOpen())
	{
		Invalidate();

		if (is_repeat)
			return true;

		gWasRefused = wParam != VK_ESCAPE && !CanBind(wParam);
		if (gWasRefused)
			return true;

		if (wParam != VK_ESCAPE)
		{
			G::Engine.Cvar_SetValue(const_cast<char *>(gBinding->name), static_cast<float>(wParam));
			Ui::PlaySound("inventory/inventory_click.wav");
		}

		gBinding = nullptr;
		return true;
	}

	// Not while something is typed into the chat or the console.
	const bool is_our_key = msg == WM_KEYDOWN && !is_repeat && *P::key_dest != 1 && !P::gameui->IsGameUIActive();

	if (is_our_key && IsKey(gKey, wParam))
	{
		Toggle();
		return true;
	}

	if (is_our_key && IsKey(gInfoKey, wParam))
	{
		G::Engine.Cvar_SetValue(const_cast<char *>("smn_showinfo"), C::show_info->value > 0.0f ? 0.0f : 1.0f);
		return true;
	}

	if (!IsOpen())
		return false;

	if (const auto handled = Ui::ProcessMouse(hwnd, msg, lParam))
		return handled == Ui::SWALLOW;

	switch (msg)
	{
	case WM_KEYDOWN:
		// The console and the function keys keep working.
		if (wParam == VK_OEM_3 || (wParam >= VK_F1 && wParam <= VK_F12))
			return false;

		OnKey(wParam);
		return true;

	case WM_CHAR:
		if (HasPages() && gPage < PAGE_TIMING && gSearch.size() < 24
			&& (isalnum(static_cast<int>(wParam & 0xFF)) || wParam == '_' || (wParam == ' ' && !gSearch.empty())))
		{
			gSearch += static_cast<char>(tolower(static_cast<int>(wParam)));
			SetTab(gTab);
		}
		return true;

	case WM_MOUSEWHEEL:
		Ui::Pointer.moved = false;
		{
			gWheel -= GET_WHEEL_DELTA_WPARAM(wParam);
			const int steps = gWheel / WHEEL_DELTA;
			gWheel %= WHEEL_DELTA;
			const int count = static_cast<int>(gRows.size());
			if (!steps || !count)
				return true;

			const int distance = steps * ((GET_KEYSTATE_WPARAM(wParam) & MK_SHIFT) || count <= VisibleRows ? 1 : 3);
			if (count <= VisibleRows)
				SetRow(std::clamp(gRow + distance, 0, count - 1));
			else
			{
				const int offset = Ui::Pointer.IsOver(ListX, ListY + 4, ListWidth, VisibleRows * RowHeight)
					? int((Ui::Pointer.y - ListY - 4) / RowHeight) : gRow - gScroll;
				gScroll = std::clamp(gScroll + distance, 0, count - VisibleRows);
				gRow = gScroll + std::clamp(offset, 0, VisibleRows - 1);
			}
		}
		return true;
	}

	return false;
}

void Menu::Register()
{
	Ui::Pointer.x = PanelX + 220.0f;
	Ui::Pointer.y = ListY + 40.0f;

	// Virtual key code, 45 is Insert.
	gKey = Settings::Register("smn_menu_key", "45");

	// 36 is Home.
	gInfoKey = Settings::Register("smn_info_key", "36");

	G::Engine.pfnAddCommand("smn_menu", Toggle);
}
