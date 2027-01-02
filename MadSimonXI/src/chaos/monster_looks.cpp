#include "events.hpp"

#include "bots/bots.hpp"

#include <algorithm>
#include <Windows.h>
#include <gl/GL.h>

#include "blood/blood.hpp"

#include "player/movement.hpp"
#include "entities/own_entities.hpp"
#include "skins/skins.hpp"
#include "entities/trigger_viewer.hpp"
#include "player/weapons.hpp"
#include "feel/feel.hpp"
#include "fixes/fixes.hpp"

#include "utils/ent_utils.hpp"
#include "utils/gfx.hpp"
#include "utils/mem_utils.hpp"
#include "world/world.hpp"

using namespace Chaos;

//
// Changes the way monsters look while they are drawn. The entities are not
// touched, so it can not break anything in the game's logic.
//

struct
{
	decltype(&::glMatrixMode) MatrixMode;
	decltype(&::glPushMatrix) PushMatrix;
	decltype(&::glPopMatrix) PopMatrix;
	decltype(&::glTranslatef) Translatef;
	decltype(&::glRotatef) Rotatef;
	decltype(&::glScalef) Scalef;
	decltype(&::glDepthRange) DepthRange;
	decltype(&::glGetFloatv) GetFloatv;
	decltype(&::glLoadMatrixf) LoadMatrixf;
	decltype(&::glMultMatrixf) MultMatrixf;
} static mat;

static engine_studio_api_t *gStudio; // The client's copy
static r_studio_interface_t *gInterface;

static int (*orgDrawModel)(int flags);
static int (*orgDrawPlayer)(int, entity_state_t *);

// However it is left, see Fixes::ForgetTexture
struct ForgetTexture_t
{
	~ForgetTexture_t() { Fixes::ForgetTexture(); }
};

static int hkDrawPlayer(int flags, entity_state_t *state)
{
	const ForgetTexture_t forget;
	if (auto bot = state ? Bots::DrawnClient(state->number) : nullptr)
		return Bots::DrawClient(*bot, flags, state, orgDrawPlayer);
	const float scale = Movement::PlayerScale();
	auto ent = gStudio->GetCurrentEntity();
	if (scale == 1 || !ent || ent != G::Engine.GetLocalPlayer() || !state)
		return orgDrawPlayer(flags, state);

	const Vector feet = ent->origin - Vector(0, 0, state->usehull ? 18.f : 36.f);
	mat.MatrixMode(GL_MODELVIEW);
	mat.PushMatrix();
	mat.Translatef(feet.x, feet.y, feet.z);
	mat.Scalef(scale, scale, scale);
	mat.Translatef(-feet.x, -feet.y, -feet.z);
	const int result = orgDrawPlayer(flags, state);
	mat.MatrixMode(GL_MODELVIEW);
	mat.PopMatrix();
	return result;
}
static void (*orgEntityLight)(alight_s *light);

static const ModelFx_t *gCurrent;

static bool IsAffected(const cl_entity_t *ent)
{
	if (!gFrame.has_models || !ent || ent->index < 2 || ent == gStudio->GetViewEntity())
		return false;

	auto edict = U::Ent::Get(ent->index);
	return edict && (edict->v.flags & FL_MONSTER);
}

static studiohdr_t *GetHeader(model_s *model)
{
	return model && model->type == mod_studio ? static_cast<studiohdr_t *>(gStudio->Mod_Extradata(model)) : nullptr;
}

// Some models keep animations in files of their own, and the game does not have
// all of those. Playing one that is missing would crash it.
static bool IsInside(studiohdr_t *header, int sequence)
{
	auto sequences = reinterpret_cast<mstudioseqdesc_t *>(reinterpret_cast<byte *>(header) + header->seqindex);
	return sequence >= 0 && sequence < header->numseq && !sequences[sequence].seqgroup;
}

// The first animation with this text in its name.
static int FindIn(studiohdr_t *header, const char *part)
{
	auto sequences = reinterpret_cast<mstudioseqdesc_t *>(reinterpret_cast<byte *>(header) + header->seqindex);
	for (int i = 0; i < header->numseq; i++)
	{
		if (!sequences[i].seqgroup && strstr(sequences[i].label, part))
			return i;
	}

	return -1;
}

