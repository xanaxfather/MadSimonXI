#include "events.hpp"
#include "shaders.hpp"

#include <algorithm>
#include <map>
#include <type_traits>

#include <Windows.h>
#include <gl/GL.h>

#include "utils/gfx.hpp"
#include "utils/rendering.hpp"

using namespace Chaos;
using U::Gfx::gl;

// Newer than the header that comes with Windows.
constexpr GLenum GL_FRAGMENT_SHADER_ = 0x8B30;
constexpr GLenum GL_VERTEX_SHADER_ = 0x8B31;
constexpr GLenum GL_COMPILE_STATUS_ = 0x8B81;
constexpr GLenum GL_LINK_STATUS_ = 0x8B82;
constexpr GLenum GL_DEPTH_COMPONENT24_ = 0x81A6;
constexpr GLenum GL_CLAMP_TO_EDGE_ = 0x812F;
constexpr GLenum GL_TEXTURE0_ = 0x84C0;

static struct
{
	decltype(&::glCopyTexImage2D) CopyTexImage2D;
	decltype(&::glCopyTexSubImage2D) CopyTexSubImage2D;
	decltype(&::glGetFloatv) GetFloatv;
	decltype(&::glGetIntegerv) GetIntegerv;
	decltype(&::glGetError) GetError;
	decltype(&::glPolygonMode) PolygonMode;
	decltype(&::glClear) Clear;
	decltype(&::glClearColor) ClearColor;

	GLuint(APIENTRY *CreateShader)(GLenum);
	void(APIENTRY *ShaderSource)(GLuint, GLsizei, const char *const *, const GLint *);
	void(APIENTRY *CompileShader)(GLuint);
	void(APIENTRY *GetShaderiv)(GLuint, GLenum, GLint *);
	void(APIENTRY *GetShaderInfoLog)(GLuint, GLsizei, GLsizei *, char *);
	void(APIENTRY *DeleteShader)(GLuint);
	GLuint(APIENTRY *CreateProgram)();
	void(APIENTRY *AttachShader)(GLuint, GLuint);
	void(APIENTRY *LinkProgram)(GLuint);
	void(APIENTRY *GetProgramiv)(GLuint, GLenum, GLint *);
	void(APIENTRY *UseProgram)(GLuint);
	GLint(APIENTRY *GetUniformLocation)(GLuint, const char *);
	void(APIENTRY *Uniform1i)(GLint, GLint);
	void(APIENTRY *Uniform1f)(GLint, GLfloat);
	void(APIENTRY *Uniform2f)(GLint, GLfloat, GLfloat);
	void(APIENTRY *Uniform3f)(GLint, GLfloat, GLfloat, GLfloat);
	void(APIENTRY *Uniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
	void(APIENTRY *Uniform4fv)(GLint, GLsizei, const GLfloat *);
} ext;

static bool gIsReady;
static std::map<std::string, GLuint> gPrograms; // 0 for those that did not compile

// The names are given out by us, see gfx.cpp.
constexpr GLuint TexScreen = 0x4D540000;
constexpr GLuint TexDepth = 0x4D540002;
constexpr GLuint TexHand = 0x4D540003; // Depth of the left hand, which is drawn after the room
constexpr GLuint TexPrevious = 0x4D540010; // And the next ones, one for each layer
constexpr size_t MaxLayers = Frame_t::MaxShaders;

static int gWidth, gHeight;
static float gProjection[16];
static float gModelView[16];
static float gDepthRange[2] = { 0.0f, 1.0f };
static bool gHasRoom, gHasHand; // The depth of the room was kept, and there is one of the left hand

// The effects on top of each other. One that is not asked for anymore stays
// until it has faded out.
struct Layer_t
{
	std::string name;
	float params[4] = {};
	float amount = 0.0f;
	bool wanted = true;
	float age = 0.0f;

