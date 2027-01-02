#include "draw.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <vector>

#include <d2d1helper.h>
#include <dwrite_3.h>
#include <wincodec.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

static ComPtr<ID2D1Factory> gFactory;
static ComPtr<IDWriteFactory> gWrite;
static ComPtr<IDWriteFontCollection> gFonts;
static ComPtr<IWICImagingFactory> gImages;

static ComPtr<ID2D1HwndRenderTarget> gWindowTarget;
static ComPtr<ID2D1RenderTarget> gTarget;
static std::map<std::wstring, ComPtr<ID2D1Bitmap>> gPictures;
static ComPtr<ID2D1BitmapBrush> gGrain;
static ComPtr<ID2D1Bitmap> gLogo;
static float gLogoInk; // Where its first letter begins, behind the smear

static float gScale = 1.0f, gAlpha = 1.0f;

// The font of the mod comes as a file. Without it, or on an old Windows, the one of Windows has to do.
static void LoadFonts()
{
	ComPtr<IDWriteFactory5> factory;
	ComPtr<IDWriteFontSetBuilder1> builder;
	if (FAILED(gWrite.As(&factory)) || FAILED(factory->CreateFontSetBuilder(&builder)))
		return;
	int count = 0;
	for (const auto name : { L"PublicSans-Regular.ttf", L"PublicSans-SemiBold.ttf" })
	{
		wchar_t path[MAX_PATH];
		ComPtr<IDWriteFontFile> file;
		if (GetFullPathNameW((std::wstring(L"cryoffear\\madsimon\\fonts\\") + name).c_str(), MAX_PATH, path, nullptr)
			&& SUCCEEDED(factory->CreateFontFileReference(path, nullptr, &file)) && SUCCEEDED(builder->AddFontFile(file.Get())))
			count++;
	}
	ComPtr<IDWriteFontSet> set;
	ComPtr<IDWriteFontCollection1> fonts;
	if (count == 2 && SUCCEEDED(builder->CreateFontSet(&set)) && SUCCEEDED(factory->CreateFontCollectionFromFontSet(set.Get(), &fonts)))
		gFonts = fonts;
}

bool Draw::Create()
{
	if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) || FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, gFactory.GetAddressOf()))
		|| FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown **>(gWrite.GetAddressOf())))
		|| FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&gImages))))
		return false;
	LoadFonts();
	return true;
}

static D2D1_COLOR_F Color(unsigned color)
{
	return D2D1::ColorF(color & 0xFFFFFF, (color >> 24) / 255.0f * gAlpha);
}

static ComPtr<ID2D1SolidColorBrush> Brush(unsigned color)
{
	ComPtr<ID2D1SolidColorBrush> brush;
	gTarget->CreateSolidColorBrush(Color(color), &brush);
	return brush;
}

// Pictures

static ComPtr<ID2D1Bitmap> FromPixels(const std::vector<unsigned> &pixels, int width, int height)
{
	ComPtr<ID2D1Bitmap> bitmap;
	gTarget->CreateBitmap(D2D1::SizeU(width, height), pixels.data(), width * 4,
		D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &bitmap);
	return bitmap;
}

// The logo belongs to the game, so it is read from there. Only the uncompressed kind, as it is one.
static void LoadLogo()
{
	std::ifstream file(L"cryoffear\\gfx\\vgui\\menu_logo.tga", std::ios::binary);
	const std::vector<unsigned char> data(std::istreambuf_iterator<char>(file), {});
	if (data.size() < 18 || data[2] != 2 || data[16] != 32)
		return;
	const int width = data[12] | data[13] << 8, height = data[14] | data[15] << 8;
	const size_t start = 18 + data[0];
	if (width <= 0 || height <= 0 || width > 4096 || height > 4096 || data.size() < start + static_cast<size_t>(width) * height * 4)
		return;

	std::vector<unsigned> pixels(static_cast<size_t>(width) * height);
	int ink = width;
	for (int y = 0; y < height; y++)
	{
		const unsigned char *from = &data[start + static_cast<size_t>(data[17] & 0x20 ? y : height - 1 - y) * width * 4];
		for (int x = 0; x < width; x++, from += 4)
		{
			const unsigned alpha = from[3];
			pixels[static_cast<size_t>(y) * width + x] = alpha << 24 | from[2] * alpha / 255 << 16 | from[1] * alpha / 255 << 8 | from[0] * alpha / 255;
			if (alpha > 200)
				ink = std::min(ink, x);
		}
	}
	gLogoInk = ink < width ? static_cast<float>(ink) : 0.0f;
	gLogo = FromPixels(pixels, width, height);
}

static void LoadGrain()
{
	constexpr int SIZE = 256;
	std::vector<unsigned> pixels(SIZE * SIZE);
	unsigned seed = 7;
	for (auto &pixel : pixels)
	{
		seed = seed * 1664525 + 1013904223;
		const unsigned alpha = (seed >> 24) % 15;
		pixel = alpha << 24 | (seed >> 16 & 1 ? alpha * 0x010101 : 0);
	}
	if (const auto bitmap = FromPixels(pixels, SIZE, SIZE))
		gTarget->CreateBitmapBrush(bitmap.Get(), D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_WRAP, D2D1_EXTEND_MODE_WRAP), &gGrain);
}

