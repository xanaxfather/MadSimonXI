#pragma once

namespace Weapons
{
	void Register();
	void Reset();
	float SwingRate(int sequence);
	float LeftSwingRate();
	bool Install();
	bool IsGun(int id);
	int TakeShots(); // Fired by Simon since the last call, -1 if that is not known
}
