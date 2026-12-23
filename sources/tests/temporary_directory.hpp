#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace sle::test {

// --------------------------------------------------------------------------
// Directory of a test, in that of the system, deleted at its end.
// --------------------------------------------------------------------------
class TemporaryDirectory
{
  public:
    TemporaryDirectory()
    {
        static std::atomic<int> count = 0;
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        const std::string name = "sle-test-" + std::to_string(now) + "-" + std::to_string(++count);
        path_ = std::filesystem::canonical(std::filesystem::temp_directory_path()) / name;
        std::filesystem::create_directory(path_);
    }
    ~TemporaryDirectory()
    {
        std::error_code error;
        std::filesystem::remove_all(path_, error);
    }
    TemporaryDirectory(const TemporaryDirectory&) = delete;
    TemporaryDirectory& operator=(const TemporaryDirectory&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const { return path_; }

    void add_file(const std::filesystem::path& name, const std::string& content = "") const
    {
        std::ofstream(path_ / name, std::ios::binary) << content;
    }
    void add_directory(const std::filesystem::path& name) const { std::filesystem::create_directory(path_ / name); }

  private:
    std::filesystem::path path_;
};

}   // namespace sle::test
