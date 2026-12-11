// Unit tests of internal/utf8.hpp: continuation bytes, length of a sequence, next and previous character,
// encoding of a code point.
#include <sle/internal/utf8.hpp>

#include <doctest/doctest.h>

#include <string>
#include <string_view>

using namespace sle;

TEST_SUITE("utf8")
{
    // ----------------------------------------------------------------------
    TEST_CASE("is_utf8_continuation: 10xxxxxx bytes only")
    {
        CHECK_FALSE(is_utf8_continuation('a'));
        CHECK_FALSE(is_utf8_continuation('\xC3'));   // lead of é
        CHECK(is_utf8_continuation('\xA9'));         // continuation of é
        CHECK(is_utf8_continuation('\x80'));
        CHECK_FALSE(is_utf8_continuation('\xF0'));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("utf8_sequence_length: 1 to 4 from the lead byte, 0 for another byte")
    {
        CHECK_EQ(utf8_sequence_length('a'), 1);
        CHECK_EQ(utf8_sequence_length(0xC3), 2);
        CHECK_EQ(utf8_sequence_length(0xE2), 3);
        CHECK_EQ(utf8_sequence_length(0xF0), 4);
        CHECK_EQ(utf8_sequence_length(0x80), 0);   // continuation
        CHECK_EQ(utf8_sequence_length(0xF8), 0);   // beyond 4 bytes
    }

    // ----------------------------------------------------------------------
    TEST_CASE("utf8_next and utf8_previous: whole characters, bounded by the text")
    {
        // "a", "é" (2 bytes), "…" (3 bytes), "b".
        const std::string_view text = "a\xC3\xA9\xE2\x80\xA6"
                                      "b";
        CHECK_EQ(utf8_next(text, 0), 1);
        CHECK_EQ(utf8_next(text, 1), 3);
        CHECK_EQ(utf8_next(text, 3), 6);
        CHECK_EQ(utf8_next(text, 6), 7);

        CHECK_EQ(utf8_previous(text, 7), 6);
        CHECK_EQ(utf8_previous(text, 6), 3);
        CHECK_EQ(utf8_previous(text, 3), 1);
        CHECK_EQ(utf8_previous(text, 1), 0);

        // At the ends: nothing beyond.
        CHECK_EQ(utf8_next(text, 7), 7);
        CHECK_EQ(utf8_previous(text, 0), 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("append_utf8: 1 to 4 bytes")
    {
        std::string text;
        append_utf8(text, U'a');
        CHECK_EQ(text, "a");
        append_utf8(text, U'é');
        CHECK_EQ(text, "a\xC3\xA9");
        append_utf8(text, U'€');
        CHECK_EQ(text, "a\xC3\xA9\xE2\x82\xAC");
        append_utf8(text, U'\U0001F600');
        CHECK_EQ(text, "a\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80");
    }
}
