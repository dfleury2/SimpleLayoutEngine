#include <sle/internal/assets.hpp>

#include <sle/painter_imgui.hpp>
#include <sle/theme.hpp>

#include <fmt/format.h>

#include <utility>

namespace sle {

// --------------------------------------------------------------------------
const std::string& engine_color_name(const EngineColor color)
{
    static const std::array<std::string, kEngineColors.size()> names = {"background", "foreground", "control",
                                                                        "border",     "primary",    "muted"};

    return names[static_cast<std::size_t>(color)];
}

// --------------------------------------------------------------------------
std::optional<EngineColor> find_engine_color(const std::string_view name)
{
    for (const EngineColor color : kEngineColors) {
        if (engine_color_name(color) == name) {
            return color;
        }
    }
    return std::nullopt;
}

// --------------------------------------------------------------------------
Color ThemeOptions::get(const EngineColor color) const
{
    switch (color) {
        case EngineColor::Background:
            return background;
        case EngineColor::Foreground:
            return foreground;
        case EngineColor::Control:
            return control;
        case EngineColor::Border:
            return border;
        case EngineColor::Primary:
            return primary;
        case EngineColor::Muted:
            return muted;
    }
    return foreground;
}

// --------------------------------------------------------------------------
ThemeOptions ThemeOptions::CreateTheme(const ThemeColor& colors, const ColorMode mode)
{
    // Scale from `light` (0) to `dark` (100); with the default colors, close to the grays of Bootstrap.
    const Color& light = colors.light;
    const Color& dark = colors.dark;
    const auto gray = [&](const int percent) { return light.mix(dark, percent); };

    // Grays of each mode, in percent of the scale.
    constexpr int kDarkText = 11, kDarkControl = 90, kDarkBorder = 80;
    constexpr int kLightControl = 6, kLightBorder = 11;
    constexpr float kMutedOpacity = 0.75f;   // of the text

    if (mode == ColorMode::Dark) {
        const Color text = gray(kDarkText);
        return {
            .background = dark,
            .foreground = text,
            .control = gray(kDarkControl),
            .border = gray(kDarkBorder),
            .primary = colors.primary,
            .muted = text.with_opacity(kMutedOpacity),
        };
    }

    return {
        .background = Colors::White,
        .foreground = dark,
        .control = gray(kLightControl),
        .border = gray(kLightBorder),
        .primary = colors.primary,
        .muted = dark.with_opacity(kMutedOpacity),
    };
}

// --------------------------------------------------------------------------
std::string Assets::load_font(std::shared_ptr<const FontFile> file, const FontFace& face)
{
    // Font rejected: no file, no family, or a family named like a keyword of the shorthand `font`.
    if (!file) {
        return "no font file";
    }
    if (face.family.empty()) {
        return "font without a family";
    }
    if (is_reserved_font_family(face.family)) {
        return fmt::format("'{}' is not a font family name (weight or style of the shorthand font)", face.family);
    }

    // A fallback is added after the others; a face replaces the one of the same weight and style.
    FontFamily& family = fonts[face.family];
    if (face.fallback) {
        family.fallbacks.push_back(std::move(file));
    }
    else {
        family.faces[FontFamily::face_index(face.weight, face.style)] = std::move(file);
    }

    return {};
}

// --------------------------------------------------------------------------
void Assets::default_font(std::string family, const float size)
{
    default_family = std::move(family);
    default_font_size = size;
}

// --------------------------------------------------------------------------
const IconDef* Assets::find_icon(const std::string& name) const
{
    const auto it = icons.find(name);
    if (it == icons.end()) {
        return nullptr;
    }

    return &it->second;
}

// --------------------------------------------------------------------------
ImagePtr Assets::find_image(const std::string& name) const
{
    const auto it = images.find(name);
    if (it == images.end()) {
        return {};
    }

    return it->second;
}

// --------------------------------------------------------------------------
Assets Assets::engine_defaults(const ThemeOptions& colors)
{
    Assets assets;
    assets.colors = colors;

    // Default font: that of ImGui, as the family `ui`.
    assets.default_font("ui", 14);
    if (auto font = imgui_default_font()) {
        (void)assets.load_font(std::move(font), {.family = "ui"});
    }

    // Arrow of an ImGui combo (RenderArrow, ImGuiDir_Down): filled triangle pointing down.
    assets.icon("chevron", {{
                               .path =
                                   {
                                       {.kind = PathCmd::Kind::Move, .p = {.x = 6, .y = 9}},
                                       {.kind = PathCmd::Kind::Line, .p = {.x = 18, .y = 9}},
                                       {.kind = PathCmd::Kind::Line, .p = {.x = 12, .y = 16}},
                                       {.kind = PathCmd::Kind::Close},
                                   },
                               .fill = true,
                           }});

    return assets;
}

}   // namespace sle