// The heads and hands that a .skin or an entity of the player turns. Right after the bones are set up:
// for the renderer of the game, which has the lamps and never gets to hkEntityLight, for the shadows,
// which are drawn without hkDrawModel, and for the eyes.
void Skins::PoseBones(const cl_entity_t *entity, const studiohdr_t *header, float (*bones)[3][4])
{
	if (!entity || entity->index < 2 || !header || !bones || !gStudio || entity == gStudio->GetViewEntity() || header->numbones > MAXSTUDIOBONES)
		return;

	auto pose = WornSkin(entity->index);
	if (!pose && !OwnEntities::All().empty())
		pose = OwnEntities::Of(U::Ent::Get(entity->index));
	if (!pose || pose->poses.empty())
		return;

	const auto names = reinterpret_cast<const mstudiobone_t *>(reinterpret_cast<const byte *>(header) + header->boneindex);
	const float time = G::Engine.GetClientTime() + entity->index * .37f;
	for (int i = 0; i < header->numbones; i++)
		OwnEntities::PoseBone(*pose, names[i].name, bones[i], time);
}

// Called after the bones are set up and before they are used.
static void hkEntityLight(alight_s *light)
{
	orgEntityLight(light);

	if (World::IsFullbright() && light)
	{
		light->ambientlight = 190;
		light->shadelight = 20;
		light->color = { 1.0f, 1.0f, 1.0f };
	}

	if (!gCurrent || gCurrent->head == 1.0f)
		return;

	auto header = GetHeader(gStudio->GetCurrentEntity()->model);
	if (!header || header->numbones > MAXSTUDIOBONES)
		return;

	auto names = reinterpret_cast<mstudiobone_t *>(reinterpret_cast<byte *>(header) + header->boneindex);
	auto bones = *reinterpret_cast<float(*)[MAXSTUDIOBONES][3][4]>(gStudio->StudioGetBoneTransform());

	int head = -1;
	for (int i = 0; i < header->numbones && head < 0; i++)
	{
		char name[33] = {};
		strncpy_s(name, names[i].name, 32);
		_strlwr_s(name);
		if (strstr(name, "head"))
			head = i;
	}

	if (head < 0)
		return;

	bool is_part[MAXSTUDIOBONES] = {};
	const float center[3] = { bones[head][0][3], bones[head][1][3], bones[head][2][3] };

	// Parents always go before their children.
	for (int i = head; i < header->numbones; i++)
	{
		is_part[i] = i == head || (names[i].parent >= 0 && is_part[names[i].parent]);
		if (!is_part[i])
			continue;

		for (int j = 0; j < 3; j++)
		{
			for (int k = 0; k < 3; k++)
				bones[i][j][k] *= gCurrent->head;

			bones[i][j][3] = center[j] + (bones[i][j][3] - center[j]) * gCurrent->head;
		}
	}
}

