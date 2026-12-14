# E-Reader Prototype + Firmware Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A working breadboard e-reader. It opens EPUBs from SD, turns pages with buttons, remembers your place, and has a front light and deep sleep.

**Architecture:** Pure logic (XHTML tokenizing, fonts, layout, zip/EPUB, progress, drawing) lives in `lib/` and is unit-tested on the PC (PlatformIO `native` env). Hardware code (display driver, SD, buttons, light, power) and the app state machine live in `src/` and are checked on the device. Tasks 1–5 need no hardware, so do them while parts ship.

**Tech Stack:** PlatformIO, Arduino framework (ESP32-S3), Unity tests, vendored `miniz` (single-file), Python 3 + Pillow (font tool).

**Spec:** `docs/2026-12-14-ereader-design.md`

**Out of this plan (separate plans later):** Stage 3, the KiCad board. Stage 4, the case.

## Global Constraints

- MCU: ESP32-S3 DevKitC-1 **N16R8**. Never use GPIO 35, 36, 37 (octal PSRAM) or 19, 20 (USB).
- Panel: GDEQ0426T82-FL01C, 800×480, SSD1677, SPI. Used in **portrait (480×800 logical)**.
- EPUB v1 scope: text, `p`, `h1–h6`, `br`, `em/i`, `strong/b`, entities. Everything else is ignored, never a crash.
- The reading position must never be lost: write progress on every page turn, atomically.
- Full refresh every **10** partial refreshes *(my call)*.
- Deep sleep after **10 min** idle *(my call)*.

## Pin map (my call, used by every hardware task)

| Signal | GPIO |
|---|---|
| SPI SCK / MOSI / MISO | 12 / 11 / 13 |
| EPD CS / DC / RST / BUSY | 10 / 9 / 8 / 7 |
| SD CS | 14 |
| Button NEXT / PREV / MENU (to GND, pull-up) | 4 / 5 / 6 |
| Front light PWM warm / cool | 15 / 16 |
| Battery ADC (100k/100k divider) | 1 |

## Review Focus

1. **Power cut or reset while saving progress.** A reasonable person expects the last good position back, not page 1. Covered by a test in Task 5.
2. **Messy real-world EPUBs:** no NCX or nav, OPF in a subfolder, `%20` in hrefs, a spine item missing from the zip. The book should still open, with fallback chapter names. Covered by tests in Task 4.
3. **Characters missing from the font** (emoji, CJK, odd punctuation). These should draw as `?` with a real width, never a zero-width loop or a crash. Covered by tests in Tasks 2 and 3.
4. **A word wider than the line** (a URL, long German words). It should be broken mid-word, never an infinite loop. Covered by a test in Task 3.
5. **Unsupported zip compression or a huge chapter (more than 4 MB).** This should show an error message, not crash or hang. Covered by a test in Task 4.

---

## Phase 0: Order parts (do first, about 1–3 weeks shipping)

