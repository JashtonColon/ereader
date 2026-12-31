#include <unity.h>
#include <vector>
#include "button_logic.h"

enum : int { kNext = 1, kPrev = 2, kMenu = 4 };

static ButtonLogic logic;
static uint32_t now;
static std::vector<Btn> got;

// Polls every 5 ms for `ms`, with the given buttons down.
static void hold(int keys, uint32_t ms) {
    for (const uint32_t end = now + ms; now != end; now += 5) {
        const Btn b = logic.update(keys & kNext, keys & kPrev, keys & kMenu, now);
        if (b != Btn::None) got.push_back(b);
    }
}

static void expect(const std::vector<Btn>& want) {
    TEST_ASSERT_EQUAL(want.size(), got.size());
    for (size_t i = 0; i < want.size(); i++) TEST_ASSERT_EQUAL(int(want[i]), int(got[i]));
}

void setUp() {
    logic = ButtonLogic();
    now = 0;
    got.clear();
}
void tearDown() {}

void test_nothing_pressed() { hold(0, 5000); expect({}); }

void test_next_fires_once_while_held() {
    hold(kNext, 25);
    expect({});
    hold(kNext, 3000);
    expect({Btn::Next});
    hold(0, 500);
    expect({Btn::Next});
}

void test_prev() { hold(kPrev, 100); hold(0, 100); expect({Btn::Prev}); }

void test_bouncing_is_one_press() {
    for (int i = 0; i < 4; i++) { hold(kNext, 5); hold(0, 5); }
    hold(kNext, 100);
    for (int i = 0; i < 4; i++) { hold(0, 5); hold(kNext, 5); }
    hold(0, 100);
    expect({Btn::Next});
}

void test_short_noise_is_ignored() { hold(kNext | kMenu, 20); hold(0, 100); expect({}); }

void test_menu_fires_on_release() {
    hold(kMenu, 500);
    expect({});
    hold(0, 100);
    expect({Btn::Menu});
}

void test_menu_long_fires_once_on_release() {
    hold(kMenu, 5000);
    expect({});
    hold(0, 500);
    expect({Btn::MenuLong});
}

void test_long_press_limit() {
    hold(kMenu, 995); hold(0, 100);
    hold(kMenu, 1000); hold(0, 100);
    expect({Btn::Menu, Btn::MenuLong});
}

void test_two_at_once_both_count() { hold(kNext | kPrev, 100); hold(0, 100); expect({Btn::Next, Btn::Prev}); }

void test_clock_wraparound() {
    now = uint32_t(0) - 500;
    hold(kMenu, 1200);
    hold(0, 100);
    hold(kNext, 100);
    expect({Btn::MenuLong, Btn::Next});
}

// The screen refresh stops the polling for a while. A button that is down afterwards still counts.
void test_gap_in_polling() {
    hold(0, 100);
    now += 1500;
    hold(kNext, 100);
    expect({Btn::Next});
}

// Every button wakes the reader, and can still be down when the program starts.
void test_button_down_at_start_is_ignored() {
    logic.begin(true, true, true);
    hold(kNext | kPrev | kMenu, 1500);
    hold(0, 100);
    expect({});
    hold(kNext, 100); hold(0, 100);
    hold(kPrev, 100); hold(0, 100);
    hold(kMenu, 100); hold(0, 100);
    expect({Btn::Next, Btn::Prev, Btn::Menu});
}

static KeyLogic keys;
static uint32_t screenMs;  // how long each press keeps the program busy

// Holds a key on the PC for `ms`: it's typed once, again after 500 ms, and then every 33 ms. Then
// nothing for `after`.
static void type(char c, uint32_t ms, uint32_t after = 1000) {
    std::vector<char> typed;
    const uint32_t start = now, end = start + ms + after;
    uint32_t nextKey = start;
    while (int32_t(end - now) > 0) {
        while (int32_t(now - nextKey) >= 0 && nextKey - start <= ms) {
            typed.push_back(c);
            nextKey += nextKey == start ? 500 : 33;
        }
        const Btn b = keys.update(typed.data(), typed.size(), now);
        typed.clear();
        if (b != Btn::None) {
            got.push_back(b);
            now += screenMs;
        }
        now += 5;
    }
}

static void start_keys(uint32_t refresh) {
    keys = KeyLogic();
    screenMs = refresh;
    now = 1000;
    keys.update(nullptr, 0, now);
}

void test_key_taps() {
    start_keys(621);
    type('n', 50); type('N', 50); type('p', 50); type('m', 50, 1500); type('m', 50, 1500); type('l', 50);
    expect({Btn::Next, Btn::Next, Btn::Prev, Btn::Menu, Btn::Menu, Btn::MenuLong});
}

void test_held_key_is_one_press() {
    for (uint32_t refresh : {621u, 1767u}) {
        for (char c : {'n', 'm', 'l'}) {
            start_keys(refresh);
            got.clear();
            type(c, 20000);
            expect({c == 'n' ? Btn::Next : Btn::MenuLong});
        }
    }
}

void test_keys_during_refresh_are_dropped() {
    start_keys(0);
    now += 1767;
    TEST_ASSERT_EQUAL(int(Btn::None), int(keys.update("nmnmm", 5, now)));
    type('x', 0);
    expect({});
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_nothing_pressed);
    RUN_TEST(test_next_fires_once_while_held);
    RUN_TEST(test_prev);
    RUN_TEST(test_bouncing_is_one_press);
    RUN_TEST(test_short_noise_is_ignored);
    RUN_TEST(test_menu_fires_on_release);
    RUN_TEST(test_menu_long_fires_once_on_release);
    RUN_TEST(test_long_press_limit);
    RUN_TEST(test_two_at_once_both_count);
    RUN_TEST(test_clock_wraparound);
    RUN_TEST(test_gap_in_polling);
    RUN_TEST(test_button_down_at_start_is_ignored);
    RUN_TEST(test_key_taps);
    RUN_TEST(test_held_key_is_one_press);
    RUN_TEST(test_keys_during_refresh_are_dropped);
    return UNITY_END();
}
