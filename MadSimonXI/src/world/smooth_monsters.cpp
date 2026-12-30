#include "world.hpp"

#include <cmath>
#include <cstring>
#include <memory>
#include <unordered_map>

#include "bots/bots.hpp"
#include "common/settings.hpp"
#include "picture/glowing_eyes.hpp"
#include "picture/sky_dome.hpp"
#include "skins/skins.hpp"
#include "feel/feel.hpp"
#include "fixes/patch.hpp"

using Fixes::Member;

//
// Monsters think ten times per second. The game guesses where they are in between, goes
// too far when the next news is late, and jumps back. And if an animation is followed by
// another one, the old one stands still while the new one is mixed in, or is dropped at
// once if there was already a third. Both are evened out here, for the picture only: what
// a shot hits is decided by the server, as before.
//

static cvar_t *gSmooth;

using Matrix_t = float[3][4];
constexpr int MAX_BONES = 128;

struct Monster_t
{
	const model_t *model = nullptr;
	float time = 0.0f;
	Matrix_t place;

	int sequence = -1, bones = 0;
	float posed = 0.0f, changed = -1.0f;
	Matrix_t last[MAX_BONES], start[MAX_BONES]; // Without the place of the monster
};

static std::unordered_map<int, std::unique_ptr<Monster_t>> gMonsters;

// Simon on a ladder
static struct
{
	Vector eyes, away;
	float seen = -1.0f, left = -1.0f; // When he was seen climbing, and when he let go
} gClimb;

void SmoothMonsters::Register()
{
	gSmooth = Settings::Register("smn_smooth_monsters", "1");
}

void SmoothMonsters::Reset()
{
	gMonsters.clear();
	gClimb.seen = gClimb.left = -1.0f;
}

static cl_entity_t *EntityOf(void *that) { return Member<cl_entity_t *>(that, 0x30); }

// The model that carries the view while Simon climbs a ladder or in a scene. Between two of its
// animations it jumps up by a step, and the new animation starts a step lower: mixed with the
// old one, the view shot up by 48 units and sank back.
static const cl_entity_t *const *gCarriesView;

static Monster_t *Find(const cl_entity_t *entity)
{
	if (gSmooth->value <= 0.0f || (gCarriesView && *gCarriesView == entity) || !entity || !entity->model || entity->index <= G::Engine.GetMaxClients() || entity->curstate.movetype != MOVETYPE_STEP)
		return nullptr;

	auto &monster = gMonsters[entity->index];
	if (!monster)
		monster = std::make_unique<Monster_t>();

	if (monster->model != entity->model)
	{
		monster->model = entity->model;
		monster->time = -1.0f;
		monster->sequence = -1;
		monster->changed = -1.0f;
	}
	return monster.get();
}

// Three directions that stand upright on each other again
static void Straighten(Matrix_t &m)
{
	const auto column = [&](int i) { return Vector(m[0][i], m[1][i], m[2][i]); };
	const Vector x = column(0).Normalize();
	Vector y = column(1);
	y = (y - x * DotProduct(x, y)).Normalize();
	const Vector z = CrossProduct(x, y);

	for (int row = 0; row < 3; row++)
	{
		m[row][0] = x[row];
		m[row][1] = y[row];
		m[row][2] = z[row];
	}
}

static void(__fastcall *orgSetUpTransform)(void *, int, int);

