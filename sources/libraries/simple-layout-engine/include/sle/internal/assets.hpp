#pragma once

#include <sle/image.hpp>
#include <sle/theme.hpp>

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// Appearance of an Engine: its six colors, given to its constructor, and the fonts and icons registered by the host.
namespace sle {

// --------------------------------------------------------------------------
// Colors, font families, icons, images and default font of an Engine. Empty (`Assets{}`, no font, no icon) or that of
// a new Engine (`Assets::engine_defaults()`).
// --------------------------------------------------------------------------
struct Assets
{
    ThemeOptions colors;
    FontFamilies fonts;
    std::unordered_map<std::string, IconDef> icons;
    std::unordered_map<std::string, ImagePtr> images;   // loaded by the host, by name
    std::string default_family = "ui";                  // font of the virtual root, inherited by the root
    float default_font_size = 14;

    // Face `face` of a family (language § 11.3): a face loaded again replaces the previous one, a fallback is added to
    // those of the family. Message of the rejection (no file, no family, reserved name), or empty.
    [[nodiscard]] std::string load_font(std::shared_ptr<const FontFile> file, const FontFace& face);
    void default_font(std::string family, float size);
    void icon(std::string name, IconDef icon) { icons[std::move(name)] = std::move(icon); }

    [[nodiscard]] Color color(const EngineColor color) const { return colors.get(color); }

    // Pointer, valid as long as the icons are not modified: an icon is not copied on each draw.
    [[nodiscard]] const IconDef* find_icon(const std::string& name) const;

    // Image loaded under `name`, or null.
    [[nodiscard]] ImagePtr find_image(const std::string& name) const;

    // Those of a new Engine: `colors`, the family `ui` at 14 px, whose regular face is the vector font embedded in ImGui
    // (ProggyForever), and
    // the icon `chevron`, the filled triangle of the arrow of an ImGui combo.
    [[nodiscard]] static Assets engine_defaults(const ThemeOptions& colors);
};

}   // namespace sle
