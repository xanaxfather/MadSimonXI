#include "fake.hpp"

#include <Windows.h>
#include <gl/GL.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <wincodec.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <thread>

#include "speed/stutter_log.hpp"
#include "utils/gfx_internal.hpp"

#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "shell32.lib")

using namespace Chaos;
using namespace U::Gfx;

float Fake::Px()
{
	// 96 if the game does not know of the size of the letters. Windows enlarges its picture then
	static const int s_dots = []
	{
		const HDC dc = GetDC(nullptr);
		const int dots = GetDeviceCaps(dc, LOGPIXELSY);
		ReleaseDC(nullptr, dc);
		return std::clamp(dots, 96, 288);
	}();
	return s_dots / 96.0f / Scale();
}

// The font in real pixels
static int Size(int pixels) { return max(static_cast<int>(roundf(pixels * Fake::Px() * Scale())), 6); }

void Fake::Label(float x, float y, const char *text, int pixels, const Color &color, Face_t face) { PlainText(x, y, text, Size(pixels), color, face); }

float Fake::LabelWidth(const char *text, int pixels, Face_t face) { return PlainWidth(text, Size(pixels), face); }

void Fake::Middle(float y, const char *text, int pixels, const Color &color, Face_t face) { Label((Width() - LabelWidth(text, pixels, face)) / 2.0f, y, text, pixels, color, face); }

void Fake::Round(float x, float y, float w, float h, float radius, const Color &color, float alpha)
{
	const float step = 1.0f / Scale();
	Rect(x, y + radius, w, h - radius * 2.0f, color, alpha);
	for (float at = 0.0f; at < radius; at += step)
	{
		const float up = radius - at - step * 0.5f, in = radius - sqrtf(max(radius * radius - up * up, 0.0f));
		Rect(x + in, y + at, w - in * 2.0f, step, color, alpha);
		Rect(x + in, y + h - at - step, w - in * 2.0f, step, color, alpha);
	}
}

// Icons

static void DrawIconInto(Texture_t &to, HICON icon, int size, UINT step = 0)
{
	if (!icon)
		return;
	BITMAPINFO info{};
	info.bmiHeader = { sizeof(BITMAPINFOHEADER), size, -size, 1, 32, BI_RGB };
	BYTE *bits = nullptr;
	const HDC dc = CreateCompatibleDC(nullptr);
	const HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, reinterpret_cast<void **>(&bits), nullptr, 0);
	if (bitmap && bits)
	{
		const auto before = SelectObject(dc, bitmap);
		memset(bits, 0, size * size * 4);
		if (DrawIconEx(dc, 0, 0, icon, size, size, step, nullptr, DI_NORMAL))
		{
			GdiFlush();
			std::vector<BYTE> pixels(size * size * 4);
			bool is_there = false;
			for (int i = 0; i < size * size; i++)
			{
				// Its colors are multiplied with how solid it is, and blue goes first
				const int a = bits[i * 4 + 3];
				is_there |= a > 0;
				for (int k = 0; k < 3; k++)
					pixels[i * 4 + k] = static_cast<BYTE>(a ? min(bits[i * 4 + 2 - k] * 255 / a, 255) : 0);
				pixels[i * 4 + 3] = static_cast<BYTE>(a);
			}
			if (!is_there)
			{
				// An old icon without it. What a white background shines through is not part of it
				memset(bits, 255, size * size * 4);
				DrawIconEx(dc, 0, 0, icon, size, size, step, nullptr, DI_NORMAL);
				GdiFlush();
				const std::vector<BYTE> white(bits, bits + size * size * 4);
				memset(bits, 0, size * size * 4);
				DrawIconEx(dc, 0, 0, icon, size, size, step, nullptr, DI_NORMAL);
				GdiFlush();
				for (int i = 0; i < size * size; i++)
				{
					for (int k = 0; k < 3; k++)
						pixels[i * 4 + k] = bits[i * 4 + 2 - k];
					pixels[i * 4 + 3] = static_cast<BYTE>(255 - std::clamp(white[i * 4 + 1] - bits[i * 4 + 1], 0, 255));
				}
			}
			Upload(to, size, size, pixels.data());
		}
		SelectObject(dc, before);
	}
	DeleteObject(bitmap);
	DeleteDC(dc);
}

