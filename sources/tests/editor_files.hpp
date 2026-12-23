#pragma once

// Files of the tests of the editor, and options of the demo host that opens them.
#include <demo_host.hpp>
#include <document.hpp>

#include <sle/painter_svg.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>

namespace editor::test {

// --------------------------------------------------------------------------
// Folder of a test, with a name of its own (the tests run at the same time), whose files have increasing dates: two writes may be closer
// than the precision of the dates.
// --------------------------------------------------------------------------
class Files
{
  public:
    explicit Files(const std::string& directory) : directory_(std::filesystem::temp_directory_path() / directory)
    {
        std::filesystem::remove_all(directory_);
        std::filesystem::create_directories(directory_ / "shared");
    }
    ~Files()
    {
        std::error_code error;
        std::filesystem::remove_all(directory_, error);
    }
    Files(const Files&) = delete;
    Files& operator=(const Files&) = delete;

    std::filesystem::path write(const std::string& name, const std::string& text)
    {
        const std::filesystem::path path = directory_ / name;
        std::ofstream(path, std::ios::binary) << text;
        std::filesystem::last_write_time(path, std::filesystem::file_time_type(std::chrono::seconds(++date_)));

        return path;
    }

    [[nodiscard]] std::string read(const std::string& name) const
    {
        std::ifstream in(directory_ / name, std::ios::binary);
        std::ostringstream text;
        text << in.rdbuf();

        return text.str();
    }

  private:
    std::filesystem::path directory_;
    int date_ = 1'000'000;
};

// --------------------------------------------------------------------------
inline demo::HostOptions options_of(const std::filesystem::path& layout)
{
    demo::HostOptions options;
    options.input = layout;

    return options;
}

// --------------------------------------------------------------------------
// Document drawn once, as by a frame of the editor.
// --------------------------------------------------------------------------
struct Drawn
{
    demo::HostOptions options;
    demo::Host host;
    editor::Document document;

    explicit Drawn(const std::filesystem::path& layout)
        : options(options_of(layout)), host(options, demo::load_fonts(options, {})), document(host, options)
    {
        draw();
    }

    void draw()
    {
        std::ostringstream out;
        sle::SvgPainter painter(out, {200, 200}, {});
        host.draw(painter, {0, 0, 200, 200}, 1.0f);
        document.update_nodes();
    }
};

}   // namespace editor::test
