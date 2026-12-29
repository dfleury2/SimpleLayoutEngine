#include <sle/font_metrics.hpp>
#include <sle/internal/path_text.hpp>
#include <sle/internal/utf8.hpp>
#include <sle/theme.hpp>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include <stb_truetype.h>

#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace sle {

namespace {

// Size of the header of a font collection, enough to read the offset of its first font.
constexpr std::size_t kCollectionHeaderSize = 16;

// Size of the header of a font (offset table), then of each entry of its table directory.
constexpr std::size_t kFontHeaderSize = 12;
constexpr std::size_t kTableEntrySize = 16;

// Units per em when the font does not give them.
constexpr int kDefaultUnitsPerEm = 1000;

// Height of the lowercase letters of a font without `x`, in em.
constexpr float kDefaultXHeight = 0.5f;

// Character that replaces an invalid UTF-8 sequence.
constexpr char32_t kReplacementCharacter = U'\uFFFD';

// Last code point of Unicode, and the surrogates, which UTF-8 does not encode.
constexpr char32_t kMaxCodePoint = 0x10FFFF;
constexpr char32_t kFirstSurrogate = 0xD800;
constexpr char32_t kLastSurrogate = 0xDFFF;

}   // namespace

// --------------------------------------------------------------------------
// Glyph index and advance of the ASCII characters, read once at loading: the text of the layouts is
// mostly ASCII, and stbtt_FindGlyphIndex searches the cmap on each call. Read-only after the
// constructor, so a FontFile shared between threads needs no lock.
// --------------------------------------------------------------------------
struct FontFile::Impl
{
    static constexpr char32_t cached = 128;

    stbtt_fontinfo info{};
    int ascent = 0, descent = 0, line_gap = 0;
    int units_per_em = kDefaultUnitsPerEm;
    float x_height = 0;
    std::array<int, cached> glyphs{};       // 0: missing
    std::array<float, cached> advances{};   // advance of the glyph, that of glyph 0 if missing
};

// --------------------------------------------------------------------------
FontFile::FontFile(std::vector<unsigned char> bytes, std::string name)
    : bytes_(std::move(bytes)), name_(std::move(name)), impl_(std::make_unique<Impl>())
{
    // stb_truetype does not check the bounds: a header and a table directory that fit in the bytes first. The
    // header of a collection gives the offset of its first font.
    const auto read_u16 = [&](const std::size_t at) { return std::size_t(bytes_[at]) << 8 | bytes_[at + 1]; };
    const int offset = bytes_.size() >= kCollectionHeaderSize ? stbtt_GetFontOffsetForIndex(bytes_.data(), 0) : -1;
    const auto start = std::size_t(std::max(offset, 0));
    const bool has_header = offset >= 0 && bytes_.size() >= start + kFontHeaderSize;
    const bool has_tables = has_header && bytes_.size() >= start + kFontHeaderSize + kTableEntrySize * read_u16(start + 4);
    if (!has_tables || stbtt_InitFont(&impl_->info, bytes_.data(), offset) == 0) {
        throw std::runtime_error(fmt::format("unreadable font: {}", name_));
    }

    // Vertical metrics, and units per em from the scale of an em of one pixel.
    stbtt_GetFontVMetrics(&impl_->info, &impl_->ascent, &impl_->descent, &impl_->line_gap);
    const float scale_em = stbtt_ScaleForMappingEmToPixels(&impl_->info, 1.0f);
    impl_->units_per_em = scale_em > 0 ? int(std::lround(1.0f / scale_em)) : kDefaultUnitsPerEm;

    // Height of the lowercase letters: top of the box of `x`.
    int left = 0;
    int bottom = 0;
    int right = 0;
    int top = 0;
    const bool has_box = stbtt_GetCodepointBox(&impl_->info, 'x', &left, &bottom, &right, &top) != 0;
    impl_->x_height = has_box && top > 0 ? float(top) : float(impl_->units_per_em) * kDefaultXHeight;

    // Glyphs and advances of the ASCII characters.
    for (char32_t character = 0; character < Impl::cached; ++character) {
        const int glyph = stbtt_FindGlyphIndex(&impl_->info, int(character));
        int advance = 0;
        int left_side_bearing = 0;
        stbtt_GetGlyphHMetrics(&impl_->info, glyph, &advance, &left_side_bearing);
        impl_->glyphs[character] = glyph;
        impl_->advances[character] = static_cast<float>(advance);
    }
}

