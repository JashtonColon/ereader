#include <unity.h>
#include <string>
#include "light.h"

static constexpr uint32_t kFull = 2047;

void setUp() {}
void tearDown() {}

static LightSettings make(uint8_t brightness, uint8_t warmth) {
    LightSettings s;
    s.brightness = brightness;
    s.warmth = warmth;
    return s;
}

static bool parses(const std::string& text) {
    LightSettings s;
    return light_parse(text, s);
}

void test_zero_brightness_is_off() {
    for (uint8_t w = 0; w <= kLightMax; w++) {
        const LightDuty d = light_duty(make(0, w), kFull);
        TEST_ASSERT_EQUAL_UINT32(0, d.warm);
        TEST_ASSERT_EQUAL_UINT32(0, d.cool);
    }
}

void test_ends_of_warmth_use_one_color() {
    LightDuty d = light_duty(make(10, 0), kFull);
    TEST_ASSERT_EQUAL_UINT32(0, d.warm);
    TEST_ASSERT_EQUAL_UINT32(kFull, d.cool);
    d = light_duty(make(10, 10), kFull);
    TEST_ASSERT_EQUAL_UINT32(kFull, d.warm);
    TEST_ASSERT_EQUAL_UINT32(0, d.cool);
}

void test_every_step_is_visible_and_within_the_limit() {
    for (uint8_t w = 0; w <= kLightMax; w++) {
        uint32_t last = 0;
        for (uint8_t b = 1; b <= kLightMax; b++) {
            const LightDuty d = light_duty(make(b, w), kFull);
            TEST_ASSERT_GREATER_THAN_UINT32(last, d.warm + d.cool);
            TEST_ASSERT_LESS_OR_EQUAL_UINT32(kFull, d.warm + d.cool);
            if (w > 0) TEST_ASSERT_GREATER_THAN_UINT32(0, d.warm);
            if (w < kLightMax) TEST_ASSERT_GREATER_THAN_UINT32(0, d.cool);
            last = d.warm + d.cool;
        }
    }
}

void test_warmth_does_not_change_the_total() {
    for (uint8_t w = 0; w <= kLightMax; w++) {
        const LightDuty d = light_duty(make(4, w), kFull);
        TEST_ASSERT_EQUAL_UINT32(kFull * 16 / 100, d.warm + d.cool);
    }
}

void test_too_large_settings_are_capped() {
    const LightDuty d = light_duty(make(255, 255), kFull);
    TEST_ASSERT_EQUAL_UINT32(kFull, d.warm);
    TEST_ASSERT_EQUAL_UINT32(0, d.cool);
}

void test_settings_roundtrip() {
    TEST_ASSERT_EQUAL_STRING("3 7\n", light_serialize(make(3, 7)).c_str());
    for (uint8_t b = 0; b <= kLightMax; b++) {
        for (uint8_t w = 0; w <= kLightMax; w++) {
            LightSettings s;
            TEST_ASSERT_TRUE(light_parse(light_serialize(make(b, w)), s));
            TEST_ASSERT_EQUAL_UINT8(b, s.brightness);
            TEST_ASSERT_EQUAL_UINT8(w, s.warmth);
        }
    }
}

void test_damaged_settings_rejected() {
    for (const char* text : {"", "\n", "3", "3 7", "10 1", "11 5\n", "3 11\n", "-1 5\n", "03 7\n",
                             "3  7\n", "3 7\n\n", "3 7 1\n", "x 7\n", "100 5\n"}) {
        TEST_ASSERT_FALSE_MESSAGE(parses(text), text);
    }
}

void test_failed_parse_leaves_out_alone() {
    LightSettings s = make(4, 6);
    TEST_ASSERT_FALSE(light_parse("3 99\n", s));
    TEST_ASSERT_EQUAL_UINT8(4, s.brightness);
    TEST_ASSERT_EQUAL_UINT8(6, s.warmth);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_zero_brightness_is_off);
    RUN_TEST(test_ends_of_warmth_use_one_color);
    RUN_TEST(test_every_step_is_visible_and_within_the_limit);
    RUN_TEST(test_warmth_does_not_change_the_total);
    RUN_TEST(test_too_large_settings_are_capped);
    RUN_TEST(test_settings_roundtrip);
    RUN_TEST(test_damaged_settings_rejected);
    RUN_TEST(test_failed_parse_leaves_out_alone);
    return UNITY_END();
}
