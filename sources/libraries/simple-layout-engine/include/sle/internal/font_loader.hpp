#pragma once

#include <imgui.h>

#include <vector>

namespace sle {

// --------------------------------------------------------------------------
// Reinforcement of the glyph coverage c, c (1 + k) / (1 + k c). ImGui blends colors without correction: light
// text looks too thin, dark text does not. Passed in ImFontConfig::FontLoaderFlags.
// --------------------------------------------------------------------------
enum class GlyphContrast : unsigned int {
    None,    // dark text
    Strong   // light text, k = 1
};

// --------------------------------------------------------------------------
// Coverage `coverage` (0 to 1) of a glyph pixel reinforced by `contrast`, on 0 to 255.
// --------------------------------------------------------------------------
[[nodiscard]] unsigned char glyph_coverage(float coverage, GlyphContrast contrast);

// --------------------------------------------------------------------------
// Pixels of a glyph drawn stretched `oversampling` times horizontally (`columns` × `rows` bytes of coverage,
// `pitch` bytes from a row to the next), filtered over the width of a pixel: each pixel is the mean of the
// last `oversampling` columns, so the image is `columns + oversampling - 1` wide. Coverage reinforced by
// `contrast`.
// --------------------------------------------------------------------------
[[nodiscard]] std::vector<unsigned char> filter_glyph(const unsigned char* buffer, int pitch, int columns, int rows, int oversampling,
                                                      GlyphContrast contrast);

// --------------------------------------------------------------------------
// Horizontal oversampling of glyphs for a given line height, in pixels: sharp fractional positions at small
// sizes, limited atlas at large ones.
// --------------------------------------------------------------------------
int glyph_oversampling(float raster_size);

// --------------------------------------------------------------------------
// FreeType glyph loader for ImFontConfig::FontLoader. Vertical hinting only (horizontal strokes snapped to
// pixels), fractional horizontal positions. Metrics of the stb_truetype loader of ImGui, hence of
// FontMetrics: advances not rounded, ascent rounded up. `imgui_freetype` is not suitable: it rounds advances
// and does not oversample.
// --------------------------------------------------------------------------
const ImFontLoader& freetype_font_loader();

}   // namespace sle
