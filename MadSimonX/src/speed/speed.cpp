#include "speed_internal.hpp"

#include "pace.hpp"

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "common/settings.hpp"
#include "speed/stutter_log.hpp"

using namespace Speed;

Gl_t Speed::gl;
void **Speed::gTable;
BYTE *Speed::gClient;
cvar_t *Speed::gBatchWalls, *Speed::gGpuModels, *Speed::gSoftHighlights;

bool Speed::HasGl()
{
	static int state;

	if (state)
		return state > 0;

	const auto lib = GetModuleHandleA("opengl32.dll");
	const auto get_proc = reinterpret_cast<PROC(WINAPI *)(const char *)>(GetProcAddress(lib, "wglGetProcAddress"));
	bool ok = get_proc != nullptr;

	auto load = [&](auto &func, const char *name)
		{
			auto proc = GetProcAddress(lib, name);
			if (!proc && get_proc)
				proc = get_proc(name);

			func = reinterpret_cast<std::remove_reference_t<decltype(func)>>(proc);
			ok &= func != nullptr;
		};

	load(gl.CreateShader, "glCreateShader");
	load(gl.ShaderSource, "glShaderSource");
	load(gl.CompileShader, "glCompileShader");
	load(gl.GetShaderiv, "glGetShaderiv");
	load(gl.GetShaderInfoLog, "glGetShaderInfoLog");
	load(gl.DeleteShader, "glDeleteShader");
	load(gl.CreateProgram, "glCreateProgram");
	load(gl.AttachShader, "glAttachShader");
	load(gl.BindAttribLocation, "glBindAttribLocation");
	load(gl.LinkProgram, "glLinkProgram");
	load(gl.GetProgramiv, "glGetProgramiv");
	load(gl.UseProgram, "glUseProgram");
	load(gl.GetUniformLocation, "glGetUniformLocation");
	load(gl.Uniform1i, "glUniform1i");
	load(gl.Uniform1f, "glUniform1f");
	load(gl.Uniform2f, "glUniform2f");
	load(gl.Uniform3fv, "glUniform3fv");
	load(gl.Uniform4f, "glUniform4f");
	load(gl.Uniform4fv, "glUniform4fv");
	load(gl.VertexAttribPointer, "glVertexAttribPointer");
	load(gl.EnableVertexAttribArray, "glEnableVertexAttribArray");
	load(gl.DisableVertexAttribArray, "glDisableVertexAttribArray");
	load(gl.GenBuffers, "glGenBuffers");
	load(gl.BindBuffer, "glBindBuffer");
	load(gl.BufferData, "glBufferData");
	load(gl.DeleteBuffers, "glDeleteBuffers");
	load(gl.MultiDrawArrays, "glMultiDrawArrays");
	load(gl.ClientActiveTexture, "glClientActiveTexture");
	load(gl.DrawArrays, "glDrawArrays");
	load(gl.EnableClientState, "glEnableClientState");
	load(gl.DisableClientState, "glDisableClientState");
	load(gl.VertexPointer, "glVertexPointer");
	load(gl.ColorPointer, "glColorPointer");
	load(gl.TexCoordPointer, "glTexCoordPointer");
	load(gl.Color4f, "glColor4f");
	load(gl.TexCoord2f, "glTexCoord2f");
	load(gl.GetIntegerv, "glGetIntegerv");
	load(gl.GetFloatv, "glGetFloatv");
	load(gl.IsEnabled, "glIsEnabled");

	if (!ok)
		G::Engine.Con_Printf("MadSimonX: the graphics driver is too old for faster drawing.\n");

	state = ok ? 1 : -1;
	return ok;
}

GLuint Speed::MakeProgram(const char *name, const char *vertex, std::initializer_list<const char *> attributes, const char *fragment)
{
	const Stutter::Span span(Stutter::SHADERS, name);
	constexpr GLenum FRAGMENT_SHADER = 0x8B30, VERTEX_SHADER = 0x8B31, COMPILE_STATUS = 0x8B81, LINK_STATUS = 0x8B82;

	GLint ok = 0;
	const auto compile = [&](GLenum kind, const char *source) -> GLuint
		{
			const GLuint shader = gl.CreateShader(kind);
			gl.ShaderSource(shader, 1, &source, nullptr);
			gl.CompileShader(shader);
			gl.GetShaderiv(shader, COMPILE_STATUS, &ok);

			if (ok)
				return shader;

			char text[512] = {};
			gl.GetShaderInfoLog(shader, sizeof(text) - 1, nullptr, text);
			G::Engine.Con_Printf("MadSimonX: the %s shader does not work: %s\n", name, text);
			gl.DeleteShader(shader);
			return 0;
		};

	const GLuint shader = compile(VERTEX_SHADER, vertex), pixels = shader && fragment ? compile(FRAGMENT_SHADER, fragment) : 0;
	if (!shader || (fragment && !pixels))
	{
		if (shader)
			gl.DeleteShader(shader);
		return 0;
	}

	const GLuint program = gl.CreateProgram();
	gl.AttachShader(program, shader);
	if (pixels)
	{
		gl.AttachShader(program, pixels);
		gl.DeleteShader(pixels);
	}

	GLuint index = 5;
	for (auto attribute : attributes)
		gl.BindAttribLocation(program, index++, attribute);

	gl.LinkProgram(program);
	gl.DeleteShader(shader);
	gl.GetProgramiv(program, LINK_STATUS, &ok);

	if (!ok)
		G::Engine.Con_Printf("MadSimonX: the %s shader does not fit this graphics card.\n", name);

	return ok ? program : 0;
}

//
// Effects: smoke, sparks and blood. Each new one read its file from the disk again,
// and never gave the memory back. The game only reads what it gets. (B193)
//

