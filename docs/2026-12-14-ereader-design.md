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
| Front-light driver | Small boost LED driver per color channel, PWM dimming from the ESP32 (exact IC chosen from the panel datasheet) | The LEDs need up to ~15 V from a 3.7 V battery |
| Display adapter | Good Display **DESPI-C02** (24-pin FPC to header) | Supplies the panel's boost circuit; its schematic becomes the reference for the board |
| Storage | microSD breakout (SPI) | |
| Buttons | 3–4 tactile switches (next, prev, menu/select; optional power) | |
| Power | 3.7 V LiPo ~1000–1500 mAh + TP4056 charger module (with protection) | |

### Stage 3: custom board (KiCad)

- ESP32-S3-WROOM-1 N16R8 module.
- Panel FPC connector and boost circuit copied from the DESPI-C02 schematic.
- 6-pin front-light FPC connector and the two LED driver channels proven on the breadboard.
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
