#include "picture_internal.hpp"

#include "air.hpp"
#include "flames.hpp"

#include "common/settings.hpp"
#include "utils/gfx.hpp"

#include <r_efx.h>
#include <triangleapi.h>

using namespace Picture;

//
// Smoke, steam and fog are flat pictures, which end in a hard line where they touch a
// wall or the ground. They fade out in front of it here, and in front of the eyes.
//

static cvar_t *gSoft;
static GLuint gProgram;
static GLint gWhole = -1;
static bool gIsFresh; // The depth was copied in this frame

static const char *c_fragment = R"(
uniform float reach; // How far in front of a wall it starts to fade
uniform vec4 kind; // 1 if it is added to the picture, fog, size of the picture on the card
void main()
{
	vec4 color = texture2D(scene, gl_TexCoord[0].xy) * gl_Color;

	if (kind.y > 0.5)
	{
		float c = gl_FogFragCoord;
		float clear = kind.y < 1.5 ? (gl_Fog.end - c) * gl_Fog.scale : kind.y < 2.5 ? exp(-gl_Fog.density * c) : exp(-gl_Fog.density * gl_Fog.density * c * c);
		color.rgb = mix(gl_Fog.color.rgb, color.rgb, clamp(clear, 0.0, 1.0));
	}

	float here = range((gl_FragCoord.z - frame.z) / frame.w);
	float soft = clamp((far_at(gl_FragCoord.xy * kind.zw) - here) / reach, 0.0, 1.0) * clamp((here - 5.0) / 30.0, 0.0, 1.0);
	soft = soft * soft * (3.0 - 2.0 * soft);

	gl_FragColor = kind.x > 0.5 ? vec4(color.rgb * soft, color.a) : vec4(color.rgb, color.a * soft);
}
)";

void Picture::RegisterSoft()
{
	gSoft = Settings::Register("smn_soft_smoke", "1");
}

void Picture::StartSoft()
{
	gIsFresh = false;
}

static float gKind[4];

static void SetKind(int mode)
{
	const float is_added = mode == kRenderTransAdd || mode == kRenderGlow ? 1.0f : 0.0f;
	if (gKind[0] != is_added)
	{
		gKind[0] = is_added;
		gl.Uniform4fv(gWhole, 1, gKind);
	}
}

static GLint gBefore;

// The unit of the textures has to be the first one afterwards, and the engine remembers what it
// has bound there. So nothing but the second unit is touched.
bool Picture::ReadySoft()
{
	static bool has_failed;
	if (!gProgram && !has_failed && gSoft->value > 0.0f && U::Gfx::IsReady() && HasGl())
	{
		gProgram = MakeProgram("smoke", nullptr, c_fragment);
		has_failed = !gProgram;
		if (gProgram)
			gWhole = gl.GetUniformLocation(gProgram, "kind");
	}
	return gProgram != 0;
}

static bool Begin(int mode, bool is_fire = false)
{
	if (gSoft->value <= 0.0f || !U::Gfx::IsReady() || !HasGl())
		return false;

	if (!ReadySoft())
		return false;

	const auto &draw = U::Gfx::gl;
	draw.ActiveTexture(0x84C1);
	gl.GetIntegerv(GL_TEXTURE_BINDING_2D, &gBefore);

	gl.UseProgram(gProgram);
	if (!gIsFresh)
	{
		gIsFresh = true;

		draw.ActiveTexture(0x84C0);
		GLint first = 0;
		gl.GetIntegerv(GL_TEXTURE_BINDING_2D, &first);
		const auto view = GetView();
		Prepare(COPY_DEPTH, view);
		draw.BindTexture(GL_TEXTURE_2D, first);
		SetView(gProgram, view);

		// Max quality scales the size of the window, see DrawOcclusion.
		GLfloat real[4] = {};
		gl.GetFloatv(GL_VIEWPORT, real);
		gl.Viewport(0, 0, 100, 100);
		gl.GetFloatv(GL_VIEWPORT, real);
		gl.Viewport(view.box[0], view.box[1], view.box[2], view.box[3]);
		const float scale = max(1.0f, real[2] / 100.0f);

		GLint fog = 0;
		if (gl.IsEnabled(GL_FOG))
			gl.GetIntegerv(GL_FOG_MODE, &fog);
		gKind[1] = !fog ? 0.0f : fog == GL_LINEAR ? 1.0f : fog == GL_EXP ? 2.0f : 3.0f;
		gKind[2] = 1.0f / (view.box[2] * scale);
		gKind[3] = 1.0f / (view.box[3] * scale);
		gKind[0] = -1.0f;
	}

	// Fire burns inside of barrels and between logs. With the distance of smoke it was gone.
	static float reach;
	if (const float wanted = is_fire ? 4.0f : 22.0f; reach != wanted)
		gl.Uniform1f(gl.GetUniformLocation(gProgram, "reach"), reach = wanted);

	SetKind(mode);
	Bind(1, COPY_DEPTH);
	draw.ActiveTexture(0x84C0);
	return true;
}

