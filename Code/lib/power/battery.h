#pragma once
#include <cstdint>

// How full a one-cell LiPo is, from its voltage: a straight line from 0% at 3300 mV to 100% at
// 4150 mV. It's a rough guess, because a real battery's voltage doesn't fall in a straight line.
uint8_t battery_pct(int mv);
