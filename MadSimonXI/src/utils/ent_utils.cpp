#include "ent_utils.hpp"

#include <array>
#include <map>
#include <string>

#include "entities/entity_editor.hpp"
#include "common/simon.h"

#include "mem_utils.hpp"

// The engine owns these structures, ours have to match its layout.
static_assert(sizeof(edict_t) == 0x32C && offsetof(edict_t, v) == 0x80);

// Places in the engine, see LateLoading.
constexpr size_t SvState = 0x87250C; // 1 is loading, 2 is running
constexpr size_t SvModelNames = 0x8614F0, SvSoundNames = 0x863FF0;
constexpr size_t ClModels = 0x1283B38, ClModelCount = 0x1284738, ClSounds = 0x128473C;
constexpr size_t ModForName = 0x62C2E, PrecacheSound = 0xC8700;
constexpr int PrecacheLimit = 768;

template <typename T>
static T *InEngine(size_t offset)
{
	return reinterpret_cast<T *>(reinterpret_cast<BYTE *>(M::GetEngine().Handle) + offset);
}

static int CountNames(size_t table)
{
	auto names = InEngine<const char *>(table);
	int n = 0;
	while (n < PrecacheLimit && names[n])
		n++;
	return n;
}

int U::Ent::LateLoading::ModelCount() { return CountNames(SvModelNames); }
model_s *U::Ent::LateLoading::ModelAt(int index) { return index > 0 && index < PrecacheLimit ? static_cast<model_s *>(InEngine<void *>(ClModels)[index]) : nullptr; }
bool U::Ent::LateLoading::IsLoading() { return *InEngine<int>(SvState) == 1; }

int U::Ent::LateLoading::FindModel(const char *name)
{
	auto names = InEngine<const char *>(SvModelNames);
	for (int i = 1; i < PrecacheLimit && names[i]; i++)
	{
		if (!_stricmp(names[i], name))
			return i;
	}
	return 0;
}

int U::Ent::LateLoading::SoundCount() { return CountNames(SvSoundNames); }

bool U::Ent::LateLoading::HasRoom(int models, int sounds)
{
	return ModelCount() + models <= PrecacheLimit && SoundCount() + sounds <= PrecacheLimit;
}

U::Ent::LateLoading::LateLoading()
	: m_state(*InEngine<int>(SvState)), m_models(ModelCount()), m_sounds(SoundCount())
{
	*InEngine<int>(SvState) = 1;
}

U::Ent::LateLoading::~LateLoading()
{
	*InEngine<int>(SvState) = m_state;

	// The client got its lists when the map was loaded, it has to be told about
	// what is new. Everything runs in one program, so that is a simple copy.
	auto load_model = reinterpret_cast<void *(__cdecl *)(const char *, int, int)>(InEngine<BYTE>(ModForName));
	auto load_sound = reinterpret_cast<void *(__cdecl *)(const char *)>(InEngine<BYTE>(PrecacheSound));

	const int models = ModelCount(), sounds = SoundCount();

	for (int i = m_models; i < models; i++)
	{
		const char *name = InEngine<const char *>(SvModelNames)[i];
		InEngine<void *>(ClModels)[i] = *name && *name != '*' ? load_model(name, 0, 1) : nullptr;
	}
	for (int i = m_sounds; i < sounds; i++)
		InEngine<void *>(ClSounds)[i] = load_sound(InEngine<const char *>(SvSoundNames)[i]);

	*InEngine<int>(ClModelCount) = max(*InEngine<int>(ClModelCount), models);
}

bool U::Ent::Exists(const char *name)
{
	return name && *name && GetProcAddress(static_cast<HMODULE>(M::GetModLib().Handle), name);
}

// The game keeps the pointer to the name of a class, so it has to stay valid.
const char *U::Ent::KeepName(const char *name)
{
	static std::map<std::string, char *> s_names;
	char *&kept = s_names[name];
	if (!kept)
		kept = _strdup(name);

	return kept;
}

edict_t *U::Ent::Create(const char *name, const Vector &pos, const Vector &angles)
{
	if (!Exists(name) || !*P::sv_edicts || !LateLoading::HasRoom() || FreeSlots() < 32)
		return nullptr;

	using Create_t = CBaseEntity * (__cdecl *)(const char *, const Vector *, const Vector *, edict_t *);
	auto create = reinterpret_cast<Create_t>(P::CBaseEntity_Create);

	LateLoading loading;

	auto entity = create(KeepName(name), &pos, &angles, nullptr);
	if (!entity || !entity->pev)
		return nullptr;

	auto ent = reinterpret_cast<edict_t *>(entity->pev->pContainingEntity);
	if (!ent || ent->free)
		return nullptr;

	// These two vanish when somebody touches them who has not unlocked them yet.
	// Says that this has been checked already.
	constexpr size_t IsUnlockChecked = 0x1BC;
	if (!strcmp(name, "weapon_axe") || !strcmp(name, "weapon_famas"))
		reinterpret_cast<bool *>(entity)[IsUnlockChecked] = true;

	return ent;
}

