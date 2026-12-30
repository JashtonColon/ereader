#include "app.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

#include <string>

#include "hw/buttons.h"
#include "hw/frontlight.h"
#include "hw/storage.h"
#include "ui/library.h"
#include "ui/light_screen.h"
#include "ui/menu.h"
#include "ui/reader.h"
#include "ui/screen.h"

enum class State : uint8_t {
    Stopped,  // something the reader has to fix first, such as no SD card
    Library,
    Reading,
    Menu,
    Light,  // over the library or a page
    Error,  // a message about one book; any button goes back to the library
};
static State state = State::Stopped;
static State beforeLight = State::Library;  // where closing the light screen goes back to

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

void app_begin() {
    light_begin();
    buttons_begin();
    screen_begin();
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
    showLibrary();
}

void app_tick() {
    const Btn button = buttons_poll();
    if (button == Btn::None) return;
    static const char* const kNames[] = {"", "NEXT", "PREV", "MENU", "MENU (long)"};
    Serial.println(kNames[size_t(button)]);

    std::string err;
    switch (state) {
        case State::Stopped:
            break;
        case State::Library:
            if (button == Btn::MenuLong) {
                openLight();
                break;
            }
            if (!library_button(button)) break;
            if (reader_open(library_selected(), err)) {
                state = State::Reading;
            } else {
                showBookError(err);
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
        case State::Light:
            if (light_screen_button(button)) break;
            state = beforeLight;
            if (state == State::Reading) {
                reader_draw();
            } else {
                library_draw();
            }
            break;
        case State::Error:
            showLibrary();
            break;
    }
}
