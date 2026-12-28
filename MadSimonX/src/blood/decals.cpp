#include "blood.hpp"

#include "common/settings.hpp"
#include "fixes/patch.hpp"
#include "picture/materials.hpp"

#include <algorithm>
#include <cmath>

//
// More blood and bullet holes. The client of the game paints them on the walls out of
// groups of pictures, see gfx/decals/decalinfo.txt. When it does, this adds others around
// them, from groups of our own. The server adds blood on the floor below a hit, as the
// game only looks for a wall behind it.
//

static cvar_t *gMore;
static BYTE *gClient, *gServer;

struct Picture_t
{
	int texture, w, h; // Half of the size
	float overlay;
};

struct Group_t
{
	const char *name;
	int count;
	struct { const char *file; int size; } pictures[4];
};

static constexpr Group_t c_groups[] =
{
	{ "smn_crater", 2, { { "smn_crater1", 9 }, { "smn_crater2", 9 } } },
	{ "smn_drops", 4, { { "smn_drops1", 24 }, { "smn_drops2", 24 }, { "smn_drops1", 36 }, { "smn_drops2", 36 } } },
	{ "smn_runs", 4, { { "smn_runs1", 20 }, { "smn_runs2", 20 }, { "smn_runs1", 28 }, { "smn_runs2", 28 } } },
};

void Blood::RegisterDecals()
{
	gMore = Settings::Register("smn_more_decals", "1");
}

static int More()
{
	return gMore ? std::clamp(static_cast<int>(gMore->value), 0, 2) : 0;
}

static float Random(float low, float high)
{
	return G::Engine.pfnRandomFloat(low, high);
}

// The game forgets all groups when it loads its list again.
static bool HasGroups()
{
	const auto pfnFind = reinterpret_cast<void *(__cdecl *)(const char *)>(gClient + 0x58CC0);
	const auto pfnTexture = reinterpret_cast<int(__cdecl *)(const char *)>(gClient + 0x58FC0);
	const auto pfnNew = reinterpret_cast<void *(__cdecl *)(size_t)>(gClient + 0xB42B2);
	const auto pfnGroup = reinterpret_cast<void *(__fastcall *)(void *, int, const char *, int, const Picture_t *)>(gClient + 0x57890);
	static bool is_missing;

	if (is_missing)
		return false;

	reinterpret_cast<void(__cdecl *)()>(gClient + 0x59110)();

	for (const auto &group : c_groups)
	{
		if (pfnFind(group.name))
			continue;

		Picture_t pictures[4] = {};
		for (int i = 0; i < group.count; i++)
		{
			const int half = group.pictures[i].size;
			pictures[i] = { pfnTexture(group.pictures[i].file), half, half, 0.5f };
			if (!pictures[i].texture)
			{
				is_missing = true;
				return false;
			}
		}

		if (auto place = pfnNew(0x1C))
			pfnGroup(place, 0, group.name, group.count, pictures);
	}

	return true;
}

static void(__cdecl *orgCreateDecal)(Vector at, Vector normal, const char *name, int persistent);

void Blood::ReadyDecals()
{
	if (orgCreateDecal && More() && G::Engine.GetEntityByIndex(0))
		HasGroups();
}


static void __cdecl hkCreateDecal(Vector at, Vector normal, const char *name, int persistent)
{
	const int more = More();
	const bool is_shot = more && name && !strcmp(name, "shot"), is_blood = more && name && !strcmp(name, "redblood");
	if (name && strstr(name, "redblood"))
		Shine::OnBlood(at, normal);
	const auto world = G::Engine.GetEntityByIndex(0);

	if (persistent || (!is_shot && !is_blood) || !world || !world->model || !HasGroups())
		return orgCreateDecal(at, normal, name, persistent);

	if (is_shot)
	{
		// The crater first, so that the hole is on top of it
		orgCreateDecal(at, normal, "smn_crater", 0);
		return orgCreateDecal(at, normal, name, 0);
	}

	// Two directions along the wall
	const Vector up = fabsf(normal.z) > 0.7f ? Vector(1, 0, 0) : Vector(0, 0, 1);
	const Vector right = CrossProduct(up, normal).Normalize(), top = CrossProduct(normal, right);
	const auto beside = [&](float low, float high)
		{
			const float turn = Random(0.0f, 6.2832f), away = Random(low, high);
			return at + right * (cosf(turn) * away) + top * (sinf(turn) * away);
		};

	orgCreateDecal(beside(0, 8), normal, "smn_drops", 0);
	if (fabsf(normal.z) < 0.4f)
		orgCreateDecal(beside(0, 10) - top * 8.0f, normal, "smn_runs", 0);

	orgCreateDecal(at, normal, name, 0);
	for (int i = more == 2 ? 3 : 1; i > 0; i--)
		orgCreateDecal(beside(14, more == 2 ? 44.0f : 28.0f), normal, i & 1 ? name : "smn_drops", 0);
}