static void Smoothen(void *that, const cl_entity_t *entity)
{
	const auto monster = Find(entity);
	if (!monster)
		return;

	auto &place = *Member<Matrix_t *>(that, 0x40A0);
	const float now = G::Engine.GetClientTime(), passed = now - monster->time;

	// Drawn a second time in the same frame
	if (passed == 0.0f)
	{
		memcpy(place, monster->place, sizeof(place));
		return;
	}

	float away = 0.0f, turned = 0.0f, size = 0.0f;
	for (int row = 0; row < 3; row++)
	{
		const float step = place[row][3] - monster->place[row][3];
		away += step * step;
		turned += place[row][0] * monster->place[row][0];
		size += place[row][0] * place[row][0];
	}

	// Somewhere else, or not seen for a while
	const bool is_new = passed < 0.0f || passed > 0.25f || away > 48.0f * 48.0f || turned < 0.5f || fabsf(size - 1.0f) > 0.02f || (entity->curstate.effects & EF_NOINTERP);
	if (!is_new)
	{
		const float part = 1.0f - expf(-passed / 0.035f);
		for (int row = 0; row < 3; row++)
			for (int i = 0; i < 4; i++)
				place[row][i] = monster->place[row][i] + (place[row][i] - monster->place[row][i]) * part;
		Straighten(place);
	}

	memcpy(monster->place, place, sizeof(place));
	monster->time = now;
}

struct Turn_t
{
	float x, y, z, w;
};

static Turn_t TurnOf(const Matrix_t &m)
{
	Turn_t q;
	const float sum = m[0][0] + m[1][1] + m[2][2];

	if (sum > 0.0f)
	{
		const float s = sqrtf(sum + 1.0f) * 2.0f;
		q = { (m[2][1] - m[1][2]) / s, (m[0][2] - m[2][0]) / s, (m[1][0] - m[0][1]) / s, s * 0.25f };
	}
	else if (m[0][0] > m[1][1] && m[0][0] > m[2][2])
	{
		const float s = sqrtf(max(1.0f + m[0][0] - m[1][1] - m[2][2], 1e-6f)) * 2.0f;
		q = { s * 0.25f, (m[0][1] + m[1][0]) / s, (m[0][2] + m[2][0]) / s, (m[2][1] - m[1][2]) / s };
	}
	else if (m[1][1] > m[2][2])
	{
		const float s = sqrtf(max(1.0f + m[1][1] - m[0][0] - m[2][2], 1e-6f)) * 2.0f;
		q = { (m[0][1] + m[1][0]) / s, s * 0.25f, (m[1][2] + m[2][1]) / s, (m[0][2] - m[2][0]) / s };
	}
	else
	{
		const float s = sqrtf(max(1.0f + m[2][2] - m[0][0] - m[1][1], 1e-6f)) * 2.0f;
		q = { (m[0][2] + m[2][0]) / s, (m[1][2] + m[2][1]) / s, s * 0.25f, (m[1][0] - m[0][1]) / s };
	}
	return q;
}

static void Mix(const Matrix_t &from, Matrix_t &to, float part)
{
	const Turn_t a = TurnOf(from), b = TurnOf(to);
	const float side = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0.0f ? -part : part, rest = 1.0f - part;

	Turn_t q = { a.x * rest + b.x * side, a.y * rest + b.y * side, a.z * rest + b.z * side, a.w * rest + b.w * side };
	const float length = 1.0f / sqrtf(max(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w, 1e-8f));
	q = { q.x * length, q.y * length, q.z * length, q.w * length };

	const Matrix_t mixed = {
		{ 1 - 2 * (q.y * q.y + q.z * q.z), 2 * (q.x * q.y - q.w * q.z), 2 * (q.x * q.z + q.w * q.y), from[0][3] * rest + to[0][3] * part },
		{ 2 * (q.x * q.y + q.w * q.z), 1 - 2 * (q.x * q.x + q.z * q.z), 2 * (q.y * q.z - q.w * q.x), from[1][3] * rest + to[1][3] * part },
		{ 2 * (q.x * q.z - q.w * q.y), 2 * (q.y * q.z + q.w * q.x), 1 - 2 * (q.x * q.x + q.y * q.y), from[2][3] * rest + to[2][3] * part },
	};
	memcpy(to, mixed, sizeof(mixed));
}

static void __fastcall hkSetUpTransform(void *that, int, int trivial_accept)
{
	orgSetUpTransform(that, 0, trivial_accept);

	const auto entity = EntityOf(that);
	Smoothen(that, entity);
	if (entity && entity->index > 0)
		Feel::MoveMonster(entity->index, *Member<Matrix_t *>(that, 0x40A0));
}

