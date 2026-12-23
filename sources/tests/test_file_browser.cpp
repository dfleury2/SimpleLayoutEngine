// Content of the file dialog, without its drawing (file_browser.hpp).
#include <sle/internal/file_browser.hpp>

#include "temporary_directory.hpp"

#include <doctest/doctest.h>

#include <filesystem>
#include <string>
#include <vector>

using namespace sle;
using sle::test::TemporaryDirectory;

namespace {

// --------------------------------------------------------------------------
std::vector<std::string> names(const FileBrowser& browser)
{
    std::vector<std::string> result;
    for (const FileEntry& entry : browser.entries()) {
        result.push_back(entry.name);
    }

    return result;
}

// --------------------------------------------------------------------------
std::size_t index_of(const FileBrowser& browser, const std::string& name)
{
    const std::vector<std::string> all = names(browser);

    return std::size_t(std::ranges::find(all, name) - all.begin());
}

// --------------------------------------------------------------------------
// Two directories and four files.
// --------------------------------------------------------------------------
void fill(const TemporaryDirectory& directory)
{
    directory.add_directory("sub");
    directory.add_directory("Alpha");
    directory.add_file("take 10.txt", "0123456789");
    directory.add_file("take 2.TXT", "01234");
    directory.add_file("image.png", "0123456");
    directory.add_file("notes");
}

// --------------------------------------------------------------------------
FileDialogOptions options_in(const TemporaryDirectory& directory)
{
    return {
        .title = {},
        .directory = directory.path(),
        .file_name = {},
        .filters = {{.name = "All", .extensions = {}}, {.name = "Text", .extensions = {".txt"}}},
    };
}

using Names = std::vector<std::string>;

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("fold_case: ASCII and Latin-1 letters")
{
    CHECK_EQ(fold_case("Été À Ça 12"), "été à ça 12");
    CHECK_EQ(fold_case("×Ω"), "×Ω");   // multiplication sign, Greek
}

// --------------------------------------------------------------------------
TEST_CASE("compare_names: without case, numbers by value")
{
    CHECK_LT(compare_names("take 2", "Take 10"), 0);
    CHECK_LT(compare_names("a", "B"), 0);
    CHECK_LT(compare_names("a", "ab"), 0);
    CHECK_LT(compare_names("a9b", "a10"), 0);
    CHECK_GT(compare_names("b", "a10"), 0);
    CHECK_EQ(compare_names("File 007", "file 7"), 0);
    CHECK_EQ(compare_names("0", "00"), 0);
}

// --------------------------------------------------------------------------
TEST_CASE("texts of the columns")
{
    FileEntry entry = {.path = "a/image.png", .name = "image.png"};
    CHECK_EQ(type_text(entry), "PNG file");
    CHECK_EQ(modified_text(entry), "");

    const auto size = [&](const std::uintmax_t bytes) {
        entry.size = bytes;
        return size_text(entry);
    };
    CHECK_EQ(size(0), "0 B");
    CHECK_EQ(size(1023), "1023 B");
    CHECK_EQ(size(2058), "2.01 KB");
    CHECK_EQ(size(20 * 1024), "20.0 KB");
    CHECK_EQ(size(300 * 1024), "300 KB");
    CHECK_EQ(size(5 * 1024 * 1024), "5.00 MB");

    CHECK_EQ(type_text({.path = "a/notes"}), "File");
    CHECK_EQ(type_text({.path = "a/b.c", .directory = true}), "Folder");
    CHECK_EQ(size_text({.path = "a/b.c", .directory = true}), "");
}

// --------------------------------------------------------------------------
TEST_CASE("matches_filter: one of the extensions, without case")
{
    const FileFilter images = {.name = "Images", .extensions = {".png", ".JPG"}};
    CHECK(matches_filter("a.PNG", images));
    CHECK(matches_filter("a.jpg", images));
    CHECK_FALSE(matches_filter("a.txt", images));
    CHECK_FALSE(matches_filter("png", images));
    CHECK(matches_filter("a.txt", {.name = "All", .extensions = {}}));
}

// --------------------------------------------------------------------------
TEST_CASE("path_steps: from the root")
{
    const std::filesystem::path root = std::filesystem::current_path().root_path();
    CHECK_EQ(path_steps(root), std::vector{root});
    CHECK_EQ(path_steps(root / "a" / "b"), std::vector{root, root / "a", root / "a" / "b"});
}

// --------------------------------------------------------------------------
TEST_CASE("list_directory: sizes and dates, error of an unknown directory")
{
    const TemporaryDirectory directory;
    directory.add_file("a.txt", "12345");
    const FileListing listing = list_directory(directory.path());
    CHECK(listing.error.empty());
    REQUIRE_EQ(listing.entries.size(), 1);
    CHECK_EQ(listing.entries[0].size, 5);

    // Written just now.
    constexpr double kMinute = 60;
    CHECK_LT(std::abs(std::difftime(std::time(nullptr), listing.entries[0].modified)), kMinute);
    CHECK_EQ(modified_text(listing.entries[0]).size(), std::string("2026-12-20 13:14").size());

    CHECK_FALSE(list_directory(directory.path() / "missing").error.empty());
}

// --------------------------------------------------------------------------
TEST_CASE("FileBrowser: sort, directories first in both orders")
{
    const TemporaryDirectory directory;
    fill(directory);
    FileBrowser browser(FileDialogMode::Open, options_in(directory));
    CHECK_EQ(names(browser), Names{"Alpha", "sub", "image.png", "notes", "take 2.TXT", "take 10.txt"});

    browser.sort_by(FileColumn::Name);
    CHECK(browser.descending());
    CHECK_EQ(names(browser), Names{"sub", "Alpha", "take 10.txt", "take 2.TXT", "notes", "image.png"});

    browser.sort_by(FileColumn::Size);
    CHECK_FALSE(browser.descending());
    CHECK_EQ(names(browser), Names{"Alpha", "sub", "notes", "take 2.TXT", "image.png", "take 10.txt"});

    browser.sort_by(FileColumn::Type);
    CHECK_EQ(names(browser), Names{"Alpha", "sub", "notes", "image.png", "take 2.TXT", "take 10.txt"});
}

// --------------------------------------------------------------------------
TEST_CASE("FileBrowser: search, filter, selection found again")
{
    const TemporaryDirectory directory;
    fill(directory);
    FileBrowser browser(FileDialogMode::Open, options_in(directory));
    browser.select(index_of(browser, "take 10.txt"));

    browser.search("TAKE");
    CHECK_EQ(names(browser), Names{"take 2.TXT", "take 10.txt"});
    CHECK_EQ(browser.selected(), 1);
    browser.search("");

    // The directories are not filtered.
    browser.choose_filter(1);
    CHECK_EQ(names(browser), Names{"Alpha", "sub", "take 2.TXT", "take 10.txt"});
    CHECK_EQ(browser.selected(), 3);
    browser.choose_filter(7);
    CHECK_EQ(browser.filter(), 1);
}

// --------------------------------------------------------------------------
TEST_CASE("FileBrowser: history, parent, directory that cannot be read")
{
    const TemporaryDirectory directory;
    fill(directory);
    FileBrowser browser(FileDialogMode::Open, options_in(directory));
    CHECK_FALSE(browser.can_go_back());

    CHECK(browser.go_to(directory.path() / "sub"));
    CHECK(browser.entries().empty());
    browser.go_up();
    CHECK_EQ(browser.directory(), directory.path());
    browser.go_back();
    CHECK_EQ(browser.directory(), directory.path() / "sub");
    CHECK(browser.can_go_forward());
    browser.go_forward();
    CHECK_EQ(browser.directory(), directory.path());

    // A new move forgets the way forward.
    browser.go_back();
    browser.go_to(directory.path() / "Alpha");
    CHECK_FALSE(browser.can_go_forward());

    CHECK_FALSE(browser.go_to(directory.path() / "missing"));
    CHECK_EQ(browser.directory(), directory.path() / "Alpha");
    CHECK_FALSE(browser.message().empty());

    // The root has no parent; a separator at the end changes nothing.
    browser.go_to(directory.path().root_path());
    CHECK_FALSE(browser.can_go_up());
    browser.go_to(directory.path() / "sub" / "");
    CHECK_EQ(browser.directory(), directory.path() / "sub");
}

// --------------------------------------------------------------------------
TEST_CASE("FileBrowser: unknown first directory, the current one")
{
    const FileBrowser browser(FileDialogMode::Open, {.title = {}, .directory = "nowhere/at/all", .file_name = {}, .filters = {}});
    CHECK_EQ(browser.directory(), std::filesystem::current_path());
    CHECK(browser.message().empty());
    REQUIRE_EQ(browser.filters().size(), 1);
    CHECK(browser.filters()[0].extensions.empty());
}

// --------------------------------------------------------------------------
TEST_CASE("FileBrowser: open a selected or typed file, enter a directory")
{
    const TemporaryDirectory directory;
    fill(directory);
    directory.add_file(std::filesystem::path("sub") / "inner.txt");
    FileBrowser browser(FileDialogMode::Open, options_in(directory));

    browser.accept();   // no name
    CHECK(browser.chosen().empty());
    browser.type_name("missing.txt");
    browser.accept();
    CHECK(browser.chosen().empty());
    CHECK_NE(browser.message().find("missing.txt"), std::string::npos);

    // A directory, selected or typed, is shown.
    browser.select(index_of(browser, "sub"));
    CHECK(browser.directory_selected());
    CHECK(browser.message().empty());
    browser.accept();
    CHECK_EQ(browser.directory(), directory.path() / "sub");
    browser.type_name("..");
    browser.accept();
    CHECK_EQ(browser.directory(), directory.path());
    CHECK(browser.name().empty());
    CHECK(browser.chosen().empty());

    browser.type_name("sub/inner.txt");
    browser.accept();
    CHECK_EQ(browser.chosen(), directory.path() / "sub" / "inner.txt");

    FileBrowser other(FileDialogMode::Open, options_in(directory));
    other.select(index_of(other, "image.png"));
    CHECK_EQ(other.name(), "image.png");
    other.accept();
    CHECK_EQ(other.chosen(), directory.path() / "image.png");
}

// --------------------------------------------------------------------------
TEST_CASE("FileBrowser: save, extension of the filter, file to replace")
{
    const TemporaryDirectory directory;
    fill(directory);
    FileDialogOptions options = options_in(directory);
    options.file_name = "new";
    FileBrowser browser(FileDialogMode::Save, options);
    browser.choose_filter(1);
    browser.accept();
    CHECK_EQ(browser.chosen(), directory.path() / "new.txt");

    // An existing file is replaced once the user has agreed.
    FileBrowser replacing(FileDialogMode::Save, options);
    replacing.type_name("image.png");
    replacing.accept();
    CHECK(replacing.chosen().empty());
    CHECK_EQ(replacing.to_replace(), directory.path() / "image.png");
    replacing.confirm_replace(false);
    CHECK(replacing.to_replace().empty());
    CHECK(replacing.chosen().empty());
    replacing.accept();
    replacing.confirm_replace(true);
    CHECK_EQ(replacing.chosen(), directory.path() / "image.png");

    FileBrowser nowhere(FileDialogMode::Save, options);
    nowhere.type_name("missing/new.txt");
    nowhere.accept();
    CHECK(nowhere.chosen().empty());
    CHECK_FALSE(nowhere.message().empty());
}

// --------------------------------------------------------------------------
TEST_CASE("FileBrowser: new directory, selected")
{
    const TemporaryDirectory directory;
    fill(directory);
    FileBrowser browser(FileDialogMode::Save, options_in(directory));
    CHECK(browser.create_directory("Été"));
    CHECK(browser.directory_selected());
    CHECK_EQ(browser.entries()[*browser.selected()].name, "Été");

    for (const char* const name : {"", "..", "a/b", "sub"}) {
        CAPTURE(name);
        CHECK_FALSE(browser.create_directory(name));
        CHECK_FALSE(browser.message().empty());
    }
}
