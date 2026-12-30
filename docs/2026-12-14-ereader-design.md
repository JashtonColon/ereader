# DIY E-Reader: Design

Date: 2026-12-14
Status: draft, awaiting approval

## Intent

Build an e-reader from scratch that the owner will use every day to read novels: their own firmware, circuit board and case. The point is both a working daily device and the fun of making every layer yourself. Prior art: the Xteink X4, a small ESP32-based e-ink reader.

Builder background: can solder and knows C/C++ and Arduino. Has never designed a circuit board.

## Goals

- Reads novels from `.epub` files copied onto a microSD card.
- Remembers your place in every book.
- Physical buttons for next page, previous page and menu.
- Front light with adjustable brightness and warm/cool color.
- Battery lasts weeks of normal reading with the light off, measured on the final board.
- Runs on a custom circuit board in a 3D-printed case.

## Non-goals (v1)

- Images, tables or complex CSS in EPUBs. Text, chapters, headings, italic and bold only.
- PDFs, comics, DRM-protected store books.
- Wi-Fi or Bluetooth book transfer (SD card only). *(my call: keeps v1 small; the ESP32 can add it later)*
- Touchscreen.

## Anti-goals

- A device that has to be plugged in every day or two. That would fail as a daily reader even if it works.
- Page turns slower than about 1 second, or heavy ghosting that makes text hard to read.
- Ever losing your reading position.

## Constraints

- First circuit board, so the board must copy a circuit already proven on the breadboard.
- Board made and assembled by JLCPCB (or similar). Through-hole and hand soldering only for connectors and the battery if needed.
- Budget: roughly $100 for the prototype parts, $30–60 per board run.

## Approaches considered

1. **Breadboard prototype → custom board → case (chosen).** Build the whole circuit from modules, write all the firmware on it, then turn the proven circuit into a board. The firmware isn't blocked by board revisions, and the first board copies a known-good circuit.
2. **Design the board first.** Faster on paper, but a first board almost always needs a respin (2–3 weeks each), and the firmware waits on hardware. Rejected.
3. **Bare ESP32 chip instead of a module.** Thinner, but needs antenna and RF design. Rejected for a first board.

## Hardware

### Stage 1: prototype parts

