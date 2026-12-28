#include "patch.hpp"
#include "fixes.hpp"

#include <algorithm>
#include <cstring>

//
// The engine has a fixed amount of room for most things that can be there at once. What
// comes after that is left out without a word: monsters are not drawn, smoke and blood
// stay away, and a new sound cuts off another one. There is more room now.
//
// Not raised, as other parts of the game count on them: 256 objects around the player (one
// bit for each in a message), 32 lamps (one bit for each on a wall), and 768 models and
// sounds per map (their numbers are sent in ten bits).
//
namespace
{
	using Fixes::Module;

	constexpr int VISIBLE = 4096; // 512 in the game
	constexpr int CUSTOM_BEAMS = 127; // 64. The code has one byte for it.
	constexpr int TEMPORARY = 2048; // 500
	constexpr int BEAMS = 1024; // 128
	constexpr int PARTICLES = 8192; // 2048
	constexpr BYTE FIRST_STATIC = 4 + 24; // 8 sounds that move, after 4 of the map

	constexpr int TEXTURES = 16384; // 4800

	constexpr size_t TEMPORARY_SIZE = 0xBFC, TEMPORARY_NEXT = 0x2C;
	constexpr size_t BEAM_SIZE = 0x7C, PARTICLE_SIZE = 0x38, TEXTURE_SIZE = 0x54;

	alignas(16) BYTE gTemporary[TEMPORARY * TEMPORARY_SIZE];
	alignas(16) BYTE gBeams[BEAMS * BEAM_SIZE];
	alignas(16) BYTE gParticles[PARTICLES * PARTICLE_SIZE];
	alignas(16) BYTE gTextures[TEXTURES * TEXTURE_SIZE];
	void *gVisible[VISIBLE], *gCustomBeams[CUSTOM_BEAMS + 1];

	BYTE *gEngine;
	void(*orgTempEntInit)(), (*orgBeamClear)();

	template <typename T>
	T &Variable(uintptr_t offset)
	{
		return *reinterpret_cast<T *>(gEngine + offset);
	}

	// Clears a table and hangs each of its places on the one before.
	void Chain(BYTE *table, size_t size, int count, size_t next)
	{
		std::memset(table, 0, size * count);
		for (int i = 0; i + 1 < count; i++)
			*reinterpret_cast<BYTE **>(table + i * size + next) = table + (i + 1) * size;
	}

	void hkTempEntInit()
	{
		Chain(gTemporary, TEMPORARY_SIZE, TEMPORARY, TEMPORARY_NEXT);
		Variable<void *>(0x36B044) = gTemporary; // Free
		Variable<void *>(0x36B040) = nullptr; // In use
	}

	void hkBeamClear()
	{
		Chain(gBeams, BEAM_SIZE, BEAMS, 0);
		Variable<void *>(0x72F330) = gBeams;
		Variable<void *>(0x72F328) = gBeams;
		Variable<void *>(0x72F324) = nullptr;
	}

	bool RaiseVisible(const Module &engine)
	{
		constexpr uintptr_t LIST = 0x10D4860;
		constexpr uintptr_t USES[] = { 0x2DB15, 0x68AE1, 0x68BC1, 0x68BDE, 0x68C40, 0x68CA4, 0x22F25, 0x239B8 };
		constexpr uintptr_t LIMITS[] = { 0x22F0D, 0x2399A, 0x2C363, 0x669A2 };

		// All of them or none
		for (const uintptr_t place : USES)
			if (*engine.At<void *>(place) != engine.At(LIST))
				return false;
		for (const uintptr_t place : LIMITS)
			if (*engine.At<int>(place + 6) != 512)
				return false;

		bool ok = true;
		for (const uintptr_t place : USES)
			ok = engine.Address(place, LIST, gVisible) && ok;
		for (const uintptr_t place : LIMITS)
			ok = engine.Bytes(place + 6, { 0x00, 0x02, 0x00, 0x00 }, { 0x00, VISIBLE >> 8, 0x00, 0x00 }) && ok;
		return ok;
	}

	bool RaiseSounds(const Module &engine)
	{
		const bool ok = engine.Bytes(0xC884D, { 0x83, 0x7D, 0xFC, 0x0C }, { 0x83, 0x7D, 0xFC, FIRST_STATIC })
			&& engine.Bytes(0xC89F1, { 0xC7, 0x45, 0xFC, 0x0C }, { 0xC7, 0x45, 0xFC, FIRST_STATIC })
			&& engine.Bytes(0xC93C7, { 0x83, 0x7D, 0xFC, 0x0C }, { 0x83, 0x7D, 0xFC, FIRST_STATIC })
			&& engine.Bytes(0xC9850 + 6, { 0x0C, 0x00, 0x00, 0x00 }, { FIRST_STATIC, 0x00, 0x00, 0x00 });

		// The sound may have started already.
		auto &count = Variable<int>(0xA649EC);
		if (ok && count > 0)
			count = max(count, static_cast<int>(FIRST_STATIC));
		return ok;
	}

