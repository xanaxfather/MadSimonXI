#include "report.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include <Windows.h>
#include <objidl.h>
#include <shellapi.h>

namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>

#include "black_box.hpp"
#include "core/global.hpp"
#include "crash.hpp"
#include "outside.hpp"
#include "session_log.hpp"
#include "text_log.hpp"
#include "utils/file_utils.hpp"
#include "utils/gfx.hpp"
#include "utils/text_utils.hpp"

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "shell32.lib")

using U::Text::Format;
namespace fs = std::filesystem;

constexpr size_t REPORTS = 10; // Only the last ones are kept

//
// A zip without any compression. That needs no library, and only the pictures are big.
//

class Zip_t
{
public:
	explicit Zip_t(const fs::path &path) : m_file(path, std::ios::binary) {}

	void Add(const std::string &name, const std::string &data)
	{
		const auto at = static_cast<uint32_t>(m_file.tellp());
		std::string head = Common(name, data);
		m_file << "PK\3\4" << head << name << data;
		m_index += "PK\1\2" + Number(20, 2) + head + Number(0, 2) + Number(0, 2) + Number(0, 2) + Number(0, 4) + Number(at, 4) + name;
		m_count++;
	}

	bool Finish()
	{
		const auto at = static_cast<uint32_t>(m_file.tellp());
		m_file << m_index << "PK\5\6" << Number(0, 4) << Number(m_count, 2) << Number(m_count, 2) << Number(static_cast<uint32_t>(m_index.size()), 4) << Number(at, 4) << Number(0, 2);
		m_file.close();
		return !m_file.fail();
	}

private:
	static std::string Number(uint32_t value, int bytes) { return std::string(reinterpret_cast<const char *>(&value), bytes); }

	static uint32_t Crc(const std::string &data)
	{
		uint32_t table[256];
		for (uint32_t i = 0; i < 256; i++)
		{
			uint32_t c = i;
			for (int k = 0; k < 8; k++)
				c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
			table[i] = c;
		}
		uint32_t crc = ~0u;
		for (const char c : data)
			crc = table[(crc ^ static_cast<BYTE>(c)) & 255] ^ (crc >> 8);
		return ~crc;
	}

	// The part that both lists have: version, flags, method, time, date, crc, sizes, name, extra
	static std::string Common(const std::string &name, const std::string &data)
	{
		SYSTEMTIME now;
		GetLocalTime(&now);
		const auto size = Number(static_cast<uint32_t>(data.size()), 4);
		return Number(20, 2) + Number(0, 2) + Number(0, 2) + Number(now.wHour << 11 | now.wMinute << 5 | now.wSecond / 2, 2) + Number((now.wYear - 1980) << 9 | now.wMonth << 5 | now.wDay, 2)
			+ Number(Crc(data), 4) + size + size + Number(static_cast<uint32_t>(name.size()), 2) + Number(0, 2);
	}

	std::ofstream m_file;
	std::string m_index;
	uint32_t m_count = 0;
};

//
// What nobody has to know
//

static void Cover(std::string &text, const std::string &name, size_t step)
{
	const auto is_same = [&](size_t at)
	{
		for (size_t i = 0; i < name.size(); i++)
			if (tolower(static_cast<BYTE>(text[at + i * step])) != tolower(static_cast<BYTE>(name[i])) || (step == 2 && text[at + i * step + 1]))
				return false;
		return true;
	};
	const int first = tolower(static_cast<BYTE>(name[0]));
	for (size_t at = 0; at + name.size() * step <= text.size(); at++)
		if (tolower(static_cast<BYTE>(text[at])) == first && is_same(at))
			for (size_t i = 0; i < name.size(); i++)
				text[at + i * step] = '*';
}

// The same length, so a crash dump still works afterwards.
static std::string Anonymous(std::string text, const std::vector<std::string> &names, bool is_binary)
{
	for (const auto &name : names)
	{
		Cover(text, name, 1);
		if (is_binary)
			Cover(text, name, 2);
	}
	// Numbers of Steam accounts, also in the dump
	for (size_t at = 0; (at = text.find("7656119", at)) != std::string::npos; at += 7)
		if (at + 17 <= text.size() && std::all_of(text.begin() + at, text.begin() + at + 17, [](char c) { return c >= '0' && c <= '9'; }))
			std::fill_n(text.begin() + at, 17, '*');
	for (size_t at = 0; (at = text.find("STEAM_", at)) != std::string::npos; at += 6)
		for (size_t i = at + 6; i < text.size() && (isdigit(static_cast<BYTE>(text[i])) || text[i] == ':'); i++)
			text[i] = '*';
	if (is_binary)
		return text;

	// Addresses of computers: four numbers with points, and no more
	for (size_t at = 0; at < text.size();)
	{
		if (!isdigit(static_cast<BYTE>(text[at])))
		{
			at++;
			continue;
		}
		size_t end = at;
		int points = 0;
		for (; end < text.size() && (isdigit(static_cast<BYTE>(text[end])) || (text[end] == '.' && end + 1 < text.size() && isdigit(static_cast<BYTE>(text[end + 1])))); end++)
			points += text[end] == '.';
		const auto number = text.substr(at, end - at);
		if (points == 3 && !number.starts_with("1.0.") && !number.starts_with("10.0."))  // Versions of this tool and of Windows look the same
			for (size_t i = at; i < end; i++)
				if (text[i] != '.')
					text[i] = '*';
		at = end;
	}
	return text;
}

