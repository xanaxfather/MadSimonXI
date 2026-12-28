#include "connection.hpp"

#include <Windows.h>
#include <winhttp.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

#pragma comment(lib, "winhttp.lib")

static const char c_application[] = "1026187815756779560";

enum Op_t : uint32_t { OP_HANDSHAKE, OP_FRAME, OP_CLOSE, OP_PING, OP_PONG };

// Never destroyed: the thread can still be in there while the game closes.
struct Shared_t
{
	std::mutex lock;
	std::condition_variable changed;
	std::string wanted, user, problem, confirmed;
	std::string name, icon; // Of the application
	std::set<std::string> pictures;
	bool knows_pictures = false, is_started = false;
	std::atomic<int> state = Discord::STATE_OFF;
};

static Shared_t &Shared()
{
	static auto *shared = new Shared_t;
	return *shared;
}

class Pipe
{
	HANDLE _pipe = INVALID_HANDLE_VALUE;

	bool Read(void *to, DWORD size, DWORD wait)
	{
		auto at = static_cast<BYTE *>(to);
		for (const DWORD start = GetTickCount(); size;)
		{
			DWORD ready = 0, done = 0;
			if (!PeekNamedPipe(_pipe, nullptr, 0, nullptr, &ready, nullptr))
				return false;
			if (!ready)
			{
				if (GetTickCount() - start > wait)
					return false;
				Sleep(20);
				continue;
			}
			if (!ReadFile(_pipe, at, min(ready, size), &done, nullptr) || !done)
				return false;
			at += done;
			size -= done;
		}
		return true;
	}

public:
	~Pipe() { Close(); }

	bool IsOpen() const { return _pipe != INVALID_HANDLE_VALUE; }

	bool Open()
	{
		for (int i = 0; i < 10; i++)
		{
			const std::string name = "\\\\.\\pipe\\discord-ipc-" + std::to_string(i);
			_pipe = CreateFileA(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
			if (IsOpen())
				return true;
		}
		return false;
	}

	void Close()
	{
		if (IsOpen())
			CloseHandle(_pipe);
		_pipe = INVALID_HANDLE_VALUE;
	}

	bool Send(uint32_t op, const std::string &text)
	{
		// In one piece, Discord takes two for a broken message.
		std::vector<BYTE> frame(8 + text.size());
		const uint32_t head[] = { op, static_cast<uint32_t>(text.size()) };
		memcpy(frame.data(), head, 8);
		memcpy(frame.data() + 8, text.data(), text.size());
		DWORD done = 0;
		return WriteFile(_pipe, frame.data(), static_cast<DWORD>(frame.size()), &done, nullptr) && done == frame.size();
	}

	// Nothing there is fine and leaves the text empty. False: the connection is gone.
	bool Receive(uint32_t &op, std::string &text, DWORD wait)
	{
		text.clear();
		const DWORD start = GetTickCount();
		for (;;)
		{
			DWORD ready = 0;
			if (!PeekNamedPipe(_pipe, nullptr, 0, nullptr, &ready, nullptr))
				return false;
			if (ready >= 8)
				break;
			if (GetTickCount() - start >= wait)
				return true;
			Sleep(20);
		}
		uint32_t head[2];
		if (!Read(head, 8, 1000) || head[1] > 1 << 20)
			return false;
		op = head[0];
		text.resize(head[1]);
		return Read(text.data(), head[1], 1000);
	}
};

// The first text with this name. All that is needed from the few answers there are.
static std::string Find(const std::string &json, const char *name, size_t from = 0, size_t *end = nullptr)
{
	const std::string key = std::string("\"") + name + "\"";
	size_t at = json.find(key, from);
	if (at == std::string::npos)
		return "";
	at = json.find_first_not_of(" :", at + key.size());
	if (at == std::string::npos || json[at] != '"')
		return "";
	std::string out;
	for (at++; at < json.size() && json[at] != '"'; at++)
	{
		if (json[at] == '\\' && at + 1 < json.size())
			at++;
		out += json[at];
	}
	if (end)
		*end = at;
	return out;
}

// Everybody may ask this, no account is involved.
static std::string Get(const std::wstring &path)
{
	std::string text;
	DWORD status = 0;
	if (auto session = WinHttpOpen(L"MadSimonXI", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0))
	{
		WinHttpSetTimeouts(session, 5000, 5000, 5000, 5000);
		if (auto host = WinHttpConnect(session, L"discord.com", INTERNET_DEFAULT_HTTPS_PORT, 0))
		{
			if (auto request = WinHttpOpenRequest(host, L"GET", path.c_str(), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE))
			{
				DWORD size = sizeof(status);
				if (WinHttpSendRequest(request, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(request, nullptr)
					&& WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr))
				{
					char part[4096];
					for (DWORD done = 0; text.size() < 1 << 20 && WinHttpReadData(request, part, sizeof(part), &done) && done;)
						text.append(part, done);
				}
				WinHttpCloseHandle(request);
			}
			WinHttpCloseHandle(host);
		}
		WinHttpCloseHandle(session);
	}
	return status == 200 ? text : "";
}

// What the application on Discord is called, its icon, and which pictures were uploaded
static void AskForPictures()
{
	const std::wstring id(c_application, std::end(c_application) - 1);
	const auto about = Get(L"/api/v10/applications/" + id + L"/rpc"), text = Get(L"/api/v10/oauth2/applications/" + id + L"/assets");
	if (about.empty() || text.empty())
		return;

	std::set<std::string> names;
	for (size_t at = 0;;)
	{
		const auto name = Find(text, "name", at, &at);
		if (name.empty())
			break;
		names.insert(name);
	}
	auto &shared = Shared();
	std::lock_guard guard(shared.lock);
	shared.pictures = std::move(names);
	shared.name = Find(about, "name");
	shared.icon = Find(about, "icon");
	shared.knows_pictures = true;
}

static void Work()
{
	using namespace std::chrono_literals;
	auto &shared = Shared();
	Pipe pipe;
	std::string shown;
	unsigned count = 0;
	DWORD sent = 0;
	bool has_asked = false, is_refused = false;

	auto drop = [&](Discord::State_t state) { pipe.Close(); shown.clear(); shared.state = state; };

	for (;;)
	{
		std::string wanted;
		{
			std::unique_lock guard(shared.lock);
			shared.changed.wait_for(guard, pipe.IsOpen() ? 500ms : 5000ms);
			wanted = shared.wanted;
		}

		if (wanted.empty())
		{
			if (pipe.IsOpen())
				pipe.Send(OP_FRAME, "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(GetCurrentProcessId()) + "},\"nonce\":\"off\"}"), Sleep(100);
			drop(Discord::STATE_OFF);
			is_refused = false;
			continue;
		}
		if (is_refused)
			continue;

		if (!std::exchange(has_asked, true))
			AskForPictures();

		uint32_t op = 0;
		std::string answer;
		if (!pipe.IsOpen())
		{
			if (!pipe.Open())
			{
				shared.state = Discord::STATE_NOT_RUNNING;
				continue;
			}
			if (!pipe.Send(OP_HANDSHAKE, std::string("{\"v\":1,\"client_id\":\"") + c_application + "\"}") || !pipe.Receive(op, answer, 8000)
				|| answer.empty() || op == OP_CLOSE)
			{
				is_refused = op == OP_CLOSE && !answer.empty();
				std::lock_guard guard(shared.lock);
				shared.problem = Find(answer, "message");
				drop(is_refused ? Discord::STATE_REFUSED : Discord::STATE_NOT_RUNNING);
				continue;
			}
			std::lock_guard guard(shared.lock);
			shared.user = Find(answer, "global_name");
			if (shared.user.empty())
				shared.user = Find(answer, "username");
			shared.problem.clear();
			shared.confirmed.clear();
			shared.state = Discord::STATE_CONNECTED;
			sent = GetTickCount() - 60000;
		}

		// Discord takes five in twenty seconds. The last one counts, so nothing is lost.
		if (wanted != shown && GetTickCount() - sent >= 4500)
		{
			if (!pipe.Send(OP_FRAME, "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(GetCurrentProcessId()) + ",\"activity\":" + wanted
				+ "},\"nonce\":\"" + std::to_string(++count) + "\"}"))
			{
				drop(Discord::STATE_NOT_RUNNING);
				continue;
			}
			shown = wanted;
			sent = GetTickCount();
		}

		for (;;)
		{
			if (!pipe.Receive(op, answer, 0) || op == OP_CLOSE)
			{
				drop(Discord::STATE_NOT_RUNNING);
				break;
			}
			if (answer.empty())
				break;
			if (op == OP_PING)
				pipe.Send(OP_PONG, answer);
			else if (answer.find("\"evt\":\"ERROR\"") != std::string::npos)
			{
				std::lock_guard guard(shared.lock);
				shared.problem = Find(answer, "message");
				shared.confirmed.clear();
			}
			else if (answer.find("\"SET_ACTIVITY\"") != std::string::npos)
			{
				std::lock_guard guard(shared.lock);
				shared.problem.clear();
				shared.confirmed = Find(answer, "details") + " | " + Find(answer, "state");
			}
			op = OP_FRAME;
		}
	}
}

