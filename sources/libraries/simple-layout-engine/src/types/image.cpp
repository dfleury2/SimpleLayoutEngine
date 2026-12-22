#include <sle/internal/builtin_types.hpp>
#include <sle/internal/image_layout.hpp>
#include <sle/internal/properties.hpp>

#include <algorithm>

namespace sle {

namespace {

// --------------------------------------------------------------------------
Vec2 natural_size(const ImageFile& image, const float k)
{
    return {
        .x = float(image.width()) * k,
        .y = float(image.height()) * k,
    };
}

// --------------------------------------------------------------------------
ImageFit fit_of(const std::string& keyword)
{
    if (keyword == Keyword::cover) {
        return ImageFit::Cover;
    }
    if (keyword == Keyword::fill) {
        return ImageFit::Fill;
    }

    return ImageFit::Contain;
}

}   // namespace

// --------------------------------------------------------------------------
Vec2 ImageType::measure(const Widget& widget, const MeasureContext& context) const
{
    const ImagePtr image = context.image(widget, get(widget, Property::image));

    return image ? natural_size(*image, widget.box.k) : Vec2{};
}

// --------------------------------------------------------------------------
ImageLook ImageType::look(const Widget& widget, const DrawContext& context) const
{
    ImageLook appearance;
    appearance.image = context.image(widget, get(widget, Property::image));
    if (!appearance.image) {
        return appearance;
    }

    // Image in the rectangle; its corners are those of the part that is seen.
    const ImageFit fit = fit_of(get(widget, Property::fit).text());
    const Rect copy = fit_rect(fit, natural_size(*appearance.image, widget.box.k), widget.rect);
    appearance.fill = {
        .copy = copy,
        .repeat_x = false,
        .repeat_y = false,
        .area = intersection(copy, widget.rect),
        .corners = Corners::all(widget.box.rounding),
        .opacity = std::clamp(float(get(widget, Property::opacity).number()), 0.0f, 1.0f),
    };

    return appearance;
}

// --------------------------------------------------------------------------
void ImageType::draw(const Widget& widget, DrawContext& context) const
{
    const ImageLook appearance = look(widget, context);
    if (appearance.image) {
        context.painter().image(*appearance.image, appearance.fill);
    }
}

}   // namespace sle