	GLuint slot = 0; // Of the previous picture
	bool has_previous = false;
	float since = 0.0f; // Its age
	float hold = 0.0f;  // Seconds until the next picture of the slideshow
};

static std::vector<Layer_t> gLayers;

static float gLightAmount;
static Frame_t gLight;
static std::vector<Light_t> gLamps;

static float gClock;
static GLuint gPrevious = TexPrevious;
static float gSincePrevious;

bool Fx::Init()
{
	if (!U::Gfx::IsReady())
		return false;

	auto lib = GetModuleHandleA("opengl32.dll");
	auto get_proc = reinterpret_cast<PROC(WINAPI *)(const char *)>(GetProcAddress(lib, "wglGetProcAddress"));

	bool ok = get_proc != nullptr;

	auto load = [&](auto &func, const char *name)
		{
			using Func = std::remove_reference_t<decltype(func)>;

			func = reinterpret_cast<Func>(GetProcAddress(lib, name));
			if (!func && get_proc)
				func = reinterpret_cast<Func>(get_proc(name));

			if (!func)
			{
				G::Engine.Con_DPrintf("MadSimonX: no %s.\n", name);
				ok = false;
			}
		};

	load(ext.CopyTexImage2D, "glCopyTexImage2D");
	load(ext.CopyTexSubImage2D, "glCopyTexSubImage2D");
	load(ext.GetFloatv, "glGetFloatv");
	load(ext.GetIntegerv, "glGetIntegerv");
	load(ext.GetError, "glGetError");
	load(ext.PolygonMode, "glPolygonMode");
	load(ext.Clear, "glClear");
	load(ext.ClearColor, "glClearColor");
	load(ext.CreateShader, "glCreateShader");
	load(ext.ShaderSource, "glShaderSource");
	load(ext.CompileShader, "glCompileShader");
	load(ext.GetShaderiv, "glGetShaderiv");
	load(ext.GetShaderInfoLog, "glGetShaderInfoLog");
	load(ext.DeleteShader, "glDeleteShader");
	load(ext.CreateProgram, "glCreateProgram");
	load(ext.AttachShader, "glAttachShader");
	load(ext.LinkProgram, "glLinkProgram");
	load(ext.GetProgramiv, "glGetProgramiv");
	load(ext.UseProgram, "glUseProgram");
	load(ext.GetUniformLocation, "glGetUniformLocation");
	load(ext.Uniform1i, "glUniform1i");
	load(ext.Uniform1f, "glUniform1f");
	load(ext.Uniform2f, "glUniform2f");
	load(ext.Uniform3f, "glUniform3f");
	load(ext.Uniform4f, "glUniform4f");
	load(ext.Uniform4fv, "glUniform4fv");

	gIsReady = ok;
	return ok;
}

bool Fx::IsReady()
{
	return gIsReady;
}

static GLuint Compile(GLenum type, const std::string &source, const char *name)
{
	const GLuint shader = ext.CreateShader(type);
	const char *text = source.c_str();

	ext.ShaderSource(shader, 1, &text, nullptr);
	ext.CompileShader(shader);

	GLint ok = 0;
	ext.GetShaderiv(shader, GL_COMPILE_STATUS_, &ok);

	if (!ok)
	{
		char log[900] = {};
		ext.GetShaderInfoLog(shader, sizeof(log), nullptr, log);
		G::Engine.Con_Printf("MadSimonX: shader '%s' failed: %s\n", name, log);
		ext.DeleteShader(shader);
		return 0;
	}

	return shader;
}

static GLuint GetProgram(const std::string &name)
{
	auto it = gPrograms.find(name);
	if (it != gPrograms.end())
		return it->second;

	GLuint program = 0;

	for (auto &&s : c_shaders)
	{
		if (name != s.name)
			continue;

		static const GLuint s_vertex = Compile(GL_VERTEX_SHADER_,
			"#version 120\nvoid main() { gl_Position = vec4(gl_Vertex.xy, 0.0, 1.0); gl_TexCoord[0] = gl_MultiTexCoord0; }", "vertex");

		const GLuint fragment = Compile(GL_FRAGMENT_SHADER_,
			std::string(c_prelude) + "vec3 fx(vec2 uv) {\n" + s.body + "\n}\n" + c_epilogue, s.name);

		if (!s_vertex || !fragment)
			break;

		program = ext.CreateProgram();
		ext.AttachShader(program, s_vertex);
		ext.AttachShader(program, fragment);
		ext.LinkProgram(program);

		GLint ok = 0;
		ext.GetProgramiv(program, GL_LINK_STATUS_, &ok);
		if (!ok)
		{
			G::Engine.Con_Printf("MadSimonX: shader '%s' did not link.\n", s.name);
			program = 0;
		}
	}

	gPrograms[name] = program;
	return program;
}

int Fx::CompileAll()
{
	int failed = 0;
	for (auto &&s : c_shaders)
		failed += gIsReady && GetProgram(s.name) ? 0 : 1;

	return failed;
}

static void SetupTexture(GLuint id, GLenum format)
{
	gl.BindTexture(GL_TEXTURE_2D, id);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, format == GL_RGB8 ? GL_LINEAR : GL_NEAREST);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, format == GL_RGB8 ? GL_LINEAR : GL_NEAREST);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE_);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE_);
	ext.CopyTexImage2D(GL_TEXTURE_2D, 0, format, 0, 0, gWidth, gHeight, 0);
}