// --------------------------------------------------------------------------
FontFile::~FontFile() = default;

// --------------------------------------------------------------------------
std::shared_ptr<const FontFile> FontFile::load(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error(fmt::format("font not found: {}", to_utf8(path)));
    }

    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    return from_bytes(std::move(bytes), to_utf8(path.filename()));
}

// --------------------------------------------------------------------------
bool FontFile::has_glyph(const char32_t character) const
{
    if (character < Impl::cached) {
        return impl_->glyphs[character] != 0;
    }

    return stbtt_FindGlyphIndex(&impl_->info, int(character)) != 0;
}

// --------------------------------------------------------------------------
float FontFile::advance_units(const char32_t character) const
{
    if (character < Impl::cached) {
        return impl_->advances[character];
    }

    int advance = 0;
    int left_side_bearing = 0;
    stbtt_GetCodepointHMetrics(&impl_->info, int(character), &advance, &left_side_bearing);

    return static_cast<float>(advance);
}

// --------------------------------------------------------------------------
float FontFile::ascent_units() const
{
    return static_cast<float>(impl_->ascent);
}

// --------------------------------------------------------------------------
float FontFile::descent_units() const
{
    return static_cast<float>(impl_->descent);
}

// --------------------------------------------------------------------------
float FontFile::units_per_em() const
{
    return static_cast<float>(impl_->units_per_em);
}

// --------------------------------------------------------------------------
float FontFile::x_height_units() const
{
    return impl_->x_height;
}

// --------------------------------------------------------------------------
int utf8_sequence_length(const unsigned char lead)
{
    if (lead < 0x80) {
        return 1;   // 0xxxxxxx
    }
    if ((lead >> 5) == 0x6) {
        return 2;   // 110xxxxx
    }
    if ((lead >> 4) == 0xE) {
        return 3;   // 1110xxxx
    }
    if ((lead >> 3) == 0x1E) {
        return 4;   // 11110xxx
    }

    return 0;
}

// --------------------------------------------------------------------------
std::size_t utf8_next(const std::string_view text, const std::size_t index)
{
    if (index >= text.size()) {
        return text.size();
    }

    std::size_t next = index + 1;
    while (next < text.size() && is_utf8_continuation(text[next])) {
        ++next;
    }

    return next;
}

// --------------------------------------------------------------------------
std::size_t utf8_previous(const std::string_view text, const std::size_t index)
{
    if (index == 0) {
        return 0;
    }

    std::size_t previous = index;
    do {
        --previous;
    } while (previous > 0 && is_utf8_continuation(text[previous]));

    return previous;
}

