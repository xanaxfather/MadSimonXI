#include "picture_internal.hpp"

#include "light_shafts.hpp"
#include "glowing_eyes.hpp"
#include "sky_dome.hpp"
#include "materials.hpp"
#include "fire_light.hpp"
#include "rain.hpp"
#include "utils/clock.hpp"
#include "wet_ground.hpp"

#include "common/settings.hpp"
#include "core/quality.hpp"
#include "fixes/fixes.hpp"
#include "auto_quality.hpp"
#include "speed/frame_pacing.hpp"
#include "speed/speed.hpp"
#include "log/stutter_log.hpp"
#include "utils/gfx.hpp"

#include <algorithm>
#include <map>
#include <string>
#include <string_view>

static void PictureTimes_f();

using namespace Picture;

Gl_t Picture::gl;

static cvar_t *gLight, *gFlashlight;
static BYTE *gClient;

// Far above of the names that the engine and the rest of the mod use
constexpr GLuint FIRST_COPY = 0x4D570000;

void Picture::Register()
{
	gLight = Settings::Register("smn_better_light", "1");
	gWater = Settings::Register("smn_better_water", "1");
	gOcclusion = Settings::Register("smn_ambient_occlusion", "100");
	gFlashlight = Settings::Register("smn_better_flashlight", "1");
	RegisterLens();
	RegisterOcclusionView();
	RegisterPolish();
	RegisterSoft();
	RegisterAir();
	Flames::Register();
	Eyes::Register();
	SkyDome::Register();
	Wet::Register();
	Rain::Register();
	Shine::Register();
	G::Engine.pfnAddCommand("smn_picture_times", PictureTimes_f);
}

//
// What each effect costs the graphics card. The answers are read some frames later, when they
// are there, as waiting for one would cost more than the effect. For the graph, the automatic
// quality, the input delay and smn_picture_times.
//

struct Span_t
{
	const char *name;
	GLuint query;
};

struct Slot_t
{
	Span_t spans[128];
	int count;
	bool is_asked;
	float cpu;
};

static Slot_t gSlots[6];
static int gSlot;
static bool gIsLive; // In a frame that is measured
static HGLRC gLiveContext;
static LONGLONG gLiveStart;
static Picture::Costs_t gLive;

static const char *gCosting; // One at a time, so a part inside of another one interrupts it

static void StartCost(const char *name)
{
	gCosting = nullptr;
	auto &slot = gSlots[gSlot];
	if (!name || slot.count >= int(std::size(slot.spans)))
		return;

	auto &span = slot.spans[slot.count++];
	span.name = name;
	if (!span.query)
		gl.GenQueries(1, &span.query);
	gl.BeginQuery(0x88BF, span.query); // GL_TIME_ELAPSED
	gCosting = name;
}

static void EndCost()
{
	if (std::exchange(gCosting, nullptr))
		gl.EndQuery(0x88BF);
}

Picture::Cost::Cost(const char *name)
	: mName(gIsLive ? name : nullptr), mOuter(gCosting)
{
	if (!mName)
		return;
	EndCost();
	StartCost(mName);
}

Picture::Cost::~Cost()
{
	if (!mName || !gIsLive)
		return;
	EndCost();
	StartCost(mOuter);
}

const Picture::Costs_t &Picture::Costs()
{
	return gLive;
}

// smn_picture_times adds up this many frames
static int gTimesLeft, gTimes;
static bool gTimesPasses; // Each step of an effect by itself
static std::map<GLuint, const char *> gNames;
static double gSums[2];
static std::map<std::string, double> gParts;

static void AddTimes(const std::map<std::string_view, float> &parts, float gpu, float cpu)
{
	if (!gTimesLeft)
		return;

	for (const auto &[name, ms] : parts)
		gParts[std::string(name)] += ms;
	gSums[0] += gpu;
	gSums[1] += cpu;
	if (--gTimesLeft)
		return;

	double sum = 0.0;
	std::string text;
	for (const auto &[name, time] : gParts)
	{
		if (name == "game")
			continue;
		char part[96];
		snprintf(part, sizeof(part), "%s %.2f, ", name.c_str(), time / gTimes);
		text += part;
		sum += time / gTimes;
	}
	G::Engine.Con_Printf("Picture: %s%.2f ms in all.\n", text.c_str(), sum);
	G::Engine.Con_Printf("Whole frame: %.2f ms on the graphics card, %.2f ms on the processor. From the mouse to the picture: %.1f ms. Automatic quality saves %.0f%%, resolution %.0f%%. The graphics card waited %.2f ms for the screen.\n", gSums[0] / gTimes, gSums[1] / gTimes, Pace::Delay(), Thrift::Saving() * 100.0f, Thrift::Part() * 100.0f, gLive.wait);
}