static HICON StockIcon(SHSTOCKICONID id)
{
	SHSTOCKICONINFO info{ sizeof(info) };
	return SUCCEEDED(SHGetStockIconInfo(id, SHGSI_ICON | SHGSI_LARGEICON, &info)) ? info.hIcon : nullptr;
}

static const Texture_t &GetIcon(int icon)
{
	static Texture_t s_icons[Fake::ICON_COUNT];
	static bool s_known[Fake::ICON_COUNT];
	auto &texture = s_icons[icon];
	if (s_known[icon])
		return texture;
	s_known[icon] = true;

	const int big = static_cast<int>(32 * Fake::Px() * Scale() + 0.5f);
	if (icon >= Fake::ICON_POINTER)
	{
		const LPWSTR name = icon == Fake::ICON_POINTER ? IDC_ARROW : icon == Fake::ICON_HAND ? IDC_HAND : IDC_WAIT;
		DrawIconInto(texture, LoadCursorW(nullptr, name), big, icon >= Fake::ICON_BUSY ? icon - Fake::ICON_BUSY : 0);
		return texture;
	}

	HICON handle = nullptr;
	if (icon == Fake::ICON_GAME)
	{
		char path[MAX_PATH];
		GetModuleFileNameA(nullptr, path, MAX_PATH);
		ExtractIconExA(path, 0, &handle, nullptr, 1);
		if (!handle) // The exe has none, its shortcut takes this one
			handle = static_cast<HICON>(LoadImageA(nullptr, (std::string(G::Engine.pfnGetGameDirectory()) + "/coficon.ico").c_str(), IMAGE_ICON, 48, 48, LR_LOADFROMFILE));
	}
	else
	{
		static const SHSTOCKICONID c_ids[] = { SIID_ERROR, SIID_WARNING, SIID_INFO, SIID_RECYCLERFULL, SIID_FOLDER, SIID_DESKTOPPC, SIID_SHIELD };
		handle = StockIcon(c_ids[icon]);
	}
	DrawIconInto(texture, handle, big);
	if (handle)
		DestroyIcon(handle);
	return texture;
}

static void DrawWhite(const Texture_t &texture, float x, float y, float w, float h)
{
	SetColor(White, 1.0f);
	DrawTexture(texture, ToPixels(x), ToPixels(y), w * Scale(), h * Scale());
}

void Fake::Icon(Icon_t icon, float x, float y, float size)
{
	if (const auto &texture = GetIcon(icon); texture.id)
		DrawWhite(texture, x, y, size, size);
}

void Fake::Pointer(float x, float y, bool is_busy)
{
	const int step = static_cast<int>(G::Engine.GetClientTime() * 30.0f) % 18;
	const auto &texture = GetIcon(is_busy ? ICON_BUSY + step : ICON_POINTER);
	if (!texture.id)
		return Cursor(x, y);
	// The picture of the pointer begins at its tip, the one of the ring in its middle
	const float size = 32.0f * Px(), back = is_busy ? size * 0.5f : 0.0f;
	DrawWhite(texture, x - back, y - back, size, size);
}

void Fake::Spinner(float x, float y, float radius, float t, float dot)
{
	// Five dots that start one after another, slow at the top and fast at the bottom
	for (int i = 0; i < 5; i++)
	{
		const float part = fmodf(t / 4.6f - i * 0.036f + 1.0f, 1.0f) * 2.6f;
		if (part > 2.0f || t < i * 0.17f)
			continue;
		const float turn = part - sinf(part * 6.2832f) * 0.09f, a = turn * 6.2832f + 1.5708f;
		Round(x + cosf(a) * radius - dot * 0.5f, y + sinf(a) * radius - dot * 0.5f, dot, dot, dot * 0.5f, White, min((2.0f - part) * 6.0f, 1.0f));
	}
}

// This PC

const char *Fake::Exe()
{
	static const std::string s_name = []
	{
		char path[MAX_PATH] = "";
		GetModuleFileNameA(nullptr, path, MAX_PATH);
		const std::string all = path;
		return all.substr(all.find_last_of("/\\") + 1);
	}();
	return s_name.c_str();
}

