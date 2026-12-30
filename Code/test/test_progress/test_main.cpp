#include <unity.h>
#include <cstdint>
#include <string>
#include "progress.h"

static const Progress kSample{3, {17, 402}, 1};

void setUp() {}
void tearDown() {}

static void check_roundtrip(const Progress& p) {
    Progress q{};
    TEST_ASSERT_TRUE(progress_parse(progress_serialize(p), q));
    TEST_ASSERT_EQUAL_UINT32(p.chapter, q.chapter);
    TEST_ASSERT_EQUAL_UINT32(p.pos.block, q.pos.block);
    TEST_ASSERT_EQUAL_UINT32(p.pos.byte, q.pos.byte);
    TEST_ASSERT_EQUAL_UINT32(p.fontSize, q.fontSize);
}

static bool parses(const std::string& s) {
    Progress q;
    return progress_parse(s, q);
}

void test_roundtrip() { check_roundtrip(kSample); }

void test_roundtrip_smallest_and_largest() {
    check_roundtrip({0, {0, 0}, 0});
    check_roundtrip({UINT16_MAX, {UINT32_MAX, UINT32_MAX}, UINT8_MAX});
}

// Changing this line would make every saved position unreadable. The checksum is from Python's
// zlib.crc32(b"v1 3 17 402 1 ").
void test_exact_format() {
    TEST_ASSERT_EQUAL_STRING("v1 3 17 402 1 27745b4f\n", progress_serialize(kSample).c_str());
}

void test_empty_rejected() { TEST_ASSERT_FALSE(parses("")); }

// A power cut can stop the write after any byte.
void test_truncated_rejected() {
    const std::string s = progress_serialize(kSample);
    for (size_t n = 0; n < s.size(); n++) {
        const std::string cut = s.substr(0, n);
        TEST_ASSERT_FALSE_MESSAGE(parses(cut), cut.c_str());
    }
}

void test_bitflip_rejected() {
    const std::string s = progress_serialize(kSample);
    for (size_t i = 0; i < s.size(); i++) {
        for (int bit = 0; bit < 8; bit++) {
            std::string bad = s;
            bad[i] = char(bad[i] ^ (1 << bit));
            TEST_ASSERT_FALSE_MESSAGE(parses(bad), bad.c_str());
        }
    }
}

void test_extra_text_rejected() {
    const std::string s = progress_serialize(kSample);
    TEST_ASSERT_FALSE(parses(s + "x"));
    TEST_ASSERT_FALSE(parses(s + s));
    TEST_ASSERT_FALSE(parses(" " + s));
}

// These have correct checksums, but the chapter (65536) or font size (256) doesn't fit.
void test_out_of_range_rejected() {
    TEST_ASSERT_FALSE(parses("v1 65536 17 402 1 e6468060\n"));
    TEST_ASSERT_FALSE(parses("v1 3 17 402 256 70ab91f5\n"));
}

void test_failed_parse_leaves_out_alone() {
    Progress q{9, {8, 7}, 6};
    TEST_ASSERT_FALSE(progress_parse("v1 3 17 402 1 00000000\n", q));
    TEST_ASSERT_EQUAL_UINT32(9, q.chapter);
    TEST_ASSERT_EQUAL_UINT32(8, q.pos.block);
    TEST_ASSERT_EQUAL_UINT32(7, q.pos.byte);
    TEST_ASSERT_EQUAL_UINT32(6, q.fontSize);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_roundtrip);
    RUN_TEST(test_roundtrip_smallest_and_largest);
    RUN_TEST(test_exact_format);
    RUN_TEST(test_empty_rejected);
    RUN_TEST(test_truncated_rejected);
    RUN_TEST(test_bitflip_rejected);
    RUN_TEST(test_extra_text_rejected);
    RUN_TEST(test_out_of_range_rejected);
    RUN_TEST(test_failed_parse_leaves_out_alone);
    return UNITY_END();
}
