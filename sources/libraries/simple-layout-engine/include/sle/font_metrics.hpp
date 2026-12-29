#pragma once

#include <sle/geometry.hpp>

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace sle {

// --------------------------------------------------------------------------
// TrueType font file loaded once, shared by text measurement and the outputs.
// --------------------------------------------------------------------------
class FontFile
{
  public:
    static std::shared_ptr<const FontFile> load(const std::filesystem::path& path);
    static std::shared_ptr<const FontFile> from_bytes(std::vector<unsigned char> bytes, std::string name)
    {
        return std::shared_ptr<const FontFile>(new FontFile(std::move(bytes), std::move(name)));
    }

    ~FontFile();
    FontFile(const FontFile&) = delete;
    FontFile& operator=(const FontFile&) = delete;

    const std::vector<unsigned char>& bytes() const { return bytes_; }
    const std::string& name() const { return name_; }

    bool has_glyph(char32_t c) const;
    float advance_units(char32_t c) const;   // horizontal advance, in font units
    float ascent_units() const;
    float descent_units() const;   // negative
    float units_per_em() const;
    float x_height_units() const;   // height of the lowercase letters, that of `x`

  private:
    FontFile(std::vector<unsigned char> bytes, std::string name);

    struct Impl;
    std::vector<unsigned char> bytes_;
    std::string name_;
    std::unique_ptr<Impl> impl_;
};

// --------------------------------------------------------------------------
// Face loaded by the host (language § 11.3): its family, its weight and its style, or a fallback font of the family,
// which gives the characters missing from its faces (♭, ♯…).
// --------------------------------------------------------------------------
struct FontFace
{
    std::string family;
    FontWeight weight = FontWeight::Regular;
    FontStyle style = FontStyle::Normal;
    bool fallback = false;
};

// --------------------------------------------------------------------------
// Names that are not family names: the weights and the styles of the shorthand `font`.
// --------------------------------------------------------------------------
bool is_reserved_font_family(std::string_view name);

// --------------------------------------------------------------------------
// Font family: up to four faces (regular, bold, italic, bold italic), then fallbacks for missing characters.
// --------------------------------------------------------------------------
struct FontFamily
{
    static constexpr std::size_t kFaces = 4;

    std::array<std::shared_ptr<const FontFile>, kFaces> faces;   // by face_index()
    std::vector<std::shared_ptr<const FontFile>> fallbacks;

    static constexpr std::size_t face_index(FontWeight weight, FontStyle style)
    {
        return static_cast<std::size_t>(weight) + 2 * static_cast<std::size_t>(style);
    }

    // Face loaded with this weight and this style, or null.
    [[nodiscard]] const std::shared_ptr<const FontFile>& find(FontWeight weight, FontStyle style) const
    {
        return faces[face_index(weight, style)];
    }
    [[nodiscard]] const std::shared_ptr<const FontFile>& regular() const { return find(FontWeight::Regular, FontStyle::Normal); }

    // Face used for this weight and this style: that one, otherwise the regular face.
    // std::runtime_error if the family has no regular face.
    [[nodiscard]] const FontFile& face(FontWeight weight, FontStyle style) const;

    // File that draws the character `c` in the face `face` of the family: the face itself, otherwise the first
    // fallback that has it, otherwise the face again (its missing glyph).
    [[nodiscard]] const FontFile& glyph_source(const FontFile& face, char32_t c) const;
};

// --------------------------------------------------------------------------
using FontFamilies = std::unordered_map<std::string, FontFamily>;

// --------------------------------------------------------------------------
// Tolerance of the width given to FontMetrics::truncate: float rounding must not truncate.
// --------------------------------------------------------------------------
inline constexpr float kTruncateTolerance = 0.01f;

// --------------------------------------------------------------------------
// Text measurement, independent of the output. ImGui size convention: the size of a font is its
// line height (ascent − descent), widths rounded up to the pixel.
// View of font families (FontFamilies), without copy: to be built when needed, valid as long as the families
// exist; a change of the families is seen immediately.
// --------------------------------------------------------------------------
class FontMetrics
{
  public:
    explicit FontMetrics(const FontFamilies& fonts) : fonts_(&fonts) {}

    // A family that has a regular face: one that a layout can name.
    bool has_family(const std::string& name) const;
    // The family has this face, without replacement by the regular face.
    bool has_face(const std::string& family, FontWeight weight, FontStyle style) const;
    // Regular face of the family.
    const FontFile& file(const std::string& family) const { return this->family(family).face(FontWeight::Regular, FontStyle::Normal); }

    // Font of the face used for this weight and this style (the regular face if the family does not have it).
    Font font(const std::string& family, float size, FontWeight weight = FontWeight::Regular, FontStyle style = FontStyle::Normal) const;
    float width(const Font& font, std::string_view text) const;
    float ascent(const Font& font) const;     // from the baseline to the top of the line, rounded up
    float x_height(const Font& font) const;   // height of the lowercase letters
    float line_height(const Font& font) const { return font.size; }

    // Text truncated with "…" ("..." if the font lacks it) to fit in `max_width`.
    std::string truncate(const Font& font, std::string_view text, float max_width) const;

    // Same, for a text followed by another one that does not fit: always ends with "…", alone if nothing else fits.
    std::string ellipsize(const Font& font, std::string_view text, float max_width) const;

  private:
    const FontFamily& family(const std::string& name) const;

    const FontFamilies* fonts_;
};

// --------------------------------------------------------------------------
// UTF-8 decoding (invalid character: U+FFFD).
// --------------------------------------------------------------------------
std::u32string utf8_decode(std::string_view text);

}   // namespace sle
