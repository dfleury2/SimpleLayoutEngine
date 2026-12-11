#pragma once

#include <sle/font_metrics.hpp>
#include <sle/painter.hpp>

#include <memory>
#include <optional>
#include <ostream>
#include <sstream>
#include <string>
#include <vector>

namespace sle {

// --------------------------------------------------------------------------
// Face that the SVG may declare (@font-face), embedded in base64 if `url` is empty. Only the faces of the drawn texts
// are declared, with the regular faces of their fallback families.
// --------------------------------------------------------------------------
struct SvgFontFace
{
    std::string family;                     // name loaded in the engine ("ui", "mono"…)
    std::shared_ptr<const FontFile> file;   // content, for embedding
    std::string url;                        // otherwise: path relative to the SVG
    std::vector<std::string> fallbacks;     // fallback families for missing characters
    FontWeight weight = FontWeight::Regular;
    FontStyle style = FontStyle::Normal;
};

// --------------------------------------------------------------------------
struct SvgOptions
{
    std::vector<SvgFontFace> fonts;
    std::optional<Color> background;   // background of the whole image
    bool groups = true;                // one <g> per node, with its path and its position in the source
};

// --------------------------------------------------------------------------
// SVG output: <rect>, <circle>, <path>, <text>, <clipPath>, one <g> per node. The drawing is kept until finish(),
// which writes the document: the header declares only the faces used.
// --------------------------------------------------------------------------
class SvgPainter final : public Painter
{
  public:
    SvgPainter(std::ostream& out, Vec2 size, SvgOptions options);
    ~SvgPainter() override;

    void rect(const Rect& rect, const Fill& fill, const Stroke& line, const Corners& corners) override;
    void circle(Vec2 center, float radius, const Fill& fill, const Stroke& line) override;
    void path(std::span<const PathCmd> commands, const Fill& fill, const Stroke& line) override;
    void text(Vec2 baseline, const Font& font, Color color, std::string_view text) override;
    void push_clip(const Rect& rect) override;
    void pop_clip() override;
    void begin_node(const LayoutBox& node) override;
    void end_node() override;

    // Closes the document (called by the destructor otherwise).
    void finish();

  private:
    std::string paint(const Fill& fill, const Stroke& line) const;
    void indent();

    void use_face(const std::string& family, FontWeight weight, FontStyle style);

    std::ostream& target_;     // document, written by finish()
    std::ostringstream out_;   // drawing, until finish()
    Vec2 size_;
    SvgOptions options_;
    std::vector<bool> used_;   // by face of options_.fonts
    int clip_counter_ = 0;
    int depth_ = 1;
    bool finished_ = false;
};

}   // namespace sle