// The frame that was drawn some frames ago. False if the graphics card is not there yet.
static bool ReadSlot(Slot_t &slot)
{
	if (!slot.is_asked)
		return true;

	GLuint value = 0;
	if (slot.count)
		gl.GetQueryObjectuiv(slot.spans[slot.count - 1].query, 0x8867, &value); // GL_QUERY_RESULT_AVAILABLE
	if (slot.count && !value)
		return false;

	std::map<std::string_view, float> parts;
	float gpu = 0.0f;
	for (int i = 0; i < slot.count; i++)
	{
		gl.GetQueryObjectuiv(slot.spans[i].query, 0x8866, &value);
		const float ms = value / 1000000.0f;
		if (!strcmp(slot.spans[i].name, "wait"))
		{
			gLive.wait = ms;
			continue;
		}
		parts[slot.spans[i].name] += ms;
		gpu += ms;
	}
	slot.is_asked = false;

	gLive.number++;
	gLive.gpu = gpu;
	gLive.cpu = slot.cpu;

	// The parts jump about, so the graph shows their mean of about half a second.
	for (auto &part : gLive.parts)
	{
		const auto it = parts.find(part.name);
		part.ms += ((it != parts.end() ? it->second : 0.0f) - part.ms) * 0.03f;
	}
	for (const auto &[name, ms] : parts)
		if (std::ranges::find(gLive.parts, name, &Picture::Costs_t::Part_t::name) == gLive.parts.end())
			gLive.parts.push_back({ std::string(name), ms });

	AddTimes(parts, gpu, slot.cpu);
	return true;
}

void Picture::StartFrame(bool is_wanted)
{
	static const auto get_context = reinterpret_cast<HGLRC(WINAPI *)()>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "wglGetCurrentContext"));

	gIsLive = false;
	if ((!is_wanted && !gTimesLeft) || !get_context || !HasGl())
		return;

	// The queries went with the old window.
	if (const auto context = get_context(); context != gLiveContext)
	{
		for (auto &slot : gSlots)
			slot = {};
		gLiveContext = context;
	}

	const int next = (gSlot + 1) % int(std::size(gSlots));
	if (!ReadSlot(gSlots[next]))
		return;

	gSlot = next;
	gSlots[next].count = 0;
	gIsLive = true;

	// In a full screen the graphics card waits for the screen as soon as something is drawn
	// into the window. That is no work, and counted as such the quality went down for nothing.
	StartCost("wait");
	Quality::TouchWindow();
	EndCost();

	gLiveStart = U::Clock::Ticks();
	StartCost("game");
}

void Picture::BeginWork()
{
	gLiveStart = U::Clock::Ticks();
}

void Picture::EndFrame()
{
	if (!std::exchange(gIsLive, false))
		return;
	EndCost();
	gSlots[gSlot].cpu = U::Clock::Milliseconds(U::Clock::Ticks() - gLiveStart);
	gSlots[gSlot].is_asked = true;
}

static void PictureTimes_f()
{
	gTimes = gTimesLeft = std::clamp(G::Engine.Cmd_Argc() > 1 ? atoi(G::Engine.Cmd_Argv(1)) : 100, 1, 1000);
	gTimesPasses = G::Engine.Cmd_Argc() > 2;
	gParts.clear();
	gSums[0] = gSums[1] = 0.0;
}

static void ReadyFlashlight();

void Picture::ReadyPrograms()
{
	ReadyFlashlight();
	ReadySoft();
	Shine::Ready();
	Wet::Ready();
}

// Share the depth and distances until either water renderer writes the surface.
static bool gKeepsDepth, gHasDepth, gHasDistances, gHasWorld, gHasSmallWorld;

Copy_t Picture::gDistances = COPY_FAR;

bool Picture::ReadyDistances(const View_t &view)
{
	static GLuint program;
	static bool has_failed;

	if (!program && !has_failed)
	{
		program = MakeProgram("distances", c_whole, R"(
varying vec2 uv;
void main()
{
	float d = raw(pixel_middle(uv));
	gl_FragColor = vec4(d >= 0.99999 ? 100000.0 : range(d));
}
)");
		has_failed = !program;
	}
	if (has_failed)
		return false;

	if (!gKeepsDepth || !gHasDistances)
	{
		Prepare(COPY_DEPTH, view);
		// Not over the ones that the air was made with
		gDistances = gLayers.air_far == COPY_FAR ? COPY_FAR_2 : COPY_FAR;
		if (!DrawInto(gDistances, view))
		{
			has_failed = true;
			return false;
		}
		Bind(1, COPY_DEPTH);
		gl.UseProgram(program);
		SetView(program, view);
		DrawQuad();
		DrawBack(view);
		gHasDistances = true;
	}
	Bind(2, gDistances);
	U::Gfx::gl.ActiveTexture(0x84C0);
	return true;
}

