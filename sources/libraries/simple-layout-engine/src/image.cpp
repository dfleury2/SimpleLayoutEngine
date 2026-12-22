#include <sle/image.hpp>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include <stb_image.h>

#include <fmt/format.h>

#include <limits>
#include <stdexcept>
#include <utility>

namespace sle {

namespace {

// Channels of a decoded pixel: red, green, blue, alpha.
constexpr int kChannels = 4;

}   // namespace

// --------------------------------------------------------------------------
std::shared_ptr<const ImageFile> ImageFile::from_bytes(std::vector<unsigned char> bytes, std::string name)
{
    return std::shared_ptr<const ImageFile>(new ImageFile(std::move(bytes), std::move(name)));
}

// --------------------------------------------------------------------------
ImageFile::ImageFile(std::vector<unsigned char> bytes, std::string name) : bytes_(std::move(bytes)), name_(std::move(name))
{
    const auto fail = [&](const std::string& reason) { throw std::runtime_error(fmt::format("not a PNG image ({}): {}", reason, name_)); };
    if (bytes_.empty()) {
        fail("empty");
    }
    if (bytes_.size() > std::size_t(std::numeric_limits<int>::max())) {
        fail("too large");
    }

    // Decoded with an alpha channel, whatever the format of the file.
    int file_channels = 0;
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> decoded(
        stbi_load_from_memory(bytes_.data(), int(bytes_.size()), &width_, &height_, &file_channels, kChannels), &stbi_image_free);
    if (!decoded) {
        fail(stbi_failure_reason());
    }
    const std::size_t size = std::size_t(width_) * std::size_t(height_) * kChannels;
    pixels_.assign(decoded.get(), decoded.get() + size);
}

}   // namespace sle
