#include <sle/internal/path_text.hpp>

#ifdef _WIN32
#include <sle/font_metrics.hpp>
#endif

namespace sle {

// --------------------------------------------------------------------------
std::string to_utf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();

    return {text.begin(), text.end()};
}

// --------------------------------------------------------------------------
std::string to_generic_utf8(const std::filesystem::path& path)
{
    const std::u8string text = path.generic_u8string();

    return {text.begin(), text.end()};
}

// --------------------------------------------------------------------------
std::filesystem::path path_from_utf8(const std::string_view text)
{
#ifdef _WIN32
    return utf8_decode(text);
#else
    return text;   // bytes of the name, whatever they are
#endif
}

}   // namespace sle