bool Picture::HasBetterLight()
{
	return gLight && gLight->value > 0.0f;
}

// The driver finishes everything else before it answers this one, so it is asked once. All
// names here are written in the code and stay where they are.
static GLint(APIENTRY *orgGetUniformLocation)(GLuint, const char *);

static GLint APIENTRY FindUniform(GLuint program, const char *name)
{
	static std::map<std::pair<GLuint, const char *>, GLint> s_places;

	const auto [it, is_new] = s_places.try_emplace({ program, name }, -1);
	if (is_new)
		it->second = orgGetUniformLocation(program, name);
	return it->second;
}

bool Picture::HasGl()
{
	static int state;
	if (state)
		return state > 0;

	const auto lib = GetModuleHandleA("opengl32.dll");
	const auto get = reinterpret_cast<PROC(WINAPI *)(const char *)>(GetProcAddress(lib, "wglGetProcAddress"));
	bool ok = get != nullptr;

	auto load = [&](auto &func, const char *name)
		{
			auto proc = GetProcAddress(lib, name);
			if (!proc && get)
				proc = get(name);
			func = reinterpret_cast<std::remove_reference_t<decltype(func)>>(proc);
			ok = ok && proc;
		};

#define LOAD(name) load(gl.name, "gl" #name)
	LOAD(CopyTexImage2D); LOAD(CopyTexSubImage2D); LOAD(GetFloatv); LOAD(GetIntegerv); LOAD(GetTexImage);
	LOAD(GetTexLevelParameteriv); LOAD(GetTexParameteriv); LOAD(IsEnabled); LOAD(Viewport); LOAD(PushMatrix); LOAD(PopMatrix);
	LOAD(TexParameterf); LOAD(CreateShader); LOAD(ShaderSource); LOAD(CompileShader); LOAD(GetShaderiv); LOAD(GetShaderInfoLog);
	LOAD(DeleteShader); LOAD(CreateProgram); LOAD(AttachShader); LOAD(LinkProgram); LOAD(GetProgramiv); LOAD(UseProgram);
	LOAD(GetUniformLocation); LOAD(Uniform1i); LOAD(Uniform1f); LOAD(Uniform2f); LOAD(Uniform3f); LOAD(BlendEquation); LOAD(GenQueries); LOAD(BeginQuery); LOAD(EndQuery); LOAD(GetQueryObjectuiv); LOAD(Uniform4fv); LOAD(GenFramebuffers);
	LOAD(BindFramebuffer); LOAD(FramebufferTexture2D); LOAD(CheckFramebufferStatus); LOAD(GenerateMipmap);
#undef LOAD

	if (get)
		gl.BlitFramebuffer = reinterpret_cast<decltype(gl.BlitFramebuffer)>(get("glBlitFramebuffer"));

	orgGetUniformLocation = gl.GetUniformLocation;
	gl.GetUniformLocation = FindUniform;

	state = ok ? 1 : -1;
	return ok;
}

GLuint Picture::MakeProgram(const char *name, const char *vertex, const char *fragment)
{
	const Stutter::Span span(Stutter::SHADERS, name);
	GLint ok = 0;
	const GLuint program = gl.CreateProgram();

	for (const bool is_vertex : { true, false })
	{
		if (is_vertex && !vertex)
			continue;

		const std::string text = is_vertex ? std::string("#version 120\n") + vertex : std::string("#version 120\n") + c_common + fragment;
		const char *source = text.c_str();
		const GLuint shader = gl.CreateShader(is_vertex ? 0x8B31 : 0x8B30);

		gl.ShaderSource(shader, 1, &source, nullptr);
		gl.CompileShader(shader);
		gl.GetShaderiv(shader, 0x8B81, &ok);
		if (!ok)
		{
			char log[512] = {};
			gl.GetShaderInfoLog(shader, sizeof(log) - 1, nullptr, log);
			G::Engine.Con_Printf("Mad Simon XI: the %s shader does not work: %s\n", name, log);
			gl.DeleteShader(shader);
			return 0;
		}

		gl.AttachShader(program, shader);
		gl.DeleteShader(shader);
	}

	gl.LinkProgram(program);
	gl.GetProgramiv(program, 0x8B82, &ok);
	gNames[program] = name;
	return ok ? program : 0;
}

