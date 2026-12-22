#pragma once

#include <sle/image.hpp>

#include <imgui.h>

#include <cstdint>
#include <memory>
#include <vector>

// Textures of the images drawn by ImGuiPainter.
namespace sle {

// --------------------------------------------------------------------------
// Pixels of a texture made from an image, and the number of copies of the image that they hold on each axis.
// --------------------------------------------------------------------------
struct TexturePixels
{
    int width = 0;
    int height = 0;
    int across = 1;
    int down = 1;
    std::vector<std::uint8_t> rgba;
};

// --------------------------------------------------------------------------
// Halvings of an image before it is drawn in `drawn` output pixels: the renderers of ImGui have no mipmaps, and an image
// reduced by more than half would sparkle.
// --------------------------------------------------------------------------
[[nodiscard]] int reduction_level(const ImageFile& image, ImVec2 drawn);

// --------------------------------------------------------------------------
// Image divided by two `level` times; if `tiled`, a small one is copied side by side, so that a repeated image needs few
// rectangles.
// --------------------------------------------------------------------------
[[nodiscard]] TexturePixels texture_pixels(const ImageFile& image, int level, bool tiled);

// --------------------------------------------------------------------------
// Textures of one ImGui context, shared by the engines that draw in it. They belong to the context, by its hooks: a
// texture is created by the renderer backend at its first draw, destroyed when it is no longer drawn (image replaced,
// engine destroyed), and the others are released with the context, after the shutdown of its backend.
// --------------------------------------------------------------------------
class ImGuiImages
{
  public:
    // Those of the current context, created at the first call.
    static ImGuiImages& current();

    ImGuiImages() = default;
    ImGuiImages(const ImGuiImages&) = delete;
    ImGuiImages& operator=(const ImGuiImages&) = delete;

    // Texture to draw one copy of `image` in `drawn` output pixels, kept as long as it is drawn.
    struct Texture
    {
        ImTextureRef reference;
        int across = 1;
        int down = 1;
    };
    Texture texture(const ImageFile& image, ImVec2 drawn, bool tiled);

    // Textures held, those being destroyed included.
    [[nodiscard]] std::size_t count() const { return entries_.size(); }

  private:
    struct Entry
    {
        ImagePtr image;
        int level = 0;
        bool tiled = false;
        int across = 1;
        int down = 1;
        int last_frame = 0;   // last frame that drew it
        std::unique_ptr<ImTextureData> data;
    };

    // At the end of each frame: textures no longer drawn given to the backend to be destroyed, then forgotten.
    void release_unused();

    std::vector<Entry> entries_;
};

}   // namespace sle
