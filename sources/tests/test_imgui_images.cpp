// Unit tests of internal/imgui_images.hpp: pixels and lifetime of the textures of the images, and their drawing by
// ImGuiPainter, with a renderer backend reduced to the state of the textures.
#include "image_file.hpp"

#include <sle/internal/imgui_images.hpp>
#include <sle/painter_imgui.hpp>

#include <doctest/doctest.h>
#include <imgui.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

using namespace sle;

namespace {

// --------------------------------------------------------------------------
// ImGui context whose backend creates and destroys the textures without a screen.
// --------------------------------------------------------------------------
class Headless
{
  public:
    Headless()
    {
        ImGui::SetCurrentContext(ImGui::CreateContext());
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {200, 200};
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    }
    ~Headless()
    {
        // Shutdown of a renderer backend: the textures of this context only.
        for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) {
            if (texture->RefCount == 1) {
                destroy(*texture);
            }
        }
        ImGui::DestroyContext();
    }
    Headless(const Headless&) = delete;
    Headless& operator=(const Headless&) = delete;

    // Frame that draws with `body`, given the background draw list.
    template <class F>
    void frame(F&& body)
    {
        ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
        ImGui::NewFrame();
        body(*ImGui::GetBackgroundDrawList());
        ImGui::Render();
        for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) {
            if (texture->Status == ImTextureStatus_WantCreate) {
                texture->SetTexID(++last_id_);
                texture->SetStatus(ImTextureStatus_OK);
            }
            else if (texture->Status == ImTextureStatus_WantDestroy && texture->UnusedFrames > 0) {
                destroy(*texture);
            }
        }
    }

  private:
    static void destroy(ImTextureData& texture)
    {
        texture.SetTexID(ImTextureID_Invalid);
        texture.SetStatus(ImTextureStatus_Destroyed);
    }

    ImTextureID last_id_ = 0;
};

}   // namespace

TEST_SUITE("imgui_images")
{
    // ----------------------------------------------------------------------
    TEST_CASE("reduction_level: halvings before the drawing, by the axis that is the least reduced")
    {
        const ImagePtr image = test::image();   // 4 x 2
        CHECK_EQ(reduction_level(*image, {4, 2}), 0);
        CHECK_EQ(reduction_level(*image, {8, 4}), 0);
        CHECK_EQ(reduction_level(*image, {3, 1.5f}), 0);
        CHECK_EQ(reduction_level(*image, {2, 1}), 1);
        CHECK_EQ(reduction_level(*image, {1, 0.5f}), 2);
        CHECK_EQ(reduction_level(*image, {1, 2}), 0);
        CHECK_EQ(reduction_level(*image, {0, 0}), 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("texture_pixels: the image, reduced, or copied side by side")
    {
        const ImagePtr image = test::image();
        const TexturePixels whole = texture_pixels(*image, 0, false);
        CHECK_EQ(whole.width, 4);
        CHECK_EQ(whole.height, 2);
        CHECK_EQ(whole.rgba, image->pixels());

        const TexturePixels reduced = texture_pixels(*image, 5, false);
        CHECK_EQ(reduced.width, 1);
        CHECK_EQ(reduced.height, 1);
        CHECK_EQ(reduced.rgba.size(), 4);

        // Copies: the pixel after the last one of a copy is the first one of the next.
        const TexturePixels tiled = texture_pixels(*image, 0, true);
        CHECK_EQ(tiled.width, 4 * tiled.across);
        CHECK_EQ(tiled.height, 2 * tiled.down);
        CHECK_GT(tiled.across, 1);
        REQUIRE_EQ(tiled.rgba.size(), std::size_t(tiled.width) * std::size_t(tiled.height) * 4);
        const std::vector<std::uint8_t> red = {255, 0, 0, 255};
        CHECK_EQ(std::vector(tiled.rgba.begin() + 16, tiled.rgba.begin() + 20), red);
        const auto third_row = tiled.rgba.begin() + 2 * tiled.width * 4;
        CHECK_EQ(std::vector(third_row, third_row + 4), red);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("ImGuiImages: one texture per image, destroyed when it is no longer drawn, made again if needed")
    {
        const ImagePtr image = test::image();
        Headless context;
        ImGuiImages& images = ImGuiImages::current();
        CHECK_EQ(&images, &ImGuiImages::current());
        const auto use = [&](ImDrawList&) { (void)images.texture(*image, {4, 2}, false); };
        context.frame(use);
        context.frame(use);
        CHECK_EQ(images.count(), 1);

        // No longer drawn: destroyed by the backend, then forgotten.
        for (int frame = 0; frame < 130; ++frame) {
            context.frame([](ImDrawList&) {});
        }
        CHECK_EQ(images.count(), 0);
        context.frame(use);
        CHECK_EQ(images.count(), 1);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("ImGuiImages: a context destroyed with its textures, another one after it")
    {
        const ImagePtr image = test::image();
        for (int window = 0; window < 2; ++window) {
            Headless context;
            context.frame([&](ImDrawList&) { (void)ImGuiImages::current().texture(*image, {4, 2}, false); });
            CHECK_EQ(ImGuiImages::current().count(), 1);
        }

        // The image is only held by the test.
        CHECK_EQ(image.use_count(), 1);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("ImGuiPainter: images drawn in their area, with the coordinates of the texture")
    {
        const ImagePtr image = test::image();
        const auto font = FontFile::load(std::string(SIMPLE_LAYOUT_FONT_DIR) + "/Inter-Regular.ttf");
        Headless context;

        // Vertices added by an image; the painter only uses the fonts for a text.
        const auto vertices = [&](const ImageFill& fill) {
            std::vector<ImDrawVert> added;
            context.frame([&](ImDrawList& list) {
                const ImGuiFonts fonts({{.family = "ui", .file = font}});
                ImGuiPainter painter(list, fonts);
                const int before = list.VtxBuffer.Size;
                painter.image(*image, fill);
                for (int index = before; index < list.VtxBuffer.Size; ++index) {
                    added.push_back(list.VtxBuffer[index]);
                }
            });
            return added;
        };

        // Right half of a copy cut by the area.
        ImageFill fill{
            .copy = {-40, 0, 80, 40},
            .area = {0, 0, 100, 100},
        };
        const auto cut = vertices(fill);
        REQUIRE_EQ(cut.size(), 4);
        CHECK_EQ(cut[0].pos.x, 0);
        CHECK_EQ(cut[0].uv.x, doctest::Approx(0.5f));
        CHECK_EQ(cut[2].pos.x, 40);
        CHECK_EQ(cut[2].uv.x, doctest::Approx(1));

        // Repeated: everything in the area, few rectangles.
        fill.copy = {3, 3, 4, 2};
        fill.repeat_x = true;
        fill.repeat_y = true;
        const auto repeated = vertices(fill);
        CHECK_LE(repeated.size(), 4 * 4);
        for (const ImDrawVert& vertex : repeated) {
            CHECK_GE(vertex.pos.x, 0);
            CHECK_LE(vertex.pos.x, 100);
        }

        // Rounded corners: no vertex at the corner of the area.
        fill = {
            .copy = {0, 0, 100, 100},
            .area = {0, 0, 100, 100},
            .corners = Corners::all(20),
        };
        const auto rounded = vertices(fill);
        CHECK_GT(rounded.size(), 8);
        for (const ImDrawVert& vertex : rounded) {
            CHECK_GT(vertex.pos.x + vertex.pos.y, 5);
        }

        // Invisible.
        fill.opacity = 0;
        CHECK(vertices(fill).empty());
    }
}
