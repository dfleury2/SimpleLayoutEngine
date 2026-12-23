#pragma once

#include <imgui.h>

#include <cstddef>
#include <string>

namespace editor {

// --------------------------------------------------------------------------
// Field of a std::string, which grows with the text. `hint`: shown while it is empty.
// --------------------------------------------------------------------------
inline bool text_field(const char* label, const std::string& hint, std::string& text)
{
    const auto resize = [](ImGuiInputTextCallbackData* data) {
        if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
            auto& edited = *static_cast<std::string*>(data->UserData);
            edited.resize(static_cast<std::size_t>(data->BufTextLen));
            data->Buf = edited.data();
        }
        return 0;
    };

    return ImGui::InputTextWithHint(label, hint.c_str(), text.data(), text.capacity() + 1, ImGuiInputTextFlags_CallbackResize, resize,
                                    &text);
}

}   // namespace editor