static int DrawModel(int flags)
{
	auto ent = gStudio->GetCurrentEntity();

	if (!(flags & STUDIO_RENDER))
		return orgDrawModel(flags);

	if (const float drop = PhantomDrop(ent); drop > 0.0f)
	{
		mat.MatrixMode(GL_MODELVIEW);
		mat.PushMatrix();
		mat.Translatef(0.0f, 0.0f, -drop);
		const int result = orgDrawModel(flags);
		mat.MatrixMode(GL_MODELVIEW);
		mat.PopMatrix();
		return result;
	}

	if (!IsAffected(ent))
		return orgDrawModel(flags);

	const ModelFx_t &fx = gFrame.models;

	if (fx.hidden)
		return orgDrawModel(flags & ~STUDIO_RENDER);

	const auto cur = ent->curstate;
	const auto latched = ent->latched;
	const auto model = ent->model;

	if (fx.rendermode >= 0)
		ent->curstate.rendermode = fx.rendermode;
	if (fx.renderfx >= 0)
	{
		ent->curstate.renderfx = fx.renderfx;
		ent->curstate.renderamt = fx.renderamt;
		ent->curstate.rendercolor = { fx.color.r, fx.color.g, fx.color.b };
	}
	else if (fx.rendermode >= 0)
		ent->curstate.renderamt = fx.renderamt;

	if (fx.model)
	{
		if (auto header = GetHeader(fx.model); header && header->numseq > 0)
		{
			// The numbers of the animations are different in every model.
			const auto edict = U::Ent::Get(ent->index);
			const bool moves = edict && edict->v.velocity.Length2D() > 15.0f;

			int sequence = FindIn(header, moves ? "walk" : "idle");
			if (sequence < 0)
				sequence = max(FindIn(header, "run"), 0);

			ent->model = fx.model;
			ent->curstate.sequence = ent->latched.prevsequence = sequence;
			ent->curstate.animtime = ent->latched.prevanimtime = 1.0f;
			ent->curstate.frame = 0.0f;
			ent->curstate.framerate = 1.0f;
			ent->curstate.body = 0;
			ent->curstate.skin = 0;
		}
	}

	if (fx.anim)
	{
		const float now = G::Engine.GetClientTime();
		const auto header = GetHeader(ent->model);

		if (fx.anim == ANIM_WRONG && header && header->numseq > 1)
		{
			// The same one for a while, then the next.
			const int sequence = (ent->index * 7 + static_cast<int>(now / 2.5f)) % header->numseq;
			if (IsInside(header, sequence))
				ent->curstate.sequence = ent->latched.prevsequence = sequence;
			ent->curstate.framerate = 1.0f;
		}
		else
		{
			ent->curstate.frame = fx.anim == ANIM_STUCK ? static_cast<float>(ent->index * 53 % 255) : Random(0.0f, 255.0f);
			ent->curstate.animtime = ent->latched.prevanimtime = now;
			ent->curstate.framerate = 0.0f;
			ent->latched.prevsequence = ent->curstate.sequence;
		}
	}

	float range[2];
	if (fx.through_walls)
	{
		mat.GetFloatv(GL_DEPTH_RANGE, range);
		mat.DepthRange(range[0], range[0] + (range[1] - range[0]) * 0.32);
	}

	// Simon is measured from the waist, monsters are from the feet.
	const float lift = fx.lift + (fx.model && strstr(fx.model->name, "player.mdl") ? 36.0f : 0.0f);
	const Vector center = ent->origin;
	const float middle = 36.0f;

	mat.MatrixMode(GL_MODELVIEW);
	mat.PushMatrix();
	mat.Translatef(center.x, center.y, center.z + lift);
	mat.Rotatef(fx.spin, 0.0f, 0.0f, 1.0f);
	if (fx.tip != 0.0f)
	{
		mat.Translatef(0.0f, 0.0f, middle);
		mat.Rotatef(fx.tip, 1.0f, 0.0f, 0.0f);
		mat.Translatef(0.0f, 0.0f, -middle);
	}
	mat.Scalef(fx.x, fx.y, fx.z);
	mat.Translatef(-center.x, -center.y, -center.z);

	// The game's own model renderer can not do big heads and shells. Only the monster goes without
	// it: Simon's hands were too dark, and so was the phone.
	static cvar_t *const s_renderer = G::Engine.pfnGetCvarPointer("gl_modelrenderer");
	const bool is_plain = s_renderer && (fx.head != 1.0f || fx.renderfx >= 0);
	const float renderer = is_plain ? s_renderer->value : 0.0f;
	if (is_plain)
		s_renderer->value = 0.0f;

	gCurrent = &fx;
	const int result = orgDrawModel(flags);
	gCurrent = nullptr;

	if (is_plain)
		s_renderer->value = renderer;

	mat.MatrixMode(GL_MODELVIEW);
	mat.PopMatrix();

	if (fx.through_walls)
		mat.DepthRange(range[0], range[1]);

	ent->curstate = cur;
	ent->latched = latched;
	ent->model = model;

	return result;
}