static void End()
{
	const auto &draw = U::Gfx::gl;
	gl.UseProgram(0);
	draw.ActiveTexture(0x84C1);
	draw.BindTexture(GL_TEXTURE_2D, gBefore);
	draw.ActiveTexture(0x84C0);
}

// Sprites of the engine. Most of them are lights, and those belong to their wall.
static bool IsSmoke(const cl_entity_t *entity)
{
	const int mode = entity->curstate.rendermode;
	if (mode != kRenderTransAdd && mode != kRenderTransAlpha && mode != kRenderTransTexture)
		return false;

	const char *name = entity->model ? entity->model->name : "";
	if (strstr(name, "lightfog") || strstr(name, "glowfog"))
		return false;

	for (const char *part : { "smoke", "steam", "mist", "fog", "puff", "stmbal" })
		if (strstr(name, part))
			return true;

	return false;
}

// The flat beams that the game has below its lamps
static bool IsBeam(const cl_entity_t *entity)
{
	const char *name = entity->model ? entity->model->name : "";
	return strstr(name, "lightfog") != nullptr;
}

static void(__cdecl *orgDrawSprite)(cl_entity_t *);

static void __cdecl hkDrawSprite(cl_entity_t *entity)
{
	const bool is_fire = strstr(entity->model ? entity->model->name : "", "fire") != nullptr;
	if (Flames::IsFire(entity))
		Flames::Seen(entity->origin, 34.0f * max(0.3f, entity->curstate.scale));

	const int amount = entity->curstate.renderamt;
	if (const float covered = IsBeam(entity) ? Air::Covers(entity->origin) : 0.0f; covered > 0.0f)
		entity->curstate.renderamt = static_cast<int>(amount * (1.0f - 0.6f * covered));

	const bool is_soft = (is_fire || IsSmoke(entity)) && Begin(entity->curstate.rendermode, is_fire);
	if (!Flames::IsFire(entity) || !Flames::DrawBetween(entity, orgDrawSprite))
		orgDrawSprite(entity);
	if (is_soft)
		End();
	entity->curstate.renderamt = amount;
}

// Particles of the game. Each kind says by itself how it is mixed.
static void (*orgRenderMode)(int);

static void SoftRenderMode(int mode)
{
	orgRenderMode(mode);
	SetKind(mode);
}

static void(__fastcall *orgDrawParticles)(void *);

static void __fastcall hkDrawParticles(void *system)
{
	Flames::SeenParticles(system);
	if (!Begin(kRenderTransAdd, Flames::IsFire(system)))
	{
		orgDrawParticles(system);
		return;
	}

	auto &render_mode = const_cast<triangleapi_t *>(G::Engine.pTriAPI)->RenderMode;
	orgRenderMode = render_mode;
	render_mode = SoftRenderMode;
	orgDrawParticles(system);
	render_mode = orgRenderMode;
	End();
}

bool Picture::InstallSoft()
{
	const Fixes::Module engine(M::GetEngine()), client(M::GetClient());

	return !memcmp(engine.At<BYTE>(0x67D80), "\x55\x8B\xEC\x83\xEC\x4C\x8B\x45\x08\x8B\x88", 11) && !memcmp(client.At<BYTE>(0x81D60), "\x55\x8B\xEC\x83\xEC\x30\x56\x57\x8B\xF9", 10)
		&& engine.Hook(0x67D80, hkDrawSprite, &orgDrawSprite) && client.Hook(0x81D60, hkDrawParticles, &orgDrawParticles);
}
