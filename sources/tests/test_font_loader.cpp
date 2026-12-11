// Unit tests of internal/font_loader.hpp: same metrics as FontMetrics, vertically snapped glyphs, contrast
// variants of ImGuiFonts.
#include <sle/font_metrics.hpp>
#include <sle/internal/assets.hpp>
#include <sle/internal/font_loader.hpp>
#include <sle/painter_imgui.hpp>

#include <doctest/doctest.h>

#include <cfloat>
#include <cmath>
#include <filesystem>
#include <memory>
#include <vector>

using namespace sle;

namespace {

// --------------------------------------------------------------------------
// ImGui context without a window, whose textures are never uploaded.
// --------------------------------------------------------------------------
struct Context
{
    Context()
    {
        ImGui::CreateContext();
        ImGui::GetIO().IniFilename = nullptr;
        ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    }
    ~Context()
    {
        ImGui::GetIO().BackendFlags &= ~ImGuiBackendFlags_RendererHasTextures;
        ImGui::DestroyContext();
    }
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;
};

// --------------------------------------------------------------------------
std::shared_ptr<const FontFile> inter()
{
    return FontFile::load(std::filesystem::path(SIMPLE_LAYOUT_FONT_DIR) / "Inter-Regular.ttf");
}

// --------------------------------------------------------------------------
// Sum of the coverages of a glyph in the atlas.
// --------------------------------------------------------------------------
double ink(ImFont& font, float size, ImWchar c)
{
    const ImFontGlyph& glyph = *font.GetFontBaked(size)->FindGlyph(c);
    ImTextureData& texture = *font.OwnerAtlas->TexData;
    const int x0 = int(std::lround(glyph.U0 * float(texture.Width))), x1 = int(std::lround(glyph.U1 * float(texture.Width)));
    const int y0 = int(std::lround(glyph.V0 * float(texture.Height))), y1 = int(std::lround(glyph.V1 * float(texture.Height)));
    double sum = 0;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            sum += static_cast<const unsigned char*>(texture.GetPixelsAt(x, y))[texture.BytesPerPixel - 1];
        }
    }
    return sum;
}

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("glyph_oversampling: fine at text sizes, none at display sizes")
{
    CHECK_EQ(glyph_oversampling(14), 4);
    CHECK_EQ(glyph_oversampling(24), 4);
    CHECK_EQ(glyph_oversampling(36), 2);
    CHECK_EQ(glyph_oversampling(72), 1);
}

// --------------------------------------------------------------------------
TEST_CASE("glyph_coverage: kept for dark text, reinforced for light text, bounds unchanged")
{
    CHECK_EQ(glyph_coverage(0, GlyphContrast::None), 0);
    CHECK_EQ(glyph_coverage(0.5f, GlyphContrast::None), 128);
    CHECK_EQ(glyph_coverage(1, GlyphContrast::None), 255);

    // 0.5 × 2 / 1.5 = 2/3.
    CHECK_EQ(glyph_coverage(0, GlyphContrast::Strong), 0);
    CHECK_EQ(glyph_coverage(0.5f, GlyphContrast::Strong), 170);
    CHECK_EQ(glyph_coverage(1, GlyphContrast::Strong), 255);
}

// --------------------------------------------------------------------------
TEST_CASE("filter_glyph: mean of the last columns, image wider by oversampling - 1")
{
    // Two rows of three columns, the second row after a padding byte.
    const std::vector<unsigned char> bitmap{255, 0, 255, 99, 255, 255, 255, 99};
    const std::vector<unsigned char> pixels = filter_glyph(bitmap.data(), 4, 3, 2, 2, GlyphContrast::None);
    REQUIRE_EQ(pixels.size(), 8);   // (3 + 2 - 1) × 2

    // First row: 255, (255 + 0) / 2, (0 + 255) / 2, 255 / 2.
    CHECK_EQ(pixels[0], 128);
    CHECK_EQ(pixels[1], 128);
    CHECK_EQ(pixels[2], 128);
    CHECK_EQ(pixels[3], 128);

    // Second row: full, then half at both ends.
    CHECK_EQ(pixels[4], 128);
    CHECK_EQ(pixels[5], 255);
    CHECK_EQ(pixels[6], 255);
    CHECK_EQ(pixels[7], 128);

    // Without oversampling: the bitmap as it is.
    const std::vector<unsigned char> same = filter_glyph(bitmap.data(), 4, 3, 2, 1, GlyphContrast::None);
    CHECK_EQ(same, std::vector<unsigned char>{255, 0, 255, 255, 255, 255});
}