// The weapon has a place on the screen and a field of view of its own.
static int DrawHeld(int flags, bool is_held)
{
	if (!is_held)
		return DrawModel(flags);
	if (Camera::HidesWeapon())
		return DrawModel(flags & ~STUDIO_RENDER);

	const float scale = Camera::WeaponScale();
	if (scale == 1.0f)
		return DrawModel(flags);

	float m[16];
	mat.MatrixMode(GL_PROJECTION);
	mat.PushMatrix();
	mat.GetFloatv(GL_PROJECTION_MATRIX, m);
	for (int i = 0; i < 16; i += 4)
	{
		m[i] *= scale;
		m[i + 1] *= scale;
	}
	mat.LoadMatrixf(m);
	mat.MatrixMode(GL_MODELVIEW);

	const int result = DrawModel(flags);

	mat.MatrixMode(GL_PROJECTION);
	mat.PopMatrix();
	mat.MatrixMode(GL_MODELVIEW);
	return result;
}

// Move just the held model in camera space. Roll inward, draw across the
// sleeve below the frame, then bring the grip back up with a small rebound.
bool Blood::BeginWipe(bool left)
{
	const float t = WipeProgress(left);
	if (t <= 0 || !mat.MultMatrixf)
		return false;

	auto ease = [t](float from, float to) {
		const float u = std::clamp((t - from) / (to - from), 0.f, 1.f);
		return u * u * (3.f - 2.f * u);
	};
	const float turn = ease(0, .25f) - ease(.56f, .95f);
	const float sweep = ease(.20f, .52f) - ease(.55f, .92f);
	const float lift = ease(0, .19f) - ease(.19f, .38f);
	const float settle = ease(.73f, .90f) - ease(.90f, 1.f);
	const float side = left ? -1.f : 1.f;

	GLfloat world[16];
	constexpr GLfloat identity[] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
	mat.MatrixMode(GL_MODELVIEW);
	mat.GetFloatv(GL_MODELVIEW_MATRIX, world);
	mat.PushMatrix();
	mat.LoadMatrixf(identity);
	mat.Translatef(side * (1.6f * turn - 7.f * sweep), -3.f * sweep, 1.5f * turn);
	mat.Rotatef(side * (-28.f * turn + 10.f * sweep + 2.f * settle), 0, 0, 1);
	mat.Rotatef(9.f * lift - 38.f * sweep + 2.f * settle, 1, 0, 0);
	mat.MultMatrixf(world);
	return true;
}

void Blood::EndWipe()
{
	mat.MatrixMode(GL_MODELVIEW);
	mat.PopMatrix();
}

static int hkDrawModel(int flags)
{
	const ForgetTexture_t forget;
	const auto held = gStudio->GetCurrentEntity();
	if (held && Bots::IsDrawnAsPlayer(held->index))
		return Bots::DrawCompanion(flags);
	const bool is_held = (flags & STUDIO_RENDER) && held && held == gStudio->GetViewEntity() && held->model;

	const int dropped = !is_held && (flags & STUDIO_RENDER) && held && held->model
		? Blood::DroppedStage(held->index, held->model->name) : Blood::FirstStage;
	const bool paint = is_held || dropped > Blood::FirstStage ||
		((flags & STUDIO_RENDER) && held && held->model && strstr(held->model->name, "/w_sledgeshovel.mdl"));
	if (paint)
		Blood::BeginModel(held->model->name, false, is_held ? 0 : dropped);

	// Speed only the swing that scheduled the hit. Leave idle, draw and
	// other view model sequences at their original rate.
	const float originalRate = is_held ? held->curstate.framerate : 1.f;
	if (is_held)
		held->curstate.framerate *= Weapons::SwingRate(held->curstate.sequence);
	const float began = is_held ? held->curstate.animtime : 0.0f;
	if (is_held)
		held->curstate.animtime += Feel::HandDelay(began);
	const bool wiping = is_held && Blood::BeginWipe(false);

	// The shell of light around an entity of the player, see DrawWith
	static cvar_t *const s_renderer = G::Engine.pfnGetCvarPointer("gl_modelrenderer");
	const auto own = !is_held && held && held->index >= 2 && (flags & STUDIO_RENDER) && !OwnEntities::All().empty()
		? OwnEntities::Of(U::Ent::Get(held->index)) : nullptr;
	const bool plain = s_renderer && own && held->curstate.renderfx == kRenderFxGlowShell;
	const float renderer = plain ? std::exchange(s_renderer->value, 0.0f) : 0.0f;

	const int result = DrawHeld(flags, is_held);
	if (plain)
		s_renderer->value = renderer;
	if (wiping)
		Blood::EndWipe();
	if (is_held)
	{
		held->curstate.framerate = originalRate;
		held->curstate.animtime = began;
	}

	if (paint)
		Blood::EndModel();

	// The bones are still the ones that have just been drawn.
	if (result && (flags & STUDIO_RENDER))
	{
		using Matrix_t = const float(*)[3][4];
		auto ent = gStudio->GetCurrentEntity();

		if (ent && ent != gStudio->GetViewEntity())
			Highlight::OnModelDrawn(ent, GetHeader(ent->model), reinterpret_cast<Matrix_t>(gStudio->StudioGetBoneTransform()));

		if (Viewer::AreHitboxesVisible() && ent)
			Viewer::OnModelDrawn(ent, GetHeader(ent->model), reinterpret_cast<Matrix_t>(gStudio->StudioGetRotationMatrix()), reinterpret_cast<Matrix_t>(gStudio->StudioGetBoneTransform()));
	}

	return result;
}