const char *Picture::c_common = R"(
#extension GL_ARB_texture_gather : enable
uniform sampler2D scene, depth, distances;
uniform vec4 lens, frame; // Projection. Size of a pixel, range of the depth
float raw(vec2 uv) { return (texture2D(depth, uv).r - frame.z) / frame.w; }
float range(float d) { return lens.w / (d * 2.0 - 1.0 + lens.z); }
float far_at(vec2 uv) { return range(min(raw(uv), 1.0)); }
float small_far(vec2 uv) { return texture2D(distances, uv).r; } // 100000 for the sky
// Of a pixel. The points of a picture with half the size are on the border of two, where rounding
// went up in some rows and down in others: flat walls got bands of shade that followed the view.
vec2 pixel_middle(vec2 p) { return (floor(p / frame.xy + 0.25) + 0.5) * frame.xy; }
vec3 place(vec2 uv, float z) { return vec3((uv * 2.0 - 1.0) / lens.xy * z, -z); }
float grid(vec2 p) { return fract(52.9829189 * fract(dot(floor(p), vec2(0.06711056, 0.00583715)))); }

// The first number of the four pixels around a corner: left and right below, left and right above
vec4 four(sampler2D what, vec2 corner, vec2 size)
{
#ifdef GL_ARB_texture_gather
	return textureGather(what, corner).wzxy;
#else
	vec2 low = corner - size * 0.5, high = corner + size * 0.5;
	return vec4(texture2D(what, low).r, texture2D(what, vec2(high.x, low.y)).r, texture2D(what, vec2(low.x, high.y)).r, texture2D(what, high).r);
#endif
}
)";

View_t Picture::GetView()
{
	View_t view;
	float matrix[16];

	gl.GetIntegerv(GL_VIEWPORT, view.box);
	gl.GetFloatv(GL_PROJECTION_MATRIX, matrix);
	gl.GetFloatv(GL_DEPTH_RANGE, view.range);
	gl.GetIntegerv(0x8CA6, &view.screen); // FRAMEBUFFER_BINDING

	view.projection[0] = matrix[0];
	view.projection[1] = matrix[5];
	view.projection[2] = matrix[10];
	view.projection[3] = matrix[14];
	return view;
}

void Picture::SetView(GLuint program, const View_t &view)
{
	const float frame[] = { 1.0f / view.box[2], 1.0f / view.box[3], view.range[0], view.range[1] - view.range[0] };

	// "ndc = (P10 * z + P14) / -z" the other way around
	const float lens[] = { view.projection[0], view.projection[1], view.projection[2], view.projection[3] };

	gl.Uniform4fv(gl.GetUniformLocation(program, "lens"), 1, lens);
	gl.Uniform4fv(gl.GetUniformLocation(program, "frame"), 1, frame);
	gl.Uniform1i(gl.GetUniformLocation(program, "scene"), 0);
	gl.Uniform1i(gl.GetUniformLocation(program, "depth"), 1);
	gl.Uniform1i(gl.GetUniformLocation(program, "distances"), 2);
}

void Picture::Bind(int unit, Copy_t copy)
{
	U::Gfx::gl.ActiveTexture(0x84C0 + unit);
	U::Gfx::gl.BindTexture(GL_TEXTURE_2D, FIRST_COPY + copy);
}

int Picture::Divide(Copy_t copy, const View_t &view)
{
	// Shadows in corners and light in the air are soft, so on a big screen a third is enough. The
	// screen counts: a lower resolution to save time went from a third to a half, which cost more.
	const int tall = IsPart() ? max(view.box[3], WholeBox()[3]) : view.box[3];
	return copy < COPY_HALF ? 1 : copy <= COPY_AIR_2 ? copy != COPY_HALF && tall > 1200 ? 3 : 2 : copy < COPY_WIDE ? 4 : 16;
}

void Picture::KeepDepth(bool on)
{
	gKeepsDepth = on;
	StartAround();
	gHasDepth = gHasDistances = gHasWorld = gHasSmallWorld = false;
}

// Wet ground, blood and water mirror or bend what is behind them. For that one copy is enough,
// they need not see each other in it.
static int gSizes[COPY_COUNT][2];

static bool IsCopyReady(Copy_t copy, const View_t &view)
{
	const int divide = Divide(copy, view);
	return gSizes[copy][0] == (view.box[2] + divide - 1) / divide && gSizes[copy][1] == (view.box[3] + divide - 1) / divide;
}

void Picture::PrepareWorld(const View_t &view)
{
	static int last[2];
	if (gHasWorld && last[0] == view.box[2] && last[1] == view.box[3])
		return Bind(0, COPY_COLOR);
	Prepare(COPY_COLOR, view);
	last[0] = view.box[2];
	last[1] = view.box[3];
	gHasWorld = gKeepsDepth;
}

static int gColorFrame = -2; // When the whole color was copied last

void Picture::PreparePart(const View_t &view, const int (&part)[4])
{
	if (gHasWorld || gFrame - gColorFrame > 1 || !IsCopyReady(COPY_COLOR, view))
		return PrepareWorld(view);

	Bind(0, COPY_COLOR);
	const int x = std::clamp(part[0], 0, view.box[2]), y = std::clamp(part[1], 0, view.box[3]);
	const int w = std::clamp(part[2], 0, view.box[2]) - x, h = std::clamp(part[3], 0, view.box[3]) - y;
	const Cost cost("copies");
	if (w > 0 && h > 0)
		gl.CopyTexSubImage2D(GL_TEXTURE_2D, 0, x, y, view.box[0] + x, view.box[1] + y, w, h);
}

