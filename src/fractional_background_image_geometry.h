#pragma once

#include "fractional_background_repeat_geometry.h"
#include "background_image_geometry.h"
#include "background_repeat_geometry.h"
#include "fractional_sampling_geometry.h"

#include <array>
#include <cstddef>
#include <string>

namespace jellyframe::detail {

struct FractionalBackgroundImageTile {
    Rect sampling_rect;
    std::string packet;
};

inline constexpr std::size_t kMaximumFractionalBackgroundTiles = 64;

struct FractionalBackgroundImagePlan {
    std::array<FractionalBackgroundImageTile, kMaximumFractionalBackgroundTiles> tiles{};
    std::size_t count = 0;
};

enum class FractionalBackgroundImageStatus : std::uint8_t {
    Ready, Empty, InvalidGeometry, MissingIntrinsicSize, Limit
};

FractionalBackgroundImageStatus plan_fractional_background_image(
    const BackgroundImageGeometryRequest& image,
    BackgroundAxisRepeat repeat_x, BackgroundAxisRepeat repeat_y,
    std::size_t max_tiles, FractionalBackgroundImagePlan& output);

} // namespace jellyframe::detail