	// The game keeps the textures of all models and sprites of the whole session, and ends
	// with "Texture Overflow" when the table is full. (B251)
	bool RaiseTextures(const Module &engine)
	{
		constexpr uintptr_t OLD = 0xFD5DA0, COUNT = 0x10384A0;
		constexpr uintptr_t c_places[] = { 0x5DBA0, 0x5F674, 0x5F6B6, 0x60857, 0x608B6, 0x60CD8, 0x60DD1, 0x611E5, 0x6125C };

		const auto table = engine.At<BYTE>(OLD);
		for (auto place : c_places)
			if (*engine.At<BYTE *>(place) != table)
				return false;
		if (!engine.Bytes(0x60DED, { 0xC0, 0x12, 0x00, 0x00 }, { 0x00, 0x40, 0x00, 0x00 }))
			return false;

		// The engine may have some already
		std::memcpy(gTextures, table, std::clamp(Variable<int>(COUNT), 0, 4800) * TEXTURE_SIZE);
		for (auto place : c_places)
			engine.Address(place, OLD, gTextures);
		return true;
	}
}

void Fixes::InstallLimits()
{
	const Module engine(M::GetEngine());
	gEngine = engine.At<BYTE>(0);

	Check("more visible objects", RaiseVisible(engine));
	Check("more sprites and beams", engine.Address(0x22EEF + 3, 0xAD58A0, gCustomBeams) && engine.Address(0x23982 + 3, 0xAD58A0, gCustomBeams)
		&& engine.Address(0xB5417 + 3, 0xAD58A0, gCustomBeams)
		&& engine.Bytes(0x22EDD + 6, { 0x40, 0x7D }, { CUSTOM_BEAMS, 0x7D }) && engine.Bytes(0x2396A + 6, { 0x40, 0x7D }, { CUSTOM_BEAMS, 0x7D }));
	Check("more smoke, blood and shells", !memcmp(engine.At(0x429BD), "\x55\x8B\xEC\x51\x68\x30\x68\x17\x00", 9) && engine.Hook(0x429BD, hkTempEntInit, &orgTempEntInit));
	Check("more beams", !memcmp(engine.At(0xB1C2C), "\x55\x8B\xEC\x51\xA1", 5) && engine.Hook(0xB1C2C, hkBeamClear, &orgBeamClear));
	Check("more textures", RaiseTextures(engine));
	Check("more sounds at once", RaiseSounds(engine));

	// The engine takes its own table when it starts, unless that has happened already. The
	// next map clears the table, whichever it is. "-particles" may ask for even more.
	auto &particles = Variable<void *>(0xAD5884);
	auto &count = Variable<int>(0xAD5678);
	if (!particles)
		Check("more particles", engine.Bytes(0xB1CF7 + 6, { 0x00, 0x08, 0x00, 0x00 }, { 0x00, 0x20, 0x00, 0x00 }));
	else if (count < PARTICLES)
	{
		particles = gParticles;
		count = PARTICLES;
	}
}

// The rings and splashes of rain. With more than 4000 of them the game wrote a line into
// the console for each drop that hit the ground, hundreds in a second.
void Fixes::InstallRainLimit()
{
	constexpr int SPLASHES = 16000, OLD = 4000, SIZE = 0x34;
	const Module client(M::GetClient());

	const auto array = client.At<BYTE *>(0x19023C);
	const auto size = client.At<int>(0x190240);
	const auto code = client.At<BYTE>(0x1184); // Where the game makes room for them

	const bool is_known = code[0] == 0x68 && *reinterpret_cast<const int *>(code + 1) == (OLD + 1) * SIZE && code[5] == 0xE8
		&& *reinterpret_cast<BYTE *const *>(client.At(0x857A8 + 1)) == reinterpret_cast<BYTE *>(array);
	if (!is_known || !*array || *size != OLD + 1)
		return Check("more rain", false);

	// The game frees it with its own functions when it closes, so it has to come from them.
	const auto allocate = reinterpret_cast<void *(__cdecl *)(size_t)>(code + 10 + *reinterpret_cast<const int *>(code + 6));
	const auto room = static_cast<BYTE *>(allocate((SPLASHES + 1) * SIZE));
	if (!room)
		return;

	bool ok = true;
	for (uintptr_t at : { 0x8562D, 0x8576D, 0x861B4, 0x862D4, 0x93089, 0x93179 })
		ok = ok && client.Bytes(at, { 0xA0, 0x0F, 0x00, 0x00 }, { SPLASHES & 0xFF, SPLASHES >> 8, 0x00, 0x00 });

	// The list of free ones ended behind the last one, and goes on there now.
	memcpy(room, *array, (OLD + 1) * SIZE);
	for (int i = OLD + 1; i <= SPLASHES; i++)
		*reinterpret_cast<int *>(room + i * SIZE) = i + 1;
	*array = room;
	*size = SPLASHES + 1;
	Check("more rain", ok);
}
