// Unit tests of font_metrics.hpp: UTF-8 decoding, file that draws a character.
#include <sle/font_metrics.hpp>
#include <sle/painter_imgui.hpp>

#include <doctest/doctest.h>

#include <filesystem>
#include <string>

using namespace sle;

namespace {

// U+FFFD repeated `n` times, followed by `tail`.
std::u32string bad(int n, const std::u32string& tail = {})
{
    return std::u32string(static_cast<std::size_t>(n), char32_t(0xFFFD)) + tail;
}

}   // namespace

TEST_SUITE("font_metrics")
{
    // ----------------------------------------------------------------------
    TEST_CASE("utf8_decode: valid sequences of 1 to 4 bytes")
    {
        CHECK_EQ(utf8_decode("a\xC3\xA9\xE2\x82\xAC\xF0\x9F\x8E\xB5"), std::u32string(U"aé€\U0001F3B5"));
        CHECK_EQ(utf8_decode("\xF4\x8F\xBF\xBF"), std::u32string(U"\U0010FFFF"));
        CHECK(utf8_decode("").empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("utf8_decode: invalid sequences give U+FFFD and decoding goes on")
    {
        // Lone continuation byte, invalid lead byte ("z" is not a hexadecimal digit).
        CHECK_EQ(utf8_decode("\x80z"), bad(1, U"z"));
        CHECK_EQ(utf8_decode("\xFFz"), bad(1, U"z"));
        // Truncated sequence at the end of the text.
        CHECK_EQ(utf8_decode("z\xE2\x82"), U"z" + bad(2));
        // Bad continuation byte: the next character is not swallowed.
        CHECK_EQ(utf8_decode("\xC3z"), bad(1, U"z"));
        CHECK_EQ(utf8_decode("\xE2\x82z"), bad(2, U"z"));
        // Overlong forms.
        CHECK_EQ(utf8_decode("\xC0\xAF"), bad(2));
        CHECK_EQ(utf8_decode("\xE0\x80\xAF"), bad(3));
        CHECK_EQ(utf8_decode("\xF0\x80\x80\xAF"), bad(4));
        // Surrogate, beyond U+10FFFF.
        CHECK_EQ(utf8_decode("\xED\xA0\x80"), bad(3));
        CHECK_EQ(utf8_decode("\xF4\x90\x80\x80"), bad(4));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("FontFamily::glyph_source: the face, otherwise the first fallback that has the character")
    {
        // Face of ImGui, without "…", and Inter as fallback, which has it.
        const auto face = imgui_default_font();
        REQUIRE(face);
        const auto inter = FontFile::load(std::filesystem::path(SIMPLE_LAYOUT_FONT_DIR) / "Inter-Regular.ttf");
        FontFamily family;
        family.faces[FontFamily::face_index(FontWeight::Regular, FontStyle::Normal)] = face;
        family.fallbacks.push_back(inter);
        REQUIRE_FALSE(face->has_glyph(U'…'));
        REQUIRE(inter->has_glyph(U'…'));

        CHECK_EQ(&family.glyph_source(*face, U'A'), face.get());
        CHECK_EQ(&family.glyph_source(*face, U'…'), inter.get());

        // In none of them: the face, for its missing glyph.
        CHECK_EQ(&family.glyph_source(*face, U'\U0001F600'), face.get());
    }
}