| Part | Choice | Why |
|---|---|---|
| MCU | ESP32-S3 DevKitC-1 **N16R8** (16 MB flash, 8 MB PSRAM) | PSRAM holds the framebuffer plus a whole chapter; the same chip goes on the final board as a module |
| Display | Good Display **GDEQ0426T82-FL01C**, 4.26" 800×480, SSD1677 controller, SPI, factory-bonded warm/cool front light (7 LEDs, 6-pin FPC, ≤15 V / ≤15 mA) | Has its own controller, so you just send pixels; the front light can't be bought separately, so get the bonded version |
| Front-light driver | One MT3608 boost module set to 15 V, with a 220 Ω resistor and a 2N7000 per color, PWM dimming from the ESP32 (see [Front-light circuit](#front-light-circuit)) | The LEDs need about 15 V from a 3.7 V battery |
| Display adapter | Good Display **DESPI-C02** (24-pin FPC to header) | Supplies the panel's boost circuit; its schematic becomes the reference for the board |
| Storage | microSD breakout (SPI) | |
| Buttons | 3–4 tactile switches (next, prev, menu/select; optional power) | |
| Power | 3.7 V LiPo ~1000–1500 mAh + TP4056 charger module (with protection) | |

### Front-light circuit

Status: chosen from the datasheets on 2026-12-30. Not built or measured yet.

**The LEDs.** Good Display's [drawing of the panel](https://www.good-display.com/companyfile/1941.html) (GDEQ0426T82-FL01C, 2025-09-25) shows five cool LEDs in series and five warm ones in series. Each color takes at most 15 V and 15 mA.

**The light's 6-pin cable,** from the same drawing. With the screen facing you and the cables pointing down, the light's cable is the narrow one on the left, and pin 1 is its left edge.

| Pin | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| Goes to | C+ (cool) | C- (cool) | nothing | nothing | W+ (warm) | W- (warm) |

A breakout board can number its pins from the other end, depending on which way up the cable goes in. That would connect both colors backwards, so follow the cable and not the numbers printed on the breakout.

**Breadboard: one MT3608 module for both colors.**

```
dev kit 5V ── IN+ [MT3608, set to 15.0 V] OUT+ ──┬── 220 Ω ── C+ (pin 1) C- (pin 2) ── drain  Q1 2N7000
dev kit GND ─ IN- [                     ] OUT- ─┐└── 220 Ω ── W+ (pin 5) W- (pin 6) ── drain  Q2 2N7000
                                                └── GND ── source of Q1 and Q2

GPIO 16 (cool) ── gate of Q1, and 100k from that gate to GND
GPIO 15 (warm) ── gate of Q2, and 100k from that gate to GND
```

- The 220 Ω keeps the current at or under 15 mA if the LEDs drop at least 11.7 V, because (15 - 11.7) / 220 = 15 mA. Five white LEDs normally drop more than that. The price is less light: if the LEDs drop 14 V, they get about 4.5 mA. If that's too dim, use the measured voltage to pick a smaller resistor.
- The 100k resistors keep the light off while the ESP32 starts or sleeps.
- The 2N7000 can need up to 3.0 V at its gate to start conducting ([datasheet](https://www.onsemi.com/download/data-sheet/pdf/2n7000-d.pdf)), and the ESP32 gives 3.3 V. Most work, but a bad one makes the light dim. The test below finds it.
- The module uses about 1 mA even with the light off, which will show in the sleep current.

**Test it before connecting the panel:**

1. With nothing on the output, turn the module's screw until it gives 15.0 V, and no more. New modules can start much higher, and up to 28 V would destroy the LEDs.
2. Put a 1k resistor in place of each color's LEDs, with the multimeter in series. At brightness 10, set warmth to 0 for cool and 10 for warm. Expect about 12 mA. If it's lower, measure from the 2N7000's drain to GND: more than 0.3 V means that transistor isn't turning on fully, so swap it.
3. Check the pin order with 10k in series with the 15 V, which limits the current to 1.5 mA. With + on pin 1 and - on pin 2, the cool LEDs should glow faintly, and with + on pin 5 and - on pin 6, the warm ones. If nothing glows, the breakout is probably numbered from the other end.
4. Every time you plug in or unplug the cable, including for step 3, first unplug the power and wait until the output is under 1 V.
5. Connect one color, start at brightness 1, and measure the current at every step up to 10. Stop if it goes over 15 mA. Then do the other color.

**Firmware.** PWM at 25 kHz, which can't be heard or seen. Warm and cool share one total, so together they never draw more than one color at full brightness. `/settings.txt` holds `brightness warmth`, each from 0 to 10.

**Custom board: one TPS61169 per color, with a 15 Ω sense resistor.** It holds the current steady as the LEDs warm up and the battery drains, which the resistor circuit doesn't, and it shuts down when the light is off. From its [datasheet](https://www.ti.com/lit/gpn/TPS61169):

- It runs from 2.7 to 5.5 V, so a battery is enough.
- 204 mV / 15 Ω = 13.6 mA, and 14.7 mA at the top of its tolerance (220 mV).
- It takes PWM from 5 to 100 kHz, so the firmware stays the same.
- **With no panel connected, its output rises to about 37.5 V** (39 V at most) before it protects itself. That breaks this project's 15 V limit for an open output, which is why it isn't on the breadboard. The board needs a 50 V output capacitor, and the panel must never be plugged in while it's powered.

### Stage 3: custom board (KiCad)

- ESP32-S3-WROOM-1 N16R8 module.
- Panel FPC connector and boost circuit copied from the DESPI-C02 schematic.
- 6-pin front-light FPC connector and two constant-current LED drivers (see [Front-light circuit](#front-light-circuit)). They aren't the breadboard circuit, so test one on a breakout before ordering the board.
- LiPo charger IC (e.g. MCP73831), low-quiescent 3.3 V LDO, battery voltage divider to an ADC pin.
- USB-C for charging and flashing (ESP32-S3 native USB, no USB-UART chip).
- microSD socket, buttons, JST battery connector.
- Two-layer board sized to sit behind the panel.

## Firmware

PlatformIO, Arduino framework on the ESP32-S3. *(my call: matches the builder's Arduino experience; ESP-IDF calls are still available where needed)*

Written from scratch:
- **Display driver** for the SSD1677 from its datasheet: init, full refresh, partial refresh, sleep. Full refresh every N page turns to clear ghosting.
- **EPUB reader:** read `container.xml` → OPF → spine order → chapter XHTML files.
- **XHTML tokenizer:** a minimal tag/text scanner handling `p`, `h1–h6`, `br`, `em/i`, `strong/b` and entities. Everything else is ignored.
- **Layout engine:** word wrap, margins, line spacing, paragraph indent, simple hyphenation (optional), split into pages.
- **Reader UI:** library list, reading view, a menu with chapter list, font size and go to %.
- **Persistence:** a per-book progress file on the SD card (chapter + character offset), written on every page turn. A cache of page offsets per chapter, so reopening is instant.
- **Front light:** brightness and warm/cool mix through PWM, with a button shortcut. Turns off in sleep.
- **Power:** deep sleep with button wake (ext1) after X minutes idle, and a sleep screen.

Uses existing code:
- **Unzip:** miniz (tinfl), already in the ESP32 ROM / ESP-IDF.
- **Fonts:** a PC-side script turns TTF fonts into bitmap font files at 2–3 sizes (regular/italic/bold), stored on the SD card or in flash. *(my call: simpler and faster than rasterizing on the device; stb_truetype on the device is a later upgrade)*

## Case (Stage 4)

Designed after the board exists (Fusion 360 / FreeCAD / OnShape, the builder's choice). Two-part shell, button caps, USB-C and SD access. 3D printed, either the builder's own printer or a print service.

## Milestones

1. Panel displays "hello" from your own driver.
2. Text file paginated with your own fonts and buttons.
3. Real EPUB opens, chapters work, progress is saved.
4. Deep sleep and battery reading; measure current.
5. KiCad board designed, reviewed, ordered, brought up.
6. Case printed; daily use.

## Left to the builder

- Exact pins, button count and placement.
- Font choice and sizes.
- Board outline and case shape.
- Library-screen look.
