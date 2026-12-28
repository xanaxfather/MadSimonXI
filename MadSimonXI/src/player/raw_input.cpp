#include "raw_input.hpp"

#include "core/global.hpp"

#include "common/console_commands.hpp"
#include "common/ui.hpp"

// What the mouse has moved since the game last asked
static LONG gX, gY;

// Tablets, remote desktops and virtual machines tell where they are, not how far they went.
static POINT gPlace;
static bool gHasPlace;

bool RawInput::Listen(HWND window, bool enable)
{
	RAWINPUTDEVICE device = {};
	device.usUsagePage = 0x01;
	device.usUsage = 0x02;
	device.dwFlags = enable ? 0 : RIDEV_REMOVE;
	device.hwndTarget = enable ? window : nullptr;

	return RegisterRawInputDevices(&device, 1, sizeof(device)) == TRUE;
}

bool RawInput::IsOn()
{
	return C::m_rawinput && C::m_rawinput->value > 0.0f;
}

static void Add(const RAWMOUSE &mouse)
{
	if (!(mouse.usFlags & MOUSE_MOVE_ABSOLUTE))
	{
		gHasPlace = false;
		gX += mouse.lLastX;
		gY += mouse.lLastY;
		return;
	}

	const bool is_whole = (mouse.usFlags & MOUSE_VIRTUAL_DESKTOP) != 0;
	const POINT place = {
		MulDiv(mouse.lLastX, GetSystemMetrics(is_whole ? SM_CXVIRTUALSCREEN : SM_CXSCREEN), 65535),
		MulDiv(mouse.lLastY, GetSystemMetrics(is_whole ? SM_CYVIRTUALSCREEN : SM_CYSCREEN), 65535),
	};

	if (gHasPlace)
	{
		gX += place.x - gPlace.x;
		gY += place.y - gPlace.y;
	}
	gPlace = place;
	gHasPlace = true;
}

void RawInput::Process(UINT msg, WPARAM wParam, LPARAM lParam)
{
	if (msg != WM_INPUT || !IsOn())
		return;

	RAWINPUT input;
	UINT size = sizeof(input);
	const UINT received = GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, &input, &size, sizeof(RAWINPUTHEADER));

	if (received != static_cast<UINT>(-1) && received >= sizeof(RAWINPUTHEADER) && input.header.dwType == RIM_TYPEMOUSE)
		Add(input.data.mouse);
}

void RawInput::Move()
{
	if (!IsOn())
		return;

	// The game has read its messages at the start of the frame. The mouse has moved since
	// then, and a fast one has sent many of them. Our menu gets its own the normal way.
	if (!Ui::IsOpen())
	{
		MSG msg;
		for (int i = 0; i < 1000 && PeekMessageA(&msg, nullptr, WM_INPUT, WM_INPUT, PM_REMOVE | PM_QS_INPUT); i++)
		{
			Process(msg.message, msg.wParam, msg.lParam);
			DefWindowProcA(msg.hwnd, msg.message, msg.wParam, msg.lParam);
		}

		if (!P::gameui->IsGameUIActive())
		{
			*P::mx_accum += gX;
			*P::my_accum += gY;
		}
	}
	gX = gY = 0;
}

void RawInput::AfterMove()
{
	// The game leaves it there while something else has the mouse, like the inventory. The
	// view then jumped when that was closed.
	if (IsOn())
		*P::mx_accum = *P::my_accum = 0;
}
