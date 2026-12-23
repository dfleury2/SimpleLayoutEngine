#include "file_dialog.hpp"

#include <sle/internal/path_text.hpp>

#include <portable-file-dialogs.h>

#include <string>
#include <vector>

namespace editor {

namespace {

// On Linux, the dialogs are other programs, which may not be installed.
// --------------------------------------------------------------------------
struct Helper : pfd::internal::dialog
{
    [[nodiscard]] bool available() const { return is_zenity() || is_kdialog(); }
};

// --------------------------------------------------------------------------
bool dialog_available()
{
#ifdef _WIN32
    return true;
#else
    return Helper().available();
#endif
}

// --------------------------------------------------------------------------
std::vector<std::string> filters()
{
    return {"SimpleLayout files (*.layout)", "*.layout", "All files", "*"};
}

}   // namespace

// --------------------------------------------------------------------------
struct SystemFileDialog::Impl
{
    std::unique_ptr<pfd::open_file> open;
    std::unique_ptr<pfd::save_file> save;
};

// --------------------------------------------------------------------------
SystemFileDialog::SystemFileDialog() : impl_(std::make_unique<Impl>())
{
}

// --------------------------------------------------------------------------
SystemFileDialog::~SystemFileDialog() = default;

// --------------------------------------------------------------------------
bool SystemFileDialog::ask_open(const std::filesystem::path& directory)
{
    if (!dialog_available()) {
        return false;
    }
    impl_->open =
        std::make_unique<pfd::open_file>("Open a layout", sle::to_utf8(std::filesystem::path(directory).make_preferred()), filters());

    return true;
}

// --------------------------------------------------------------------------
bool SystemFileDialog::ask_save(const std::filesystem::path& proposed)
{
    if (!dialog_available()) {
        return false;
    }
    impl_->save =
        std::make_unique<pfd::save_file>("Save the layout as", sle::to_utf8(std::filesystem::path(proposed).make_preferred()), filters());

    return true;
}

// --------------------------------------------------------------------------
std::optional<std::filesystem::path> SystemFileDialog::answer()
{
    // The window goes on being drawn: no wait here.
    constexpr int kNoWait = 0;
    if (impl_->open && impl_->open->ready(kNoWait)) {
        const std::vector<std::string> chosen = impl_->open->result();
        impl_->open.reset();
        return chosen.empty() ? std::filesystem::path() : sle::path_from_utf8(chosen.front());
    }
    if (impl_->save && impl_->save->ready(kNoWait)) {
        const std::string chosen = impl_->save->result();
        impl_->save.reset();
        return sle::path_from_utf8(chosen);
    }

    return std::nullopt;
}

}   // namespace editor
