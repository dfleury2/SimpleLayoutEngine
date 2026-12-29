// Unit tests of image.hpp, and of the images loaded by an Engine: by the host, or named by a layout.
#include "image_file.hpp"
#include "recording_log.hpp"

#include <sle/engine.hpp>
#include <sle/painter.hpp>

#include <doctest/doctest.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace sle;

namespace {

// --------------------------------------------------------------------------
// Images drawn.
// --------------------------------------------------------------------------
class RecordingPainter final : public Painter
{
  public:
    void rect(const Rect&, const Fill&, const Stroke&, const Corners&) override {}
    void circle(Vec2, float, const Fill&, const Stroke&) override {}
    void path(std::span<const PathCmd>, const Fill&, const Stroke&) override {}
    void text(Vec2, const Font&, Color, std::string_view) override {}
    void image(const ImageFile& image, const ImageFill& fill) override { images.emplace_back(&image, fill); }
    void push_clip(const Rect&) override {}
    void pop_clip() override {}

    std::vector<std::pair<const ImageFile*, ImageFill>> images;
};

// --------------------------------------------------------------------------
bool contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

// --------------------------------------------------------------------------
// The test image as a file of the memory tree.
// --------------------------------------------------------------------------
std::string source_text()
{
    const auto bytes = test::image_bytes();

    return {bytes.begin(), bytes.end()};
}

}   // namespace

