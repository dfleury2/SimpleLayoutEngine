// sle-player: reads a .layout file and draws it in an SDL3 (default) or GLFW (--glfw) window with Dear ImGui,
// as an interactive output: the engine reads the mouse and the keyboard from ImGui (Engine::frame), handles
// click, Toggle, Combo, Slider and TextEdit, then calls the actions of the demo theme, which write their call
// on the console; the data does not change. Plays the role of the host: demo theme and JSON data document
// (sle-lib-demo).
#include "demo_host.hpp"
#include "interaction.hpp"

#include <CLI/CLI.hpp>
#include <fmt/format.h>
#include <imgui.h>

#include <cstdlib>
#include <exception>
#include <iostream>
#include <regex>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>   // SetConsoleOutputCP
#endif

namespace {

// --------------------------------------------------------------------------
struct Options
{
    demo::HostOptions host;
    std::string size = "1024x768";
    float scale = 1.0f;
    sle::Backend backend = sle::Backend::SDL3;
};

// --------------------------------------------------------------------------
sle::Vec2 parse_size(const std::string& s)
{
    static const std::regex re(R"(^\s*([0-9]+(?:\.[0-9]+)?)\s*[xX]\s*([0-9]+(?:\.[0-9]+)?)\s*$)");

    std::smatch m;
    if (!std::regex_match(s, m, re)) {
        throw std::runtime_error(fmt::format("invalid size '{}': WIDTHxHEIGHT expected", s));
    }

    return {
        .x = std::stof(m[1].str()),
        .y = std::stof(m[2].str()),
    };
}

// --------------------------------------------------------------------------
// Frame of the player, in the loop of the engine (Engine::run_loop): F1 shows the ID stack of ImGui, F5
// reloads, Escape closes (except while editing).
// --------------------------------------------------------------------------
class Player
{
  public:
    Player(demo::Host& host, const Options& opt) : host_(host), opt_(opt) {}

    // ----------------------------------------------------------------------
    int run(const sle::Vec2& size)
    {
        const sle::WindowOptions window{
            .title = fmt::format("{} - SimpleLayout player ({})", opt_.host.input.filename().string(),
                                 opt_.backend == sle::Backend::SDL3 ? "SDL" : "GLFW"),
            .width = static_cast<int>(size.x),
            .height = static_cast<int>(size.y),
        };

        host_.engine().backend(opt_.backend, window);

        return host_.engine().run_loop([this](const float scale) { frame(scale); });
    }

  private:
    // ----------------------------------------------------------------------
    void frame(const float scale)
    {
        handle_keys();

        // Transparent ImGui window over the whole window, behind the others: the layout takes all its space
        // (input, drawing, actions), then one ImGui item per node for the ID Stack Tool.
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
        ImGui::Begin("##layout", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav |
                         ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PopStyleVar(2);
        host_.frame(scale * opt_.scale, true);
        player::submit_items(host_.boxes());
        ImGui::End();
        if (announce_) {
            player::print_handlers(host_.boxes());
            announce_ = false;
        }

        // ImGui debugging: ID stack tool only (hovered item).
        if (show_id_stack_) {
            // Initial size, then the one chosen with the mouse.
            const float em = ImGui::GetFontSize();
            ImGui::SetNextWindowSize({em * 40, em * 24}, ImGuiCond_FirstUseEver);
            ImGui::ShowIDStackToolWindow(&show_id_stack_);
        }
    }

    // ----------------------------------------------------------------------
    void handle_keys()
    {
        if (ImGui::IsKeyPressed(ImGuiKey_F1, false)) {
            show_id_stack_ = !show_id_stack_;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) {
            std::printf("reloading %s\n", opt_.host.input.string().c_str());
            if (host_.load()) {
                announce_ = true;
            }
        }
        // Escape closes, except when the keyboard is taken (the engine then ends the editing or closes the
        // list).
        if (!ImGui::GetIO().WantCaptureKeyboard && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            host_.engine().quit();
        }
    }

    demo::Host& host_;
    const Options& opt_;
    bool announce_ = true;         // list of the handlers after the first draw of a load
    bool show_id_stack_ = false;   // F1: ID Stack Tool of ImGui
};

}   // namespace

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    Options opt;

    CLI::App app{"SimpleLayout player: interactive .layout file (Dear ImGui), actions written to the console", "sle-player"};
    app.add_option("layout", opt.host.input, ".layout file")->required()->check(CLI::ExistingFile);
    app.add_option("-d,--data", opt.host.data, "JSON data document (default: <name>.json next to the .layout)")->check(CLI::ExistingFile);
    app.add_option("-s,--size", opt.size, "Initial window size in px, WIDTHxHEIGHT")->capture_default_str();
    app.add_option("-r,--root", opt.host.root, "Identifier of the node to draw (default: root of the file)");
    app.add_option("--scale", opt.scale, "Scale on top of the screen density")->capture_default_str();
    app.add_option("--font-zoom", opt.host.font_zoom, "Host font factor")->capture_default_str();
    app.add_option("--fonts", opt.host.fonts_dir,
                   "Directory of the demo fonts (Inter-*.ttf: family 'ui', JetBrainsMono-*.ttf: family 'mono')")
        ->check(CLI::ExistingDirectory);
    app.add_option("--font", opt.host.fonts,
                   "Font face: family[:face]=file.ttf, face: regular (default), bold, italic, bold-italic or fallback");
    app.add_option("--action", opt.host.actions, "Additional action: name or name:types (bool, int, number, string)");
    app.add_flag_callback("--glfw", [&opt] { opt.backend = sle::Backend::GLFW; }, "GLFW backend");

    CLI11_PARSE(app, argc, argv);

    try {
        demo::Host host(opt.host, demo::load_fonts(opt.host, demo::executable_dir(argv[0])));
        if (!host.load()) {
            throw std::runtime_error("host load error");
        }

        return Player(host, opt).run(parse_size(opt.size));
    }
    catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << std::endl;
        return EXIT_FAILURE;
    }
}