// A ninth of the pixels on a big screen. The mirrors look at it from a picture of that size anyway.
Copy_t Picture::PrepareSmallWorld(const View_t &view)
{
	static GLint screen = -1, samples;
	if (screen != view.screen)
	{
		screen = view.screen;
		gl.GetIntegerv(0x80A9, &samples); // Several for each pixel can't be made smaller in one step
	}
	if (gHasSmallWorld)
	{
		Bind(0, COPY_WORLD);
		return COPY_WORLD;
	}
	if (gHasWorld || samples || !gl.BlitFramebuffer || Quality::IsOn() || !DrawInto(COPY_WORLD, view))
	{
		PrepareWorld(view);
		return COPY_COLOR;
	}

	const Cost cost("copies");
	const int divide = Divide(COPY_WORLD, view);
	U::Gfx::gl.PushAttrib(GL_SCISSOR_BIT);
	U::Gfx::gl.Disable(GL_SCISSOR_TEST);
	gl.BindFramebuffer(0x8CA8, view.screen); // Only to read from
	gl.BlitFramebuffer(view.box[0], view.box[1], view.box[0] + view.box[2], view.box[1] + view.box[3],
		0, 0, (view.box[2] + divide - 1) / divide, (view.box[3] + divide - 1) / divide, GL_COLOR_BUFFER_BIT, GL_LINEAR);
	U::Gfx::gl.PopAttrib();
	DrawBack(view);
	Bind(0, COPY_WORLD);
	gHasSmallWorld = gKeepsDepth;
	return COPY_WORLD;
}

void Picture::Prepare(Copy_t copy, const View_t &view)
{
	if (copy == COPY_COLOR)
	{
		gHasWorld = false;
		gColorFrame = gFrame;
	}
	constexpr GLenum CLAMP = 0x812F;

	const auto &draw = U::Gfx::gl;
	const int divide = Divide(copy, view);
	const int w = (view.box[2] + divide - 1) / divide, h = (view.box[3] + divide - 1) / divide;

	Bind(0, copy);
	if (copy == COPY_DEPTH && gKeepsDepth && gHasDepth && gSizes[copy][0] == w && gSizes[copy][1] == h)
		return;
	if (gSizes[copy][0] != w || gSizes[copy][1] != h)
	{
		const bool shade = copy >= COPY_SHADE && copy <= COPY_SHADE_NEW;
		const GLenum filter = copy == COPY_DEPTH || copy == COPY_FAR || copy == COPY_FAR_2 || shade ? GL_NEAREST : GL_LINEAR;
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, CLAMP);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, CLAMP);
		gSizes[copy][0] = w;
		gSizes[copy][1] = h;

		if (divide > 1)
		{
			// The four shade textures only need light and distance, both at 16 bits.
			constexpr GLenum RG16 = 0x822C, R32F = 0x822E;
			const GLenum format = shade ? RG16 : copy == COPY_HALF || copy == COPY_WORLD ? GL_RGBA8 : copy == COPY_FAR || copy == COPY_FAR_2 ? R32F : GL_RGBA16;
			draw.TexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		}
		else
			gl.CopyTexImage2D(GL_TEXTURE_2D, 0, copy == COPY_DEPTH ? 0x81A6 : GL_RGB8, view.box[0], view.box[1], w, h, 0);
		return;
	}

	if (divide == 1)
	{
		Cost cost("copies");
		gl.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, view.box[0], view.box[1], w, h);
	}
	gHasDepth |= copy == COPY_DEPTH;
}

const char *Picture::c_whole = R"(
varying vec2 uv;
void main() { uv = gl_Vertex.xy; gl_Position = vec4(gl_Vertex.xy * 2.0 - 1.0, 0.0, 1.0); }
)";

void Picture::DrawQuad()
{
	const char *name = nullptr;
	if (gTimesLeft && gTimesPasses)
	{
		GLint program = 0;
		gl.GetIntegerv(0x8B8D, &program); // CURRENT_PROGRAM
		const auto it = gNames.find(program);
		name = it != gNames.end() ? it->second : nullptr;
	}
	const Cost cost(name);

	const auto &draw = U::Gfx::gl;
	draw.Begin(GL_QUADS);
	draw.Vertex2f(0, 0);
	draw.Vertex2f(1, 0);
	draw.Vertex2f(1, 1);
	draw.Vertex2f(0, 1);
	draw.End();
}

constexpr GLenum FRAMEBUFFER = 0x8D40;

