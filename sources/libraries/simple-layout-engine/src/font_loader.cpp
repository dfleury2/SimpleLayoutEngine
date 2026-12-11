#include <sle/internal/font_loader.hpp>

#include <imgui_internal.h>

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_ADVANCES_H
#include FT_OUTLINE_H
#include FT_TRUETYPE_TABLES_H
#include FT_TRUETYPE_TAGS_H

#include <cmath>
#include <cstddef>
#include <memory>
#include <type_traits>
#include <vector>

namespace sle {

namespace {

struct LibraryDeleter
{
    void operator()(FT_Library library) const { FT_Done_FreeType(library); }
};

struct FaceDeleter
{
    void operator()(FT_Face face) const { FT_Done_Face(face); }
};

// --------------------------------------------------------------------------
// Open font, one per ImFontConfig (ImFontConfig::FontLoaderData). Each one has its FreeType library: ImGui
// does not call LoaderInit of a loader chosen per font.
// --------------------------------------------------------------------------
struct Source
{
    std::unique_ptr<std::remove_pointer_t<FT_Library>, LibraryDeleter> library;
    std::unique_ptr<std::remove_pointer_t<FT_Face>, FaceDeleter> face;   // closed before the library
    float scale = 0;                                                     // font units → pixels, for a size of 1
    int ascent = 0;
    int descent = 0;   // negative
    FT_Int32 hinting = FT_LOAD_TARGET_LIGHT;
};

// --------------------------------------------------------------------------
Source& source_of(const ImFontConfig& config)
{
    return *static_cast<Source*>(config.FontLoaderData);
}

// --------------------------------------------------------------------------
// TrueType instructions of the font if it has any: FreeType only follows their vertical effect (v40
// interpreter), like DirectWrite. Otherwise light hinting, vertical too; FT_LOAD_TARGET_NORMAL would then go
// through the auto-hinter, which also distorts horizontally.
// --------------------------------------------------------------------------
FT_Int32 hinting_of(FT_Face face)
{
    FT_ULong length = 0;
    const bool instructed = FT_Load_Sfnt_Table(face, TTAG_fpgm, 0, nullptr, &length) == 0 && length > 0;
    if (instructed) {
        return FT_LOAD_TARGET_NORMAL;
    }

    return FT_LOAD_TARGET_LIGHT;
}

// --------------------------------------------------------------------------
std::unique_ptr<Source> open_source(const ImFontConfig& config)
{
    // FreeType library of the source.
    auto source = std::make_unique<Source>();
    FT_Library library = nullptr;
    if (FT_Init_FreeType(&library) != 0) {
        return nullptr;
    }
    source->library.reset(library);

    // Face read from the bytes of the configuration.
    FT_Face face = nullptr;
    const auto* bytes = static_cast<const FT_Byte*>(config.FontData);
    if (FT_New_Memory_Face(library, bytes, config.FontDataSize, FT_Long(config.FontNo), &face) != 0) {
        return nullptr;
    }
    source->face.reset(face);

    // Ascent and descent of the hhea table, like stb_truetype: FreeType sometimes prefers OS/2 to it for
    // FT_Face::ascender.
    source->ascent = face->ascender;
    source->descent = face->descender;
    if (const auto* header = static_cast<const TT_HoriHeader*>(FT_Get_Sfnt_Table(face, FT_SFNT_HHEA))) {
        source->ascent = header->Ascender;
        source->descent = header->Descender;
    }
    if (!FT_IS_SCALABLE(face) || source->ascent <= source->descent) {
        return nullptr;
    }

    // Scale from font units to pixels for a line of 1, and hinting.
    source->scale = 1.0f / float(source->ascent - source->descent);
    source->hinting = hinting_of(face);

    return source;
}

// --------------------------------------------------------------------------
bool source_init(ImFontAtlas*, ImFontConfig* config)
{
    auto source = open_source(*config);
    if (!source) {
        return false;
    }

    // Merged font: size relative to the first one (same computation as the stb_truetype loader of ImGui).
    const float reference_size = config->DstFont->Sources[0]->SizePixels;
    if (config->MergeMode && config->SizePixels == 0.0f) {
        config->SizePixels = reference_size;
    }
    if (config->MergeMode && config->SizePixels != 0.0f && reference_size != 0.0f) {
        source->scale *= config->SizePixels / reference_size;
    }
    source->scale *= config->ExtraSizeScale;

    // Taken back by source_destroy.
    config->FontLoaderData = source.release();

    return true;
}

// --------------------------------------------------------------------------
void source_destroy(ImFontAtlas*, ImFontConfig* config)
{
    const std::unique_ptr<Source> source(static_cast<Source*>(config->FontLoaderData));
    config->FontLoaderData = nullptr;
}

// --------------------------------------------------------------------------
int glyph_index(ImFontAtlas*, ImFontConfig* config, ImWchar codepoint)
{
    return int(FT_Get_Char_Index(source_of(*config).face.get(), codepoint));
}

// --------------------------------------------------------------------------
bool contains_glyph(ImFontAtlas*, ImFontConfig* config, int index)
{
    return index > 0 && index < source_of(*config).face->num_glyphs;
}

// --------------------------------------------------------------------------
bool baked_init(ImFontAtlas*, ImFontConfig* config, ImFontBaked* baked, void*)
{
    // Metrics of the baked size, given by the first font only.
    if (!config->MergeMode) {
        const Source& source = source_of(*config);
        const float scale = source.scale * baked->Size / config->ExtraSizeScale;
        baked->Ascent = std::ceil(float(source.ascent) * scale);
        baked->Descent = std::floor(float(source.descent) * scale);
    }

    return true;
}

// --------------------------------------------------------------------------
// Image of a glyph: coverage (0 to 255), `oversampling` columns per pixel.
// --------------------------------------------------------------------------
struct GlyphImage
{
    int width = 0;
    int height = 0;
    float left = 0;   // from the glyph origin, in pixels
    float top = 0;    // from the baseline, in pixels (downwards)
    std::vector<unsigned char> pixels;
};

// --------------------------------------------------------------------------
// Draws the outline already loaded (and hinted) in `face.glyph`. The outline is stretched horizontally, then
// filtered over the width of a pixel: the interpolation of the texture gives the coverage at a fractional
// position.
// --------------------------------------------------------------------------
bool render(FT_Face face, const int oversampling, const GlyphContrast contrast, GlyphImage& image)
{
    // Outline stretched horizontally, then drawn.
    const FT_GlyphSlot slot = face->glyph;
    if (slot->format != FT_GLYPH_FORMAT_OUTLINE) {
        return false;
    }
    const FT_Matrix stretch{FT_Fixed(oversampling) * 0x10000, 0, 0, 0x10000};
    FT_Outline_Transform(&slot->outline, &stretch);
    if (FT_Render_Glyph(slot, FT_RENDER_MODE_NORMAL) != 0) {
        return false;
    }

    // A space: an empty image.
    const FT_Bitmap& bitmap = slot->bitmap;
    const int columns = int(bitmap.width);
    if (columns == 0 || bitmap.rows == 0) {
        return true;
    }

    // Filtered image, placed back at the scale of the pixels: the filter widens it by `oversampling - 1` columns.
    image.width = columns + oversampling - 1;
    image.height = int(bitmap.rows);
    image.left = (float(slot->bitmap_left) - float(oversampling - 1) / 2) / float(oversampling);
    image.top = float(-slot->bitmap_top);
    image.pixels = filter_glyph(bitmap.buffer, bitmap.pitch, columns, image.height, oversampling, contrast);

    return true;
}

// --------------------------------------------------------------------------
bool load_glyph(ImFontAtlas* atlas, ImFontConfig* config, ImFontBaked* baked, void*, int index, ImFontGlyph* out_glyph,
                float* out_advance_x)
{
    const Source& source = source_of(*config);
    const FT_Face face = source.face.get();
    const float scale = source.scale * baked->Size;

    // Original advance, in font units: that of FontMetrics, without the rounding of hinting. Only the advance
    // when it is all that is asked for.
    FT_Fixed units = 0;
    if (FT_Get_Advance(face, FT_UInt(index), FT_LOAD_NO_SCALE, &units) != 0) {
        return false;
    }
    const float advance = float(units) * scale;
    if (out_advance_x) {
        *out_advance_x = advance;
        return true;
    }

    // Glyph loaded at the size of the raster, 16.16 scales from font units to 64ths of a pixel, then drawn.
    const float density = config->RasterizerDensity * baked->RasterizerDensity;
    const auto fixed_scale = FT_Long(std::lround(double(scale) * double(density) * 64.0 * 65536.0));
    FT_Size_RequestRec request{FT_SIZE_REQUEST_TYPE_SCALES, fixed_scale, fixed_scale, 0, 0};
    const int oversampling = glyph_oversampling(baked->Size * density);
    GlyphImage image;
    const bool sized = FT_Request_Size(face, &request) == 0;
    const bool loaded = sized && FT_Load_Glyph(face, FT_UInt(index), FT_LOAD_NO_BITMAP | source.hinting) == 0;
    if (!loaded || !render(face, oversampling, GlyphContrast{config->FontLoaderFlags}, image)) {
        return false;
    }

    // A space: its advance only.
    out_glyph->AdvanceX = advance;
    if (image.pixels.empty()) {
        return true;
    }

    // Room in the atlas.
    const ImFontAtlasRectId id = ImFontAtlasPackAddRect(atlas, image.width, image.height);
    if (id == ImFontAtlasRectId_Invalid) {
        return false;
    }
    ImTextureRect* rect = ImFontAtlasPackGetRect(atlas, id);

    // Rectangle of the glyph, in pixels of the line: offset of the configuration rounded at the size of the font,
    // image placed from the origin and the baseline.
    const float reference_size = baked->OwnerFont->Sources[0]->SizePixels;
    const float offset_scale = reference_size != 0.0f ? baked->Size / reference_size : 1.0f;
    const float x = std::floor(config->GlyphOffset.x * offset_scale + 0.5f) + image.left / density;
    const float y = std::floor(config->GlyphOffset.y * offset_scale + 0.5f) + baked->Ascent + image.top / density;
    out_glyph->X0 = x;
    out_glyph->Y0 = y;
    out_glyph->X1 = x + float(image.width) / (float(oversampling) * density);
    out_glyph->Y1 = y + float(image.height) / density;
    out_glyph->Visible = true;
    out_glyph->PackId = id;

    // Pixels copied in the atlas.
    ImFontAtlasBakedSetFontGlyphBitmap(atlas, baked, config, out_glyph, rect, image.pixels.data(), ImTextureFormat_Alpha8, image.width);

    return true;
}

}   // namespace

// --------------------------------------------------------------------------
unsigned char glyph_coverage(const float coverage, const GlyphContrast contrast)
{
    // c (1 + k) / (1 + k c): k = 1 reinforces the coverage of light text, k = 0 keeps it.
    const float k = contrast == GlyphContrast::Strong ? 1.0f : 0.0f;
    const float reinforced = 255.0f * coverage * (1.0f + k) / (1.0f + k * coverage);

    return static_cast<unsigned char>(std::lround(reinforced));
}

// --------------------------------------------------------------------------
std::vector<unsigned char> filter_glyph(const unsigned char* buffer, const int pitch, const int columns, const int rows,
                                        const int oversampling, const GlyphContrast contrast)
{
    const int width = columns + oversampling - 1;
    std::vector<unsigned char> pixels;
    pixels.reserve(std::size_t(width) * std::size_t(rows));

    // Sliding sum of the last `oversampling` columns of each row, zero beyond its ends.
    for (int y = 0; y < rows; ++y) {
        const unsigned char* row = buffer + std::ptrdiff_t(y) * pitch;
        int sum = 0;
        for (int x = 0; x < width; ++x) {
            if (x < columns) {
                sum += row[x];
            }
            if (x >= oversampling) {
                sum -= row[x - oversampling];
            }
            pixels.push_back(glyph_coverage(float(sum) / float(255 * oversampling), contrast));
        }
    }

    return pixels;
}

// --------------------------------------------------------------------------
int glyph_oversampling(const float raster_size)
{
    if (raster_size <= 24.0f) {
        return 4;
    }
    if (raster_size <= 48.0f) {
        return 2;
    }

    return 1;
}

// --------------------------------------------------------------------------
const ImFontLoader& freetype_font_loader()
{
    static const ImFontLoader loader = [] {
        ImFontLoader callbacks;
        callbacks.Name = "SimpleLayout FreeType";
        callbacks.FontSrcInit = source_init;
        callbacks.FontSrcDestroy = source_destroy;
        callbacks.FontSrcGetGlyphIndexFromCodepoint = glyph_index;
        callbacks.FontSrcContainsGlyph = contains_glyph;
        callbacks.FontBakedInit = baked_init;
        callbacks.FontBakedLoadGlyph = load_glyph;
        return callbacks;
    }();

    return loader;
}

}   // namespace sle
