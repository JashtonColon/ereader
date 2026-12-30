#include <unity.h>
#include <cstring>
#include <string>
#include "xhtml.h"

// Expands a string literal to the (pointer, length) pair xhtml_to_blocks takes.
#define S(str) (str), strlen(str)

static std::string joined(const Block& block) {
    std::string out;
    for (const Run& run : block.runs) out += run.text;
    return out;
}

void setUp() {}
void tearDown() {}

void test_paragraphs_and_styles() {
    auto b = xhtml_to_blocks(S("<html><body><p>Hi <em>there</em>!</p><h2>Two</h2></body></html>"));
    TEST_ASSERT_EQUAL(2, b.size());
    TEST_ASSERT_EQUAL(BlockKind::Paragraph, b[0].kind);
    TEST_ASSERT_EQUAL(3, b[0].runs.size());
    TEST_ASSERT_EQUAL_STRING("Hi ", b[0].runs[0].text.c_str());
    TEST_ASSERT_EQUAL(Style::Italic, b[0].runs[1].style);
    TEST_ASSERT_EQUAL(BlockKind::Heading, b[1].kind);
}

void test_entities_to_utf8() {
    auto b = xhtml_to_blocks(S("<p>a&amp;b &#8217;&#x2014;&nbsp;</p>"));
    TEST_ASSERT_EQUAL(1, b.size());
    TEST_ASSERT_EQUAL_STRING("a&b \xE2\x80\x99\xE2\x80\x94\xC2\xA0", b[0].runs[0].text.c_str());
}

void test_whitespace_collapsed_and_br() {
    auto b = xhtml_to_blocks(S("<p>a \n\t  b<br/>c</p>"));
    TEST_ASSERT_EQUAL(1, b.size());
    TEST_ASSERT_EQUAL_STRING("a b\nc", joined(b[0]).c_str());
}

void test_ignores_head_script_style_and_unknown_tags() {
    auto b = xhtml_to_blocks(S("<head><title>X</title><style>p{}</style></head>"
                               "<body><div><span>ok</span></div><script>x</script><img src='a'/></body>"));
    TEST_ASSERT_EQUAL(1, b.size());
    TEST_ASSERT_EQUAL_STRING("ok", joined(b[0]).c_str());
}

void test_garbage_does_not_crash() {
    xhtml_to_blocks(S("<p><<<&#99999999;&bogus;</em></p"));  // must return, any result
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_paragraphs_and_styles);
    RUN_TEST(test_entities_to_utf8);
    RUN_TEST(test_whitespace_collapsed_and_br);
    RUN_TEST(test_ignores_head_script_style_and_unknown_tags);
    RUN_TEST(test_garbage_does_not_crash);
    return UNITY_END();
}
