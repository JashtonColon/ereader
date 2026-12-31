#include "ssd1677.h"

#include <Arduino.h>
#include <SPI.h>

#include "pins.h"

// The register values are the ones Good Display and Waveshare use for this panel.

namespace {

constexpr int kWidth = 800, kHeight = 480;
constexpr size_t kBufferSize = size_t(kWidth) * kHeight / 8;
constexpr uint32_t kBusyTimeoutMs = 5000;

// If the picture has random dots on the breadboard, try 4000000 or shorter wires.
const SPISettings kSpi(10000000, MSBFIRST, SPI_MODE0);

enum Cmd : uint8_t {
    kDriverOutput = 0x01,
    kSoftStart = 0x0C,
    kDeepSleep = 0x10,
    kDataEntryMode = 0x11,
    kSoftReset = 0x12,
    kTempSensor = 0x18,
    kTempWrite = 0x1A,
    kUpdate = 0x20,
    kUpdateSource = 0x21,
    kUpdateMode = 0x22,
    kGateVoltage = 0x03,
    kSourceVoltage = 0x04,
    kVcom = 0x2C,
    kWaveform = 0x32,
    kRamNew = 0x24,       // the picture to show
    kRamPrevious = 0x26,  // the picture on the screen, which a partial refresh compares to
    kBorder = 0x3C,
    kRamXRange = 0x44,
    kRamYRange = 0x45,
    kRamXStart = 0x4E,
    kRamYStart = 0x4F,
};

// Both of these also switch the panel's high voltage on before the refresh and off after it.
constexpr uint8_t kModeFull = 0xD7;     // uses the temperature written to kTempWrite
constexpr uint8_t kModePartial = 0xFF;  // measures the temperature itself

constexpr uint8_t kModeGray = 0xC7;     // uses the waveform written to kWaveform

// How to drive each of the four shades. From Waveshare's code for this panel (EPD_4in26.c).
constexpr uint8_t kGrayWaveform[] = {
    0x80, 0x48, 0x4A, 0x22, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // white
    0x0A, 0x48, 0x68, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // light gray
    0x88, 0x48, 0x60, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // dark gray
    0xA8, 0x48, 0x45, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // black
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // the common electrode
    // How long each step takes, and how often it repeats.
    0x07, 0x1E, 0x1C, 0x02, 0x00, 0x05, 0x01, 0x05, 0x01, 0x02,
    0x08, 0x01, 0x01, 0x04, 0x04, 0x00, 0x02, 0x00, 0x02, 0x01,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01,
    0x22, 0x22, 0x22, 0x22, 0x22,  // the speed
};
static_assert(sizeof kGrayWaveform == 105, "the display expects 105 bytes");

constexpr uint8_t lo(int v) { return uint8_t(v & 0xFF); }
constexpr uint8_t hi(int v) { return uint8_t(v >> 8); }

}  // namespace

void Ssd1677::begin() {
    pinMode(pins::kEpdCs, OUTPUT);
    digitalWrite(pins::kEpdCs, HIGH);
    pinMode(pins::kEpdRst, OUTPUT);
    digitalWrite(pins::kEpdRst, HIGH);
    pinMode(pins::kEpdDc, OUTPUT);
    // The pull-up makes a loose BUSY wire read as busy, so it gives an error in the log.
    pinMode(pins::kEpdBusy, INPUT_PULLUP);
    SPI.begin(pins::kSpiSck, pins::kSpiMiso, pins::kSpiMosi);
    ready_ = hasPicture_ = false;
    wake();
}

void Ssd1677::showFull(const uint8_t* buf) {
    if (!ready_ && !wake()) return;
    writeRam(kRamNew, buf);
    writeRam(kRamPrevious, buf);  // for the next partial refresh

    const uint8_t border[] = {0x01};
    const uint8_t source[] = {0x40, 0x00};  // ignore the previous picture
    // Pretending that the panel is hot (0x5A = 90 C) picks its fast full refresh, about 1.5 s
    // instead of 4 s.
    const uint8_t temperature[] = {0x5A};
    command(kBorder, border, sizeof border);
    command(kUpdateSource, source, sizeof source);
    command(kTempWrite, temperature, sizeof temperature);
    hasPicture_ = refresh(kModeFull, "full refresh");
}

void Ssd1677::showPartial(const uint8_t* buf) {
    if (!ready_ && !wake()) return;
    if (!hasPicture_) {
        showFull(buf);
        return;
    }
    writeRam(kRamNew, buf);

    const uint8_t border[] = {0x80};        // leave the border alone
    const uint8_t source[] = {0x00, 0x00};  // compare to the previous picture
    command(kBorder, border, sizeof border);
    command(kUpdateSource, source, sizeof source);
    hasPicture_ = refresh(kModePartial, "partial refresh");
    if (hasPicture_) writeRam(kRamPrevious, buf);
}

