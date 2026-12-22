#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace sle {

// --------------------------------------------------------------------------
// PNG image, decoded once; shared by the engine, the layouts and the outputs.
// --------------------------------------------------------------------------
class ImageFile : public std::enable_shared_from_this<ImageFile>
{
  public:
    // Throws std::runtime_error if `bytes` is not a PNG image. `name`: for the diagnostics.
    static std::shared_ptr<const ImageFile> from_bytes(std::vector<unsigned char> bytes, std::string name);

    ImageFile(const ImageFile&) = delete;
    ImageFile& operator=(const ImageFile&) = delete;

    [[nodiscard]] const std::vector<unsigned char>& bytes() const { return bytes_; }   // the PNG file
    [[nodiscard]] const std::string& name() const { return name_; }

    // Size in pixels of the image.
    [[nodiscard]] int width() const { return width_; }
    [[nodiscard]] int height() const { return height_; }

    // Pixels from the top left one, row by row: red, green, blue, alpha, not premultiplied.
    [[nodiscard]] const std::vector<std::uint8_t>& pixels() const { return pixels_; }

  private:
    ImageFile(std::vector<unsigned char> bytes, std::string name);

    std::vector<unsigned char> bytes_;
    std::string name_;
    int width_ = 0;
    int height_ = 0;
    std::vector<std::uint8_t> pixels_;
};

// --------------------------------------------------------------------------
using ImagePtr = std::shared_ptr<const ImageFile>;

}   // namespace sle