// --------------------------------------------------------------------------
TEST_CASE("freetype_font_loader: same metrics as FontMetrics")
{
    const Context context;
    Assets theme;
    (void)theme.load_font(inter(), {.family = "ui"});
    const FontMetrics metrics{theme.fonts};
    const ImGuiFonts fonts({{.family = "ui", .file = inter(), .fallbacks = {}}});

    for (const float size : {10.0f, 13.0f, 14.0f, 15.0f, 22.0f, 40.0f, 64.0f}) {
        CAPTURE(size);
        const Font font = metrics.font("ui", size);
        for (const bool dark : {false, true}) {
            ImFont& f = fonts.get("ui", FontWeight::Regular, FontStyle::Normal, dark);
            CHECK_EQ(f.GetFontBaked(size)->Ascent, metrics.ascent(font));
            for (const char* text : {"Autumn Leaves", "All the Things You Are", "CAFÉ CRÈME", "132 BPM"}) {
                CAPTURE(text);
                CHECK_EQ(std::ceil(f.CalcTextSizeA(size, FLT_MAX, 0.0f, text).x), metrics.width(font, text));
            }
        }
    }
}

// --------------------------------------------------------------------------
TEST_CASE("freetype_font_loader: glyphs on whole rows, baseline included")
{
    const Context context;
    const ImGuiFonts fonts({{.family = "ui", .file = inter(), .fallbacks = {}}});
    ImFontBaked& baked = *fonts.get("ui").GetFontBaked(14.0f);

    const ImFontGlyph& h = *baked.FindGlyph('H');
    REQUIRE(h.Visible);
    CHECK_EQ(h.Y0, std::floor(h.Y0));
    CHECK_EQ(h.Y1, baked.Ascent);   // sits on the baseline
    CHECK_FALSE(baked.FindGlyph(' ')->Visible);
    CHECK_GT(baked.FindGlyph(' ')->AdvanceX, 0);
}

// --------------------------------------------------------------------------
TEST_CASE("freetype_font_loader: native hinting, as DirectWrite (x-height of Inter at 16 px)")
{
    const Context context;
    const ImGuiFonts fonts({{.family = "ui", .file = inter(), .fallbacks = {}}});
    const ImFontGlyph& x = *fonts.get("ui").GetFontBaked(16.0f)->FindGlyph('x');
    CHECK_EQ(x.Y1 - x.Y0, 8.0f);   // 7 with light hinting
}

// --------------------------------------------------------------------------
TEST_CASE("ImGuiFonts: light text is reinforced, dark text is not")
{
    const Context context;
    const ImGuiFonts fonts({{.family = "ui", .file = inter(), .fallbacks = {}}});
    CHECK_EQ(&fonts.get("ui"), &fonts.get("ui", FontWeight::Regular, FontStyle::Normal, false));
    CHECK_NE(&fonts.get("ui", FontWeight::Regular, FontStyle::Normal, false),
             &fonts.get("ui", FontWeight::Regular, FontStyle::Normal, true));
    CHECK_EQ(&fonts.get("unknown", FontWeight::Regular, FontStyle::Normal, true),
             &fonts.get("ui", FontWeight::Regular, FontStyle::Normal, true));
    CHECK_GT(ink(fonts.get("ui", FontWeight::Regular, FontStyle::Normal, false), 14.0f, 'a'),
             1.1 * ink(fonts.get("ui", FontWeight::Regular, FontStyle::Normal, true), 14.0f, 'a'));
}