static void(__fastcall *orgSetupBones)(void *);

static void SmoothBones(void *that)
{
	constexpr float LONG = 0.25f;

	const auto entity = EntityOf(that);
	const auto header = Member<const studiohdr_t *>(that, 0x44);
	const auto monster = header && header->numbones <= MAX_BONES ? Find(entity) : nullptr;
	const auto &place = *Member<Matrix_t *>(that, 0x40A0);

	// A model that is drawn larger or smaller stays as the game has it.
	if (!monster || fabsf(place[0][0] * place[0][0] + place[1][0] * place[1][0] + place[2][0] * place[2][0] - 1.0f) > 0.02f)
	{
		orgSetupBones(that);
		return;
	}

	const float now = G::Engine.GetClientTime();
	const bool is_seen = monster->bones == header->numbones && now >= monster->posed && now - monster->posed < 0.25f;

	if (is_seen && monster->sequence >= 0 && monster->sequence != entity->curstate.sequence)
	{
		memcpy(monster->start, monster->last, header->numbones * sizeof(Matrix_t));
		monster->changed = now;
	}
	else if (!is_seen)
	{
		monster->changed = -1.0f;
	}
	monster->sequence = entity->curstate.sequence;
	monster->bones = header->numbones;

	// The mixture of the game would come on top of ours.
	const float before = entity->latched.sequencetime;
	if (is_seen)
		entity->latched.sequencetime = 0.0f;
	orgSetupBones(that);
	entity->latched.sequencetime = before;

	auto bones = Member<Matrix_t *>(that, 0x40A8), lights = Member<Matrix_t *>(that, 0x40AC);
	float part = 1.0f;
	if (monster->changed >= 0.0f && now >= monster->changed && now - monster->changed < LONG)
	{
		part = (now - monster->changed) / LONG;
		part = part * part * (3.0f - 2.0f * part);
	}

	for (int i = 0; i < header->numbones; i++)
	{
		// Seen from the monster
		Matrix_t own;
		for (int row = 0; row < 3; row++)
			for (int k = 0; k < 4; k++)
			{
				own[row][k] = 0.0f;
				for (int j = 0; j < 3; j++)
					own[row][k] += place[j][row] * (bones[i][j][k] - (k == 3 ? place[j][3] : 0.0f));
			}

		if (part < 1.0f)
		{
			Mix(monster->start[i], own, part);

			for (int row = 0; row < 3; row++)
				for (int k = 0; k < 4; k++)
				{
					float value = k == 3 ? place[row][3] : 0.0f;
					for (int j = 0; j < 3; j++)
						value += place[row][j] * own[j][k];
					bones[i][row][k] = value;
				}
			memcpy(lights[i], bones[i], sizeof(Matrix_t));
		}

		memcpy(monster->last[i], own, sizeof(own));
	}
	monster->posed = now;
}

//
// At the top of a ladder the game puts Simon on the floor, but the animation ends up to 23 units
// above of where his eyes are then, so the view dropped. It glides there now.
//

static void LookForClimber(const cl_entity_t *entity, const studiohdr_t *header, const Matrix_t *bones)
{
	constexpr int EYE = 1;

	if (!gCarriesView || !entity || *gCarriesView != entity || !header || header->numbones <= EYE || !strstr(header->name, "ladder_climb"))
		return;
	gClimb.eyes = Vector(bones[EYE][0][3], bones[EYE][1][3], bones[EYE][2][3]);
	gClimb.seen = G::Engine.GetClientTime();
}

