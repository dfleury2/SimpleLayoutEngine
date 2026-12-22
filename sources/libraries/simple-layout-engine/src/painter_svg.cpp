#include <sle/internal/image_layout.hpp>
#include <sle/internal/svg_text.hpp>
#include <sle/painter_svg.hpp>

#include <fmt/format.h>

#include <algorithm>

namespace sle {

namespace {

// --------------------------------------------------------------------------
// Name of the family `family` in the CSS of the document.
// --------------------------------------------------------------------------
std::string css_family(const std::string& family)
{
    return fmt::format("sl-{}", family);
}

}   // namespace

// --------------------------------------------------------------------------
std::string svg_number(const float value)
{
    // Two decimals, then the trailing zeros and the point removed.
    std::string text = fmt::format("{:.2f}", value);
    while (text.back() == '0') {
        text.pop_back();
    }
    if (text.back() == '.') {
        text.pop_back();
    }

    // A small negative number rounded to zero.
    if (text == "-0") {
        return "0";
    }

    return text;
}

// --------------------------------------------------------------------------
std::string css_color(const Color color)
{
    if (color.a == 255) {
        return fmt::format("#{:02x}{:02x}{:02x}", color.r, color.g, color.b);
    }

    const std::string opacity = svg_number(float(color.a) / 255.0f);

    return fmt::format("rgba({},{},{},{})", color.r, color.g, color.b, opacity);
}

// --------------------------------------------------------------------------
std::string xml_escape(const std::string_view text)
{
    std::string escaped;
    for (const char character : text) {
        switch (character) {
            case '&':
                escaped += "&amp;";
                break;
            case '<':
                escaped += "&lt;";
                break;
            case '>':
                escaped += "&gt;";
                break;
            case '"':
                escaped += "&quot;";
                break;
            default:
                escaped += character;
        }
    }

    return escaped;
}

// --------------------------------------------------------------------------
std::string base64(const std::vector<unsigned char>& data)
{
    static constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string encoded;
    encoded.reserve((data.size() + 2) / 3 * 4);

    // Each group of three bytes gives four characters of six bits; `=` for the bytes missing at the end.
    for (std::size_t index = 0; index < data.size(); index += 3) {
        const bool has_second = index + 1 < data.size();
        const bool has_third = index + 2 < data.size();
        const unsigned first = data[index];
        const unsigned second = has_second ? data[index + 1] : 0;
        const unsigned third = has_third ? data[index + 2] : 0;

        encoded += kAlphabet[first >> 2];
        encoded += kAlphabet[((first & 3) << 4) | (second >> 4)];
        encoded += has_second ? kAlphabet[((second & 15) << 2) | (third >> 6)] : '=';
        encoded += has_third ? kAlphabet[third & 63] : '=';
    }

    return encoded;
}

// --------------------------------------------------------------------------
std::string css_string(const std::string_view text)
{
    std::string quoted = "'";
    for (const char character : text) {
        const auto byte = static_cast<unsigned char>(character);
        const bool is_control = byte < 0x20 || byte == 0x7F;
        if (character == '\\' || character == '\'') {
            quoted += '\\';
            quoted += character;
        }
        else if (is_control) {
            quoted += fmt::format("\\{:x} ", byte);
        }
        else {
            quoted += character;
        }
    }
    quoted += '\'';

    return quoted;
}

// --------------------------------------------------------------------------
SvgPainter::SvgPainter(std::ostream& out, Vec2 size, SvgOptions options)
    : target_(out), size_(size), options_(std::move(options)), used_(options_.fonts.size(), false)
{
}

// --------------------------------------------------------------------------
SvgPainter::~SvgPainter()
{
    finish();
}

// --------------------------------------------------------------------------
void SvgPainter::finish()
{
    if (finished_) {
        return;
    }
    finished_ = true;

    // Root element, of the size of the drawing.
    const std::string width = svg_number(size_.x);
    const std::string height = svg_number(size_.y);
    target_ << fmt::format(R"(<svg xmlns="http://www.w3.org/2000/svg" width="{0}" height="{1}" viewBox="0 0 {0} {1}">)", width, height)
            << '\n';

    // Font faces of the drawn texts, embedded or from their URL.
    if (!options_.fonts.empty()) {
        target_ << "  <style>\n";
        for (std::size_t index = 0; index < options_.fonts.size(); ++index) {
            if (!used_[index]) {
                continue;
            }
            const SvgFontFace& face = options_.fonts[index];
            const bool embedded = face.url.empty() && face.file;
            const std::string source = embedded ? fmt::format("data:font/ttf;base64,{}", base64(face.file->bytes())) : face.url;
            const std::string weight = face.weight == FontWeight::Bold ? " font-weight: bold;" : "";
            const std::string style = face.style == FontStyle::Italic ? " font-style: italic;" : "";
            const std::string family = xml_escape(css_string(css_family(face.family)));
            target_ << fmt::format("    @font-face {{ font-family: {};{}{} src: url({}); }}\n", family, weight, style,
                                   xml_escape(css_string(source)));
        }

        // Positions computed by the engine: no kerning or ligatures, spaces preserved.
        target_ << "    text { font-kerning: none; font-variant-ligatures: none; white-space: pre; }\n";
        target_ << "  </style>\n";
    }

    // Background of the whole image, then the drawing.
    if (options_.background) {
        target_ << fmt::format(R"(  <rect width="100%" height="100%" fill="{}"/>)", css_color(*options_.background)) << '\n';
    }
    target_ << out_.str() << "</svg>\n";
    target_.flush();
}

// --------------------------------------------------------------------------
// Marks the face of a drawn text, and the regular faces of the fallback families of its family.
// --------------------------------------------------------------------------
void SvgPainter::use_face(const std::string& family, const FontWeight weight, const FontStyle style)
{
    for (std::size_t index = 0; index < options_.fonts.size(); ++index) {
        const SvgFontFace& face = options_.fonts[index];
        if (used_[index] || face.family != family || face.weight != weight || face.style != style) {
            continue;
        }

        used_[index] = true;
        for (const std::string& fallback : face.fallbacks) {
            use_face(fallback, FontWeight::Regular, FontStyle::Normal);
        }
    }
}

// --------------------------------------------------------------------------
void SvgPainter::indent()
{
    for (int level = 0; level < depth_; ++level) {
        out_ << "  ";
    }
}

// --------------------------------------------------------------------------
std::string SvgPainter::paint(const Fill& fill, const Stroke& line) const
{
    // Fill, `none` when transparent.
    const std::string fill_color = fill.color.visible() ? css_color(fill.color) : "none";
    std::string attributes = fmt::format(R"( fill="{}")", fill_color);

    // Stroke, when visible, with its round caps.
    if (line.color.visible() && line.width > 0) {
        attributes += fmt::format(R"( stroke="{}" stroke-width="{}")", css_color(line.color), svg_number(line.width));
        if (line.round_caps) {
            attributes += R"( stroke-linecap="round" stroke-linejoin="round")";
        }
    }

    return attributes;
}

// --------------------------------------------------------------------------
void SvgPainter::rect(const Rect& rect, const Fill& fill, const Stroke& line, const Corners& corners)
{
    indent();

    // Same radius at every corner: a rectangle, its radius bounded by half of each side.
    if (corners.uniform()) {
        const float radius = std::min({corners.tl, rect.w / 2, rect.h / 2});
        const std::string rounding = radius > 0 ? fmt::format(R"( rx="{}")", svg_number(radius)) : "";
        out_ << fmt::format(R"(<rect x="{}" y="{}" width="{}" height="{}"{}{}/>)", svg_number(rect.x), svg_number(rect.y),
                            svg_number(rect.w), svg_number(rect.h), rounding, paint(fill, line))
             << '\n';
        return;
    }

    // Different corners: a path of lines and arcs, clockwise from the top-left corner.
    const float left = rect.x;
    const float top = rect.y;
    const float right = rect.right();
    const float bottom = rect.bottom();
    const auto number = [](const float value) { return svg_number(value); };
    const std::string top_side = fmt::format("M{} {} H{}", number(left + corners.tl), number(top), number(right - corners.tr));
    const std::string top_right = fmt::format("A{0} {0} 0 0 1 {1} {2}", number(corners.tr), number(right), number(top + corners.tr));
    const std::string right_side = fmt::format("V{}", number(bottom - corners.br));
    const std::string bottom_right = fmt::format("A{0} {0} 0 0 1 {1} {2}", number(corners.br), number(right - corners.br), number(bottom));
    const std::string bottom_side = fmt::format("H{}", number(left + corners.bl));
    const std::string bottom_left = fmt::format("A{0} {0} 0 0 1 {1} {2}", number(corners.bl), number(left), number(bottom - corners.bl));
    const std::string left_side = fmt::format("V{}", number(top + corners.tl));
    const std::string top_left = fmt::format("A{0} {0} 0 0 1 {1} {2}", number(corners.tl), number(left + corners.tl), number(top));
    out_ << fmt::format(R"(<path d="{} {} {} {} {} {} {} {} Z"{}/>)", top_side, top_right, right_side, bottom_right, bottom_side,
                        bottom_left, left_side, top_left, paint(fill, line))
         << '\n';
}

// --------------------------------------------------------------------------
void SvgPainter::circle(const Vec2 center, const float radius, const Fill& fill, const Stroke& line)
{
    indent();
    out_ << fmt::format(R"(<circle cx="{}" cy="{}" r="{}"{}/>)", svg_number(center.x), svg_number(center.y), svg_number(radius),
                        paint(fill, line))
         << '\n';
}

// --------------------------------------------------------------------------
void SvgPainter::path(std::span<const PathCmd> commands, const Fill& fill, const Stroke& line)
{
    // Commands of the path, separated by a space.
    std::string data;
    for (const auto& command : commands) {
        const Vec2& point = command.p;
        switch (command.kind) {
            case PathCmd::Kind::Move:
                data += fmt::format("M{} {} ", svg_number(point.x), svg_number(point.y));
                break;
            case PathCmd::Kind::Line:
                data += fmt::format("L{} {} ", svg_number(point.x), svg_number(point.y));
                break;
            case PathCmd::Kind::Cubic:
                data += fmt::format("C{} {} {} {} {} {} ", svg_number(command.c1.x), svg_number(command.c1.y), svg_number(command.c2.x),
                                    svg_number(command.c2.y), svg_number(point.x), svg_number(point.y));
                break;
            case PathCmd::Kind::Close:
                data += "Z ";
                break;
        }
    }
    if (!data.empty()) {
        data.pop_back();
    }

    indent();
    out_ << fmt::format(R"(<path d="{}"{}/>)", data, paint(fill, line)) << '\n';
}

// --------------------------------------------------------------------------
void SvgPainter::text(const Vec2 baseline, const Font& font, const Color color, const std::string_view text)
{
    // Families: that of the font, its fallbacks, then a generic one for a font not declared in the SVG.
    std::string families = css_string(css_family(font.family));
    for (const auto& face : options_.fonts) {
        if (face.family == font.family) {
            for (const auto& fallback : face.fallbacks) {
                families += fmt::format(", {}", css_string(css_family(fallback)));
            }
            break;   // same fallbacks for all the faces of a family
        }
    }
    families += ", sans-serif";
    use_face(font.family, font.weight, font.style);

    // Weight, style and spacing, when they are not the default ones.
    std::string attributes;
    if (font.weight == FontWeight::Bold) {
        attributes += R"( font-weight="bold")";
    }
    if (font.style == FontStyle::Italic) {
        attributes += R"( font-style="italic")";
    }
    if (font.letter_spacing != 0) {
        attributes += fmt::format(R"( letter-spacing="{}")", svg_number(font.letter_spacing));
    }

    indent();
    out_ << fmt::format(R"(<text x="{}" y="{}" font-family="{}" font-size="{}"{} fill="{}">{}</text>)", svg_number(baseline.x),
                        svg_number(baseline.y), xml_escape(families), svg_number(font.em_size), attributes, css_color(color),
                        xml_escape(text))
         << '\n';
}

// --------------------------------------------------------------------------
int SvgPainter::embed(const ImageFile& image)
{
    const auto known = std::ranges::find(images_, &image, &ImagePtr::get);
    const int number = int(known - images_.begin()) + 1;
    if (known != images_.end()) {
        return number;
    }

    // The PNG file as it is, in a square of size 1, scaled where it is used.
    images_.push_back(image.shared_from_this());
    indent();
    out_ << fmt::format(
                R"(<defs><image id="image{}" width="1" height="1" preserveAspectRatio="none" href="data:image/png;base64,{}"/></defs>)",
                number, base64(image.bytes()))
         << '\n';

    return number;
}

// --------------------------------------------------------------------------
void SvgPainter::image(const ImageFile& image, const ImageFill& fill)
{
    const Rect& copy = fill.copy;
    const Rect covered = covered_area(fill);
    if (covered.w <= 0 || covered.h <= 0 || copy.w <= 0 || copy.h <= 0 || fill.opacity <= 0) {
        return;
    }
    const int number = embed(image);

    // Rounded corners, or a copy larger than the area: cut at the area.
    const float radius = std::min({fill.corners.tl, fill.area.w / 2, fill.area.h / 2});
    const bool repeated = fill.repeat_x || fill.repeat_y;
    const bool overflows = !repeated && covered != copy;
    std::string attributes;
    if (radius > 0 || overflows) {
        const int id = ++clip_counter_;
        const std::string rounding = radius > 0 ? fmt::format(R"( rx="{}")", svg_number(radius)) : "";
        indent();
        out_ << fmt::format(R"(<clipPath id="clip{}"><rect x="{}" y="{}" width="{}" height="{}"{}/></clipPath>)", id,
                            svg_number(fill.area.x), svg_number(fill.area.y), svg_number(fill.area.w), svg_number(fill.area.h), rounding)
             << '\n';
        attributes += fmt::format(R"svg( clip-path="url(#clip{})")svg", id);
    }
    if (fill.opacity < 1) {
        attributes += fmt::format(R"( opacity="{}")", svg_number(fill.opacity));
    }

    // One copy; the clip is on a group, so as not to be scaled with it.
    const std::string size = fmt::format("scale({:.6g} {:.6g})", copy.w, copy.h);
    if (!repeated) {
        indent();
        out_ << fmt::format(R"(<g{}><use href="#image{}" transform="translate({} {}) {}"/></g>)", attributes, number, svg_number(copy.x),
                            svg_number(copy.y), size)
             << '\n';
        return;
    }

    // Pattern of one copy, which fills the area covered by the copies.
    const int pattern = ++pattern_counter_;
    indent();
    out_ << fmt::format(R"(<pattern id="pattern{}" patternUnits="userSpaceOnUse" x="{}" y="{}" width="{:.6g}" height="{:.6g}">)", pattern,
                        svg_number(copy.x), svg_number(copy.y), copy.w, copy.h)
         << fmt::format(R"(<use href="#image{}" transform="{}"/></pattern>)", number, size) << '\n';
    indent();
    out_ << fmt::format(R"svg(<rect x="{}" y="{}" width="{}" height="{}" fill="url(#pattern{})"{}/>)svg", svg_number(covered.x),
                        svg_number(covered.y), svg_number(covered.w), svg_number(covered.h), pattern, attributes)
         << '\n';
}

// --------------------------------------------------------------------------
void SvgPainter::push_clip(const Rect& rect)
{
    // Clip path of the rectangle, then a group that uses it.
    const int id = ++clip_counter_;
    indent();
    out_ << fmt::format(R"(<clipPath id="clip{}"><rect x="{}" y="{}" width="{}" height="{}"/></clipPath>)", id, svg_number(rect.x),
                        svg_number(rect.y), svg_number(rect.w), svg_number(rect.h))
         << '\n';
    indent();
    out_ << fmt::format(R"svg(<g clip-path="url(#clip{})">)svg", id) << '\n';
    ++depth_;
}

// --------------------------------------------------------------------------
void SvgPainter::pop_clip()
{
    --depth_;
    indent();
    out_ << "</g>\n";
}

// --------------------------------------------------------------------------
void SvgPainter::begin_node(const LayoutBox& node)
{
    if (!options_.groups) {
        return;
    }

    indent();
    out_ << fmt::format(R"(<g data-path="{}" data-type="{}" data-source="{}">)", xml_escape(node.path), node.type, xml_escape(node.source))
         << '\n';
    ++depth_;
}

// --------------------------------------------------------------------------
void SvgPainter::end_node()
{
    if (!options_.groups) {
        return;
    }

    --depth_;
    indent();
    out_ << "</g>\n";
}

}   // namespace sle
