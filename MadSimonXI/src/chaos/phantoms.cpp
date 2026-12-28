#include "chaos_internal.hpp"

#include <algorithm>

using namespace Chaos;

// Phantoms

struct PhantomSlot_t
{
	cl_entity_t ent;
	int slot = -1; // Who has it
	std::string model;
	std::string sequence;
	bool wanted;
	float drop;
};

static PhantomSlot_t gPhantoms[48];

static PhantomSlot_t *FindPhantom(int slot)
{
	slot = SlotOf(slot);

	PhantomSlot_t *unused = nullptr;
	for (auto &&p : gPhantoms)
	{
		if (p.slot == slot)
			return &p;
		if (p.slot < 0 && !unused)
			unused = &p;
	}

	if (unused)
	{
		unused->slot = slot;
		unused->model.clear();
	}
	return unused;
}

void Chaos::Glow(int slot, const char *sprite, const Vector &origin, float scale, const Color &color, int alpha)
{
	auto loaded = ClientModelPtr(sprite);
	auto found = loaded ? FindPhantom(slot) : nullptr;
	if (!found)
		return;

	auto &&ent = found->ent;
	if (found->model != sprite)
	{
		ent = {};
		found->model = sprite;
		found->sequence.clear();
	}

	ent.model = loaded;
	ent.curstate.modelindex = ClientModel(sprite);
	ent.origin = ent.curstate.origin = ent.latched.prevorigin = origin;
	ent.curstate.scale = scale;
	ent.curstate.rendermode = kRenderTransAdd;
	ent.curstate.renderamt = alpha;
	ent.curstate.rendercolor = { color.r, color.g, color.b };
	found->drop = 0.0f;
	found->wanted = true;
}

// The game lights a model with what there is in the middle of its box. Things
// that stand on the floor would get the darkness inside of it.
void Chaos::LightFrom(cl_entity_t &ent)
{
	static constexpr float c_heights[] = { 24.0f, 48.0f, 0.0f, -24.0f, -48.0f };

	float height = 0.0f;
	for (float h : c_heights)
	{
		Vector at = ent.origin + Vector(0.0f, 0.0f, h);
		if (G::Engine.PM_PointContents(at, nullptr) != CONTENTS_SOLID)
		{
			height = h;
			break;
		}
	}

	ent.curstate.mins = Vector(-16.0f, -16.0f, height - 16.0f);
	ent.curstate.maxs = Vector(16.0f, 16.0f, height + 16.0f);
}

void Chaos::Phantom(int slot, const char *model, const Vector &origin, const Vector &angles, const char *sequence, int alpha, float speed)
{
	auto loaded = ClientModelPtr(model);
	auto found = loaded ? FindPhantom(slot) : nullptr;
	if (!found)
		return;

	auto &&p = *found;
	auto &&ent = p.ent;

	if (p.model != model || p.sequence != sequence || ent.model != loaded)
	{
		ent = {};
		p.model = model;
		p.sequence = sequence;

		ent.model = loaded;
		ent.curstate.modelindex = ClientModel(model);
		ent.curstate.sequence = max(FindSequence(model, sequence), 0);
		ent.curstate.animtime = G::Engine.GetClientTime();
		ent.latched.prevanimtime = ent.curstate.animtime;
		ent.latched.prevsequence = ent.curstate.sequence;
		ent.curstate.scale = 1.0f;
	}

	// The light of a model is taken from below its origin: one that is in the
	// floor would be black. It is only drawn lower then, see monster_looks.cpp.
	const Vector me = Me()->v.origin;
	const float floor = me.z - 34.0f;
	p.drop = (origin - me).Length2D() < 80.0f ? std::clamp(floor - origin.z, 0.0f, 60.0f) : 0.0f;
	const Vector place = origin + Vector(0.0f, 0.0f, p.drop);

	p.wanted = true;
	ent.origin = ent.curstate.origin = ent.latched.prevorigin = place;
	LightFrom(ent);
	ent.angles = ent.curstate.angles = ent.latched.prevangles = angles;
	ent.curstate.framerate = speed;
	ent.curstate.rendermode = alpha < 255 ? kRenderTransTexture : kRenderNormal;
	ent.curstate.renderamt = alpha;
}

float Chaos::PhantomDrop(const cl_entity_t *ent)
{
	for (auto &&p : gPhantoms)
	{
		if (ent == &p.ent)
			return p.drop;
	}

	return 0.0f;
}

void Chaos::CreateEntities()
{
	for (auto &&p : gPhantoms)
	{
		if (p.wanted && p.ent.model)
			G::Engine.CL_CreateVisibleEntity(ET_NORMAL, &p.ent);
	}
}

void ForgetPhantoms()
{
	for (auto &&p : gPhantoms)
	{
		// Nobody has asked for it since the last frame.
		if (!p.wanted)
			p.slot = -1;
		p.wanted = false;
	}
}