void Models::Init()
{
	auto lib = GetModuleHandleA("opengl32.dll");
	if (!lib || !U::Gfx::IsReady())
		return;

	bool ok = true;
	auto load = [&](auto &func, const char *name)
		{
			func = reinterpret_cast<std::remove_reference_t<decltype(func)>>(GetProcAddress(lib, name));
			ok = ok && func;
		};

	load(mat.MatrixMode, "glMatrixMode");
	load(mat.PushMatrix, "glPushMatrix");
	load(mat.PopMatrix, "glPopMatrix");
	load(mat.Translatef, "glTranslatef");
	load(mat.Rotatef, "glRotatef");
	load(mat.Scalef, "glScalef");
	load(mat.DepthRange, "glDepthRange");
	load(mat.GetFloatv, "glGetFloatv");
	load(mat.LoadMatrixf, "glLoadMatrixf");
	load(mat.MultMatrixf, "glMultMatrixf");

	if (!ok)
		return;

	const auto client = reinterpret_cast<BYTE *>(M::GetClient().Handle);

	gInterface = reinterpret_cast<r_studio_interface_t *>(client + 0x18F830);
	gStudio = reinterpret_cast<engine_studio_api_t *>(client + 0x5457B0);

	Bots::InitDrawing(gStudio, gInterface);

	orgDrawPlayer = gInterface->StudioDrawPlayer;
	U::Memory::CreateMemoryBackup(&gInterface->StudioDrawPlayer, sizeof(void *));
	U::Memory::WritePointer(&gInterface->StudioDrawPlayer, hkDrawPlayer);
	orgDrawModel = gInterface->StudioDrawModel;
	orgEntityLight = gStudio->StudioEntityLight;

	U::Memory::CreateMemoryBackup(&gInterface->StudioDrawModel, sizeof(void *));
	U::Memory::CreateMemoryBackup(&gStudio->StudioEntityLight, sizeof(void *));
	U::Memory::WritePointer(&gInterface->StudioDrawModel, hkDrawModel);
	U::Memory::WritePointer(&gStudio->StudioEntityLight, hkEntityLight);
}

int Chaos::FindSequence(const char *model, const char *part)
{
	auto header = gStudio ? GetHeader(ClientModelPtr(model)) : nullptr;
	return header ? FindIn(header, part) : -1;
}

Vector Chaos::Lift(const char *model)
{
	auto header = gStudio ? GetHeader(ClientModelPtr(model)) : nullptr;
	if (!header || header->numseq < 1)
		return G::ZeroVec;

	auto sequences = reinterpret_cast<mstudioseqdesc_t *>(reinterpret_cast<byte *>(header) + header->seqindex);
	return Vector(0.0f, 0.0f, max(0.0f, -sequences[max(FindIn(header, "idle"), 0)].bbmin.z));
}
