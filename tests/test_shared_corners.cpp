#include "app/renderer/shared_corners.hpp"

#include <catch2/catch_test_macros.hpp>

#include <vector>

using namespace snooker::renderer;

TEST_CASE("Corners that are exactly alike are sent to the graphics card once", "[renderer][mesh]") {
    // Two triangles of a square, with a colour as the third number: the last corner is where the first is, but in another colour
    const std::vector<float> list{0, 0, 1, /**/ 1, 0, 1, /**/ 1, 1, 1, /**/ 0, 0, 1, /**/ 1, 1, 1, /**/ 0, 0, 2};
    const SharedCorners s = shareCorners(list, 3);
    CHECK(s.first == std::vector<std::uint32_t>{0, 1, 2, 5});
    CHECK(s.places == std::vector<std::uint16_t>{0, 1, 2, 0, 2, 3});
    CHECK(shareCorners({}, 3).places.empty());
}

TEST_CASE("More different corners than 16 bits can count are left as they are", "[renderer][mesh]") {
    std::vector<float> list;
    for (int i = 0; i < 65536; ++i) list.push_back(static_cast<float>(i));
    list.push_back(3.0f);
    const SharedCorners fits = shareCorners(list, 1);
    CHECK(fits.first.size() == 65536);
    CHECK(fits.places.back() == 3);
    list.push_back(-1.0f);
    CHECK(shareCorners(list, 1).places.empty());
    CHECK(shareCorners(list, 1).first.empty());
}