void SmoothMonsters::GlideView(ref_params_t *view)
{
	constexpr float LONG = 0.35f, HIGHEST = 40.0f;

	if (!gCarriesView || *gCarriesView || gSmooth->value <= 0.0f)
		return;

	const float now = G::Engine.GetClientTime();
	if (gClimb.seen >= 0.0f)
	{
		const Vector from(view->vieworg[0], view->vieworg[1], view->vieworg[2]);
		gClimb.away = gClimb.eyes - from;
		gClimb.left = now - gClimb.seen < 0.2f && now >= gClimb.seen && gClimb.away.Length() < HIGHEST ? now : -1.0f;
		gClimb.seen = -1.0f;
	}
	if (gClimb.left < 0.0f || now < gClimb.left || now - gClimb.left >= LONG)
		return;

	float part = 1.0f - (now - gClimb.left) / LONG;
	part = part * part * (3.0f - 2.0f * part);
	const auto gun = G::Engine.GetViewModel();
	for (int i = 0; i < 3; i++)
	{
		view->vieworg[i] += gClimb.away[i] * part;
		if (gun)
			gun->origin[i] += gClimb.away[i] * part;
	}
}

static void __fastcall hkSetupBones(void *that)
{
	SmoothBones(that);
	// Before the light, which both ways to draw a model and the eyes below take from the bones
	Skins::PoseBones(EntityOf(that), Member<const studiohdr_t *>(that, 0x44), Member<Matrix_t *>(that, 0x40A8));
	Bots::SeenActor(EntityOf(that), Member<const studiohdr_t *>(that, 0x44), Member<const Matrix_t *>(that, 0x40A8));
	Bots::PoseBones(Member<const studiohdr_t *>(that, 0x44), Member<Matrix_t *>(that, 0x40A8));
	LookForClimber(EntityOf(that), Member<const studiohdr_t *>(that, 0x44), Member<const Matrix_t *>(that, 0x40A8));
	SkyDome::Seen(EntityOf(that), Member<const model_t *>(that, 0x34), Member<const studiohdr_t *>(that, 0x44));
	Eyes::Seen(EntityOf(that), Member<const model_t *>(that, 0x34), Member<const studiohdr_t *>(that, 0x44), Member<const Matrix_t *>(that, 0x40A8));
}

//
// Doors, lifts and trains arrive here rounded to an eighth of a unit. A slow one moves less
// than that per picture, so it stands still in some of them and jumps in others. The server
// runs in the same process and knows the exact place.
//

void SmoothMonsters::PlaceDoors()
{
	if (gSmooth->value <= 0.0f || G::Engine.GetMaxClients() > 1 || !*P::sv_edicts)
		return;

	for (int i = 2; i < *P::sv_numedicts; i++)
	{
		const edict_t &door = (*P::sv_edicts)[i];
		if (door.free || door.v.movetype != MOVETYPE_PUSH || !door.v.modelindex)
			continue;

		const auto entity = G::Engine.GetEntityByIndex(i);
		if (!entity || !entity->model || entity->curstate.movetype != MOVETYPE_PUSH)
			continue;

		// Only the rounding is taken back. A larger difference means other news.
		bool is_same = true;
		for (int k = 0; k < 3; k++)
			is_same = is_same && fabsf(door.v.origin[k] - entity->origin[k]) <= 0.13f;
		if (is_same)
			for (int k = 0; k < 3; k++)
				entity->origin[k] = door.v.origin[k];
	}
}

bool SmoothMonsters::Install()
{
	const Fixes::Module client(M::GetClient());

	// Where the message "AttachCam" looks whether there is one already
	if (const auto look = client.At<BYTE>(0x6F93E); look[0] == 0x83 && look[1] == 0x3D && *reinterpret_cast<BYTE **>(look + 2) == client.At<BYTE>(0x542BC0))
		gCarriesView = client.At<const cl_entity_t *>(0x542BC0);

	return !memcmp(client.At<BYTE>(0x8F210), "\x55\x8B\xEC\x83\xEC\x24\x56\x8B\xF1\x0F\x57\xFF", 12) && !memcmp(client.At<BYTE>(0x8F860), "\x55\x8B\xEC\x83\xEC\x4C\xA1", 7)
		&& client.Hook(0x8F210, hkSetUpTransform, &orgSetUpTransform) && client.Hook(0x8F860, hkSetupBones, &orgSetupBones);
}
