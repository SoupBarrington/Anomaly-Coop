#pragma once
#include <cstdint>

// Local FX only. The caller's own weapon already played its shot.
// mode 0 is the barrel, mode 1 is the grenade launcher.
void coop_muzzle_note(uint8_t mode, float x, float y, float z);