static void Capture(GLuint id)
{
	gl.BindTexture(GL_TEXTURE_2D, id);
	ext.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, gWidth, gHeight);
}

static void Pass(const char *name, const float *params, float amount)
{
	const GLuint program = GetProgram(name);
	if (!program)
		return;

	auto at = [program](const char *uniform) { return ext.GetUniformLocation(program, uniform); };

	ext.UseProgram(program);
	ext.Uniform1i(at("tex"), 0);
	ext.Uniform1i(at("prv"), 1);
	ext.Uniform1i(at("dep"), 2);
	ext.Uniform1i(at("hnd"), 3);
	ext.Uniform1f(at("two"), gHasHand ? 1.0f : 0.0f);
	ext.Uniform2f(at("res"), static_cast<float>(gWidth), static_cast<float>(gHeight));
	ext.Uniform1f(at("t"), gClock);
	ext.Uniform1f(at("dt"), gSincePrevious);
	ext.Uniform1f(at("amt"), amount);
	ext.Uniform1f(at("seed"), 0.0f);
	ext.Uniform4f(at("p"), params[0], params[1], params[2], params[3]);

	// Turns the depth back into a distance.
	ext.Uniform4f(at("proj"), gProjection[10], gProjection[14], gDepthRange[0], gDepthRange[1]);

	const Frame_t &l = gLight;
	ext.Uniform3f(at("mul"), l.mul[0], l.mul[1], l.mul[2]);
	ext.Uniform3f(at("add"), l.add[0], l.add[1], l.add[2]);
	ext.Uniform4f(at("misc"), l.gamma, l.saturation, l.ambient, 0.0f);
	ext.Uniform4f(at("spot"), l.spot_x, l.spot_y, l.spot_r, l.spot_dark);
	ext.Uniform3f(at("fogc"), l.fog_color[0], l.fog_color[1], l.fog_color[2]);
	ext.Uniform3f(at("ringc"), l.ring_color[0], l.ring_color[1], l.ring_color[2]);
	ext.Uniform4f(at("dist"), l.fog, l.ring, l.ring_width, 0.0f);

	if (gProjection[0] != 0.0f && gProjection[5] != 0.0f)
		ext.Uniform4f(at("view"), 1.0f / gProjection[0], 1.0f / gProjection[5], gProjection[8], gProjection[9]);
	const float *mv = gModelView;
	ext.Uniform3f(at("mx"), mv[0], mv[1], mv[2]);
	ext.Uniform3f(at("my"), mv[4], mv[5], mv[6]);
	ext.Uniform3f(at("mz"), mv[8], mv[9], mv[10]);
	ext.Uniform3f(at("mt"), mv[12], mv[13], mv[14]);

	// Only the lighting pass has them.
	if (const GLint where = at("lpos"); where >= 0 && gProjection[0] != 0.0f && gProjection[5] != 0.0f)
	{
		constexpr int Limit = 24;
		float positions[Limit][4] = {}, colors[Limit][4] = {};
		const int count = min(static_cast<int>(gLamps.size()), Limit);

		for (int i = 0; i < count; i++)
		{
			auto &&lamp = gLamps[i];
			const float *m = gModelView;
			for (int j = 0; j < 3; j++)
				positions[i][j] = m[j] * lamp.origin.x + m[4 + j] * lamp.origin.y + m[8 + j] * lamp.origin.z + m[12 + j];

			positions[i][3] = max(lamp.radius, 1.0f);
			colors[i][0] = lamp.color.r / 255.0f;
			colors[i][1] = lamp.color.g / 255.0f;
			colors[i][2] = lamp.color.b / 255.0f;
			colors[i][3] = lamp.dark ? 1.0f : 0.0f;
		}

		ext.Uniform4fv(where, Limit, positions[0]);
		ext.Uniform4fv(at("lcol"), Limit, colors[0]);
		ext.Uniform1i(at("lights"), count);
	}

	if (gHasHand)
	{
		gl.ActiveTexture(GL_TEXTURE0_ + 3);
		gl.BindTexture(GL_TEXTURE_2D, TexHand);
	}
	gl.ActiveTexture(GL_TEXTURE0_ + 1);
	gl.BindTexture(GL_TEXTURE_2D, gPrevious);
	gl.ActiveTexture(GL_TEXTURE0_ + 2);
	gl.BindTexture(GL_TEXTURE_2D, TexDepth);
	gl.ActiveTexture(GL_TEXTURE0_);
	gl.BindTexture(GL_TEXTURE_2D, TexScreen);

	gl.Disable(GL_BLEND);
	gl.Begin(GL_QUADS);
	gl.TexCoord2f(0, 0); gl.Vertex2f(-1, -1);
	gl.TexCoord2f(1, 0); gl.Vertex2f(1, -1);
	gl.TexCoord2f(1, 1); gl.Vertex2f(1, 1);
	gl.TexCoord2f(0, 1); gl.Vertex2f(-1, 1);
	gl.End();

	ext.UseProgram(0);
}

