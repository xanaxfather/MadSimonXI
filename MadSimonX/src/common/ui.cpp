#include "ui.hpp"

#include <algorithm>

#include "common/menu.hpp"
#include "common/outfits.hpp"

#include "utils/gfx.hpp"

Ui::Pointer_t Ui::Pointer;

bool Ui::IsOpen()
{
	return Menu::IsOpen() || Outfits::IsOpen();
}

bool Ui::Pointer_t::IsOver(float left, float top, float w, float h) const
{
	return x >= left && x < left + w && y >= top && y < top + h;
}

static void OnRawMouse(HWND hwnd, LPARAM lParam)
{
	RAWINPUT raw;
	UINT size = sizeof(raw);

	if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) == static_cast<UINT>(-1))
		return;

	if (raw.header.dwType != RIM_TYPEMOUSE || (raw.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE))
		return;

	if (!raw.data.mouse.lLastX && !raw.data.mouse.lLastY)
		return;

	auto &&p = Ui::Pointer;
	p.x = std::clamp(p.x + raw.data.mouse.lLastX / U::Gfx::Scale(), 0.0f, U::Gfx::Width() - 1.0f);
	p.y = std::clamp(p.y + raw.data.mouse.lLastY / U::Gfx::Scale(), 0.0f, U::Gfx::Height - 1.0f);
	p.moved = true;

	// The game does not recenter the real cursor while its camera is still, and
	// a click must not land outside of the window.
	if (GetForegroundWindow() == hwnd)
		SetCursorPos(G::Engine.GetWindowCenterX(), G::Engine.GetWindowCenterY());
}

Ui::Handled_t Ui::ProcessMouse(HWND hwnd, UINT msg, LPARAM lParam)
{
	switch (msg)
	{
	case WM_INPUT:
		OnRawMouse(hwnd, lParam);
		return PASS_ON; // Windows has to clean up after it

	case WM_LBUTTONDOWN:
	case WM_LBUTTONDBLCLK:
		Pointer.held = true;
		Pointer.clicked = true;
		return SWALLOW;

	// The state of the buttons comes with the movement as well. Releases go
	// through, the game may be waiting for one since before the screen was opened.
	case WM_LBUTTONUP:
		Pointer.held = false;
		return PASS_ON;
	case WM_MOUSEMOVE:
	case WM_RBUTTONDOWN:
	case WM_MBUTTONDOWN:
	case WM_XBUTTONDOWN:
		return SWALLOW;
	}

	return NOT_HANDLED;
}

void Ui::OnOpen()
{
	Pointer.held = false;
	Pointer.clicked = false;
	Pointer.moved = false;

	Run("-forward;-back;-moveleft;-moveright;-attack;-attack2;-jump;-duck;-use");
}

float Ui::Fade::Update(bool is_open, float close_time)
{
	// The time jumps back when a save is loaded.
	const float now = G::Engine.GetClientTime();
	const float passed = std::clamp(now - _last, 0.0f, 0.1f);
	_last = now;

	_opacity = std::clamp(_opacity + (is_open ? passed / Time : -passed / close_time), 0.0f, 1.0f);
	return _opacity;
}

void Ui::Run(const std::string &command)
{
	G::Engine.pfnClientCmd(const_cast<char *>((command + "\n").c_str()));
}

void Ui::PlaySound(const char *name)
{
	G::Engine.pfnPlaySoundByName(const_cast<char *>(name), 1.0f);
}

int Ui::ScrollTo(int row, int scroll, int visible)
{
	return std::clamp(scroll, max(row - visible + 1, 0), row);
}
