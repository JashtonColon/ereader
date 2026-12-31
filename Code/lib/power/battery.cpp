#include "battery.h"

static constexpr int kEmptyMv = 3300, kFullMv = 4150;

uint8_t battery_pct(int mv) {
    if (mv <= kEmptyMv) return 0;
    if (mv >= kFullMv) return 100;
    return uint8_t((mv - kEmptyMv) * 100 / (kFullMv - kEmptyMv));
}
