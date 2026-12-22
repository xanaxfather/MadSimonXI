#pragma once

//
// The game draws its HUD with the same number of pixels on every screen, so it gets
// smaller the higher the resolution is. (B560)
//

namespace HudSize
{
	extern void Register();
	extern bool Install();
}