// --------------------------------------------------------------------------
void append_utf8(std::string& text, const char32_t code_point)
{
    // Largest code point of a sequence of 1, 2 and 3 bytes.
    constexpr char32_t kMaxOneByte = 0x7F;
    constexpr char32_t kMaxTwoBytes = 0x7FF;
    constexpr char32_t kMaxThreeBytes = 0xFFFF;

    // Lead byte of a sequence of 2, 3 and 4 bytes; continuation byte, carrying 6 bits of the code point.
    constexpr char32_t kLeadTwoBytes = 0xC0;
    constexpr char32_t kLeadThreeBytes = 0xE0;
    constexpr char32_t kLeadFourBytes = 0xF0;
    constexpr char32_t kContinuation = 0x80;
    constexpr char32_t kContinuationMask = 0x3F;
    constexpr int kContinuationBits = 6;

    // A single byte: ASCII.
    if (code_point <= kMaxOneByte) {
        text += char(code_point);
        return;
    }

    // Number of continuation bytes, and the lead byte with the highest bits.
    int continuations = 3;
    char32_t lead = kLeadFourBytes;
    if (code_point <= kMaxTwoBytes) {
        continuations = 1;
        lead = kLeadTwoBytes;
    }
    else if (code_point <= kMaxThreeBytes) {
        continuations = 2;
        lead = kLeadThreeBytes;
    }
    text += char(lead | (code_point >> (continuations * kContinuationBits)));

    // Continuation bytes, 6 bits each, from the highest.
    for (int index = continuations - 1; index >= 0; --index) {
        text += char(kContinuation | ((code_point >> (index * kContinuationBits)) & kContinuationMask));
    }
}

// --------------------------------------------------------------------------
std::u32string utf8_decode(const std::string_view text)
{
    // Smallest code point of a sequence of each length: a smaller one is an overlong form.
    static constexpr char32_t kMinimum[] = {0, 0, 0x80, 0x800, 0x10000};
    // Bits of the code point in the lead byte of a sequence of each length.
    static constexpr unsigned char kLeadBits[] = {0, 0x7F, 0x1F, 0x0F, 0x07};

    std::u32string decoded;
    for (std::size_t index = 0; index < text.size();) {
        // Sequence started by the lead byte, complete within the text.
        const auto lead = static_cast<unsigned char>(text[index]);
        const int length = utf8_sequence_length(lead);
        bool valid = length != 0 && index + std::size_t(length) <= text.size();

        // Code point: the bits of the lead byte, then 6 bits per continuation byte.
        char32_t code_point = valid ? lead & kLeadBits[length] : 0;
        for (int offset = 1; valid && offset < length; ++offset) {
            const char byte = text[index + std::size_t(offset)];
            if (!is_utf8_continuation(byte)) {
                valid = false;
            }
            code_point = (code_point << 6) | (static_cast<unsigned char>(byte) & 0x3F);
        }

        // Overlong form, beyond Unicode, or surrogate.
        const bool overlong = valid && code_point < kMinimum[length];
        const bool beyond_unicode = code_point > kMaxCodePoint;
        const bool surrogate = code_point >= kFirstSurrogate && code_point <= kLastSurrogate;
        if (overlong || beyond_unicode || surrogate) {
            valid = false;
        }

        // Invalid sequence: one replacement character for its first byte, the decoding goes on with the next one.
        if (!valid) {
            decoded += kReplacementCharacter;
            ++index;
            continue;
        }

        decoded += code_point;
        index += static_cast<std::size_t>(length);
    }

    return decoded;
}

// --------------------------------------------------------------------------
bool is_reserved_font_family(const std::string_view name)
{
    return name == "regular" || name == "bold" || name == "normal" || name == "italic";
}

// --------------------------------------------------------------------------
const FontFile& FontFamily::face(const FontWeight weight, const FontStyle style) const
{
    // The face asked for, otherwise the regular face.
    if (const auto& asked = find(weight, style)) {
        return *asked;
    }
    if (const auto& regular_face = regular()) {
        return *regular_face;
    }

    throw std::runtime_error("font family without a regular face");
}

// --------------------------------------------------------------------------
const FontFile& FontFamily::glyph_source(const FontFile& face, const char32_t character) const
{
    if (face.has_glyph(character)) {
        return face;
    }

    for (const auto& fallback : fallbacks) {
        if (fallback->has_glyph(character)) {
            return *fallback;
        }
    }

    return face;
}

// --------------------------------------------------------------------------
bool FontMetrics::has_family(const std::string& name) const
{
    const auto it = fonts_->find(name);

    return it != fonts_->end() && it->second.regular() != nullptr;
}

