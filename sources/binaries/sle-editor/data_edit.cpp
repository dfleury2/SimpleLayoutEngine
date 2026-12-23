#include "data_edit.hpp"

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <algorithm>

namespace editor {

namespace {

constexpr const char* kBlanks = " \t\r\n";

// --------------------------------------------------------------------------
// Positions of the values of a JSON text already checked by nlohmann::json, which does not give them.
// --------------------------------------------------------------------------
class DataReader
{
  public:
    // After a byte order mark, which is accepted.
    explicit DataReader(const std::string& text) : text_(text), offset_(text.starts_with("\xEF\xBB\xBF") ? 3 : 0) {}

    DataValue value(const std::string& name, const std::string& path)
    {
        skip_blanks();
        DataValue result;
        result.name = name;
        result.path = path;
        result.range.begin = offset_;
        switch (text_[offset_]) {
            case '{':
                result.kind = DataValue::Kind::Object;
                members(result);
                break;
            case '[':
                result.kind = DataValue::Kind::Array;
                members(result);
                break;
            case '"':
                result.kind = DataValue::Kind::String;
                skip_string();
                break;
            case 't':
            case 'f':
                result.kind = DataValue::Kind::Bool;
                skip_word();
                break;
            case 'n':
                result.kind = DataValue::Kind::Null;
                skip_word();
                break;
            default:
                result.kind = DataValue::Kind::Number;
                skip_word();
        }
        result.range.end = offset_;
        result.member = result.range;

        return result;
    }

  private:
    void skip_blanks() { offset_ = std::min(text_.find_first_not_of(kBlanks, offset_), text_.size()); }
    void skip_word() { offset_ = std::min(text_.find_first_of(",]} \t\r\n", offset_), text_.size()); }

    void skip_string()
    {
        ++offset_;
        while (text_[offset_] != '"') {
            offset_ += text_[offset_] == '\\' ? 2 : 1;
        }
        ++offset_;
    }

    // Members of an object or of an array, up to its closing character.
    void members(DataValue& container)
    {
        const bool is_object = container.kind == DataValue::Kind::Object;
        const char closing = is_object ? '}' : ']';
        ++offset_;
        skip_blanks();
        while (text_[offset_] != closing) {
            const std::size_t begin = offset_;
            const std::string index = std::to_string(container.children.size());
            std::string name = index;
            std::string path = fmt::format("{}[{}]", container.path, index);
            if (is_object) {
                skip_string();
                name = json_content(text_.substr(begin, offset_ - begin));
                path = container.path.empty() ? name : fmt::format("{}.{}", container.path, name);
                skip_blanks();
                ++offset_;   // colon
            }
            DataValue& child = container.children.emplace_back(value(name, path));
            child.member.begin = begin;

            // Next member.
            skip_blanks();
            if (text_[offset_] == ',') {
                ++offset_;
                skip_blanks();
            }
        }
        ++offset_;
    }

    const std::string& text_;
    std::size_t offset_;
};

// --------------------------------------------------------------------------
// Blanks before a byte.
// --------------------------------------------------------------------------
std::string blanks_before(const std::string& text, const std::size_t offset)
{
    const std::size_t begin = text.find_last_not_of(kBlanks, offset - 1) + 1;

    return text.substr(begin, offset - begin);
}

}   // namespace

// --------------------------------------------------------------------------
bool is_data(const std::string& text)
{
    return nlohmann::json::accept(text);
}

// --------------------------------------------------------------------------
std::optional<DataValue> parse_data(const std::string& text)
{
    if (!is_data(text)) {
        return std::nullopt;
    }

    return DataReader(text).value({}, {});
}

// --------------------------------------------------------------------------
std::string json_string(const std::string& content)
{
    // A text typed by the user is UTF-8; otherwise its incorrect bytes are replaced.
    return nlohmann::json(content).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

// --------------------------------------------------------------------------
std::string json_content(const std::string& json)
{
    return nlohmann::json::parse(json).get<std::string>();
}

// --------------------------------------------------------------------------
std::string with_member(const std::string& text, const DataValue& container, const std::string& key, const std::string& value)
{
    const bool is_object = container.kind == DataValue::Kind::Object;
    const std::string member = is_object ? fmt::format("{}: {}", json_string(key), value) : value;
    if (container.children.empty()) {
        return edited(text, {
                                .range =
                                    {
                                        .begin = container.range.begin + 1,
                                        .end = container.range.end - 1,
                                    },
                                .text = is_object ? fmt::format(" {} ", member) : member,
                            });
    }

    // Separated from the last one as that one is from what precedes it.
    const TextRange& last = container.children.back().member;
    const std::string blanks = blanks_before(text, last.begin);
    const bool has_blanks = container.children.size() > 1 || blanks.find('\n') != std::string::npos;

    return edited(text, {
                            .range =
                                {
                                    .begin = last.end,
                                    .end = last.end,
                                },
                            .text = fmt::format(",{}{}", has_blanks ? blanks : " ", member),
                        });
}

// --------------------------------------------------------------------------
std::string without_member(const std::string& text, const DataValue& container, const std::size_t index)
{
    // With the comma before it; the first one, with the comma after it; a single one, with all the blanks.
    const std::vector<DataValue>& children = container.children;
    TextRange range{
        .begin = container.range.begin + 1,
        .end = container.range.end - 1,
    };
    if (index > 0) {
        range = {
            .begin = children[index - 1].member.end,
            .end = children[index].member.end,
        };
    }
    else if (children.size() > 1) {
        range = {
            .begin = children[0].member.begin,
            .end = children[1].member.begin,
        };
    }

    return edited(text, {
                            .range = range,
                            .text = {},
                        });
}

}   // namespace editor