//
// The axe and the FAMAS are kept back until they are unlocked by playing. This
// says yes while the object exists, without changing what is really unlocked.
// The TMP and the MP5 have a check of their own, see OpenDonatorWeapons().
//
class NoUnlocks
{
	static constexpr size_t IsUnlocked = 0xDD000;

	std::array<BYTE, 5> m_old;

	static BYTE *At()
	{
		return reinterpret_cast<BYTE *>(M::GetModLib().Handle) + IsUnlocked;
	}

public:
	NoUnlocks()
	{
		static constexpr std::array<BYTE, 5> ReturnTrue = { 0xB0, 0x01, 0xC2, 0x0C, 0x00 };
		memcpy(m_old.data(), At(), m_old.size());
		U::Memory::WriteMemory(At(), ReturnTrue.data(), ReturnTrue.size());
	}

	~NoUnlocks()
	{
		U::Memory::WriteMemory(At(), m_old.data(), m_old.size());
	}

	NoUnlocks(const NoUnlocks &) = delete;
	NoUnlocks &operator=(const NoUnlocks &) = delete;
};

//
// The game keeps the TMP and the MP5 for donators. Its developer is fine with
// everybody having them. Only the jumps at these two weapons change (jne -> jmp),
// nothing else that the game does for donators.
//
void U::Ent::OpenDonatorWeapons()
{
	struct Jump_t
	{
		size_t offset;
		BYTE distance;
	};

	static constexpr Jump_t c_jumps[] =
	{
		{ 0x11C858, 0x1A }, // Picking up the TMP
		{ 0x11C8C2, 0x43 }, // Picking up the MP5
		{ 0xE0B67, 0x0C }, // Being given the TMP
		{ 0xE0BB2, 0x2C }, // Being given the MP5
	};

	auto base = reinterpret_cast<BYTE *>(M::GetModLib().Handle);

	for (auto &&jump : c_jumps)
	{
		auto at = base + jump.offset;
		if (at[0] == 0x75 && at[1] == jump.distance)
			U::Memory::WriteU8(at, 0xEB);
	}
}

bool U::Ent::Give(const char *name)
{
	return GiveTo(Get(1), name);
}

bool U::Ent::GiveTo(edict_t *ent, const char *name)
{
	auto player = ent ? reinterpret_cast<CBasePlayer *>(ent->pvPrivateData) : nullptr;

	// What the map does not use is not loaded yet.
	if (!player || !Exists(name) || !LateLoading::HasRoom())
		return false;

	LateLoading loading;
	NoUnlocks no_unlocks;
	P::GiveNamedItem(player, 0, KeepName(name), false, false);
	return true;
}

void U::Ent::PickUp(edict_t *item, edict_t *player)
{
	NoUnlocks no_unlocks;
	if (item->v.iuser4 == 1) // Only what is given takes a touch
		return G::EntityInterface.pfnTouch(item, player);

	// What lies in a map looks whether the player holds the key.
	const int buttons = player->v.button;
	player->v.button |= IN_USE;
	G::EntityInterface.pfnUse(item, player);
	player->v.button = buttons;
}

CBasePlayerItem *U::Ent::HeldItem(const edict_t *ent)
{
	// The player of the game is bigger than in the headers of this project. This
	// is where the saved games of the game have it.
	constexpr size_t Offset = 0x252C;

	auto player = ent ? static_cast<BYTE *>(ent->pvPrivateData) : nullptr;
	return player ? *reinterpret_cast<CBasePlayerItem **>(player + Offset) : nullptr;
}

CBasePlayerItem *U::Ent::HeldItem()
{
	return HeldItem(Get(1));
}

void U::Ent::Spawn(const char *name, const Vector &pos)
{
	if (!name || !*name)
	{
		G::Engine.Con_Printf("Incorrect entity name.\n");
		return;
	}

	G::Engine.Con_DPrintf("Creating '%s'...\n", name);

	if (!Create(name, pos, G::ZeroVec))
		G::Engine.Con_Printf("Could not create entity '%s'.\n", name);
}

