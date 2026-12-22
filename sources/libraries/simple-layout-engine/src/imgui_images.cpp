#include <sle/internal/imgui_images.hpp>

#include <imgui_internal.h>

#define STB_IMAGE_RESIZE_IMPLEMENTATION
#define STB_IMAGE_RESIZE_STATIC
#include <stb_image_resize2.h>

#include <algorithm>
#include <cstring>
#include <utility>

namespace sle {

namespace {

// Bytes of a pixel: red, green, blue, alpha.
constexpr int kChannels = 4;

// Size from which a repeated image is not copied in its texture, in pixels.
constexpr int kTiledSize = 128;

// Frames without a draw after which a texture is destroyed.
constexpr int kUnusedFrames = 120;

// --------------------------------------------------------------------------
// Hook of a context for `type`, which receives its ImGuiImages.
// --------------------------------------------------------------------------
void add_hook(const ImGuiContextHookType type, const ImGuiContextHookCallback callback, ImGuiImages* images)
{
    ImGuiContextHook hook;
    hook.Type = type;
    hook.Callback = callback;
    hook.UserData = images;
    ImGui::AddContextHook(ImGui::GetCurrentContext(), &hook);
}

// --------------------------------------------------------------------------
// End of the context: the backend has destroyed its textures.
// --------------------------------------------------------------------------
void on_shutdown(ImGuiContext*, ImGuiContextHook* hook)
{
    delete static_cast<ImGuiImages*>(std::exchange(hook->UserData, nullptr));
}

}   // namespace

// --------------------------------------------------------------------------
int reduction_level(const ImageFile& image, const ImVec2 drawn)
{
    if (drawn.x <= 0 || drawn.y <= 0) {
        return 0;
    }

    // The axis that is the least reduced keeps its details.
    float reduction = std::min(float(image.width()) / drawn.x, float(image.height()) / drawn.y);
    int level = 0;
    while (reduction >= 2) {
        reduction /= 2;
        ++level;
    }

    return level;
}

// --------------------------------------------------------------------------
TexturePixels texture_pixels(const ImageFile& image, const int level, const bool tiled)
{
    // Image reduced, colors weighted by their opacity.
    TexturePixels pixels;
    const int width = std::max(1, image.width() >> level);
    const int height = std::max(1, image.height() >> level);
    std::vector<std::uint8_t> reduced = image.pixels();
    if (level > 0) {
        reduced.resize(std::size_t(width) * std::size_t(height) * kChannels);
        stbir_resize_uint8_srgb(image.pixels().data(), image.width(), image.height(), 0, reduced.data(), width, height, 0, STBIR_RGBA);
    }

    // Copies side by side.
    if (tiled) {
        pixels.across = std::max(1, kTiledSize / width);
        pixels.down = std::max(1, kTiledSize / height);
    }
    pixels.width = width * pixels.across;
    pixels.height = height * pixels.down;
    if (pixels.across == 1 && pixels.down == 1) {
        pixels.rgba = std::move(reduced);
        return pixels;
    }
    const std::ptrdiff_t line = std::ptrdiff_t(width) * kChannels;
    pixels.rgba.reserve(std::size_t(pixels.width) * std::size_t(pixels.height) * kChannels);
    for (int row = 0; row < pixels.height; ++row) {
        const auto first = reduced.begin() + (row % height) * line;
        for (int copy = 0; copy < pixels.across; ++copy) {
            pixels.rgba.insert(pixels.rgba.end(), first, first + line);
        }
    }

    return pixels;
}

// --------------------------------------------------------------------------
ImGuiImages& ImGuiImages::current()
{
    // Already in the hooks of the context.
    for (const ImGuiContextHook& hook : ImGui::GetCurrentContext()->Hooks) {
        if (hook.Callback == &on_shutdown && hook.UserData) {
            return *static_cast<ImGuiImages*>(hook.UserData);
        }
    }

    // Owned by the context from now on (on_shutdown). Unused textures are released before the end of a frame, when ImGui
    // lists again the textures given to the backend.
    auto* images = new ImGuiImages;
    const auto on_end_frame = [](ImGuiContext*, ImGuiContextHook* hook) { static_cast<ImGuiImages*>(hook->UserData)->release_unused(); };
    add_hook(ImGuiContextHookType_EndFramePre, on_end_frame, images);
    add_hook(ImGuiContextHookType_Shutdown, &on_shutdown, images);

    return *images;
}

// --------------------------------------------------------------------------
ImGuiImages::Texture ImGuiImages::texture(const ImageFile& image, const ImVec2 drawn, const bool tiled)
{
    // Texture already made, unless it is being destroyed.
    const int level = reduction_level(image, drawn);
    auto entry = std::ranges::find_if(entries_, [&](const Entry& candidate) {
        const bool same = candidate.image.get() == &image && candidate.level == level && candidate.tiled == tiled;
        return same && !candidate.data->WantDestroyNextFrame;
    });

    // New texture, created by the backend at the end of the frame.
    if (entry == entries_.end()) {
        const TexturePixels pixels = texture_pixels(image, level, tiled);
        auto data = std::make_unique<ImTextureData>();
        data->Create(ImTextureFormat_RGBA32, pixels.width, pixels.height);
        data->UseColors = true;
        std::memcpy(data->GetPixels(), pixels.rgba.data(), pixels.rgba.size());
        ImGui::RegisterUserTexture(data.get());
        entries_.push_back({
            .image = image.shared_from_this(),
            .level = level,
            .tiled = tiled,
            .across = pixels.across,
            .down = pixels.down,
            .last_frame = 0,
            .data = std::move(data),
        });
        entry = std::prev(entries_.end());
    }
    entry->last_frame = ImGui::GetFrameCount();

    return {
        .reference = entry->data->GetTexRef(),
        .across = entry->across,
        .down = entry->down,
    };
}

// --------------------------------------------------------------------------
void ImGuiImages::release_unused()
{
    for (Entry& entry : entries_) {
        if (ImGui::GetFrameCount() - entry.last_frame > kUnusedFrames) {
            entry.data->WantDestroyNextFrame = true;
        }
    }

    // Destroyed by the backend, at its request only.
    std::erase_if(entries_, [](const Entry& entry) {
        const bool destroyed = entry.data->WantDestroyNextFrame && entry.data->Status == ImTextureStatus_Destroyed;
        if (destroyed) {
            ImGui::UnregisterUserTexture(entry.data.get());
        }
        return destroyed;
    });
}

}   // namespace sle
