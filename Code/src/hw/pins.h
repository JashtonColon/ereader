#pragma once
#include <cstdint>

// GPIO numbers. Don't use 35, 36, 37 (the PSRAM is on them) or 19, 20 (USB).
namespace pins {

// The display and the SD card share the SPI bus.
constexpr int8_t kSpiSck = 12, kSpiMosi = 11, kSpiMiso = 13;

constexpr int8_t kEpdCs = 10, kEpdDc = 9, kEpdRst = 8, kEpdBusy = 7;
constexpr int8_t kSdCs = 14;

// Buttons connect the pin to GND and need the pull-up on.
constexpr int8_t kBtnNext = 4, kBtnPrev = 5, kBtnMenu = 6;

constexpr int8_t kLightWarm = 15, kLightCool = 16;
constexpr int8_t kBattery = 1;  // half the battery voltage, from two 100k resistors

}  // namespace pins