void Discord::Show(const std::string &activity)
{
	auto &shared = Shared();
	{
		std::lock_guard guard(shared.lock);
		if (shared.wanted == activity)
			return;
		shared.wanted = activity;
		if (!std::exchange(shared.is_started, true))
			std::thread(Work).detach();
	}
	shared.changed.notify_one();
}

Discord::State_t Discord::State() { return static_cast<State_t>(Shared().state.load()); }

std::string Discord::User()
{
	std::lock_guard guard(Shared().lock);
	return Shared().user;
}

std::string Discord::Confirmed()
{
	std::lock_guard guard(Shared().lock);
	return Shared().state == Discord::STATE_CONNECTED ? Shared().confirmed : "";
}

std::string Discord::Problem()
{
	std::lock_guard guard(Shared().lock);
	return Shared().problem;
}

bool Discord::KnowsPictures()
{
	std::lock_guard guard(Shared().lock);
	return Shared().knows_pictures;
}

bool Discord::HasPicture(const std::string &name)
{
	std::lock_guard guard(Shared().lock);
	return Shared().pictures.count(name) > 0;
}

std::string Discord::Name()
{
	std::lock_guard guard(Shared().lock);
	return Shared().name;
}

std::string Discord::Icon()
{
	std::lock_guard guard(Shared().lock);
	return Shared().icon.empty() ? "" : std::string("https://cdn.discordapp.com/app-icons/") + c_application + "/" + Shared().icon + ".png?size=512";
}

std::string Discord::Quote(const std::string &text)
{
	std::wstring wide(text.size(), L'\0');
	wide.resize(MultiByteToWideChar(1252, 0, text.data(), static_cast<int>(text.size()), wide.data(), static_cast<int>(wide.size())));
	std::string utf8(wide.size() * 3, '\0');
	utf8.resize(WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), utf8.data(), static_cast<int>(utf8.size()), nullptr, nullptr));

	std::string out = "\"";
	for (char c : utf8)
	{
		if (c == '"' || c == '\\')
			out += '\\';
		if (static_cast<unsigned char>(c) >= ' ')
			out += c;
	}
	return out + '"';
}