TEST_SUITE("image")
{
    // ----------------------------------------------------------------------
    TEST_CASE("ImageFile: size and pixels of a PNG file")
    {
        const ImagePtr image = test::image();
        CHECK_EQ(image->width(), 4);
        CHECK_EQ(image->height(), 2);
        CHECK_EQ(image->bytes(), test::image_bytes());
        CHECK_EQ(image->name(), "four-by-two.png");

        // Red, then green; the second row at half opacity.
        const std::vector<std::uint8_t>& pixels = image->pixels();
        REQUIRE_EQ(pixels.size(), 4 * 2 * 4);
        CHECK_EQ(std::vector(pixels.begin(), pixels.begin() + 8), (std::vector<std::uint8_t>{255, 0, 0, 255, 0, 255, 0, 255}));
        CHECK_EQ(pixels.back(), 128);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("ImageFile: bytes that are not a PNG image")
    {
        CHECK_THROWS_AS(ImageFile::from_bytes({}, "empty.png"), std::runtime_error);
        CHECK_THROWS_AS(ImageFile::from_bytes({'n', 'o'}, "text.png"), std::runtime_error);

        // Truncated file.
        auto bytes = test::image_bytes();
        bytes.resize(bytes.size() / 2);
        CHECK_THROWS_AS(ImageFile::from_bytes(std::move(bytes), "cut.png"), std::runtime_error);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Engine: images loaded by the host, from a file and from bytes")
    {
        const auto log = std::make_shared<test::RecordingLog>();
        Engine engine({}, log);
        CHECK_MESSAGE(engine.load_image_file("logo", test::image_path()), log->take_text());
        CHECK(engine.load_image_data("cover", test::image_bytes()));
        CHECK(engine.load_text("Row #main { Image { image: logo; } Image { image: \"cover\"; } }"));
        CHECK_EQ(log->take_text(), "");

        // Failures, with a diagnostic; the image already loaded is kept.
        CHECK_FALSE(engine.load_image_file("logo", "missing.png"));
        CHECK(contains(log->take_text(), "image not found: missing.png"));
        CHECK_FALSE(engine.load_image_data("cover", {'n', 'o'}));
        CHECK(contains(log->take_text(), "not a PNG image"));
        CHECK_FALSE(engine.load_image_data("", test::image_bytes()));
        CHECK(contains(log->take_text(), "image without a name"));
        RecordingPainter painter;
        engine.draw("main", {0, 0, 100, 100}, {}, painter);
        CHECK_EQ(painter.images.size(), 2);
        CHECK_EQ(log->take_text(), "");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Engine: an image loaded again under its name replaces the previous one from the next draw on")
    {
        Engine engine;
        REQUIRE(engine.load_image_data("logo", test::image_bytes()));
        REQUIRE(engine.load_text("Row #main { Image { image: logo; } }"));
        RecordingPainter before;
        engine.draw("main", {0, 0, 100, 100}, {}, before);
        const ImagePtr kept = before.images.at(0).first->shared_from_this();
        REQUIRE(engine.load_image_data("logo", test::image_bytes()));
        RecordingPainter after;
        engine.draw("main", {0, 0, 100, 100}, {}, after);
        CHECK_NE(after.images.at(0).first, kept.get());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Engine: a name written in the layout must be loaded, a name of the data may come later")
    {
        const auto log = std::make_shared<test::RecordingLog>();
        Engine engine({}, log);
        CHECK_FALSE(engine.load_text("Row #main { Image { image: logo; } }"));
        CHECK(contains(log->take_text(), "no image loaded under the name 'logo'"));
        CHECK_FALSE(engine.load_text("Row #main { Image { image: \"logo.png\"; } }"));
        CHECK(contains(log->take_text(), "write image(\"logo.png\")"));

        // From the data: a warning and nothing drawn, then the image.
        const nlohmann::json data = {{"cover", "one"}};
        REQUIRE(engine.load_text("Row #main { Image { image: $cover; } }"));
        RecordingPainter unknown;
        engine.draw("main", {0, 0, 100, 100}, data, unknown);
        CHECK(unknown.images.empty());
        CHECK(contains(log->take_text(), "no image loaded under the name 'one'"));
        REQUIRE(engine.load_image_data("one", test::image_bytes()));
        RecordingPainter known;
        engine.draw("main", {0, 0, 100, 100}, data, known);
        CHECK_EQ(known.images.size(), 1);
        CHECK_EQ(log->take_text(), "");

        // null: nothing, without a warning.
        RecordingPainter none;
        engine.draw("main", {0, 0, 100, 100}, {{"cover", nullptr}}, none);
        CHECK(none.images.empty());
        CHECK_EQ(log->take_text(), "");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("markup: the background image of the style of a tag is ignored, with a warning")
    {
        const auto log = std::make_shared<test::RecordingLog>();
        Engine engine({}, log);
        engine.add_source("logo.png", source_text());
        REQUIRE(engine.load_text("style key { background: image(\"logo.png\") #ff0000; }"
                                 "Row #main { Label { text: \"<key>a</key>\"; markup: true; } }"));
        RecordingPainter painter;
        engine.draw("main", {0, 0, 100, 100}, {}, painter);
        CHECK(painter.images.empty());
        CHECK(contains(log->take_text(), "markup: background image of the tag 'key' ignored"));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("image(): file relative to the file that contains it, read once, carried by a variable and a parameter")
    {
        const auto log = std::make_shared<test::RecordingLog>();
        Engine engine({}, log);
        engine.add_source("shared/logo.png", source_text());
        engine.add_source("shared/theme.layout", "$logo = image(\"logo.png\");");
        const bool ok = engine.load_text(R"L(
import "shared/theme.layout";

component Cover($picture) {
    Image { image: $picture; }
}

Row #main {
    background-image: $logo;
    Image { image: image("shared/logo.png"); }
    Cover { picture: $logo; }
}
)L");
        REQUIRE_MESSAGE(ok, log->take_text());
        RecordingPainter painter;
        engine.draw("main", {0, 0, 100, 100}, {}, painter);
        CHECK_EQ(log->take_text(), "");
        REQUIRE_EQ(painter.images.size(), 3);
        CHECK_EQ(painter.images[0].first, painter.images[1].first);
        CHECK_EQ(painter.images[1].first, painter.images[2].first);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("image(): a file found nowhere, an absolute path and an invalid file are errors on loading")
    {
        const auto log = std::make_shared<test::RecordingLog>();
        Engine engine({}, log);
        engine.add_source("text.png", "not an image");
        CHECK_FALSE(engine.load_text("Row #main { Image { image: image(\"missing.png\"); } }", "a.layout"));
        CHECK(contains(log->take_text(), "a.layout:1:28: error: image not found: missing.png (searched: memory:missing.png)"));
        CHECK_FALSE(engine.load_text("Row #main { Image { image: image(\"text.png\"); } }"));
        CHECK(contains(log->take_text(), "not a PNG image"));
        CHECK_FALSE(engine.load_text("Row #main { Image { image: image(\"/logo.png\"); } }"));
        CHECK(contains(log->take_text(), "absolute path of an image"));
        CHECK_FALSE(engine.load_text("Row #main { Image { image: image(\"{$name}.png\"); } }"));
        CHECK(contains(log->take_text(), "string without interpolation expected"));
    }
}
