#include "frame_graph.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include <Windows.h>
#include <psapi.h>

#include "common/settings.hpp"
#include "fixes/fixes.hpp"
#include "picture/picture.hpp"
#include "picture/auto_quality.hpp"
#include "core/sync.hpp"
#include "frame_pacing.hpp"
#include "utils/gfx.hpp"

//
// A small panel in the style of the inventory: how long every frame took, and which part of
// the picture costs the most right now.
//

static cvar_t *gGraph;
static constexpr int COUNT = 240;
static float gFrames[COUNT];
static int gNext;

// smn_memory: what could pile up in a long session
static void Memory_f()
{
	PROCESS_MEMORY_COUNTERS_EX memory {};
	memory.cb = sizeof(memory);
	K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&memory), sizeof(memory));

	int textures = 0;
	if (const auto is_texture = reinterpret_cast<decltype(&::glIsTexture)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glIsTexture")))
		for (GLuint name = 1; name < 32768; name++)
			textures += is_texture(name) ? 1 : 0;

	DWORD handles = 0;
	GetProcessHandleCount(GetCurrentProcess(), &handles);
	G::Engine.Con_Printf("Memory: %.1f MB, %d textures, %d particle systems, %lu handles.\n", memory.PrivateUsage / 1048576.0, textures, Fixes::ParticleSystems(), handles);
}

void Graph::Register()
{
	G::Engine.pfnAddCommand("smn_memory", Memory_f);
	gGraph = Settings::Register("smn_frame_graph", "0");
}

bool Graph::IsOn()
{
	return gGraph && gGraph->value > 0.0f;
}

void Graph::AddFrame()
{
	gFrames[gNext] = Pace::FrameTime();
	gNext = (gNext + 1) % COUNT;
}

void Graph::Draw()
{
	if (!IsOn())
		return;

	constexpr float X = 24.0f, Y = 24.0f, WIDTH = 288.0f, PAD = 14.0f, INNER = WIDTH - PAD * 2.0f, TALL = 48.0f;

	// The numbers change four times per second, or nobody can read them.
	struct Line_t { std::string name; float ms; };
	static std::vector<Line_t> lines;
	static float mean, worst, gpu, cpu, delay;
	static ULONGLONG next;

	if (const auto now = GetTickCount64(); now >= next)
	{
		next = now + 250;
		float sum = 0.0f;
		worst = 0.0f;
		for (const float ms : gFrames)
		{
			sum += ms;
			worst = max(worst, ms);
		}
		mean = sum / COUNT;

		const auto &costs = Picture::Costs();
		gpu += (costs.gpu - gpu) * 0.5f;
		cpu += (costs.cpu - cpu) * 0.5f;
		delay = Pace::Delay();

		lines.clear();
		for (const auto &part : costs.parts)
			if (part.name != "game" && part.ms >= 0.01f)
				lines.push_back({ part.name, part.ms });
		std::ranges::sort(lines, std::greater(), &Line_t::ms);
		if (lines.size() > 4)
			lines.resize(4);
	}

	const float saved = Thrift::Saving(), part = Thrift::Part();
	const float height = 138.0f + 17.0f * (lines.size() + (saved > 0.0f ? 1 : 0) + (part < 1.0f ? 1 : 0) + (Sync::State() >= Sync::FORCED_ON ? 1 : 0));
	const auto right = [&](float y, const char *text, int size, const Color &color)
	{
		U::Gfx::Text(X + WIDTH - PAD - U::Gfx::TextWidth(text, size), y, text, size, color);
	};

	U::Gfx::Panel(X, Y, WIDTH, height);

	char text[64];
	snprintf(text, sizeof(text), "%.1f ms", mean);
	U::Gfx::SmearText(X + PAD, Y + 9.0f, text, 20, U::Gfx::White);
	snprintf(text, sizeof(text), "%.0f fps", mean > 0.0f ? 1000.0f / mean : 0.0f);
	right(Y + 14.0f, text, 13, U::Gfx::Normal);

	// The line is what a frame may take, a third of the way up. Longer ones are red.
	const float goal = static_cast<float>(Pace::Goal() * 1000.0), top = Y + 40.0f, bottom = top + TALL;
	U::Gfx::Rect(X + PAD, top, INNER, TALL, Color(0, 0, 0), 0.45f);
	for (int i = 0; i < COUNT; i++)
	{
		const float ms = gFrames[(gNext + i) % COUNT], tall = std::clamp(ms / (goal * 3.0f), 0.0f, 1.0f) * TALL;
		const bool is_long = ms > goal * 1.5f;
		// Whole pixels, or some would have a gap in between
		const float scale = U::Gfx::Scale(), from = roundf((X + PAD + INNER * i / COUNT) * scale) / scale, to = roundf((X + PAD + INNER * (i + 1) / COUNT) * scale) / scale;
		U::Gfx::Rect(from, bottom - tall, to - from, tall, is_long ? U::Gfx::Red : U::Gfx::Normal, is_long ? 0.95f : 0.55f);
	}
	U::Gfx::Rect(X + PAD, bottom - TALL / 3.0f, INNER, 1.0f, U::Gfx::White, 0.3f);

	snprintf(text, sizeof(text), "Graphics card %.1f   Processor %.1f", gpu, cpu);
	U::Gfx::Text(X + PAD, bottom + 7.0f, text, 12, U::Gfx::Normal);
	snprintf(text, sizeof(text), "Mouse to picture %.1f", delay);
	U::Gfx::Text(X + PAD, bottom + 24.0f, text, 12, U::Gfx::Normal);
	snprintf(text, sizeof(text), "Longest %.1f", worst);
	right(bottom + 24.0f, text, 12, worst > goal * 1.5f ? U::Gfx::Red : U::Gfx::Dim);

	float y = bottom + 44.0f;
	if (saved > 0.0f)
	{
		snprintf(text, sizeof(text), "%.0f%%", saved * 100.0f);
		U::Gfx::Text(X + PAD, y, "Automatic quality saves", 12, U::Gfx::Red);
		right(y, text, 12, U::Gfx::Red);
		y += 17.0f;
	}
	if (const auto state = Sync::State(); state >= Sync::FORCED_ON)
	{
		U::Gfx::Text(X + PAD, y, "Vertical sync", 12, U::Gfx::Red);
		right(y, state == Sync::FORCED_ON ? "forced on" : "forced off", 12, U::Gfx::Red);
		y += 17.0f;
	}
	if (part < 1.0f)
	{
		snprintf(text, sizeof(text), "%.0f%%", part * 100.0f);
		U::Gfx::Text(X + PAD, y, "Resolution", 12, U::Gfx::Red);
		right(y, text, 12, U::Gfx::Red);
		y += 17.0f;
	}
	const float most = lines.empty() ? 1.0f : max(lines[0].ms, 0.2f);
	for (const auto &line : lines)
	{
		std::string name = line.name == "air" ? "Light and fog" : line.name == "copies" ? "Screen copies" : line.name == "polish" ? "Edges and colors" : line.name;
		name[0] = static_cast<char>(toupper(name[0]));
		U::Gfx::Text(X + PAD, y, name.c_str(), 12, U::Gfx::Dim);
		U::Gfx::Rect(X + PAD + 126.0f, y + 5.0f, 84.0f * line.ms / most, 4.0f, U::Gfx::Normal, 0.6f);
		snprintf(text, sizeof(text), "%.2f", line.ms);
		right(y, text, 12, U::Gfx::Normal);
		y += 17.0f;
	}
}
