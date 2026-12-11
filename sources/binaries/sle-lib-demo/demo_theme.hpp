#pragma once

#include <sle/engine.hpp>
#include <sle/internal/assets.hpp>

#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// Demo theme (viewer and player): symbols that a host registers before loading. List documented in
// examples/README.md.
namespace demo {

// --------------------------------------------------------------------------
// Loaded face of a font family, shared by the measurement (engine) and the outputs (SVG, Dear ImGui).
// --------------------------------------------------------------------------
struct LoadedFont
{
    sle::FontFace face;
    std::shared_ptr<const sle::FontFile> file;
};

// --------------------------------------------------------------------------
// Colors of the engine of the demo, given to its constructor. The other colors of the demo are variables of
// examples/shared/colors.layout.
// --------------------------------------------------------------------------
sle::ThemeOptions colors();

// --------------------------------------------------------------------------
// Background color of the outputs (color `background` of the engine).
// --------------------------------------------------------------------------
sle::Color background();

// --------------------------------------------------------------------------
// Registers the demo icons and actions, then the given faces; the family of the first one is the default font
// (size 13).
// The engine is created with colors(). Each action, typed, writes its call on the standard output (`select(2)`); the data does not
// change.
// --------------------------------------------------------------------------
void register_theme(sle::Engine& engine, const std::vector<LoadedFont>& fonts);

// --------------------------------------------------------------------------
// Actions of the demo, registered by register_theme: each one writes its call on the standard output.
// --------------------------------------------------------------------------
std::vector<std::pair<std::string, sle::ActionSpec>> actions();

// --------------------------------------------------------------------------
// Additional action `name` or `name:types` (bool, int, number, string, separated by commas), which writes its
// call like those of the theme. Throws std::runtime_error for an unknown type.
// --------------------------------------------------------------------------
void register_action(sle::Engine& engine, const std::string& spec);

// --------------------------------------------------------------------------
// Colors, fonts and icons of the demo, for the internal API (sle-bench).
// --------------------------------------------------------------------------
sle::Assets assets(const std::vector<LoadedFont>& fonts);

}   // namespace demo