bool Picture::DrawInto(Copy_t copy, const View_t &view)
{
	static GLuint targets[COPY_COUNT];

	Prepare(copy, view);

	// Each question to the driver makes it finish what it has to do first. So these are
	// asked only once, or when the size changes.
	bool ok = true;
	if (!targets[copy])
	{
		GLint id = 0;
		gl.GetIntegerv(GL_TEXTURE_BINDING_2D, &id);
		gl.GenFramebuffers(1, &targets[copy]);
		gl.BindFramebuffer(FRAMEBUFFER, targets[copy]);
		gl.FramebufferTexture2D(FRAMEBUFFER, 0x8CE0, GL_TEXTURE_2D, id, 0);
		ok = gl.CheckFramebufferStatus(FRAMEBUFFER) == 0x8CD5;
	}
	else
	{
		gl.BindFramebuffer(FRAMEBUFFER, targets[copy]);
	}

	if (!ok)
	{
		DrawBack(view);
		return false;
	}

	const int divide = Divide(copy, view);
	Quality::TextureViewport((view.box[2] + divide - 1) / divide, (view.box[3] + divide - 1) / divide);
	return true;
}

void Picture::DrawBack(const View_t &view)
{
	gl.BindFramebuffer(FRAMEBUFFER, view.screen);
	gl.Viewport(view.box[0], view.box[1], view.box[2], view.box[3]);
}

bool Picture::IsHandPass()
{
	return gClient && *reinterpret_cast<const int *>(gClient + 0x556B48);
}

//
// The game's own textures for bumps and lamps had pictures for the distance, but
// jumped from one to the next. The jump was a ring around the player, and the lower
// the resolution, the closer it was.
//

static int(__cdecl *orgCreateTexture)(const char *file, int mipmaps, int id);

static int __cdecl hkCreateTexture(const char *file, int mipmaps, int id)
{
	const Stutter::Span span(Stutter::TEXTURES, file);
	// One that is missing was looked for in every frame, for every light and model that
	// wants it (B197). Now and then is enough.
	static std::map<std::string, DWORD> s_missing;
	const auto missing = file ? s_missing.find(file) : s_missing.end();
	if (missing != s_missing.end() && GetTickCount() - missing->second < 5000)
		return 0;

	const int texture = orgCreateTexture(file, mipmaps, id);

	if (!texture && file)
		s_missing[file] = GetTickCount();
	else if (missing != s_missing.end())
		s_missing.erase(missing);

	// The new one is still bound.
	if (texture && HasGl() && U::Gfx::IsReady())
	{
		GLint filter = 0;
		gl.GetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &filter);

		if (filter == GL_LINEAR_MIPMAP_NEAREST)
		{
			static float most;
			if (most == 0.0f)
			{
				gl.GetFloatv(0x84FF, &most); // MAX_TEXTURE_MAX_ANISOTROPY
				most = std::clamp(most, 1.0f, 8.0f);
			}

			U::Gfx::gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
			if (most > 1.0f)
				gl.TexParameterf(GL_TEXTURE_2D, 0x84FE, most);
		}
	}

	return texture;
}

//
// Light that comes back from where the flashlight hits. The game has a list of lamps
// for the frame, and this is one more: weak, and close to the wall.
//

//
// The game draws the sky into the last part of the depth, and the world before it. But if
// no sky is in sight it left out the first half of that, and a cloud or another model of
// the sky, which is drawn all the same, then moved everything after it in front of the
// walls: water of a lower floor came through the ground.
//

static bool gIsNewFrame;

void Picture::StartWorld()
{
	static const auto pfnDepthRange = reinterpret_cast<decltype(&::glDepthRange)>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "glDepthRange"));

	if (gIsNewFrame && pfnDepthRange)
		pfnDepthRange(0.0, 0.8);
	gIsNewFrame = false;
}

//
// The beam of the flashlight. The picture of the game has a dark spot in the middle and
// hard rings, and the light ends after 18 meters. The game sets its lamp anew in every
// frame, so a lamp that has the picture of the game is one that was not changed yet.
//