void U::Ent::Despawn(bool bFullDelete)
{
	auto edict = EntEdit::GetLookedAt();
	if (!edict || !edict->pvPrivateData)
	{
		G::Engine.Con_Printf("Could not find entity.\n");
		return;
	}

	const auto simon = CSimon::Instance().GetEntity();
	auto ent = (CBaseEntity *)edict->pvPrivateData;
	if (!simon || !ent)
		return;
	CallVirtual<void>(ent, SLOT_KILLED, (entvars_t *)&simon->v, 0);

	if (bFullDelete)
		P::UTIL_Remove(ent);
}

void U::Ent::Remove(edict_t *ent)
{
	if (!ent || !ent->pvPrivateData)
		return;

	// The Simon of the book turns the picture gray and starts his music. Only his death ends both,
	// and it removes him as well.
	if (!strcmp(Str(ent->v.classname), "monster_booksimon") && !ent->v.iuser1 && ent->v.frags == 0.0f && ent->v.deadflag == DEAD_NO)
	{
		if (auto world = G::Server.pfnPEntityOfEntIndex(0))
		{
			CallVirtual<void>(ent->pvPrivateData, SLOT_KILLED, &world->v, 0);
			return;
		}
	}
	P::UTIL_Remove(static_cast<CBaseEntity *>(ent->pvPrivateData));
}

void U::Ent::Enumerate(U::Ent::IterFunc_t pfnEnumer, void *arg)
{
	if (!pfnEnumer)
		return;

	auto dos = (IMAGE_DOS_HEADER *)M::GetModLib().Handle;
	auto nt = (IMAGE_NT_HEADERS *)(U::Memory::PtrOffset(dos, dos->e_lfanew));
	auto dir = (IMAGE_EXPORT_DIRECTORY *)(U::Memory::PtrOffset(dos, nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress));

	auto nameTable = (unsigned int *)((int)dos + dir->AddressOfNames);
	auto funcTable = (unsigned int *)((int)dos + dir->AddressOfFunctions);
	auto ordTable = (unsigned short *)((int)dos + dir->AddressOfNameOrdinals);

	for (auto i = 0u; i < dir->NumberOfNames; i++)
	{
		auto curName = (char *)((int)dos + *(int *)(nameTable));
		auto curFunc = (void *)((int)dos + *(int *)(funcTable));
		if (!pfnEnumer(curName, curFunc, nullptr, arg))
			break;

		nameTable++;
		funcTable++;
		ordTable++;
	}
}

edict_t *U::Ent::Get(int index)
{
	if (index < 0 || index >= Count())
		return nullptr;

	auto ent = &(*P::sv_edicts)[index];
	return ent->free ? nullptr : ent;
}

int U::Ent::Count()
{
	return *P::sv_edicts ? *P::sv_numedicts : 0;
}

int U::Ent::FreeSlots()
{
	if (!*P::sv_edicts)
		return 0;

	int used = 0;
	for (int i = 0; i < Count(); i++)
		used += !(*P::sv_edicts)[i].free;
	return (*P::gGlobals)->maxEntities - used;
}

int U::Ent::IndexOf(const edict_t *ent)
{
	return static_cast<int>(ent - *P::sv_edicts);
}

const char *U::Ent::Str(string_t s)
{
	return s ? STRING(s) : "";
}

const char *U::Ent::MoveTypeName(int movetype)
{
	switch (movetype)
	{
	case MOVETYPE_NONE: return "none";
	//case MOVETYPE_ANGLENOCLIP: return "none";
	//case MOVETYPE_ANGLECLIP: return "none";
	case MOVETYPE_WALK: return "walk";
	case MOVETYPE_STEP: return "step";
	case MOVETYPE_FLY: return "fly";
	case MOVETYPE_TOSS: return "toss";
	case MOVETYPE_PUSH: return "push";
	case MOVETYPE_NOCLIP: return "noclip";
	case MOVETYPE_FLYMISSILE: return "fly (missile)";
	case MOVETYPE_BOUNCE: return "bounce";
	case MOVETYPE_BOUNCEMISSILE: return "bounce (missile)";
	case MOVETYPE_FOLLOW: return "follow";
	case MOVETYPE_PUSHSTEP: return "push step";
	default: return "unknown";
	}
}

const char *U::Ent::SolidName(int solid)
{
	switch (solid)
	{
	case SOLID_NOT: return "not";
	case SOLID_TRIGGER: return "trigger";
	case SOLID_BBOX: return "bbox";
	case SOLID_SLIDEBOX: return "slidebox";
	case SOLID_BSP: return "bsp";
	default: return "unknown";
	}
}