- [ ] GDEQ0426T82-FL01C panel + DESPI-C02 adapter (check that the adapter fits the 24-pin FPC; the light's 6-pin FPC needs a 0.5 mm 6-pin FPC breakout)
- [ ] ESP32-S3-DevKitC-1 **N16R8**
- [ ] microSD SPI breakout + a card of 32 GB or less (FAT32)
- [ ] 3 tactile buttons, breadboard, jumper wires, 2× 100k resistors
- [ ] 3.7 V LiPo 1000–1500 mAh (JST-PH) + TP4056 module **with protection**
- [ ] Front light, DIY driver (DESPI-F01 sold out and unconfirmed for 4.26"): 6-pin 0.5 mm FPC breakout, MT3608 adjustable boost modules, 2N7000 MOSFETs. Task 10 sets the boost voltage and series resistor from the panel datasheet (≤15 V, ≤15 mA).
- [ ] Multimeter that can read mA and µA (for Task 11)

---

### Task 1: Project scaffold + XHTML tokenizer

**Files:**
- Create: `platformio.ini`, `.gitignore`, `src/main.cpp` (serial "hello" only)
- Create: `lib/xhtml/xhtml.h`, `lib/xhtml/xhtml.cpp`
- Test: `test/test_xhtml/test_main.cpp`

**Interfaces:**
- Produces:
  - `enum class Style : uint8_t { Regular=0, Italic=1, Bold=2, BoldItalic=3 };`
  - `struct Run { std::string text; Style style; };`
  - `enum class BlockKind : uint8_t { Paragraph, Heading };`
  - `struct Block { BlockKind kind; std::vector<Run> runs; };`
  - `std::vector<Block> xhtml_to_blocks(const char* data, size_t len);`

- [ ] **Step 1: Set up the tools.** Install VS Code + PlatformIO, and a native g++ (Windows: MSYS2 `mingw-w64-ucrt-x86_64-gcc`, on PATH). Run `g++ --version`. Expected: a version string. `git init`.
- [ ] **Step 2: Write `platformio.ini`** with env `esp32s3` (`platform = espressif32`, `board = esp32-s3-devkitc-1`, `framework = arduino`, `board_build.arduino.memory_type = qio_opi`, `build_flags = -DBOARD_HAS_PSRAM`, `test_ignore = *`) and env `native` (`platform = native`, `test_framework = unity`, `build_flags = -std=c++17`).
- [ ] **Step 3: Write the failing tests**

```cpp
void test_paragraphs_and_styles() {
  auto b = xhtml_to_blocks(S("<html><body><p>Hi <em>there</em>!</p><h2>Two</h2></body></html>"));
  TEST_ASSERT_EQUAL(2, b.size());
  TEST_ASSERT_EQUAL(BlockKind::Paragraph, b[0].kind);
  TEST_ASSERT_EQUAL_STRING("Hi ", b[0].runs[0].text.c_str());
  TEST_ASSERT_EQUAL(Style::Italic, b[0].runs[1].style);
  TEST_ASSERT_EQUAL(BlockKind::Heading, b[1].kind);
}
void test_entities_to_utf8() {   // &amp; &lt; &nbsp; &#8217; &#x2014;
  auto b = xhtml_to_blocks(S("<p>a&amp;b &#8217;&#x2014;&nbsp;</p>"));
  TEST_ASSERT_EQUAL_STRING("a&b \xE2\x80\x99\xE2\x80\x94\xC2\xA0", b[0].runs[0].text.c_str());
}
void test_whitespace_collapsed_and_br() {
  auto b = xhtml_to_blocks(S("<p>a \n\t  b<br/>c</p>"));
  TEST_ASSERT_EQUAL_STRING("a b\nc", joined(b[0]).c_str());
}
void test_ignores_head_script_style_and_unknown_tags() {
  auto b = xhtml_to_blocks(S("<head><title>X</title><style>p{}</style></head><body><div><span>ok</span></div><img src='a'/></body>"));
  TEST_ASSERT_EQUAL(1, b.size());
  TEST_ASSERT_EQUAL_STRING("ok", joined(b[0]).c_str());
}
void test_garbage_does_not_crash() {
  xhtml_to_blocks(S("<p><<<&#99999999;&bogus;</em></p"));  // must return, any result
}
```

(`S("...")` expands to `ptr, len`; `joined(block)` concatenates run texts. Both are test helpers.)
- [ ] **Step 4: Run it.** `pio test -e native -f test_xhtml`. Expected: FAIL (undefined `xhtml_to_blocks`).
- [ ] **Step 5: Implement `xhtml_to_blocks`.** It's a single-pass scanner. Text inside a `div` with no `p` becomes its own Paragraph. Unknown entities are kept literally. Invalid code points become U+FFFD.
- [ ] **Step 6: Run it.** Expected: 5 PASS.
- [ ] **Step 7: Flash the hello.** Flash with `pio run -e esp32s3 -t upload` once the board arrives. Serial prints "hello". (If the board hasn't arrived, skip this step and do it in Task 6.)
- [ ] **Step 8: Commit.** `feat: scaffold + xhtml tokenizer`

---

### Task 2: Bitmap font format + font tool

**Files:**
- Create: `tools/fontgen.py`, `lib/font/font.h`, `lib/font/font.cpp`
- Test: `test/test_font/test_main.cpp`, fixture `test/fixtures/test-16.fnt` (generated by fontgen from a committed OFL font, `tools/fonts/Literata-*.ttf`)

**Interfaces:**
- Produces:
  - File format, all little-endian: `"EFNT"` · `u8 version=1` · `u8 lineHeight` · `u8 ascent` · `u8 reserved` · `u16 glyphCount` · then `glyphCount` × `{u32 codepoint, u32 bitmapOffset, u8 w, u8 h, i8 xoff, i8 yoff, u8 advance, u8 pad}`, sorted by codepoint · then the bitmap blob (1 bpp, rows padded to a byte, 1 = ink).
  - Codepoints: 32–126, 160–255, U+2013 U+2014 U+2018 U+2019 U+201C U+201D U+2026 U+FFFD, and `?`.
  - `struct Glyph { uint8_t w, h; int8_t xoff, yoff; uint8_t advance; const uint8_t* bits; };`
  - `class Font { public: bool load(const uint8_t* data, size_t len); const Glyph* glyph(uint32_t cp) const; /* missing → '?' glyph, never null after load */ uint8_t lineHeight() const; uint8_t ascent() const; int textWidth(const char* utf8, size_t len) const; };`
  - `uint32_t utf8_next(const char*& p, const char* end);  // bad bytes → 0xFFFD, always advances`
  - CLI: `python tools/fontgen.py <ttf> <px> <out.fnt>`

- [ ] **Step 1: Write `fontgen.py`** using Pillow `ImageFont.truetype`. Render each codepoint, threshold at 128, crop to the ink bounding box, and write the format above. End with an assert-based self-check under `if __name__ == "__main__" and sys.argv[1] == "--selftest"`: generate a 16 px font, re-read the header, and assert the magic, version and glyph count.
- [ ] **Step 2: Run it.** `python tools/fontgen.py --selftest`, then generate `test/fixtures/test-16.fnt`. Expected: no assertion error.
- [ ] **Step 3: Write the failing tests**

```cpp
void test_load_rejects_bad_magic()   { Font f; TEST_ASSERT_FALSE(f.load((const uint8_t*)"XXXX", 4)); }
void test_load_rejects_truncated()   { Font f; TEST_ASSERT_FALSE(f.load(fnt.data(), 10)); }
void test_ascii_glyph_has_advance()  { TEST_ASSERT_TRUE(font.glyph('A')->advance > 0); }
void test_missing_glyph_falls_back() { TEST_ASSERT_EQUAL_PTR(font.glyph('?'), font.glyph(0x1F600)); }  // emoji
void test_text_width_counts_missing(){ TEST_ASSERT_EQUAL(font.textWidth("?", 1), font.textWidth("\xE4\xB8\xAD", 3)); }  // CJK
void test_utf8_bad_byte_advances()   { const char* s="\xFF" "a"; const char* p=s; TEST_ASSERT_EQUAL_HEX32(0xFFFD, utf8_next(p, s+2)); TEST_ASSERT_EQUAL_PTR(s+1, p); }
```

- [ ] **Step 4: Run it.** `pio test -e native -f test_font`. Expected: FAIL.
- [ ] **Step 5: Implement `Font` and `utf8_next`.** Look glyphs up by binary search over the table. `load` checks every offset against `len`.
- [ ] **Step 6: Run it.** Expected: 6 PASS.
- [ ] **Step 7: Commit.** `feat: bitmap font format + fontgen`

---

### Task 3: Layout engine (word wrap + pagination)

**Files:**
- Create: `lib/layout/layout.h`, `lib/layout/layout.cpp`
- Test: `test/test_layout/test_main.cpp`

**Interfaces:**
- Consumes: `Block`, `Run`, `Style` (Task 1). `Font`, `utf8_next` (Task 2).
- Produces:
  - `struct FontSet { const Font* f[4]; };  // indexed by Style`
  - `struct LayoutParams { int16_t width=480, height=800, marginX=24, marginTop=24, marginBottom=40, paraIndent=24; uint8_t lineSpacingPct=120; };`
  - `struct Pos { uint32_t block; uint32_t byte; };  // byte offset into concatenated run text of that block`
  - `struct PlacedText { int16_t x, baseline; Style style; std::string text; };`
  - `struct Page { Pos start; std::vector<PlacedText> items; };`
  - `std::vector<Page> paginate(const std::vector<Block>& blocks, const FontSet& fonts, const LayoutParams& p);`
  - `size_t page_for_pos(const std::vector<Page>& pages, Pos pos);  // page containing pos; 0 if before first, last if past end`

- [ ] **Step 1: Write the failing tests** (they use the `test-16.fnt` fixture for all 4 styles)

```cpp
void test_short_text_one_page()      { auto pg = paginate(blocks("Hello world"), fs, P); TEST_ASSERT_EQUAL(1, pg.size()); }
void test_lines_fit_width()          { for (auto& it : all_items(paginate(lorem(2000), fs, P))) TEST_ASSERT_TRUE(it.x + width(it) <= P.width - P.marginX); }
void test_many_paragraphs_paginate() { auto pg = paginate(lorem(20000), fs, P); TEST_ASSERT_TRUE(pg.size() > 3); for (auto& p : pg) for (auto& it : p.items) TEST_ASSERT_TRUE(it.baseline <= P.height - P.marginBottom); }
void test_overlong_word_is_broken()  { auto pg = paginate(blocks(std::string(500, 'W')), fs, P); TEST_ASSERT_TRUE(pg.size() >= 1); for (auto& it : all_items(pg)) TEST_ASSERT_TRUE(it.x + width(it) <= P.width - P.marginX); }
void test_unknown_chars_take_space() { auto pg = paginate(blocks("\xF0\x9F\x98\x80\xF0\x9F\x98\x80"), fs, P); TEST_ASSERT_EQUAL(1, pg[0].items.size()); }
void test_page_start_positions_increase() { auto pg = paginate(lorem(20000), fs, P); for (size_t i=1;i<pg.size();i++) TEST_ASSERT_TRUE(before(pg[i-1].start, pg[i].start)); }
void test_page_for_pos_roundtrip()   { auto pg = paginate(lorem(20000), fs, P); for (size_t i=0;i<pg.size();i++) TEST_ASSERT_EQUAL(i, page_for_pos(pg, pg[i].start)); }
void test_empty_input_one_blank_page(){ TEST_ASSERT_EQUAL(1, paginate({}, fs, P).size()); }
```

- [ ] **Step 2: Run it.** `pio test -e native -f test_layout`. Expected: FAIL.
- [ ] **Step 3: Implement `paginate` and `page_for_pos`.** Greedy word wrap. The first line of each Paragraph gets `paraIndent`. A Heading is drawn in Bold with a blank line before and after. Line height = `lineHeight * lineSpacingPct / 100`. Words wider than the line are split at the last code point that fits. Hyphenation is not in this plan (it's optional in the spec).
- [ ] **Step 4: Run it.** Expected: 8 PASS.
- [ ] **Step 5: Commit.** `feat: layout + pagination`

---

### Task 4: Zip reader + EPUB parsing

**Files:**
- Create: `lib/miniz/miniz.c`, `lib/miniz/miniz.h` (vendored single-file release), `lib/epub/zip.h`, `lib/epub/zip.cpp`, `lib/epub/epub.h`, `lib/epub/epub.cpp`, `tools/make_test_epubs.py`
- Test: `test/test_epub/test_main.cpp`, fixtures `test/fixtures/{mini,nonav,subdir,broken,stored64}.epub`

**Interfaces:**
- Consumes: `xhtml` tokenizer internals are not exposed. The EPUB code uses its own tiny attribute scan for XML (container/OPF/NCX/nav are simple).
- Produces:
  - `struct ByteSource { virtual ~ByteSource() = default; virtual size_t size() = 0; virtual size_t read(size_t off, uint8_t* buf, size_t n) = 0; };`
  - `struct MemSource : ByteSource { MemSource(const uint8_t*, size_t); ... };`
  - `struct ZipEntry { std::string name; uint32_t localOffset, compSize, size; uint16_t method; };`
  - `class ZipReader { public: bool open(ByteSource* src); const ZipEntry* find(const std::string& name) const; bool extract(const ZipEntry& e, std::vector<uint8_t>& out, std::string& err); };  // method 0 or 8 only; size > 4 MB → false + err`
  - `struct TocEntry { std::string title; size_t spineIndex; };`
  - `struct Book { std::string title; std::vector<std::string> spine; /* zip paths */ std::vector<TocEntry> toc; };`
  - `bool epub_open(ZipReader& zip, Book& out, std::string& err);`
  - `bool epub_read_chapter(ZipReader& zip, const Book& b, size_t idx, std::vector<uint8_t>& out, std::string& err);`

- [ ] **Step 1: Write `make_test_epubs.py`** using `zipfile`.
  - **mini:** `mimetype` stored; OPF at `OEBPS/content.opf`; 2 chapters; `toc.ncx` + `nav.xhtml`.
  - **nonav:** no NCX or nav.
  - **subdir:** OPF at `a/b/c.opf`, hrefs with `../` and `%20`.
  - **broken:** a spine item missing from the zip.
  - **stored64:** one chapter with a 5 MB uncompressed text, plus one entry flagged method 9.

  Run it. Expected: 5 files in `test/fixtures/`.
- [ ] **Step 2: Write the failing tests**

```cpp
void test_mini_opens_with_toc()      { Book b; TEST_ASSERT_TRUE(open("mini", b)); TEST_ASSERT_EQUAL(2, b.spine.size()); TEST_ASSERT_EQUAL_STRING("Chapter One", b.toc[0].title.c_str()); TEST_ASSERT_EQUAL_STRING("Mini Book", b.title.c_str()); }
void test_chapter_extracts_inflated(){ auto ch = chapter("mini", 1); TEST_ASSERT_NOT_NULL(strstr((char*)ch.data(), "Second chapter text")); }
void test_no_nav_falls_back()        { Book b; open("nonav", b); TEST_ASSERT_EQUAL(b.spine.size(), b.toc.size()); TEST_ASSERT_EQUAL_STRING("Chapter 1", b.toc[0].title.c_str()); }
void test_subdir_and_percent_paths() { Book b; TEST_ASSERT_TRUE(open("subdir", b)); TEST_ASSERT_EQUAL_STRING("a/text/ch 1.xhtml", b.spine[0].c_str()); TEST_ASSERT_TRUE(chapter("subdir", 0).size() > 0); }
void test_missing_spine_item_errors(){ Book b; TEST_ASSERT_TRUE(open("broken", b)); std::vector<uint8_t> o; std::string e; TEST_ASSERT_FALSE(epub_read_chapter(zip, b, 1, o, e)); TEST_ASSERT_TRUE(e.size() > 0); }
void test_oversize_and_bad_method()  { /* 5 MB entry and method-9 entry: extract returns false with non-empty err */ }
void test_not_a_zip()                { ZipReader z; MemSource m((const uint8_t*)"hello", 5); TEST_ASSERT_FALSE(z.open(&m)); }
```

- [ ] **Step 3: Run it.** `pio test -e native -f test_epub`. Expected: FAIL.
- [ ] **Step 4: Implement the zip reader.**
  - `ZipReader` finds the end-of-central-directory record, then reads the central directory.
  - `extract` skips the local header and inflates with `tinfl_decompress_mem_to_mem`.
- [ ] **Step 5: Implement the EPUB parsing.**
  - `epub_open` follows `META-INF/container.xml` → OPF → `dc:title`, manifest and spine.
  - It reads the TOC from the NCX (`navPoint/navLabel/text` + `content@src`) or the EPUB3 nav (`nav[epub:type=toc] a`), mapping each href without its `#fragment` to a spine index.
  - The fallback name is `"Chapter N"`.
  - Paths are resolved relative to the OPF directory and percent-decoded.
- [ ] **Step 6: Run it.** Expected: 7 PASS.
- [ ] **Step 7: Commit.** `feat: zip + epub parsing`

---

### Task 5: Progress file

**Files:**
- Create: `lib/progress/progress.h`, `lib/progress/progress.cpp`
- Test: `test/test_progress/test_main.cpp`

**Interfaces:**
- Consumes: `Pos` (Task 3).
- Produces:
  - `struct Progress { uint16_t chapter; Pos pos; uint8_t fontSize; };`
  - `std::string progress_serialize(const Progress&);  // one line: "v1 <chapter> <block> <byte> <fontSize> <crc32hex>\n"`
  - `bool progress_parse(const std::string& s, Progress& out);  // false on any malformation or CRC mismatch`
  - Device-side save protocol (Task 8 implements it): write `<book>.pos.tmp`, flush, close, remove `<book>.pos.bak`, rename `.pos` → `.pos.bak`, rename `.tmp` → `.pos`. Load order: `.pos`, then `.pos.bak`, then the start.

- [ ] **Step 1: Write the failing tests**

```cpp
void test_roundtrip()       { Progress p{3,{17,402},1}, q; TEST_ASSERT_TRUE(progress_parse(progress_serialize(p), q)); TEST_ASSERT_EQUAL(3,q.chapter); TEST_ASSERT_EQUAL(17,q.pos.block); TEST_ASSERT_EQUAL(402,q.pos.byte); TEST_ASSERT_EQUAL(1,q.fontSize); }
void test_empty_rejected()  { Progress q; TEST_ASSERT_FALSE(progress_parse("", q)); }
void test_truncated_rejected(){ Progress q; auto s = progress_serialize({3,{17,402},1}); TEST_ASSERT_FALSE(progress_parse(s.substr(0, s.size()/2), q)); }
void test_bitflip_rejected(){ Progress q; auto s = progress_serialize({3,{17,402},1}); s[4] ^= 1; TEST_ASSERT_FALSE(progress_parse(s, q)); }
```

- [ ] **Step 2: Run it.** `pio test -e native -f test_progress`. Expected: FAIL.
- [ ] **Step 3: Implement the progress format.** CRC32 over the text before the checksum field.
- [ ] **Step 4: Run it.** Expected: 4 PASS.
- [ ] **Step 5: Commit.** `feat: progress format`

---

### Task 6: Breadboard + SSD1677 driver + canvas

**Files:**
- Create: `lib/render/canvas.h`, `lib/render/canvas.cpp`, `src/hw/ssd1677.h`, `src/hw/ssd1677.cpp`, `src/hw/pins.h` (pin map above)
- Test: `test/test_canvas/test_main.cpp`

**Interfaces:**
- Consumes: `Font`, `Glyph`, `utf8_next` (Task 2). `Page`, `PlacedText`, `FontSet` (Task 3).
- Produces:
  - `class Canvas { public: static constexpr int W=480, H=800; explicit Canvas(uint8_t* buf48000); void clear(); void setPixel(int x, int y, bool ink); /* clips */ bool getPixel(int x, int y) const; void drawText(int x, int baseline, const char* utf8, size_t len, const Font& f); void drawPage(const Page& p, const FontSet& fs); void fillRect(int x,int y,int w,int h,bool ink); const uint8_t* panelBuffer() const; };`
    - Buffer layout = panel native 800×480, 1 bpp, 1 = white. Portrait (x, y) maps to panel (y, 479 - x). *(Verify the rotation direction on the real panel in Step 6 and flip it if the text is mirrored.)*
  - `class Ssd1677 { public: void begin(); void showFull(const uint8_t* buf); void showPartial(const uint8_t* buf); void sleep(); };`

- [ ] **Step 1: Write the failing canvas tests**

```cpp
void test_clear_is_white()        { c.clear(); for (int i=0;i<48000;i++) TEST_ASSERT_EQUAL_HEX8(0xFF, buf[i]); }
void test_set_get_corners()       { c.clear(); c.setPixel(0,0,true); c.setPixel(479,799,true); TEST_ASSERT_TRUE(c.getPixel(0,0)); TEST_ASSERT_TRUE(c.getPixel(479,799)); TEST_ASSERT_FALSE(c.getPixel(1,0)); }
void test_offscreen_is_clipped()  { guard_fill(); c.setPixel(-1,0,true); c.setPixel(480,0,true); c.setPixel(0,800,true); c.drawText(470,10,"WWWW",4,font); TEST_ASSERT_TRUE(guards_intact()); }  // buf has canary bytes either side
void test_draw_text_puts_ink()    { c.clear(); c.drawText(10,30,"A",1,font); TEST_ASSERT_TRUE(ink_count_in(10,0,40,40) > 0); }
```

- [ ] **Step 2: Run it.** `pio test -e native -f test_canvas`. Expected: FAIL.
- [ ] **Step 3: Implement `Canvas`.** Run the tests. Expected: 4 PASS.
- [ ] **Step 4: Wire the breadboard.** Connect the panel via DESPI-C02 and the SPI pins per the pin map. Power from USB for now. Continuity-check every wire with the multimeter.
- [ ] **Step 5: Implement `Ssd1677`** from the SSD1677 datasheet and Good Display's sample code for this panel (init sequence, RAM write `0x24`, display update `0x22`/`0x20`, wait on BUSY with a 5 s timeout that logs an error instead of hanging). Partial refresh uses the panel's partial LUT/mode from the sample code.
- [ ] **Step 6: Check it on the panel.** `main.cpp` draws "hello" with `test-16.fnt` embedded via `xxd -i`, does a full refresh, waits 2 s, draws a moving square with 5 partial refreshes. Expected: readable, upright text; the square moves without a full flash.
- [ ] **Step 7: Commit.** `feat: canvas + SSD1677 driver` (milestone 1)

---

### Task 7: Read a .txt with buttons

**Files:**
- Create: `src/hw/buttons.h`, `src/hw/buttons.cpp`, `src/hw/storage.h`, `src/hw/storage.cpp`
- Modify: `src/main.cpp`

**Interfaces:**
- Consumes: Tasks 2, 3, 6.
- Produces:
  - `enum class Btn : uint8_t { None, Next, Prev, Menu, MenuLong };`
  - `Btn buttons_poll();  // debounced 30 ms; MenuLong = held ≥ 1 s, fired once on release`
  - `bool storage_begin();`
  - `bool storage_read(const char* path, std::vector<uint8_t>& out);`
  - `bool storage_write_atomic(const char* path, const std::string& data);  // implements the Task 5 protocol`
  - `struct SdSource : ByteSource { explicit SdSource(File f); ... };`
  - Fonts on SD: `/fonts/<size>-<style>.fnt`, size ∈ {20, 24, 28}, style ∈ {regular, italic, bold, bolditalic}, generated with fontgen from Literata.

- [ ] **Step 1: Add the SD breakout and buttons to the breadboard.** Generate the 12 font files and copy them plus `/test.txt` (a public-domain novel from Project Gutenberg) to the card.
- [ ] **Step 2: Implement buttons and storage.** `main.cpp` treats each line of `/test.txt` as a Paragraph block, paginates and shows page 0. NEXT/PREV change page. Every 10th turn is a full refresh.
- [ ] **Step 3: Check it on the device.** Expected: text is readable, page turns take ≤ 1 s (time it via `millis()` on serial), and there's no lingering ghosting after the full refresh.
- [ ] **Step 4: Commit.** `feat: txt reading with buttons` (milestone 2)

---

### Task 8: Library + EPUB reading + saved progress

**Files:**
- Create: `src/app.h`, `src/app.cpp` (state machine), `src/ui/library.cpp`, `src/ui/reader.cpp`
- Modify: `src/main.cpp` (only `setup` calls `app_begin()`, `loop` calls `app_tick()`)

**Interfaces:**
- Consumes: everything above.
- Produces:
  - `void app_begin(); void app_tick();`
  - States: `Library → Reading ⇄ Menu`.
  - Books live in `/books/*.epub`. Progress lives at `/books/<file>.pos`.

- [ ] **Step 1: Build the library screen.** List `/books/*.epub` by filename. NEXT/PREV move the cursor, MENU opens the book. Empty folder: show "Copy .epub files to /books on the SD card".
- [ ] **Step 2: Build the reader.** Open the book and load progress (`.pos` → `.pos.bak` → start). Read the chapter, run `xhtml_to_blocks`, paginate, and jump to `page_for_pos`. NEXT past the last page goes to the next chapter, and PREV before page 0 goes to the last page of the previous chapter. Save progress on every turn. Footer: `chapter i/n · page j/m`.
- [ ] **Step 3: Handle errors.** Any `err` from the zip/EPUB code shows a full-screen message with the book name and goes back to the library on any button.
- [ ] **Step 4: Check it on the device** with 3 real EPUBs (Standard Ebooks or Project Gutenberg) and the 5 fixtures from Task 4.
  - Expected: all real books open.
  - Expected: the fixtures behave as their tests say, with an error screen and no reboot.
  - Expected: reopening a book returns to the same page.
  - Expected: pulling USB power right after a page turn, then powering on, returns to that page or the one before it. Do this 10 times.
- [ ] **Step 5: Measure chapter open time.** Log it. If the longest chapter in your 3 books takes over 2 s to open, note it in the design doc. Page-offset caching becomes a follow-up task (shortcut: not built in this plan).
- [ ] **Step 6: Commit.** `feat: epub library + reader + progress` (milestone 3)

---

### Task 9: Menu

**Files:**
- Create: `src/ui/menu.cpp`
- Modify: `src/app.cpp`

**Interfaces:**
- Consumes: `Book::toc` (Task 4), `Progress::fontSize` (Task 5), `paginate` (Task 3).
- Produces: menu items `Chapters`, `Font size`, `Go to %`, `Library`.

- [ ] **Step 1: Implement the menu.**
  - MENU in the reader opens it, NEXT/PREV move, MENU selects.
  - **Chapters:** lists `toc` titles and jumps to `spineIndex`.
  - **Font size:** cycles 20/24/28, re-paginates and keeps the same `Pos`, then saves.
  - **Go to %:** steps of 10% by chapter index.
  - **Library:** returns to the library.
- [ ] **Step 2: Check it on the device.** Expected: changing the font size keeps the same sentence on screen. Chapter jump lands on the chapter's heading. Everything still works after reopening the book.
- [ ] **Step 3: Commit.** `feat: reader menu`

---

### Task 10: Front light

**Files:**
- Create: `src/hw/frontlight.h`, `src/hw/frontlight.cpp`
- Modify: `src/app.cpp`, `docs/2026-12-14-ereader-design.md` (record the chosen driver IC and circuit)

**Interfaces:**
- Produces:
  - `void light_begin();`
  - `void light_set(uint8_t brightness /*0–10*/, uint8_t warmth /*0–10*/);`
  - `void light_off();`
  - Settings are saved in `/settings.txt` as `brightness warmth`.

- [ ] **Step 1: Choose the driver circuit.** From the FL01C datasheet, read the LED arrangement (series count per color, forward voltage, max current ≤ 15 mA). Choose a boost constant-current LED driver IC with PWM dimming, one per color (for example the TPS61169 class; it must run from 3.0–4.2 V). Write the choice and the schematic into the design doc. Order the parts and a breakout or adapter.
- [ ] **Step 2: Build one channel on the breadboard. Measure before connecting the panel:** the open-circuit voltage stays at or under 15 V, and the current into a dummy load (resistor sized for the datasheet's forward voltage) stays at or under 15 mA. Then connect the panel and repeat for the second channel.
- [ ] **Step 3: Implement the light code.** Use LEDC PWM at ≥ 20 kHz so there's no audible whine. MenuLong opens a light screen: NEXT/PREV change the brightness, MENU switches to warmth, and MenuLong again closes it and saves.
- [ ] **Step 4: Check it on the device.** Expected: even light, no flicker visible to the eye or the phone camera, the current at max is within the datasheet limit, and the settings survive a restart.
- [ ] **Step 5: Commit.** `feat: front light`

---

### Task 11: Battery + deep sleep

**Files:**
- Create: `src/hw/power.h`, `src/hw/power.cpp`
- Modify: `src/app.cpp`

**Interfaces:**
- Produces:
  - `int battery_mv();  // divider ×2, ADC1 calibrated`
  - `uint8_t battery_pct(int mv);  // linear 3300→0, 4150→100, clamped`
  - `void power_sleep(const char* bookTitle);  // light off, sleep screen, panel sleep, ext1 ANY_LOW on 4/5/6 with RTC pull-ups, deep sleep`
  - `battery_pct` is pure: add a test `test/test_power` that checks the clamp at 3000/3300/4150/4300.

- [ ] **Step 1: Write the `battery_pct` test.** It fails, then implement it and it passes.
- [ ] **Step 2: Wire the battery.** LiPo → TP4056 (protected) → the dev kit 3V3 regulator input (5V pin) *(my call for the prototype; the custom board does this properly)*. Add the 100k/100k divider to GPIO 1.
- [ ] **Step 3: Implement sleep and wake.** Sleep after 10 min idle. The sleep screen shows the book title and "Sleeping". Any button wakes the device, which reopens the same book and page. The battery % shows in the footer, and below 5% it saves and sleeps with a "Charge me" screen.
- [ ] **Step 4: Measure the current with the multimeter** in the battery lead: reading idle, during a page turn, and in deep sleep. Write all three in the design doc. Expected: the dev kit's sleep current is in the mA range because of its own parts. That's fine; it's the number the custom board must beat.
- [ ] **Step 5: Commit.** `feat: battery + deep sleep` (milestone 4)

---

## Next plans (written after this one is done)

- **Stage 3, the custom board:** KiCad schematic copied from the breadboard (ESP32-S3-WROOM-1 N16R8, DESPI-C02 boost circuit, the Task 10 LED drivers, MCP73831, low-Iq LDO, USB-C, microSD, buttons). Then the layout, a review checklist, the JLCPCB order and board bring-up.
- **Stage 4, the case:** a two-part 3D-printed shell around the finished board and panel.