static BYTE *__cdecl hkLoadEffect(char *path, int hunk, int *length)
{
	struct File_t
	{
		BYTE *text;
		int length;
	};

	static std::map<std::string, File_t> files;

	gCounts.effects++;

	auto [file, is_new] = files.try_emplace(path);
	if (is_new)
		file->second.text = G::Engine.COM_LoadFile(path, hunk, &file->second.length);

	if (length)
		*length = file->second.length;

	return file->second.text;
}

BYTE *Speed::ReadEffect(const char *path, int *length)
{
	return hkLoadEffect(const_cast<char *>(path), 5, length);
}

bool Speed::InstallEffects(const Fixes::Module &client)
{
	return client.Call(0x8115F, 0x1B2744, hkLoadEffect);
}

//
// smn_frame_times: what a frame costs
//

Counts_t Speed::gCounts;

static int gFramesLeft, gFrames;
static LONGLONG gStart, gLast, gParts[PART_COUNT];
static std::vector<float> gLong; // Of each frame, in ms
static Counts_t gTotal;

static LONGLONG Now()
{
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	return now.QuadPart;
}

Timer::Timer(Part_t part)
	: mPart(part), mStart(gFramesLeft ? Now() : 0) {}

Timer::~Timer()
{
	if (mStart)
		gParts[mPart] += Now() - mStart;
}

void Speed::CountFrame()
{
	StartSmallPictures();
	if (gFramesLeft)
	{
		if (!gStart)
		{
			gStart = gLast = Now();
			gLong.clear();
			gLong.reserve(gFrames);
			std::fill_n(gParts, static_cast<int>(PART_COUNT), 0);
			gTotal = {};
		}
		else
		{
			static const double s_ms = []
			{
				LARGE_INTEGER frequency;
				QueryPerformanceFrequency(&frequency);
				return 1000.0 / frequency.QuadPart;
			}();
			const LONGLONG now = Now();
			gLong.push_back(static_cast<float>((now - gLast) * s_ms));
			gLast = now;

			gTotal.polygons += gCounts.polygons;
			gTotal.wall_calls += gCounts.wall_calls;
			gTotal.gpu_meshes += gCounts.gpu_meshes;
			gTotal.cpu_meshes += gCounts.cpu_meshes;
			gTotal.effects += gCounts.effects;
			gTotal.triangles += gCounts.triangles;

			if (!--gFramesLeft)
			{
				LARGE_INTEGER frequency;
				QueryPerformanceFrequency(&frequency);

				const float count = static_cast<float>(gFrames);
				auto ms = [&](LONGLONG ticks) { return static_cast<float>(ticks * 1000.0 / frequency.QuadPart / gFrames); };
				const float frame = ms(Now() - gStart);

				Stutter::PrintParts();
				Pace::PrintState();
				G::Engine.Con_Printf("Triangles of models: %d.\n", gTotal.triangles / gFrames);
				G::Engine.Con_Printf("Frame: %.2f ms (%.0f fps). Walls: %.2f ms, %.2f of it lights. Models: %.2f ms.\n",
					frame, 1000.0f / frame, ms(gParts[PART_WALLS]), ms(gParts[PART_LIGHTS]), ms(gParts[PART_MODELS]));
				G::Engine.Con_Printf("Each frame: %.0f wall polygons in %.0f calls, %.1f model parts on the graphics card, %.1f on the processor. %i effects in all.\n",
					gTotal.polygons / count, gTotal.wall_calls / count, gTotal.gpu_meshes / count, gTotal.cpu_meshes / count, gTotal.effects);

				// Stutters: what the average hides
				std::ranges::sort(gLong);
				const float middle = gLong[gLong.size() / 2];
				G::Engine.Con_Printf("Longest frames: %.1f, %.1f and %.1f ms, the middle one %.1f. %d took a refresh of the screen longer, or more.\n", gLong.back(), gLong[gLong.size() - min(gLong.size(), size_t(2))],
					gLong[gLong.size() - min(gLong.size(), size_t(3))], middle, int(std::ranges::count_if(gLong, [&](float ms) { return ms > middle * 1.6f; })));
			}
		}
	}

	gCounts = {};
}

static void FrameTimes_f()
{
	const int frames = G::Engine.Cmd_Argc() > 1 ? atoi(G::Engine.Cmd_Argv(1)) : 300;

	gFrames = gFramesLeft = max(frames, 1);
	gStart = 0;
}

// Both

void Speed::OnNewMap()
{
	ResetWalls();
	ResetModels();
	ForgetSmallPictures();
	ResetLampShadow();
	ReadNextMaps();
	ForgetReady();
	Stutter::ResetMap();
}

void Speed::Register()
{
	gSoftHighlights = Settings::Register("smn_soft_highlights", "1");
	gBatchWalls = Settings::Register("smn_fast_walls", "1");
	gGpuModels = Settings::Register("smn_fast_models", "1");

	G::Engine.pfnAddCommand("smn_frame_times", FrameTimes_f);
	RegisterLampShadow();
	RegisterSmallPictures();
	RegisterMemory();
	RegisterNextMaps();
	RegisterStart();
}

bool Speed::Install()
{
	const Fixes::Module client(M::GetClient());

	gClient = client.At<BYTE>(0);
	gTable = client.At<void *>(0x1BE640);

	WarmFiles();

	bool ok = InstallWalls(client);
	ok &= InstallModels(client);
	ok &= InstallOrder(Fixes::Module(M::GetEngine()));
	ok &= InstallEffects(client);
	ok &= InstallLookups(Fixes::Module(M::GetEngine()));
	return ok;
}