static void Forget()
{
	gPictures.clear();
	gGrain.Reset();
	gLogo.Reset();
	gTarget.Reset();
	gWindowTarget.Reset();
}

static void Start(float scale)
{
	gScale = scale;
	gAlpha = 1.0f;
	gTarget->BeginDraw();
	gTarget->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
	Draw::Move(1.0f, 0, 0, 0, 0);
	gTarget->Clear(D2D1::ColorF(0x050506));
	if (!gLogo)
		LoadLogo();
	if (!gGrain)
		LoadGrain();
}

bool Draw::Begin(HWND window, float scale)
{
	if (!gWindowTarget)
	{
		RECT size;
		GetClientRect(window, &size);
		if (FAILED(gFactory->CreateHwndRenderTarget(D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), 96.0f, 96.0f),
			D2D1::HwndRenderTargetProperties(window, D2D1::SizeU(size.right, size.bottom)), &gWindowTarget)))
			return false;
		gTarget = gWindowTarget;
	}
	if (gWindowTarget->CheckWindowState() & D2D1_WINDOW_STATE_OCCLUDED)
		return false;
	Start(scale);
	return true;
}

void Draw::End()
{
	if (gTarget->EndDraw() == D2DERR_RECREATE_TARGET)
		Forget(); // The driver was restarted, for example. The next picture makes all of it again.
}

void Draw::Resize(int width, int height)
{
	if (gWindowTarget)
		gWindowTarget->Resize(D2D1::SizeU(width, height));
}

bool Draw::IsHardware()
{
	return gTarget && gTarget->IsSupported(D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_HARDWARE));
}

bool Draw::SavePicture(const std::wstring &path, int width, int height, void (*paint)())
{
	ComPtr<IWICBitmap> bitmap;
	if (FAILED(gImages->CreateBitmap(width, height, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap))
		|| FAILED(gFactory->CreateWicBitmapRenderTarget(bitmap.Get(), D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), 96.0f, 96.0f), &gTarget)))
		return false;
	Start(1.0f);
	paint();
	if (FAILED(gTarget->EndDraw()))
		return false;

	ComPtr<IWICStream> stream;
	ComPtr<IWICBitmapEncoder> encoder;
	ComPtr<IWICBitmapFrameEncode> frame;
	WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
	return SUCCEEDED(gImages->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE))
		&& SUCCEEDED(gImages->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) && SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache))
		&& SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) && SUCCEEDED(frame->SetSize(width, height))
		&& SUCCEEDED(frame->SetPixelFormat(&format)) && SUCCEEDED(frame->WriteSource(bitmap.Get(), nullptr)) && SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}

static ID2D1Bitmap *FindPicture(const std::wstring &path)
{
	if (path.empty())
		return nullptr;
	const auto [it, is_new] = gPictures.try_emplace(path);
	if (is_new)
	{
		ComPtr<IWICBitmapDecoder> decoder;
		ComPtr<IWICBitmapFrameDecode> frame;
		ComPtr<IWICFormatConverter> pixels;
		if (SUCCEEDED(gImages->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder))
			&& SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(gImages->CreateFormatConverter(&pixels))
			&& SUCCEEDED(pixels->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
			gTarget->CreateBitmapFromWicBitmap(pixels.Get(), nullptr, &it->second);
	}
	return it->second.Get();
}

bool Draw::Picture(const std::wstring &path, const D2D1_RECT_F &rect, float alpha, float zoom, float dx, float dy)
{
	const auto bitmap = FindPicture(path);
	if (!bitmap)
		return false;
	const auto size = bitmap->GetSize();
	const float width = rect.right - rect.left, height = rect.bottom - rect.top;
	const float scale = std::max(width / size.width, height / size.height) * zoom;
	const float x = (rect.left + rect.right) * 0.5f + dx, y = (rect.top + rect.bottom) * 0.5f + dy;
	gTarget->PushAxisAlignedClip(rect, D2D1_ANTIALIAS_MODE_ALIASED);
	gTarget->DrawBitmap(bitmap, D2D1::RectF(x - size.width * scale * 0.5f, y - size.height * scale * 0.5f, x + size.width * scale * 0.5f, y + size.height * scale * 0.5f),
		alpha * gAlpha, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
	gTarget->PopAxisAlignedClip();
	return true;
}

bool Draw::Logo(float x, float y, float width)
{
	if (!gLogo)
		return false;
	const auto size = gLogo->GetSize();
	const float scale = width / size.width, left = x - gLogoInk * scale;
	gTarget->DrawBitmap(gLogo.Get(), D2D1::RectF(left, y, left + width, y + size.height * scale), gAlpha, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
	return true;
}

void Draw::Grain(const D2D1_RECT_F &rect)
{
	if (gGrain)
		gTarget->FillRectangle(rect, gGrain.Get());
}

// Shapes

void Draw::Fade(float alpha)
{
	gAlpha = alpha;
}

void Draw::Move(float scale, float x, float y, float dx, float dy)
{
	gTarget->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale, D2D1::Point2F(x, y)) * D2D1::Matrix3x2F::Translation(dx, dy) * D2D1::Matrix3x2F::Scale(gScale, gScale));
}

void Draw::Fill(const D2D1_RECT_F &rect, unsigned color)
{
	gTarget->FillRectangle(rect, Brush(color).Get());
}

void Draw::Frame(const D2D1_RECT_F &rect, unsigned color, float width)
{
	const float in = width * 0.5f;
	gTarget->DrawRectangle(D2D1::RectF(rect.left + in, rect.top + in, rect.right - in, rect.bottom - in), Brush(color).Get(), width);
}

void Draw::Shade(const D2D1_RECT_F &rect, D2D1_POINT_2F from, D2D1_POINT_2F to, std::initializer_list<D2D1_GRADIENT_STOP> stops)
{
	ComPtr<ID2D1GradientStopCollection> list;
	ComPtr<ID2D1LinearGradientBrush> brush;
	if (SUCCEEDED(gTarget->CreateGradientStopCollection(stops.begin(), static_cast<UINT32>(stops.size()), &list))
		&& SUCCEEDED(gTarget->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(from, to), D2D1::BrushProperties(gAlpha), list.Get(), &brush)))
		gTarget->FillRectangle(rect, brush.Get());
}