static void(__fastcall *orgTraceBleed)(void *, int, float damage, Vector dir, TraceResult *hit, int type);

static void __fastcall hkTraceBleed(void *entity, int, float damage, Vector dir, TraceResult *hit, int type)
{
	orgTraceBleed(entity, 0, damage, dir, hit, type);

	const int more = More();
	constexpr int BLEEDS = DMG_CRUSH | DMG_BULLET | DMG_SLASH | DMG_BLAST | DMG_CLUB | DMG_MORTAR | (1 << 25), COLOR_SLOT = 28, RED = 247;
	if (!more || damage <= 0.0f || !(type & BLEEDS) || !hit)
		return;

	const auto pfnColor = reinterpret_cast<int(__fastcall *)(void *)>((*static_cast<void ***>(entity))[COLOR_SLOT]);
	const int color = pfnColor(entity);
	if (color != RED)
		return;

	const auto me = (*reinterpret_cast<entvars_t **>(static_cast<BYTE *>(entity) + 4))->pContainingEntity;
	const auto paint = reinterpret_cast<void(__cdecl *)(TraceResult *, int)>(gServer + 0x117700);
	const auto drop = [&](const Vector &way, float length)
		{
			TraceResult tr;
			G::Server.pfnTraceLine(hit->vecEndPos, hit->vecEndPos + way * length, ignore_monsters, me, &tr);
			if (tr.flFraction < 1.0f && !tr.fAllSolid)
				paint(&tr, color);
		};

	for (int i = more == 2 ? 2 : 1; i > 0; i--)
		drop(Vector(dir.x * 0.4f + Random(-0.35f, 0.35f), dir.y * 0.4f + Random(-0.35f, 0.35f), -1.0f), 160.0f);

	// A wall that the game finds too far away
	if (more == 2)
		drop(dir + Vector(Random(-0.1f, 0.1f), Random(-0.1f, 0.1f), Random(-0.1f, 0.1f)), 400.0f);
}

bool Blood::InstallDecals()
{
	const Fixes::Module client(M::GetClient()), server(M::GetModLib());
	gClient = client.At<BYTE>(0);
	gServer = server.At<BYTE>(0);

	if (memcmp(gClient + 0x57DA0, "\x55\x8B\xEC\x83\xE4\xF8\x81\xEC\x5C\x06\x00\x00", 12)
		|| memcmp(gClient + 0x57890, "\x55\x8B\xEC\x8B\x45\x08\x56\x57\x8B\xF9", 10)
		|| memcmp(gClient + 0x58CC0, "\x55\x8B\xEC\x56\x8B\x35", 6)
		|| memcmp(gClient + 0x58FC0, "\x55\x8B\xEC\x81\xEC\x04\x01\x00\x00", 9)
		|| memcmp(gServer + 0x8C7E0, "\x55\x8B\xEC\x83\xEC\x50\x57\x8B\xF9\x8B\x07\x8B\x40\x70", 14)
		|| memcmp(gServer + 0x117700, "\x55\x8B\xEC\x56\x8B\x75\x0C\x56", 8))
		return false;

	return client.Hook(0x57DA0, hkCreateDecal, &orgCreateDecal) && server.Hook(0x8C7E0, hkTraceBleed, &orgTraceBleed);
}
