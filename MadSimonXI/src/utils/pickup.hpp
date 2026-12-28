#pragma once
#include "blood/blood_paint.hpp"

namespace U::Gfx
{
	// A transparent thumbnail of the installed pickup, including replacement skins.
	Blood::Image_t PickupPicture(const std::vector<uint8_t> &file, float yaw, float elevation, const Blood::Shape_t *cached = nullptr);
}