std::string Fake::Path(const char *file)
{
	char path[MAX_PATH] = "";
	GetModuleFileNameA(nullptr, path, MAX_PATH);
	const std::string all = path;
	return all.substr(0, all.find_last_of("/\\") + 1) + file;
}

bool Fake::IsNewWindows()
{
	static const bool s_is_new = []
	{
		RTL_OSVERSIONINFOW info{ sizeof(info) };
		const auto get = reinterpret_cast<LONG(WINAPI *)(RTL_OSVERSIONINFOW *)>(GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlGetVersion"));
		return get && !get(&info) && info.dwBuildNumber >= 26100;
	}();
	return s_is_new;
}

bool Fake::IsLight()
{
	static const bool s_is_light = []
	{
		DWORD value = 1, size = sizeof(value);
		RegGetValueA(HKEY_CURRENT_USER, "Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", "SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &size);
		return value != 0;
	}();
	return s_is_light;
}

const char *Fake::Driver()
{
	static const char *const s_name = []
	{
		const auto get = reinterpret_cast<decltype(&::glGetString)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glGetString"));
		const char *vendor = get ? reinterpret_cast<const char *>(get(GL_VENDOR)) : nullptr;
		return !vendor || strstr(vendor, "NVIDIA") ? "nvlddmkm.sys" : strstr(vendor, "Intel") ? "igdkmd64.sys" : "amdkmdag.sys";
	}();
	return s_name;
}

std::string Fake::Clock(bool is_date)
{
	char text[64] = "";
	is_date ? GetDateFormatA(LOCALE_USER_DEFAULT, DATE_SHORTDATE, nullptr, nullptr, text, sizeof(text)) : GetTimeFormatA(LOCALE_USER_DEFAULT, TIME_NOSECONDS, nullptr, nullptr, text, sizeof(text));
	return text;
}

std::vector<std::string> Fake::Slots()
{
	std::vector<std::string> names;
	for (int i = 1; i <= 5; i++)
	{
		std::ifstream file(std::string(G::Engine.pfnGetGameDirectory()) + "/SAVE/saveinfo" + std::to_string(i) + ".cof");
		std::string line;
		if (file)
			std::getline(file, line);
		while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
			line.pop_back();
		names.push_back(line);
	}
	return names;
}

// The desktop

namespace
{
	std::atomic<int> gLoading; // 1 while it loads, 2 when it is there
	std::vector<BYTE> gPaper;
	UINT gPaperWidth, gPaperHeight;

	void ReadPaper()
	{
		wchar_t path[MAX_PATH] = L"";
		SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, path, 0);
		const bool is_started = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));

		IWICImagingFactory *factory = nullptr;
		IWICBitmapDecoder *decoder = nullptr;
		IWICBitmapFrameDecode *frame = nullptr;
		IWICBitmapScaler *scaler = nullptr;
		IWICFormatConverter *converter = nullptr;
		UINT w = 0, h = 0;
		if (path[0] && SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))
			&& SUCCEEDED(factory->CreateDecoderFromFilename(path, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder))
			&& SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&w, &h)) && w && h)
		{
			const float smaller = min(1.0f, 1920.0f / max(w, h));
			w = max(static_cast<UINT>(w * smaller), 1u);
			h = max(static_cast<UINT>(h * smaller), 1u);
			if (SUCCEEDED(factory->CreateBitmapScaler(&scaler)) && SUCCEEDED(scaler->Initialize(frame, w, h, WICBitmapInterpolationModeFant))
				&& SUCCEEDED(factory->CreateFormatConverter(&converter))
				&& SUCCEEDED(converter->Initialize(scaler, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
			{
				std::vector<BYTE> pixels(w * h * 4);
				if (SUCCEEDED(converter->CopyPixels(nullptr, w * 4, static_cast<UINT>(pixels.size()), pixels.data())))
				{
					gPaper = std::move(pixels);
					gPaperWidth = w;
					gPaperHeight = h;
				}
			}
		}
		for (IUnknown *object : std::initializer_list<IUnknown *>{ converter, scaler, frame, decoder, factory })
			if (object)
				object->Release();
		if (is_started)
			CoUninitialize();
		gLoading = 2;
	}
}

void Fake::LoadWallpaper()
{
	int none = 0;
	if (gLoading.compare_exchange_strong(none, 1))
		std::thread(ReadPaper).detach();
}

bool Fake::Wallpaper()
{
	static Texture_t s_texture;
	if (gLoading == 2 && !gPaper.empty())
	{
		Upload(s_texture, gPaperWidth, gPaperHeight, gPaper.data());
		std::vector<BYTE>().swap(gPaper);
	}
	if (!s_texture.id)
		return false;

	// Fills the screen, what is too much is cut off on both sides
	const float w = Width() * Scale(), h = Height * Scale();
	const float shape = w / h, own = static_cast<float>(s_texture.w) / s_texture.h;
	const float cut_x = own > shape ? (1.0f - shape / own) * 0.5f : 0.0f, cut_y = own < shape ? (1.0f - own / shape) * 0.5f : 0.0f;
	SetColor(White, 1.0f);
	DrawTexture(s_texture, 0.0f, 0.0f, w, h, cut_x, cut_y, 1.0f - cut_x, 1.0f - cut_y);
	return true;
}

// Windows

Fake::Box_t Fake::Message(const char *title, Icon_t icon, const std::vector<std::string> &lines, const std::vector<const char *> &buttons, int hot, float width, float dx, float dy)
{
	const float px = Px();
	float text_wide = 0.0f;
	for (const auto &line : lines)
		text_wide = max(text_wide, LabelWidth(line.c_str(), 12));
	const float left = icon < ICON_COUNT ? 68.0f * px : 14.0f * px;

	Box_t box{};
	box.w = max(max(width * px, left + text_wide + 38.0f * px), max(LabelWidth(title, 12) + 80.0f * px, (buttons.size() * 96.0f + 24.0f) * px));
	const float body = max(lines.size() * 16.0f + 50.0f, 84.0f) * px, foot = buttons.empty() ? 0.0f : 48.0f * px;
	box.h = 31.0f * px + body + foot;
	box.x = roundf((Width() - box.w) / 2.0f + dx);
	box.y = roundf((Height - box.h) / 2.0f + dy);

	const float r = IsNewWindows() ? 8.0f * px : 0.0f;
	for (int i = 6; i > 0; i--)
		Round(box.x - i * px, box.y - i * px + 4.0f * px, box.w + 2.0f * i * px, box.h + 2.0f * i * px, r + i * px, Color(0, 0, 0), 0.05f);
	Round(box.x - px, box.y - px, box.w + 2.0f * px, box.h + 2.0f * px, r + px, Color(120, 120, 120), 0.8f);
	Round(box.x, box.y, box.w, box.h, r, Color(255, 255, 255));
	if (foot > 0.0f)
	{
		Rect(box.x, box.y + box.h - foot, box.w, foot - r, Color(240, 240, 240), 1.0f);
		Rect(box.x + r, box.y + box.h - r, box.w - r * 2.0f, r, Color(240, 240, 240), 1.0f);
	}

	Label(box.x + 10.0f * px, box.y + 8.0f * px, title, 12, Color(0, 0, 0));
	// The cross is two lines, no letter
	for (int i = 0; i < 10; i++)
	{
		const float x = box.x + box.w - 27.0f * px + i * px, y = box.y + 11.0f * px;
		Rect(x, y + i * px, px, px, Color(40, 40, 40), 0.9f);
		Rect(x, y + (9 - i) * px, px, px, Color(40, 40, 40), 0.9f);
	}

	const float text_top = box.y + 31.0f * px + (body - lines.size() * 16.0f * px) / 2.0f;
	if (icon < ICON_COUNT)
		Icon(icon, box.x + 24.0f * px, lines.size() > 2 ? text_top : box.y + 31.0f * px + (body - 32.0f * px) / 2.0f, 32.0f * px);
	for (size_t i = 0; i < lines.size(); i++)
		Label(box.x + left, text_top + i * 16.0f * px, lines[i].c_str(), 12, Color(0, 0, 0));

	for (size_t i = 0; i < buttons.size() && i < 3; i++)
	{
		const float w = 86.0f * px, h = 24.0f * px, x = box.x + box.w - (buttons.size() - i) * 95.0f * px - 4.0f * px, y = box.y + box.h - foot + 12.0f * px;
		const bool is_hot = hot == static_cast<int>(i), is_first = i == 0;
		const float corner = IsNewWindows() ? 4.0f * px : 0.0f;
		Round(x - px, y - px, w + 2.0f * px, h + 2.0f * px, corner + px, is_hot || is_first ? Color(0, 103, 192) : Color(208, 208, 208));
		Round(x, y, w, h, corner, is_hot ? Color(224, 238, 249) : Color(253, 253, 253));
		Label(x + (w - LabelWidth(buttons[i], 12)) / 2.0f, y + 4.0f * px, buttons[i], 12, Color(0, 0, 0));
		box.buttons[i] = Vector(x + w * 0.55f, y + h * 0.5f, 0.0f);
	}
	return box;
}

void Fake::Toast(const Run_t &r, float start, float end, Icon_t icon, const char *app, const char *title, const char *text)
{
	if (r.t < start || r.t > end)
		return;
	const float px = Px(), w = 364.0f * px, h = 116.0f * px;
	const float in = std::clamp((r.t - start) / 0.25f, 0.0f, 1.0f), out = std::clamp((end - r.t) / 0.2f, 0.0f, 1.0f);
	const float slide = 1.0f - in * (2.0f - in) + (1.0f - out);
	const float x = Width() - w - 16.0f * px + slide * (w + 20.0f * px), y = Height - h - 64.0f * px;
	const bool is_light = IsLight();
	const Color ink = is_light ? Color(26, 26, 26) : Color(255, 255, 255), dim = is_light ? Color(96, 96, 96) : Color(200, 200, 200);
	const float corner = IsNewWindows() ? 8.0f * px : 0.0f;

	Round(x - px, y - px, w + 2.0f * px, h + 2.0f * px, corner + px, is_light ? Color(190, 190, 190) : Color(16, 16, 16), 0.9f);
	Round(x, y, w, h, corner, is_light ? Color(242, 242, 242) : Color(36, 36, 36), 0.98f);
	Icon(icon, x + 16.0f * px, y + 12.0f * px, 16.0f * px);
	Label(x + 40.0f * px, y + 11.0f * px, app, 12, ink);
	Label(x + w - 54.0f * px, y + 11.0f * px, "...", 12, dim);
	Label(x + w - 26.0f * px, y + 10.0f * px, "x", 13, dim);
	Label(x + 16.0f * px, y + 42.0f * px, title, 14, ink, FACE_SYSTEM_BOLD);

	// Two lines at most
	std::string line;
	float at = y + 63.0f * px;
	for (const char *word = text; *word;)
	{
		const char *stop = strchr(word, ' ');
		const std::string next(word, stop ? stop - word + 1 : strlen(word));
		if (!line.empty() && LabelWidth((line + next).c_str(), 14) > w - 32.0f * px)
		{
			Label(x + 16.0f * px, at, line.c_str(), 14, dim);
			at += 19.0f * px;
			line.clear();
		}
		line += next;
		word += next.size();
	}
	Label(x + 16.0f * px, at, line.c_str(), 14, dim);
}

void Fake::WindowsSound(const char *name)
{
	// Not louder than somebody who has turned the game off wants it
	if (G::Engine.pfnGetCvarFloat("volume") < 0.05f)
		return;
	char path[MAX_PATH] = "";
	if (GetWindowsDirectoryA(path, MAX_PATH))
		PlaySoundA((std::string(path) + "\\Media\\" + name + ".wav").c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
}

void Fake::Hang(float seconds)
{
	const Stutter::Span span(Stutter::EVENT);
	Sleep(static_cast<DWORD>(std::clamp(seconds, 0.0f, 0.9f) * 1000.0f));
}

Vector Fake::Glide(const Vector &from, const Vector &to, float part)
{
	part = std::clamp(part, 0.0f, 1.0f);
	// Fast at first, then it looks for the button. And never in a straight line
	const float eased = 1.0f - powf(1.0f - part, 3.2f);
	const Vector way = to - from;
	return from + way * eased + Vector(-way.y, way.x, 0.0f) * (0.06f * sinf(part * 3.1416f) * (1.0f - part));
}
