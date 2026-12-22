#pragma once

#include <sle/font_metrics.hpp>
#include <sle/painter.hpp>

#include <imgui.h>

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// Dear ImGui output: engine primitives drawn in an ImDrawList. Engine::frame() uses it itself
// (fonts taken from the theme); these classes remain public to draw without interaction in an ImDrawList
// chosen by the host.
namespace sle {

// --------------------------------------------------------------------------
// Face of a family loaded in the engine: same files as for text measurement.
// --------------------------------------------------------------------------
struct ImGuiFontFace
{
    std::string family;                                       // name loaded in the engine ("ui"…)
    std::shared_ptr<const FontFile> file;                     // file of the face
    std::vector<std::shared_ptr<const FontFile>> fallbacks;   // merged fallbacks (MergeMode)
    FontWeight weight = FontWeight::Regular;
    FontStyle style = FontStyle::Normal;
};

// --------------------------------------------------------------------------
// Vector font embedded in ImGui (ProggyForever), limited to Latin-1 (no "…", "œ" or "♭"), loaded once; no
// ImGui context is needed. Null if ImGui is compiled without its default fonts.
// --------------------------------------------------------------------------
std::shared_ptr<const FontFile> imgui_default_font();

// --------------------------------------------------------------------------
// Families loaded in the atlas of the current ImGui context, from the bytes of the FontFile objects, kept
// alive (the atlas does not copy them); glyphs drawn by FreeType (vertical hinting). To be built after
// ImGui::CreateContext(), before the first frame if the ImGui backend does not handle textures (otherwise at
// any time). When destroyed while its context is still the current one, removes its fonts from the atlas;
// when destroyed after the context, does nothing. If `set_default`, the first family becomes the font of the
// ImGui windows. Throws std::runtime_error if ImGui rejects a file or if the list is empty.
// --------------------------------------------------------------------------
class ImGuiFonts
{
  public:
    explicit ImGuiFonts(const std::vector<ImGuiFontFace>& fonts, bool set_default = false);
    ~ImGuiFonts();
    ImGuiFonts(const ImGuiFonts&) = delete;
    ImGuiFonts& operator=(const ImGuiFonts&) = delete;

    // Face of the family with this weight and this style, otherwise its regular face, otherwise the first face given.
    // Two variants with the same metrics: light text, with reinforced glyphs, and dark text.
    ImFont& get(const std::string& family, FontWeight weight = FontWeight::Regular, FontStyle style = FontStyle::Normal,
                bool dark_text = false) const;

  private:
    struct Variants
    {
        std::reference_wrapper<ImFont> light;   // light text
        std::reference_wrapper<ImFont> dark;    // dark text
    };

    ImGuiContext* context_ = nullptr;   // context whose atlas received the fonts
    std::vector<std::shared_ptr<const FontFile>> files_;
    std::unordered_map<std::string, Variants> fonts_;
    std::vector<Variants> order_;
};

// --------------------------------------------------------------------------
// Drawing with an ImDrawList, in pixels of the ImDrawList (the host passes the scale to the engine,
// DrawOptions), between ImGui::NewFrame() and ImGui::Render(). Text is placed on the given baseline
// (ImFontBaked::Ascent), same convention as the measurement of the engine. Differences: a filled path is
// filled sub-path by sub-path (AddConcavePolyFilled, a hole is not cut out); round stroke caps are square. The images
// need a renderer backend with ImGuiBackendFlags_RendererHasTextures, like the fonts; their textures belong to the ImGui
// context.
// --------------------------------------------------------------------------
class ImGuiPainter final : public Painter
{
  public:
    ImGuiPainter(ImDrawList& draw_list, const ImGuiFonts& fonts) : draw_(draw_list), fonts_(fonts) {}

    void rect(const Rect& rect, const Fill& fill, const Stroke& line, const Corners& corners) override;
    void circle(Vec2 center, float radius, const Fill& fill, const Stroke& line) override;
    void path(std::span<const PathCmd> commands, const Fill& fill, const Stroke& line) override;
    void text(Vec2 baseline, const Font& font, Color color, std::string_view text) override;
    void image(const ImageFile& image, const ImageFill& fill) override;
    void push_clip(const Rect& rect) override;
    void pop_clip() override;

  private:
    // Rounded rectangle added to the current path of the ImDrawList.
    void round_path(const Rect& rect, const Corners& corners);

    // Fills then strokes the current path of the ImDrawList (_Path), which is cleared.
    void finish_path(const Fill& fill, const Stroke& line, bool closed, bool convex);

    ImDrawList& draw_;
    const ImGuiFonts& fonts_;
    std::vector<ImVec2> points_;
};

}   // namespace sle
