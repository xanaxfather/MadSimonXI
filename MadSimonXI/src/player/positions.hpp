#pragma once

// Saved player positions, 10 slots per map, kept in a file between sessions.
namespace Positions
{
	constexpr int MaxSlots = 10;

	extern void Register();

	// Slots are numbered from 1.
	extern bool IsUsed(int slot);
}
