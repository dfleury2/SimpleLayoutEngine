#include <sle/internal/font_loader.hpp>
#include <sle/internal/image_layout.hpp>
#include <sle/internal/imgui_images.hpp>
#include <sle/internal/utf8.hpp>
#include <sle/painter_imgui.hpp>

#include <imgui_internal.h>   // ShadeVertsLinearUV

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace sle {

namespace {

// Size at which ImGui loads a font; the drawn size is given to each text.
constexpr float kAtlasFontSize = 13.0f;

// Size below which a repeated copy of an image is not drawn, in output pixels.
constexpr float kSmallestCopy = 0.5f;

// --------------------------------------------------------------------------
ImU32 to_imgui(const Color color)
{
    return IM_COL32(color.r, color.g, color.b, color.a);
}

// --------------------------------------------------------------------------
ImVec2 to_imgui(const Vec2 point)
{
    return {point.x, point.y};
}

// --------------------------------------------------------------------------
// Dark text, to be drawn without reinforcement: perceived luminance below a third of white.
// --------------------------------------------------------------------------
bool is_dark(const Color color)
{
    return 0.299f * float(color.r) + 0.587f * float(color.g) + 0.114f * float(color.b) < 85.0f;
}

// --------------------------------------------------------------------------
// Key of a face in ImGuiFonts: family, then the index of the face (a family name has no line feed).
// --------------------------------------------------------------------------
std::string face_key(const std::string& family, const FontWeight weight, const FontStyle style)
{
    return family + '\n' + char('0' + FontFamily::face_index(weight, style));
}

}   // namespace

// --------------------------------------------------------------------------
// ImGui does not give access to the bytes of its font, but an isolated atlas decompresses them.
// --------------------------------------------------------------------------
std::shared_ptr<const FontFile> imgui_default_font()
{
#if !defined(IMGUI_DISABLE_DEFAULT_FONT) && !defined(IMGUI_DISABLE_DEFAULT_FONT_VECTOR)
    static const std::shared_ptr<const FontFile> file = [] {
        ImFontAtlas atlas;
        const ImFont* font = atlas.AddFontDefaultVector();
        if (!font) {
            return std::shared_ptr<const FontFile>();
        }

        const ImFontConfig& source = *font->Sources[0];
        const auto* bytes = static_cast<const unsigned char*>(source.FontData);
        return FontFile::from_bytes({bytes, bytes + source.FontDataSize}, "ProggyForever.ttf");
    }();

    return file;
#else
    return nullptr;
#endif
}

// --------------------------------------------------------------------------
ImGuiFonts::ImGuiFonts(const std::vector<ImGuiFontFace>& fonts, const bool set_default)
{
    ImGuiIO& io = ImGui::GetIO();

    // Adds a file to the atlas; `merge`: fallbacks merged into the font added just before.
    const auto add = [&](const std::shared_ptr<const FontFile>& file, const std::string& family, const bool merge,
                         const GlyphContrast contrast) -> ImFont& {
        if (!file) {
            throw std::runtime_error("missing font: " + family);
        }

        ImFontConfig config;
        config.FontDataOwnedByAtlas = false;   // bytes owned by the FontFile
        config.MergeMode = merge;
        config.FontLoader = &freetype_font_loader();
        config.FontLoaderFlags = static_cast<unsigned int>(contrast);
        const auto& bytes = file->bytes();
        auto* data = const_cast<unsigned char*>(bytes.data());
        ImFont* font = io.Fonts->AddFontFromMemoryTTF(data, int(bytes.size()), kAtlasFontSize, &config);
        if (!font) {
            throw std::runtime_error("font rejected by ImGui: " + family);
        }

        files_.push_back(file);
        return *font;
    };

    // Adds a face, then its fallbacks merged into it.
    const auto add_face = [&](const ImGuiFontFace& face, const GlyphContrast contrast) -> ImFont& {
        ImFont& font = add(face.file, face.family, false, contrast);
        for (const auto& fallback : face.fallbacks) {
            add(fallback, face.family, true, contrast);
        }
        return font;
    };

    // Each face twice: reinforced for light text, as it is for dark text.
    for (const auto& face : fonts) {
        ImFont& light = add_face(face, GlyphContrast::Strong);
        ImFont& dark = add_face(face, GlyphContrast::None);
        order_.push_back({light, dark});
        fonts_.emplace(face_key(face.family, face.weight, face.style), order_.back());
    }
    if (order_.empty()) {
        throw std::runtime_error("no font for ImGui");
    }

    // First face as the font of the ImGui windows, if asked.
    if (set_default) {
        io.FontDefault = &order_.front().light.get();
    }
    context_ = ImGui::GetCurrentContext();
}

// --------------------------------------------------------------------------
ImGuiFonts::~ImGuiFonts()
{
    // Context destroyed or changed: the atlas is no longer ours (or no longer exists), nothing to remove.
    if (!context_ || ImGui::GetCurrentContext() != context_) {
        return;
    }
    ImGuiIO& io = ImGui::GetIO();
    if (io.Fonts->Locked) {
        return;
    }

    // Both variants of each face, merged fallbacks included; the default font forgotten if it is one of them.
    for (const auto& variants : order_) {
        for (const auto& font : {variants.light, variants.dark}) {
            if (io.FontDefault == &font.get()) {
                io.FontDefault = nullptr;
            }
            io.Fonts->RemoveFont(&font.get());
        }
    }
}

// --------------------------------------------------------------------------
ImFont& ImGuiFonts::get(const std::string& family, const FontWeight weight, const FontStyle style, const bool dark_text) const
{
    // The face asked for, otherwise the regular face of the family, otherwise the first face given.
    auto it = fonts_.find(face_key(family, weight, style));
    if (it == fonts_.end()) {
        it = fonts_.find(face_key(family, FontWeight::Regular, FontStyle::Normal));
    }
    const Variants& variants = it != fonts_.end() ? it->second : order_.front();

    // Variant of the color of the text.
    if (dark_text) {
        return variants.dark.get();
    }

    return variants.light.get();
}

// --------------------------------------------------------------------------
void ImGuiPainter::finish_path(const Fill& fill, const Stroke& line, const bool closed, const bool convex)
{
    // Points of the current path, which is cleared.
    points_.assign(draw_._Path.Data, draw_._Path.Data + draw_._Path.Size);
    draw_.PathClear();
    if (points_.size() < 2) {
        return;
    }

    // Fill, of a polygon of three points at least.
    const int count = int(points_.size());
    if (fill.color.visible() && points_.size() >= 3) {
        if (convex) {
            draw_.AddConvexPolyFilled(points_.data(), count, to_imgui(fill.color));
        }
        else {
            draw_.AddConcavePolyFilled(points_.data(), count, to_imgui(fill.color));
        }
    }

    // Stroke.
    if (line.color.visible() && line.width > 0) {
        const ImDrawFlags flags = closed ? ImDrawFlags_Closed : 0;
        draw_.AddPolyline(points_.data(), count, to_imgui(line.color), line.width, flags);
    }
}

// --------------------------------------------------------------------------
void ImGuiPainter::rect(const Rect& rect, const Fill& fill, const Stroke& line, const Corners& corners)
{
    round_path(rect, corners);
    finish_path(fill, line, true, true);
}

// --------------------------------------------------------------------------
void ImGuiPainter::round_path(const Rect& rect, const Corners& corners)
{
    constexpr float pi = std::numbers::pi_v<float>;

    // Radii bounded by half of the short side.
    const float limit = std::max(0.0f, std::min(rect.w, rect.h) / 2);
    const float top_left = std::min(corners.tl, limit);
    const float top_right = std::min(corners.tr, limit);
    const float bottom_right = std::min(corners.br, limit);
    const float bottom_left = std::min(corners.bl, limit);

    // Each corner, a point or a quarter of a circle around `center` from the angle `start`.
    const auto corner = [&](const float radius, const Vec2 center, const Vec2 point, const float start) {
        if (radius <= 0) {
            draw_.PathLineTo(to_imgui(point));
        }
        else {
            draw_.PathArcTo(to_imgui(center), radius, start, start + pi / 2);
        }
    };

    // Corners clockwise (y downwards), from the top-left one.
    corner(top_left, {rect.x + top_left, rect.y + top_left}, {rect.x, rect.y}, pi);
    corner(top_right, {rect.right() - top_right, rect.y + top_right}, {rect.right(), rect.y}, pi * 1.5f);
    corner(bottom_right, {rect.right() - bottom_right, rect.bottom() - bottom_right}, {rect.right(), rect.bottom()}, 0.0f);
    corner(bottom_left, {rect.x + bottom_left, rect.bottom() - bottom_left}, {rect.x, rect.bottom()}, pi / 2);
}

// --------------------------------------------------------------------------
void ImGuiPainter::circle(const Vec2 center, const float radius, const Fill& fill, const Stroke& line)
{
    if (fill.color.visible()) {
        draw_.AddCircleFilled(to_imgui(center), radius, to_imgui(fill.color));
    }
    if (line.color.visible() && line.width > 0) {
        draw_.AddCircle(to_imgui(center), radius, to_imgui(line.color), 0, line.width);
    }
}

// --------------------------------------------------------------------------
void ImGuiPainter::path(std::span<const PathCmd> commands, const Fill& fill, const Stroke& line)
{
    // Each sub-path, from a move to the next one, filled and stroked on its own.
    bool closed = false;
    for (const auto& command : commands) {
        switch (command.kind) {
            case PathCmd::Kind::Move:
                if (draw_._Path.Size > 0) {
                    finish_path(fill, line, closed, false);
                }
                closed = false;
                draw_.PathLineTo(to_imgui(command.p));
                break;
            case PathCmd::Kind::Line:
                draw_.PathLineTo(to_imgui(command.p));
                break;
            case PathCmd::Kind::Cubic:
                draw_.PathBezierCubicCurveTo(to_imgui(command.c1), to_imgui(command.c2), to_imgui(command.p));
                break;
            case PathCmd::Kind::Close:
                closed = true;
                break;
        }
    }

    if (draw_._Path.Size > 0) {
        finish_path(fill, line, closed, false);
    }
}

// --------------------------------------------------------------------------
void ImGuiPainter::text(const Vec2 baseline, const Font& font, const Color color, const std::string_view text)
{
    if (text.empty() || !color.visible()) {
        return;
    }

    // Baseline at ⌈ascent⌉ below the top of the line: same convention as the measurement of the engine.
    ImFont& imgui_font = fonts_.get(font.family, font.weight, font.style, is_dark(color));
    const float top = baseline.y - imgui_font.GetFontBaked(font.size)->Ascent;

    // Without spacing: the whole text at once.
    if (font.letter_spacing == 0) {
        draw_.AddText(&imgui_font, font.size, {baseline.x, top}, to_imgui(color), text.data(), text.data() + text.size());
        return;
    }

    // Letter by letter, each one moved by the spacing.
    float x = baseline.x;
    for (std::size_t begin = 0; begin < text.size();) {
        const std::size_t end = utf8_next(text, begin);
        const char* first = text.data() + begin;
        const char* last = text.data() + end;
        draw_.AddText(&imgui_font, font.size, {x, top}, to_imgui(color), first, last);
        x += imgui_font.CalcTextSizeA(font.size, FLT_MAX, 0, first, last).x + font.letter_spacing;
        begin = end;
    }
}

// --------------------------------------------------------------------------
void ImGuiPainter::image(const ImageFile& image, const ImageFill& fill)
{
    // Nothing seen; a repeated copy smaller than half a pixel is not drawn.
    const Rect covered = covered_area(fill);
    const Color tint = Colors::White.with_opacity(fill.opacity);
    const bool repeated = fill.repeat_x || fill.repeat_y;
    const float smallest = repeated ? kSmallestCopy : 0.0f;
    if (covered.w <= 0 || covered.h <= 0 || fill.copy.w <= smallest || fill.copy.h <= smallest || !tint.visible()) {
        return;
    }

    // Texture, which holds several copies of a small repeated image: block of copies drawn at once.
    const auto texture = ImGuiImages::current().texture(image, {fill.copy.w, fill.copy.h}, repeated);
    const Vec2 block{
        .x = fill.copy.w * float(texture.across),
        .y = fill.copy.h * float(texture.down),
    };

    // Visible area with its rounded corners, as a polygon.
    const bool rounded = fill.corners.tl > 0 || fill.corners.tr > 0 || fill.corners.br > 0 || fill.corners.bl > 0;
    std::vector<Vec2> area;
    if (rounded) {
        round_path(fill.area, fill.corners);
        for (const ImVec2& point : draw_._Path) {
            area.push_back({.x = point.x, .y = point.y});
        }
        draw_.PathClear();
    }

    // Place of a block in the texture; its edges are only smoothed when it is alone, otherwise the joints would be seen.
    const float first_x = first_copy(fill.copy.x, block.x, covered.x);
    const float first_y = first_copy(fill.copy.y, block.y, covered.y);
    const bool alone = first_x + block.x >= covered.right() && first_y + block.y >= covered.bottom();
    const ImDrawListFlags flags = draw_.Flags;
    if (!alone) {
        draw_.Flags &= ~ImDrawListFlags_AntiAliasedFill;
    }
    const auto draw_block = [&](const Rect& place) {
        const Rect seen = intersection(place, covered);
        if (seen.w <= 0 || seen.h <= 0) {
            return;
        }
        const auto coordinates = [&](const float x, const float y) { return ImVec2((x - place.x) / place.w, (y - place.y) / place.h); };

        // Rectangle, when no corner is cut.
        if (!rounded) {
            draw_.AddImage(texture.reference, {seen.x, seen.y}, {seen.right(), seen.bottom()}, coordinates(seen.x, seen.y),
                           coordinates(seen.right(), seen.bottom()), to_imgui(tint));
            return;
        }

        // Otherwise the part of the area in the block.
        points_.clear();
        for (const Vec2 point : clip_polygon(area, seen)) {
            points_.push_back(to_imgui(point));
        }
        if (points_.size() < 3) {
            return;
        }
        const int first_vertex = draw_.VtxBuffer.Size;
        draw_.AddConvexPolyFilled(points_.data(), int(points_.size()), to_imgui(tint));
        ImGui::ShadeVertsLinearUV(&draw_, first_vertex, draw_.VtxBuffer.Size, {place.x, place.y}, {place.right(), place.bottom()}, {0, 0},
                                  {1, 1}, true);
    };

    // Blocks from the first one that is seen.
    draw_.PushTexture(texture.reference);
    const int columns = int(std::ceil((covered.right() - first_x) / block.x));
    const int rows = int(std::ceil((covered.bottom() - first_y) / block.y));
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            draw_block({
                .x = first_x + float(column) * block.x,
                .y = first_y + float(row) * block.y,
                .w = block.x,
                .h = block.y,
            });
        }
    }
    draw_.PopTexture();
    draw_.Flags = flags;
}

// --------------------------------------------------------------------------
void ImGuiPainter::push_clip(const Rect& rect)
{
    draw_.PushClipRect({rect.x, rect.y}, {rect.right(), rect.bottom()}, true);
}

// --------------------------------------------------------------------------
void ImGuiPainter::pop_clip()
{
    draw_.PopClipRect();
}

}   // namespace sle
