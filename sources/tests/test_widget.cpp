// Unit tests of internal/widget.hpp: Length.
#include <sle/internal/widget.hpp>

#include <doctest/doctest.h>

#include <cmath>
#include <limits>

using namespace sle;

TEST_SUITE("widget")
{
    // ----------------------------------------------------------------------
    TEST_CASE("Length::resolve")
    {
        constexpr float inf = std::numeric_limits<float>::infinity();
        CHECK_FALSE(Length{}.resolve(100).has_value());
        CHECK_EQ((Length{Length::Kind::Px, 12}.resolve(inf)), 12);
        CHECK_EQ((Length{Length::Kind::Percent, 25}.resolve(200)), 50);
        CHECK_FALSE(Length{Length::Kind::Percent, 25}.resolve(inf).has_value());
    }
}
