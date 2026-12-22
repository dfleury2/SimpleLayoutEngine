#pragma once

// Test image of data/images, for the tests that define SIMPLE_LAYOUT_IMAGE_DIR (CMake).
#include <sle/image.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace sle::test {

// --------------------------------------------------------------------------
inline std::filesystem::path image_path()
{
    return std::filesystem::path(SIMPLE_LAYOUT_IMAGE_DIR) / "four-by-two.png";
}

// --------------------------------------------------------------------------
// 4 x 2 pixels: red, green, blue, white, then four times black at half opacity.
// --------------------------------------------------------------------------
inline std::vector<unsigned char> image_bytes()
{
    std::ifstream in(image_path(), std::ios::binary);
    if (!in) {
        throw std::runtime_error("test image not found");
    }

    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// --------------------------------------------------------------------------
inline ImagePtr image()
{
    return ImageFile::from_bytes(image_bytes(), "four-by-two.png");
}

}   // namespace sle::test