static std::vector<std::string> Names()
{
	std::vector<std::string> names;
	const auto add = [&](const char *name)
	{
		// These say nothing about anybody, and are in every other line.
		static constexpr const char *c_plain[] = { "player", "simon", "unnamed", "computer", "user", "admin", "windows", "desktop", "gamer" };
		if (name && strlen(name) >= 3 && std::ranges::none_of(c_plain, [&](const char *plain) { return !_stricmp(name, plain); }))
			names.push_back(name);
	};
	char text[256];
	DWORD size = sizeof(text);
	if (GetUserNameA(text, &size))
		add(text);
	size = sizeof(text);
	if (GetComputerNameA(text, &size))
		add(text);
	if (GetEnvironmentVariableA("USERPROFILE", text, sizeof(text)) && strrchr(text, '\\'))
		add(strrchr(text, '\\') + 1);
	if (const auto own = G::Engine.pfnGetCvarString(const_cast<char *>("name")))
		add(own);
	for (int i = 1; i <= G::Engine.GetMaxClients(); i++)
	{
		hud_player_info_t info {};
		G::Engine.pfnGetPlayerInfo(i, &info);
		add(info.name);
	}
	return names;
}

//
// Files
//

static std::string Read(const fs::path &path, size_t most = 64 << 20)
{
	std::ifstream file(path, std::ios::binary);
	std::string data;
	if (!file)
		return data;
	file.seekg(0, std::ios::end);
	const auto size = static_cast<size_t>(file.tellg());
	file.seekg(size > most ? size - most : 0);
	data.resize(min(size, most));
	file.read(data.data(), data.size());
	return data;
}

static std::vector<fs::path> Newest(const fs::path &folder, size_t most, auto fits)
{
	std::vector<std::pair<fs::file_time_type, fs::path>> found;
	std::error_code error;
	for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error))
		if (std::error_code bad; it->is_regular_file(bad) && fits(it->path()))
			found.emplace_back(it->last_write_time(bad), it->path());
	std::ranges::sort(found, std::greater());
	std::vector<fs::path> files;
	for (size_t i = 0; i < min(found.size(), most); i++)
		files.push_back(found[i].second);
	return files;
}

// The pictures of the game are about 11 MB each.
static std::string Jpeg(const fs::path &path)
{
	std::unique_ptr<Gdiplus::Bitmap> picture;
	std::string data;
	if (path.extension() == ".tga")
	{
		data = Read(path);
		if (data.size() < 18)
			return "";
		const auto head = reinterpret_cast<const BYTE *>(data.data());
		const int w = head[12] | head[13] << 8, h = head[14] | head[15] << 8, size = head[16] / 8, start = 18 + head[0];
		if (size < 3 || data.size() < static_cast<size_t>(start) + w * h * size)
			return "";
		picture = std::make_unique<Gdiplus::Bitmap>(w, h, PixelFormat24bppRGB);
		Gdiplus::BitmapData to;
		Gdiplus::Rect all(0, 0, w, h);
		if (picture->LockBits(&all, Gdiplus::ImageLockModeWrite, PixelFormat24bppRGB, &to) != Gdiplus::Ok)
			return "";
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++)
				memcpy(static_cast<BYTE *>(to.Scan0) + to.Stride * (h - 1 - y) + x * 3, data.data() + start + (y * w + x) * size, 3);
		picture->UnlockBits(&to);
	}
	else
		picture.reset(Gdiplus::Bitmap::FromFile(path.c_str()));
	if (!picture || picture->GetLastStatus() != Gdiplus::Ok)
		return "";

	static constexpr CLSID c_jpeg = { 0x557cf401, 0x1a04, 0x11d3, { 0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e } };
	ULONG quality = 88;
	Gdiplus::EncoderParameters how {};
	how.Count = 1;
	how.Parameter[0] = { Gdiplus::EncoderQuality, 1, Gdiplus::EncoderParameterValueTypeLong, &quality };
	IStream *stream = nullptr;
	if (CreateStreamOnHGlobal(nullptr, TRUE, &stream) != S_OK)
		return "";
	std::string result;
	if (picture->Save(stream, &c_jpeg, &how) == Gdiplus::Ok)
	{
		HGLOBAL memory = nullptr;
		STATSTG info {};
		if (GetHGlobalFromStream(stream, &memory) == S_OK && stream->Stat(&info, STATFLAG_NONAME) == S_OK)
			if (const auto bytes = static_cast<const char *>(GlobalLock(memory)))
			{
				result.assign(bytes, static_cast<size_t>(info.cbSize.QuadPart));
				GlobalUnlock(memory);
			}
	}
	stream->Release();
	return result;
}

//
// All of it
//

static std::atomic_bool gIsWorking, gIsDone;
static std::string gResult; // Written before gIsDone
static ULONGLONG gShownAt;