// To the right and down, and still at what is in the middle of the screen
static void MoveToHand(Light_t &lamp, const ref_params_t *view)
{
	constexpr float AIM = 250.0f, ROOM = 1.5f, CLOSE = 40.0f;
	const auto trace = [](Vector from, Vector to, int flags)
		{
			pmtrace_t hit = {};
			G::Engine.pEventAPI->EV_SetTraceHull(2);
			G::Engine.pEventAPI->EV_PlayerTrace(from, to, flags, -1, &hit);
			return hit.startsolid ? -1.0f : hit.fraction;
		};

	Vector ahead, right, up, angles = lamp.angles;
	const Vector from = lamp.origin, eyes(view->vieworg[0], view->vieworg[1], view->vieworg[2]);
	G::Engine.pfnAngleVectors(angles, ahead, right, up);
	Vector way = right * 7.0f - up * 7.0f;

	// Some room is left to the wall
	const float room = trace(from, from + way * ROOM, PM_STUDIO_IGNORE);
	if (room < 0.0f)
		return;
	const Vector hand = from + way * std::clamp(room * ROOM - (ROOM - 1.0f), 0.0f, 1.0f);

	// Right in front of a wall the hand is too low: the light was below the edge of the screen,
	// and Simon looked at a dark wall. The lamp comes up to the eyes then.
	Vector straight, turned(view->viewangles[0], view->viewangles[1], view->viewangles[2]);
	G::Engine.pfnAngleVectors(turned, straight, nullptr, nullptr);
	const float seen = max(trace(eyes, eyes + straight * AIM, PM_NORMAL), 0.0f) * AIM;
	float wanted = min(seen / CLOSE, 1.0f);

	// The same on a ladder or behind a low wall, where the eyes look over an edge, but the hand
	// is still behind it, and nearly all of the light stayed there. He keeps it up for a moment,
	// as the hand sways a little and the edge would come and go.
	static float s_lifted;
	if (seen > CLOSE && trace(hand, eyes + straight * (seen * 0.95f), PM_STUDIO_IGNORE | PM_GLASS_IGNORE) < 0.9f)
		s_lifted = 0.6f;
	else
		s_lifted = max(s_lifted - view->frametime, 0.0f);
	if (s_lifted > 0.0f)
		wanted = 0.0f;

	// Softly, or it jumps at the edge of a door
	static float s_part = 1.0f;
	s_part += (wanted - s_part) * std::clamp(view->frametime * 10.0f, 0.0f, 1.0f);

	lamp.origin = eyes + (hand - eyes) * s_part;
	const Vector turn = from + ahead * AIM - lamp.origin;
	lamp.angles.x = -atan2f(turn.z, sqrtf(turn.x * turn.x + turn.y * turn.y)) * 180.0f / 3.14159265f;
	lamp.angles.y = atan2f(turn.y, turn.x) * 180.0f / 3.14159265f;
}

static constexpr char c_picture[] = "gfx/madsimon/flashlight.tga";

static bool HasFlashlightPicture()
{
	static int has_picture = -1;
	if (!gFlashlight || gFlashlight->value <= 0.0f || !gClient)
		return false;

	if (has_picture < 0)
	{
		const auto file = G::Engine.COM_LoadFile(const_cast<char *>(c_picture), 5, nullptr);
		has_picture = file != nullptr;
		if (file)
			G::Engine.COM_FreeFile(file);
	}

	return has_picture > 0;
}

// Read when a map starts. The first time that the light went on, the game stopped for a moment.
static void ReadyFlashlight()
{
	if (HasFlashlightPicture() && !memcmp(gClient + 0x6A1F0, "\x55\x8B\xEC", 3))
		reinterpret_cast<int(__cdecl *)(const char *, int, int)>(gClient + 0x6A1F0)(c_picture, 1, 1);
}

static void ImproveFlashlight(const ref_params_t *view)
{
	const float time = view->time;
	if (!HasFlashlightPicture())
		return;

	const auto lamps = reinterpret_cast<Light_t *>(gClient + 0x4CC550);
	for (int i = 0; i < 32; i++)
	{
		auto &lamp = lamps[i];
		if (lamp.key >= 0 || lamp.die < time || (strcmp(lamp.picture, "gfx/flashlight2.tga") && strcmp(lamp.picture, "gfx/low/flashlight2.tga")))
			continue;

		strcpy_s(lamp.picture, c_picture);
		lamp.radius *= 1.5f;
		lamp.cone[0] += 6.0f;
		lamp.cone[1] += 6.0f;
		lamp.color = lamp.color * 1.15f;

		// This one is so close to the eyes that each shadow hides behind what throws it
		if (lamp.key == -8 && Speed::HasLampShadows())
			MoveToHand(lamp, view);
	}
}

// What a flashlight does to the air. Also those of others.
static void AddFlashlights(const ref_params_t *view)
{
	const float time = view->time;
	Eyes::StartFrame(view);
	Shine::StartFrame(view);
	if (!gClient || (!Air::HasBeams() && !Eyes::IsUsed() && !Shine::NeedsLamps()))
		return;

	const auto lamps = reinterpret_cast<const Light_t *>(gClient + 0x4CC550);
	for (int i = 0; i < 32; i++)
		if (const auto &lamp = lamps[i]; lamp.die >= time && lamp.radius > 0.0f && lamp.cone[0] > 1.0f && lamp.cone[0] < 120.0f)
		{
			if (Air::HasBeams())
				Air::AddBeam(lamp.origin, lamp.angles, Vector(1.0f, 0.95f, 0.84f) * 1.0f, lamp.cone[0], min(lamp.radius, 620.0f));
			Eyes::AddLamp(lamp.origin, lamp.angles, lamp.cone[0], lamp.radius);
			Shine::AddLamp(lamp.origin, lamp.angles, lamp.cone[0], lamp.radius);
		}
}

