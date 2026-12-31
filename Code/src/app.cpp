#include "app.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

#include <cstring>
#include <string>

#include "battery.h"
#include "hw/buttons.h"
#include "hw/frontlight.h"
#include "hw/power.h"
#include "hw/storage.h"
#include "ui/library.h"
#include "ui/light_screen.h"
#include "ui/manga.h"
#include "ui/menu.h"
#include "ui/reader.h"
#include "ui/screen.h"

enum class State : uint8_t {
    Stopped,  // something the reader has to fix first, such as no SD card
    Library,
    Reading,
    Menu,
    Manga,  // reading, or its menu
    Light,  // over the library or a page
    Error,  // a message about one book; any button goes back to the library
};
static State state = State::Stopped;
static State beforeLight = State::Library;  // where closing the light screen goes back to

static constexpr uint32_t kIdleSleepMs = 10 * 60 * 1000;
static constexpr uint32_t kBatteryCheckMs = 60 * 1000;
static constexpr uint8_t kLowBatteryPct = 5;

static uint32_t lastButtonAt = 0;
static uint32_t batteryCheckedAt = 0;

// These keep their value in deep sleep, and go back to this after RST or a power cut.
RTC_DATA_ATTR static char sleepingBook[768] = "";  // the open book's file name, at most 255 characters
RTC_DATA_ATTR static bool askedForCharge = false;  // "Charge me" is already on the screen

static void showLibrary() {
    state = State::Library;
    library_draw();
}

static void showBookError(const std::string& err) {
    state = State::Error;
    screen_message(library_selected(), err + "\n\nPress any button to go back.");
}

static void openLight() {
    beforeLight = state;
    state = State::Light;
    light_screen_open();
}

// Opens the book under the library's cursor.
static void openBook() {
    std::string err;
    if (manga_is(library_selected())) {
        if (manga_open(library_selected(), err)) {
            state = State::Manga;
        } else {
            showBookError(err);
        }
    } else if (reader_open(library_selected(), err)) {
        state = State::Reading;
    } else {
        showBookError(err);
    }
}

static bool batteryIsLow() {
    // A screen refresh or the SD card can pull the voltage down for a moment, so look twice.
    for (int i = 0; i < 2; i++) {
        if (i > 0) delay(200);
        const int mv = battery_mv();
        if (mv == 0 || battery_pct(mv) >= kLowBatteryPct) return false;
    }
    return true;
}

// Deep sleep. A button starts the program again, and app_begin() opens the same book.
[[noreturn]] static void goToSleep(bool lowBattery) {
    std::string title = "E-reader";
    if (state == State::Light) {
        light_screen_save();
        state = beforeLight;
    }
    if (state == State::Reading || state == State::Menu || state == State::Manga) {
        const std::string& file = library_selected();
        if (file.size() < sizeof sleepingBook) strcpy(sleepingBook, file.c_str());
        if (state == State::Manga) {
            manga_retry_save();
            title.clear();
        } else {
            reader_retry_save();
            title = reader_book().book().title;
        }
        if (title.empty()) title = library_title(file);
    }
    if (lowBattery) {
        screen_sleep("Charge me", "The battery is almost empty. Charge it, then press any button.");
    } else {
        screen_sleep(title, "Sleeping. Press any button to wake up.");
    }
    askedForCharge = lowBattery;
    light_off();
    power_sleep();
}

void app_begin() {
    power_begin();
    light_begin();
    buttons_begin();
    // Still empty: don't spend what's left on drawing the same message again.
    if (askedForCharge && batteryIsLow()) power_sleep();
    askedForCharge = false;
    screen_begin();
    if (batteryIsLow()) goToSleep(true);
    if (!storage_begin()) {
        screen_message("No SD card",
                       "Can't read the SD card. Check that it's in, that it's FAT32, and the wiring. "
                       "Then press RST.");
        return;
    }
    light_screen_restore();
    std::string err;
    if (!screen_load_fonts(kDefaultFontSize, err)) {
        screen_message("Fonts missing", err);
        return;
    }
    // A chapter is thousands of small strings. Without this they fill the chip's own memory, which
    // the rest of the program needs, before they go to the 8 MB PSRAM.
    heap_caps_malloc_extmem_enable(16);
    library_begin();
    Serial.println("keys: N = next, P = previous, M = menu, hold M = light or back");

    const std::string book = sleepingBook;
    sleepingBook[0] = '\0';
    if (!book.empty() && library_select(book)) {
        openBook();
    } else {
        showLibrary();
    }
}

void app_tick() {
    const Btn button = buttons_poll();
    if (button == Btn::None) {
        if (millis() - batteryCheckedAt >= kBatteryCheckMs) {
            batteryCheckedAt = millis();
            if (batteryIsLow()) goToSleep(true);
        }
        // The PC's keys can't wake it, and there may be no buttons yet.
        if (!buttons_from_pc() && millis() - lastButtonAt >= kIdleSleepMs) goToSleep(false);
        return;
    }
    lastButtonAt = millis();
    static const char* const kNames[] = {"", "NEXT", "PREV", "MENU", "MENU (long)"};
    Serial.println(kNames[size_t(button)]);

    std::string err;
    switch (state) {
        case State::Stopped:
            break;
        case State::Library:
            if (button == Btn::MenuLong) {
                openLight();
            } else if (library_button(button)) {
                openBook();
            }
            break;
        case State::Reading:
            if (button == Btn::Menu) {
                state = State::Menu;
                menu_open();
            } else if (button == Btn::MenuLong) {
                openLight();
            } else if (!reader_button(button, err)) {
                showBookError(err);
            }
            break;
        case State::Menu:
            switch (menu_button(button, err)) {
                case MenuResult::Stay:
                    break;
                case MenuResult::Read:
                    state = State::Reading;
                    reader_draw();
                    break;
                case MenuResult::Library:
                    reader_close();
                    showLibrary();
                    break;
                case MenuResult::Failed:
                    showBookError(err);
                    break;
            }
            break;
        case State::Manga:
            switch (manga_button(button, err)) {
                case MangaResult::Stay:
                    break;
                case MangaResult::Light:
                    openLight();
                    break;
                case MangaResult::Library:
                    showLibrary();
                    break;
                case MangaResult::Failed:
                    showBookError(err);
                    break;
            }
            break;
        case State::Light:
            if (light_screen_button(button)) break;
            state = beforeLight;
            if (state == State::Reading) {
                reader_draw();
            } else if (state == State::Manga) {
                if (!manga_draw(err)) showBookError(err);
            } else {
                library_draw();
            }
            break;
        case State::Error:
            showLibrary();
            break;
    }
}
