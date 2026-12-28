#include "text_log.hpp"

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <ctime>
#include <map>
#include <mutex>
#include <thread>

#include <Windows.h>

#include "global.hpp"

struct Queue_t
{
	std::mutex lock;
	std::condition_variable has_text;
	std::map<std::string, std::string> texts; // By path
	bool has_thread = false;
};

// Never destroyed: the thread may still look at it when the game goes
static Queue_t &Queue()
{
	static auto &queue = *new Queue_t;
	return queue;
}

static void WriteAll(const std::map<std::string, std::string> &texts)
{
	for (const auto &[path, text] : texts)
	{
		FILE *file = nullptr;
		if (fopen_s(&file, path.c_str(), "a") || !file)
			continue;
		fputs(text.c_str(), file);
		fclose(file);
	}
}

static void Work()
{
	auto &queue = Queue();
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
	for (;;)
	{
		std::map<std::string, std::string> texts;
		{
			std::unique_lock hold(queue.lock);
			queue.has_text.wait(hold, [&] { return !queue.texts.empty(); });
			texts.swap(queue.texts);
		}
		WriteAll(texts);
		std::this_thread::sleep_for(std::chrono::milliseconds(250)); // Several notes at once
	}
}

std::string TextLog::Path(const char *name)
{
	return std::string(G::Engine.pfnGetGameDirectory()) + "\\" + name;
}

void TextLog::Append(const char *name, const std::string &text)
{
	auto &queue = Queue();
	{
		std::scoped_lock hold(queue.lock);
		queue.texts[Path(name)] += text;
		if (!std::exchange(queue.has_thread, true))
			std::thread(Work).detach();
	}
	queue.has_text.notify_one();
}

void TextLog::Flush()
{
	auto &queue = Queue();
	std::map<std::string, std::string> texts;

	// In a crash the other thread may hold it for good.
	if (std::unique_lock hold(queue.lock, std::try_to_lock); hold)
		texts.swap(queue.texts);
	WriteAll(texts);
}

std::string TextLog::Begin(const char *name, unsigned most_bytes)
{
	const auto path = Path(name);
	WIN32_FILE_ATTRIBUTE_DATA data {};
	if (GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &data) && data.nFileSizeLow > most_bytes)
	{
		// The last one stays, a bug may be in it.
		const auto old = path.substr(0, path.rfind('.')) + "_old.txt";
		MoveFileExA(path.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING);
	}

	const std::time_t now = std::time(nullptr);
	char when[32] = "";
	std::tm local {};
	if (!localtime_s(&local, &now))
		std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M", &local);
	return when;
}