void Picture::BounceLight(const ref_params_t *view)
{
	if (IsHandPass())
		return;

	gIsNewFrame = true;
	StartSoft();
	StartPolish();
	StartLayers();
	Focus(view);
	ImproveFlashlight(view);
	Air::Frame(view);
	Flames::Frame(view);
	Wet::Frame(view);
	AddFlashlights(view);

	// The one in the hand, the phone and other things with a light, and the one of the suit
	constexpr int FLASHLIGHTS[] = { -8, -66, -1 }, OURS = -7717;
	static float strength;

	if (!HasBetterLight() || !gClient)
	{
		strength = 0.0f;
		return;
	}

	const auto lamps = reinterpret_cast<const Light_t *>(gClient + 0x4CC550);
	const Light_t *flashlight = nullptr;
	for (int key : FLASHLIGHTS)
		for (int i = 0; i < 32 && !flashlight; i++)
			if (lamps[i].key == key && lamps[i].die >= view->time && lamps[i].radius > 0.0f)
				flashlight = &lamps[i];

	if (!flashlight)
	{
		strength = 0.0f;
		return;
	}

	Vector ahead, angles = flashlight->angles, from = flashlight->origin;
	G::Engine.pfnAngleVectors(angles, ahead, nullptr, nullptr);

	pmtrace_t hit = {};
	G::Engine.pEventAPI->EV_SetTraceHull(2);
	G::Engine.pEventAPI->EV_PlayerTrace(from, from + ahead * flashlight->radius, PM_STUDIO_IGNORE, -1, &hit);

	const bool is_lit = !hit.startsolid && hit.fraction < 1.0f;
	const float left = 1.0f - hit.fraction;
	const float wanted = is_lit ? left * left : 0.0f;
	strength += (wanted - strength) * min(1.0f, view->frametime * 12.0f);

	if (!is_lit || strength < 0.02f)
		return;

	const float die = flashlight->die;
	const auto lamp = reinterpret_cast<Light_t *(__cdecl *)(int)>(gClient + 0x5C0F0)(OURS);
	lamp->origin = from + ahead * max(0.0f, hit.fraction * flashlight->radius - 28.0f);
	lamp->radius = 150.0f + 120.0f * hit.fraction;
	lamp->color = Vector(0.1f, 0.095f, 0.085f) * strength;
	lamp->die = die;
}

bool Picture::Install()
{
	const Fixes::Module client(M::GetClient());
	gClient = client.At<BYTE>(0);

	bool ok = !memcmp(gClient + 0x69630, "\x55\x8B\xEC\xB8\x24\x0C\x0C\x00", 8) && client.Hook(0x69630, hkCreateTexture, &orgCreateTexture);

	// The lightmaps took the nearest point as soon as they got small.
	if (!memcmp(gClient + 0x5A5A0, "\xC7\x04\x24\x00\x00\x18\x46", 7))
		U::Memory::WriteU32(gClient + 0x5A5A3, 0x46180400); // GL_LINEAR as a float
	else
		ok = false;

	Fixes::Check("soft smoke", InstallSoft());
	Fixes::Check("automatic resolution", InstallResolution(Fixes::Module(M::GetEngine())));
	Fixes::Check("light in the air", Air::Install(Fixes::Module(M::GetEngine())));
	Fixes::Check("light of fire", Flames::Install(client));
	Fixes::Check("gray of the night vision", InstallPolish());
	Fixes::Check("wet surfaces", Wet::Install(client));
	Fixes::Check("better rain", Rain::Install(client));
	return InstallGrain() && ok;
}

void Picture::ReadFog(float (&fog)[4])
{
	std::fill(std::begin(fog), std::end(fog), 0.0f);
	if (gl.IsEnabled(GL_FOG))
	{
		GLint kind = 0;
		gl.GetIntegerv(GL_FOG_MODE, &kind);
		fog[0] = kind == GL_LINEAR ? 1.0f : kind == GL_EXP ? 2.0f : 3.0f;
		gl.GetFloatv(GL_FOG_DENSITY, &fog[1]);
		gl.GetFloatv(GL_FOG_START, &fog[2]);
		gl.GetFloatv(GL_FOG_END, &fog[3]);
	}
}

void Picture::DrawFlat()
{
	const auto &draw = U::Gfx::gl;
	draw.Disable(GL_DEPTH_TEST);
	draw.Disable(GL_CULL_FACE);
	draw.Disable(GL_ALPHA_TEST);
	draw.Disable(GL_BLEND);
	draw.Disable(GL_SCISSOR_TEST);
	draw.DepthMask(GL_FALSE);
}