void Fx::Before3D()
{
	if (!gIsReady)
		return;

	const Frame_t &f = gFrame;

	// Maps have holes in the places that nobody is supposed to see, and the
	// engine does not clean the screen behind them.
	if (f.wireframe || f.thirdperson || f.fov > 0.0f || f.height != 0.0f || f.yaw != 0.0f || f.pitch != 0.0f || f.roll != 0.0f)
	{
		ext.ClearColor(0.0f, 0.0f, 0.0f, 1.0f);
		ext.Clear(GL_COLOR_BUFFER_BIT);
		ext.ClearColor(1.0f, 0.0f, 0.0f, 0.5f); // The engine's own
	}

	if (f.wireframe)
		ext.PolygonMode(GL_FRONT_AND_BACK, GL_LINE);
}

bool Fx::IsBusy()
{
	return !gLayers.empty() || gLightAmount > 0.0f || gFrame.shader_count > 0 || gFrame.wireframe;
}

void Fx::After3D()
{
	if (!gIsReady)
		return;

	ext.GetFloatv(GL_PROJECTION_MATRIX, gProjection);
	ext.GetFloatv(GL_MODELVIEW_MATRIX, gModelView);
	ext.GetFloatv(GL_DEPTH_RANGE, gDepthRange);
}

static bool UsesDepth(const std::string &name)
{
	for (auto other : { "blur", "missing", "slip", "lowtex", "devgrid", "zfight", "mirrorhall", "flood", "zone", "tiles", "overgrown", "groundfog", "blueprint" })
	{
		if (name == other)
			return true;
	}
	return false;
}

static void DrawLayer(Layer_t &layer, float passed)
{
	const GLuint previous = TexPrevious + layer.slot;
	layer.age += passed;

	if (layer.name == "slideshow")
	{
		// Shows an old picture for a while. The parameter is for how long.
		layer.hold -= passed;
		if (!layer.has_previous || layer.hold <= 0.0f)
		{
			Capture(previous);
			layer.hold = layer.params[0] > 0.0f ? layer.params[0] : Random(0.1f, 1.1f);
			layer.has_previous = true;
		}

		gl.BindTexture(GL_TEXTURE_2D, previous);
		gl.Disable(GL_BLEND);
		gl.Enable(GL_TEXTURE_2D);
		gl.Color4ub(255, 255, 255, 255);

		const float fw = static_cast<float>(gWidth), fh = static_cast<float>(gHeight);
		gl.Begin(GL_QUADS);
		gl.TexCoord2f(0, 1); gl.Vertex2f(0, 0);
		gl.TexCoord2f(1, 1); gl.Vertex2f(fw, 0);
		gl.TexCoord2f(1, 0); gl.Vertex2f(fw, fh);
		gl.TexCoord2f(0, 0); gl.Vertex2f(0, fh);
		gl.End();
		return;
	}

	Capture(TexScreen);

	if (!layer.has_previous)
	{
		Capture(previous);
		layer.has_previous = true;
		layer.since = 0.0f;
	}
	layer.since += passed;

	gPrevious = previous;
	gSincePrevious = layer.since;
	Pass(layer.name.c_str(), layer.params, layer.amount);

	// Not on every frame: the steps would be too small for 8 bits and the
	// trails would never be gone.
	if ((layer.name == "trails" && layer.since >= 0.012f) || layer.name == "mirrorhall")
	{
		Capture(previous);
		layer.since = 0.0f;
	}
}