// --------------------------------------------------------------------------
bool FontMetrics::has_face(const std::string& family_name, const FontWeight weight, const FontStyle style) const
{
    const auto it = fonts_->find(family_name);

    return it != fonts_->end() && it->second.find(weight, style) != nullptr;
}

// --------------------------------------------------------------------------
const FontFamily& FontMetrics::family(const std::string& name) const
{
    const auto it = fonts_->find(name);
    if (it == fonts_->end()) {
        throw std::runtime_error(fmt::format("unknown font family: {}", name));
    }

    return it->second;
}

// --------------------------------------------------------------------------
Font FontMetrics::font(const std::string& family_name, const float size, const FontWeight weight, const FontStyle style) const
{
    // Face used: the one asked for if the family has it, otherwise the regular face.
    const FontFamily& font_family = family(family_name);
    const bool found = font_family.find(weight, style) != nullptr;
    const FontFile& file = font_family.face(weight, style);

    // Size of the em from the size of the line (ascent − descent).
    const float line_units = file.ascent_units() - file.descent_units();

    return {
        .family = family_name,
        .weight = found ? weight : FontWeight::Regular,
        .style = found ? style : FontStyle::Normal,
        .size = size,
        .em_size = size * file.units_per_em() / line_units,
    };
}

// --------------------------------------------------------------------------
// Width like ImGui::CalcTextSize: advances scaled to the line height, without kerning, rounded up to the
// pixel. A missing character is taken from the first fallback that contains it.
// --------------------------------------------------------------------------
float FontMetrics::width(const Font& font, const std::string_view text) const
{
    const FontFamily& font_family = family(font.family);
    const FontFile& face = font_family.face(font.weight, font.style);
    const std::u32string characters = utf8_decode(text);

    // Spacing between the letters.
    float width = 0;
    if (characters.size() > 1) {
        width += font.letter_spacing * float(characters.size() - 1);
    }

    // Advance of each character, in the file that draws it.
    for (const char32_t character : characters) {
        const FontFile& source = font_family.glyph_source(face, character);
        const float line_units = source.ascent_units() - source.descent_units();
        width += source.advance_units(character) * font.size / line_units;
    }

    return std::ceil(width);
}

// --------------------------------------------------------------------------
float FontMetrics::ascent(const Font& font) const
{
    const FontFile& file = family(font.family).face(font.weight, font.style);
    const float line_units = file.ascent_units() - file.descent_units();

    return std::ceil(file.ascent_units() * font.size / line_units);
}

// --------------------------------------------------------------------------
float FontMetrics::x_height(const Font& font) const
{
    const FontFile& file = family(font.family).face(font.weight, font.style);
    const float line_units = file.ascent_units() - file.descent_units();

    return file.x_height_units() * font.size / line_units;
}

// --------------------------------------------------------------------------
std::string FontMetrics::truncate(const Font& font, const std::string_view text, const float max_width) const
{
    if (width(font, text) <= max_width) {
        return std::string(text);
    }

    return ellipsize(font, text, max_width);
}

// --------------------------------------------------------------------------
std::string FontMetrics::ellipsize(const Font& font, const std::string_view text, const float max_width) const
{
    // Mark: "…", or three dots in a font without it (that of ImGui).
    const FontFamily& font_family = family(font.family);
    const FontFile& face = font_family.face(font.weight, font.style);
    const bool has_ellipsis = font_family.glyph_source(face, U'…').has_glyph(U'…');
    const std::string mark = has_ellipsis ? "…" : "...";
    const float mark_width = width(font, mark);

    // Characters removed from the end until the rest, the spacing before the mark and the mark fit.
    const auto fits = [&](const std::size_t end) {
        return width(font, text.substr(0, end)) + font.letter_spacing + mark_width <= max_width;
    };
    std::size_t end = text.size();
    while (end > 0 && !fits(end)) {
        end = utf8_previous(text, end);
    }

    return std::string(text.substr(0, end)) + mark;
}

}   // namespace sle