void Ssd1677::showGray(const uint8_t* first, const uint8_t* second) {
    if (!ready_ && !wake()) return;
    writeRam(kRamNew, first, true);
    writeRam(kRamPrevious, second, true);

    const uint8_t border[] = {0x01};
    const uint8_t source[] = {0x00, 0x00};
    const uint8_t gate[] = {0x17}, voltages[] = {0x41, 0xA8, 0x32}, vcom[] = {0x30};
    command(kBorder, border, sizeof border);
    command(kUpdateSource, source, sizeof source);
    command(kWaveform, kGrayWaveform, sizeof kGrayWaveform);
    command(kGateVoltage, gate, sizeof gate);
    command(kSourceVoltage, voltages, sizeof voltages);
    command(kVcom, vcom, sizeof vcom);
    refresh(kModeGray, "gray refresh");
    // The next show resets the display, which brings back its own waveforms and voltages.
    ready_ = hasPicture_ = false;
}

void Ssd1677::sleep() {
    if (!ready_) return;
    const uint8_t mode[] = {0x01};
    command(kDeepSleep, mode, sizeof mode);
    ready_ = hasPicture_ = false;
}

// Resets the display, which also wakes it from sleep, and sets it up.
bool Ssd1677::wake() {
    hasPicture_ = false;
    digitalWrite(pins::kEpdRst, LOW);
    delay(10);
    digitalWrite(pins::kEpdRst, HIGH);
    delay(10);
    if (!waitIdle("reset")) return false;
    command(kSoftReset);
    delay(10);
    if (!waitIdle("soft reset")) return false;

    const uint8_t sensor[] = {0x80};  // the one inside the controller
    const uint8_t softStart[] = {0xAE, 0xC7, 0xC3, 0xC0, 0x80};
    const uint8_t driver[] = {lo(kHeight - 1), hi(kHeight - 1), 0x02};
    // The panel's rows are wired in reverse, so row 0 of the buffer goes to the last one.
    const uint8_t entry[] = {0x01};
    const uint8_t xRange[] = {0, 0, lo(kWidth - 1), hi(kWidth - 1)};
    const uint8_t yRange[] = {lo(kHeight - 1), hi(kHeight - 1), 0, 0};
    command(kTempSensor, sensor, sizeof sensor);
    command(kSoftStart, softStart, sizeof softStart);
    command(kDriverOutput, driver, sizeof driver);
    command(kDataEntryMode, entry, sizeof entry);
    command(kRamXRange, xRange, sizeof xRange);
    command(kRamYRange, yRange, sizeof yRange);
    ready_ = true;
    return true;
}

// The display holds BUSY high while it works.
bool Ssd1677::waitIdle(const char* what) {
    const uint32_t start = millis();
    while (digitalRead(pins::kEpdBusy) == HIGH) {
        if (millis() - start > kBusyTimeoutMs) {
            Serial.printf("display: still busy %lu ms after %s, check the wiring\n",
                          (unsigned long)kBusyTimeoutMs, what);
            ready_ = false;
            return false;
        }
        delay(1);
    }
    return true;
}

bool Ssd1677::refresh(uint8_t mode, const char* what) {
    command(kUpdateMode, &mode, 1);
    command(kUpdate);
    delay(1);  // time for BUSY to go high
    return waitIdle(what);
}

void Ssd1677::command(uint8_t cmd, const uint8_t* data, size_t len) {
    SPI.beginTransaction(kSpi);
    digitalWrite(pins::kEpdCs, LOW);
    digitalWrite(pins::kEpdDc, LOW);
    SPI.write(cmd);
    digitalWrite(pins::kEpdDc, HIGH);
    if (len > 0) SPI.writeBytes(data, len);
    digitalWrite(pins::kEpdCs, HIGH);
    SPI.endTransaction();
}

void Ssd1677::writeRam(uint8_t cmd, const uint8_t* buf, bool invert) {
    const uint8_t x[] = {0, 0};
    const uint8_t y[] = {lo(kHeight - 1), hi(kHeight - 1)};
    command(kRamXStart, x, sizeof x);
    command(kRamYStart, y, sizeof y);
    if (!invert) {
        command(cmd, buf, kBufferSize);
        return;
    }
    command(cmd);
    SPI.beginTransaction(kSpi);
    digitalWrite(pins::kEpdCs, LOW);
    uint8_t row[kWidth / 8];
    for (size_t i = 0; i < kBufferSize; i += sizeof row) {
        for (size_t j = 0; j < sizeof row; j++) row[j] = uint8_t(~buf[i + j]);
        SPI.writeBytes(row, sizeof row);
    }
    digitalWrite(pins::kEpdCs, HIGH);
    SPI.endTransaction();
}