static void Pack(const fs::path &mod, const std::string &text, const std::vector<std::string> &names, bool opens)
{
	std::error_code error;
	const auto folder = mod / "bugreports";
	fs::create_directories(folder, error);
	SYSTEMTIME now;
	GetLocalTime(&now);
	const auto path = folder / Format("madsimon-report-%04d-%02d-%02d-%02d%02d%02d.zip", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);

	Zip_t zip(path);
	zip.Add("report.txt", Anonymous(text, names, false));
	const auto add = [&](const fs::path &file, const std::string &as)
	{
		const bool is_binary = file.extension() == ".dmp";
		if (auto data = Read(file, is_binary ? 64 << 20 : 2 << 20); !data.empty())
			zip.Add(as, Anonymous(std::move(data), names, is_binary));
	};
	for (const char *name : { "madsimon_session.txt", "madsimon_session_old.txt", "madsimon_details.txt", "madsimon_details_old.txt", "madsimon_stutters.txt", "madsimon_settings.txt", "madsimon_chaos.txt", "madsimon_packs.txt" })
		add(mod / name, name);
	for (const auto &file : Newest(mod / "crashes", 9, [](const fs::path &) { return true; }))
		add(file, "crashes/" + file.filename().string());
	for (const auto &file : Newest(mod / "blackbox", 5, [](const fs::path &) { return true; }))
		add(file, "blackbox/" + file.filename().string());

	Gdiplus::GdiplusStartupInput input;
	ULONG_PTR token = 0;
	if (Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok)
	{
		const auto is_picture = [](const fs::path &file)
		{
			const auto type = file.extension();
			return type == ".bmp" || (type == ".tga" && file.filename().string().starts_with("HalfLife"));
		};
		for (const auto &file : Newest(mod / "..", 4, is_picture))
			if (const auto data = Jpeg(file); !data.empty())
				zip.Add("pictures/" + file.stem().string() + ".jpg", data);
		Gdiplus::GdiplusShutdown(token);
	}

	const bool is_done = zip.Finish();
	gResult = is_done ? path.filename().string() : "";
	if (is_done && opens)
		ShellExecuteW(nullptr, nullptr, L"explorer.exe", (L"/select,\"" + fs::absolute(path, error).lexically_normal().wstring() + L"\"").c_str(), nullptr, SW_SHOWNORMAL);

	auto old = Newest(folder, 1000, [](const fs::path &file) { return file.extension() == ".zip"; });
	for (size_t i = REPORTS; i < old.size(); i++)
		fs::remove(old[i], error);
}

static void Report_f()
{
	if (gIsWorking.exchange(true))
		return G::Engine.Con_Printf("The bug report is still being made.\n");
	const bool opens = G::Engine.Cmd_Argc() < 2 || strcmp(G::Engine.Cmd_Argv(1), "quiet");

	std::string text = Format("A bug report of Mad Simon XI %s\n\n", Outside::Version());
	text += "Please write here what went wrong, and what you did just before:\n\n\n\n";
	text += "------------------------------------------------------------\n"
		"session     what happened and when, a line that starts with MARK is where F8 was pressed\n"
		"details     what the bots did, and everything that the map fired\n"
		"stutters    each long frame, and why\n"
		"blackbox    the last minute before a mark or a problem\n"
		"crashes     what broke, and where. Open .dmp files with Visual Studio\n"
		"pictures    the last four that the game has saved\n\n"
		"The names of the players, of this computer and of its user are covered with stars. Pictures are as they are:\n"
		"look at them before you send this file to somebody.\n"
		"------------------------------------------------------------\n\n";
	text += Session::Head() + "\nNow: " + (G::Engine.GetLocalPlayer() ? Session::Place() : "the main menu") + "\n";

	// Everything that waits to be written comes before this.
	TextLog::Later([mod = fs::path(U::File::InMod("")), text, names = Names(), opens]
		{
			gResult.clear();
			try { Pack(mod, text, names, opens); }
			catch (const std::exception &) {}
			gIsDone = true;
		});
}

void Report::Frame()
{
	if (!gIsDone.exchange(false))
		return;
	gIsWorking = false;
	gShownAt = GetTickCount64();
	if (gResult.empty())
		G::Engine.Con_Printf("Mad Simon XI: the bug report could not be written.\n");
	else
		G::Engine.Con_Printf("The bug report is ready: cryoffear\\bugreports\\%s\n", gResult.c_str());
}

void Report::Draw()
{
	const ULONGLONG passed = GetTickCount64() - gShownAt;
	if (!gShownAt || passed > 5000)
		return;
	U::Gfx::SetOpacity(std::clamp((5000 - passed) / 500.0f, 0.0f, 1.0f));
	U::Gfx::Text(28.0f, 48.0f, gResult.empty() ? "The bug report could not be written" : ("Bug report: cryoffear\\bugreports\\" + gResult).c_str(), 16, U::Gfx::White);
	U::Gfx::SetOpacity(1.0f);
}

void Report::Register()
{
	G::Engine.pfnAddCommand("smn_report", Report_f);
}