void Draw::Arrow(float x, float y, unsigned color)
{
	ComPtr<ID2D1PathGeometry> path;
	ComPtr<ID2D1GeometrySink> sink;
	if (FAILED(gFactory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink)))
		return;
	sink->BeginFigure(D2D1::Point2F(x - 4.0f, y + 2.0f), D2D1_FIGURE_BEGIN_FILLED);
	sink->AddLine(D2D1::Point2F(x, y - 2.5f));
	sink->AddLine(D2D1::Point2F(x + 4.0f, y + 2.0f));
	sink->EndFigure(D2D1_FIGURE_END_CLOSED);
	if (SUCCEEDED(sink->Close()))
		gTarget->FillGeometry(path.Get(), Brush(color).Get());
}

// Text

static ComPtr<IDWriteTextLayout> Layout(const std::wstring &text, const Draw::Text_t &how)
{
	const bool is_heading = how.weight == Draw::HEADING;
	ComPtr<IDWriteTextFormat> format;
	ComPtr<IDWriteTextLayout> layout;
	if (FAILED(gWrite->CreateTextFormat(is_heading ? L"Arial" : gFonts ? L"Public Sans" : L"Segoe UI", is_heading ? nullptr : gFonts.Get(),
		is_heading ? DWRITE_FONT_WEIGHT_BOLD : how.weight == Draw::BOLD ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
		DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, how.size, L"en-us", &format)))
		return nullptr;
	if (how.line > 0.0f)
		format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, how.line, how.line * 0.8f);
	if (how.is_one_line)
	{
		ComPtr<IDWriteInlineObject> dots;
		const DWRITE_TRIMMING trimming = { DWRITE_TRIMMING_GRANULARITY_CHARACTER };
		format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
		if (SUCCEEDED(gWrite->CreateEllipsisTrimmingSign(format.Get(), &dots)))
			format->SetTrimming(&trimming, dots.Get());
	}
	format->SetTextAlignment(how.is_centered ? DWRITE_TEXT_ALIGNMENT_CENTER : how.is_right ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
	gWrite->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), format.Get(), how.width, 1000.0f, &layout);
	return layout;
}

D2D1_SIZE_F Draw::Measure(const std::wstring &text, const Text_t &how)
{
	DWRITE_TEXT_METRICS size = {};
	if (const auto layout = Layout(text, how))
		layout->GetMetrics(&size);
	return D2D1::SizeF(size.width, size.height);
}

D2D1_SIZE_F Draw::Text(const std::wstring &text, float x, float y, const Text_t &how)
{
	const auto layout = Layout(text, how);
	if (!layout)
		return {};
	if (how.is_exact)
	{
		DWRITE_OVERHANG_METRICS over;
		if (SUCCEEDED(layout->GetOverhangMetrics(&over)))
			x += over.left; // Below 0 when the ink begins inside
	}
	if (how.is_smeared)
		for (int i = 1; i <= 7; i++)
		{
			const auto faint = Brush((how.color & 0xFFFFFF) | static_cast<unsigned>(36 - i * 4) << 24);
			for (const float way : { -2.0f, 2.0f })
				gTarget->DrawTextLayout(D2D1::Point2F(x + way * i, y), layout.Get(), faint.Get());
		}
	gTarget->DrawTextLayout(D2D1::Point2F(x, y), layout.Get(), Brush(how.color).Get());
	DWRITE_TEXT_METRICS size;
	layout->GetMetrics(&size);
	return D2D1::SizeF(size.width, size.height);
}
