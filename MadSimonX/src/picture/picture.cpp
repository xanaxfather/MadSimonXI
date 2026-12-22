#include "picture_internal.hpp"

#include "common/settings.hpp"
#include "fixes/fixes.hpp"
#include "utils/gfx.hpp"

#include <algorithm>
#include <map>
#include <string>

using namespace Picture;

Gl_t Picture::gl;

static cvar_t *gLight;
static BYTE *gClient;

// Far above of the names that the engine and the rest of the mod use
constexpr GLuint FIRST_COPY = 0x4D570000;

void Picture::Register()
{
	gLight = Settings::Register("smn_better_light", "1");
	gWater = Settings::Register("smn_better_water", "1");
	gOcclusion = Settings::Register("smn_ambient_occlusion", "100");
	RegisterLens();
	RegisterSoft();
}

bool Picture::HasBetterLight()
{
	return gLight && gLight->value > 0.0f;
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
	LOAD(GetUniformLocation); LOAD(Uniform1i); LOAD(Uniform1f); LOAD(Uniform2f); LOAD(Uniform4fv); LOAD(GenFramebuffers);
	LOAD(BindFramebuffer); LOAD(FramebufferTexture2D); LOAD(CheckFramebufferStatus); LOAD(GenerateMipmap);
#undef LOAD

	state = ok ? 1 : -1;
	return ok;
}

GLuint Picture::MakeProgram(const char *name, const char *vertex, const char *fragment)
{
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
			G::Engine.Con_Printf("MadSimonX: the %s shader does not work: %s\n", name, log);
			gl.DeleteShader(shader);
			return 0;
		}

		gl.AttachShader(program, shader);
		gl.DeleteShader(shader);
	}

	gl.LinkProgram(program);
	gl.GetProgramiv(program, 0x8B82, &ok);
	return ok ? program : 0;
}

const char *Picture::c_common = R"(
uniform sampler2D scene, depth;
uniform vec4 lens, frame; // Projection. Size of a pixel, range of the depth
float raw(vec2 uv) { return (texture2D(depth, uv).r - frame.z) / frame.w; }
float range(float d) { return lens.w / (d * 2.0 - 1.0 + lens.z); }
float far_at(vec2 uv) { return range(min(raw(uv), 1.0)); }
vec3 place(vec2 uv, float z) { return vec3((uv * 2.0 - 1.0) / lens.xy * z, -z); }
float grid(vec2 p) { return fract(52.9829189 * fract(dot(floor(p), vec2(0.06711056, 0.00583715)))); }
)";

View_t Picture::GetView()
{
	View_t view;
	float matrix[16];

	gl.GetIntegerv(GL_VIEWPORT, view.box);
	gl.GetFloatv(GL_PROJECTION_MATRIX, matrix);
	gl.GetFloatv(GL_DEPTH_RANGE, view.range);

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
}

void Picture::Bind(int unit, Copy_t copy)
{
	U::Gfx::gl.ActiveTexture(0x84C0 + unit);
	U::Gfx::gl.BindTexture(GL_TEXTURE_2D, FIRST_COPY + copy);
}

void Picture::Prepare(Copy_t copy, const View_t &view)
{
	static int sizes[COPY_COUNT][2];
	constexpr GLenum CLAMP = 0x812F;

	const auto &draw = U::Gfx::gl;
	const int divide = copy == COPY_HALF ? 2 : 1;
	const int w = (view.box[2] + divide - 1) / divide, h = (view.box[3] + divide - 1) / divide;

	Bind(0, copy);
	if (sizes[copy][0] != w || sizes[copy][1] != h)
	{
		const GLenum filter = copy == COPY_DEPTH ? GL_NEAREST : GL_LINEAR;
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, CLAMP);
		draw.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, CLAMP);
		sizes[copy][0] = w;
		sizes[copy][1] = h;

		if (copy == COPY_HALF)
			draw.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		else
			gl.CopyTexImage2D(GL_TEXTURE_2D, 0, copy == COPY_DEPTH ? 0x81A6 : GL_RGB8, view.box[0], view.box[1], w, h, 0);
		return;
	}

	if (copy != COPY_HALF)
		gl.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, view.box[0], view.box[1], w, h);
}

//
// The game's own textures for bumps and lamps had pictures for the distance, but
// jumped from one to the next. The jump was a ring around the player, and the lower
// the resolution, the closer it was.
//

static int(__cdecl *orgCreateTexture)(const char *file, int mipmaps, int id);

static int __cdecl hkCreateTexture(const char *file, int mipmaps, int id)
{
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

struct Lamp_t
{
	Vector origin;
	float radius;
	Vector color;
	float die, decay;
	int key;
	Vector angles;
	float cone[2];
	char picture[64];
};

static_assert(sizeof(Lamp_t) == 0x7C);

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

void Picture::BounceLight(const ref_params_t *view)
{
	gIsNewFrame = true;
	StartSoft();
	Focus(view);

	constexpr int FLASHLIGHT = -1, OURS = -7717;
	static float strength;

	if (!HasBetterLight() || !gClient)
	{
		strength = 0.0f;
		return;
	}

	const auto lamps = reinterpret_cast<const Lamp_t *>(gClient + 0x4CC550);
	const Lamp_t *flashlight = nullptr;
	for (int i = 0; i < 32; i++)
		if (lamps[i].key == FLASHLIGHT && lamps[i].die >= view->time && lamps[i].radius > 0.0f)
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
	const auto lamp = reinterpret_cast<Lamp_t *(__cdecl *)(int)>(gClient + 0x5C0F0)(OURS);
	lamp->origin = from + ahead * max(0.0f, hit.fraction * 700.0f - 28.0f);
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
	return InstallGrain() && ok;
}