static void ReadyTextures()
{
	const int w = U::Draw::ScreenWidth(), h = U::Draw::ScreenHeight();
	if (w == gWidth && h == gHeight)
		return;

	gWidth = w;
	gHeight = h;
	SetupTexture(TexScreen, GL_RGB8);
	for (GLuint i = 0; i < MaxLayers; i++)
		SetupTexture(TexPrevious + i, GL_RGB8);
	for (auto &&layer : gLayers)
		layer.has_previous = false;
	SetupTexture(TexDepth, GL_DEPTH_COMPONENT24_);
	SetupTexture(TexHand, GL_DEPTH_COMPONENT24_);
}

// The distance is needed by the lighting and by some of the effects.
static bool WantsDepth()
{
	return gLightAmount > 0.0f || std::any_of(gLayers.begin(), gLayers.end(), [](auto &&l) { return UsesDepth(l.name); });
}

// The flood, the tiles and all others that lie on the floor were gone with something in both
// hands, or with a mask on: the engine clears the distances before it draws those.
void Fx::KeepDepth()
{
	if (!gIsReady || !WantsDepth())
		return;

	U::Gfx::Begin();
	ReadyTextures();
	Capture(TexDepth);
	U::Gfx::End();
	gHasRoom = true;
}

void Fx::Draw()
{
	gHasHand = std::exchange(gHasRoom, false);
	if (!gIsReady)
		return;

	ext.PolygonMode(GL_FRONT_AND_BACK, GL_FILL);

	static float s_last;
	const float now = G::Engine.GetClientTime();
	const float passed = std::clamp(now - s_last, 0.0f, 0.1f);
	s_last = now;
	gClock += passed;

	// Effects come and go within a moment instead of popping up, each on its own.
	for (auto &&layer : gLayers)
		layer.wanted = false;

	for (int i = 0; i < gFrame.shader_count; i++)
	{
		auto &&wanted = gFrame.shaders[i];

		auto it = std::find_if(gLayers.begin(), gLayers.end(), [&](auto &&l) { return l.name == wanted.name && !l.wanted; });
		if (it == gLayers.end())
		{
			if (gLayers.size() >= MaxLayers)
			{
				// Takes the place of one that fades out.
				it = std::find_if(gLayers.begin(), gLayers.end(), [](auto &&l) { return !l.wanted; });
				if (it == gLayers.end())
					break;
				gLayers.erase(it);
			}

			Layer_t layer;
			layer.name = wanted.name;
			while (std::any_of(gLayers.begin(), gLayers.end(), [&](auto &&l) { return l.slot == layer.slot; }))
				layer.slot++;

			gLayers.push_back(layer);
			it = gLayers.end() - 1;
		}

		std::copy_n(wanted.sp, 4, it->params);
		it->wanted = true;
		it->amount = min(it->amount + passed * (wanted.strength > 1.0f ? 1000.0f : 2.5f), min(wanted.strength, 1.0f));
	}

	std::erase_if(gLayers, [&](auto &&l) { return !l.wanted && (l.amount -= passed * 2.5f) <= 0.0f; });

	gLamps = ActiveLights();
	const bool wants_light = gFrame.has_tint || gFrame.fog > 0.0f || gFrame.ring > 0.0f || gFrame.ambient != 1.0f || !gLamps.empty();
	if (wants_light)
		gLight = gFrame;

	gLightAmount = std::clamp(gLightAmount + (wants_light ? passed : -passed) * 2.5f, 0.0f, 1.0f);

	if (gLayers.empty() && gLightAmount <= 0.0f)
		return;

	U::Gfx::Begin();

	ReadyTextures();
	if (WantsDepth())
		Capture(gHasHand ? TexHand : TexDepth);

	if (gLightAmount > 0.0f)
	{
		Capture(TexScreen);

		const float none[4] = {};
		Pass("light", none, gLightAmount);
	}

	for (auto &&layer : gLayers)
		DrawLayer(layer, passed);

	U::Gfx::End();
}
