#include "fractional_background_image_geometry.h"

#include <algorithm>
#include <limits>

namespace jellyframe::detail {
namespace {
bool valid_repeat(BackgroundAxisRepeat repeat) noexcept {
    return repeat == BackgroundAxisRepeat::NoRepeat || repeat == BackgroundAxisRepeat::Repeat ||
        repeat == BackgroundAxisRepeat::Space || repeat == BackgroundAxisRepeat::Round;
}

BackgroundRepeatAxisMode repeat_mode(BackgroundAxisRepeat repeat) noexcept {
    switch (repeat) {
    case BackgroundAxisRepeat::NoRepeat: return BackgroundRepeatAxisMode::NoRepeat;
    case BackgroundAxisRepeat::Repeat: return BackgroundRepeatAxisMode::Repeat;
    case BackgroundAxisRepeat::Space: return BackgroundRepeatAxisMode::Space;
    case BackgroundAxisRepeat::Round: return BackgroundRepeatAxisMode::Round;
    }
    return static_cast<BackgroundRepeatAxisMode>(255);
}

BackgroundRational positioned_origin(int origin, int extent, BackgroundRational tile,
                                     std::int32_t percent) noexcept {
    BackgroundRational free_space, offset, result;
    if (!background_rational_subtract({extent, 1}, tile, free_space) ||
        !background_rational_multiply(free_space, {percent, 100000}, offset) ||
        !background_rational_add({origin, 1}, offset, result)) return {0, 0};
    return result;
}

bool valid_rational(BackgroundRational value) noexcept {
    return background_rational_valid(value);
}

bool encode_tile(BackgroundRational x, BackgroundRational y,
                 BackgroundRational width, BackgroundRational height,
                 Rect& anchor, std::string& packet) noexcept {
    BackgroundRational right, bottom, offset_x, offset_y;
    std::int64_t left_edge = 0, top_edge = 0, right_edge = 0, bottom_edge = 0;
    if (!background_rational_floor(x, left_edge) ||
        !background_rational_floor(y, top_edge) ||
        !background_rational_add(x, width, right) ||
        !background_rational_add(y, height, bottom) ||
        !background_rational_ceil(right, right_edge) ||
        !background_rational_ceil(bottom, bottom_edge) ||
        left_edge < std::numeric_limits<int>::min() ||
        left_edge > std::numeric_limits<int>::max() ||
        top_edge < std::numeric_limits<int>::min() ||
        top_edge > std::numeric_limits<int>::max() ||
        right_edge <= left_edge || bottom_edge <= top_edge ||
        right_edge > left_edge + std::numeric_limits<int>::max() ||
        bottom_edge > top_edge + std::numeric_limits<int>::max() ||
        !background_rational_subtract(x, {left_edge, 1}, offset_x) ||
        !background_rational_subtract(y, {top_edge, 1}, offset_y)) return false;

    const Rect candidate{static_cast<int>(left_edge), static_cast<int>(top_edge),
        static_cast<int>(right_edge - left_edge), static_cast<int>(bottom_edge - top_edge)};
    std::string packet_candidate;
    if (offset_x.numerator != 0 || offset_y.numerator != 0 ||
        width.denominator != 1 || height.denominator != 1) {
        const FractionalSampling sampling{
            {offset_x.numerator, offset_x.denominator},
            {offset_y.numerator, offset_y.denominator},
            {width.numerator, width.denominator},
            {height.numerator, height.denominator}};
        Rect support;
        if (!fractional_sampling_bounds(candidate, sampling, support) ||
            !encode_fractional_sampling(sampling, packet_candidate)) return false;
    }
    anchor = candidate;
    packet = std::move(packet_candidate);
    return true;
}
} // namespace

FractionalBackgroundImageStatus plan_fractional_background_image(
    const BackgroundImageGeometryRequest& request,
    BackgroundAxisRepeat repeat_x, BackgroundAxisRepeat repeat_y,
    std::size_t max_tiles, FractionalBackgroundImagePlan& output) {
    using Status = FractionalBackgroundImageStatus;
    if (!valid_repeat(repeat_x) || !valid_repeat(repeat_y) ||
        request.positioning_area.width < 0 ||
        request.positioning_area.height < 0 || request.painting_area.width < 0 ||
        request.painting_area.height < 0 || request.position_x_percent_q1000 < 0 ||
        request.position_x_percent_q1000 > 100000 ||
        request.position_y_percent_q1000 < 0 || request.position_y_percent_q1000 > 100000)
        return Status::InvalidGeometry;
    if (max_tiles == 0) return Status::Limit;
    if (request.positioning_area.width == 0 || request.positioning_area.height == 0 ||
        request.painting_area.width == 0 || request.painting_area.height == 0) return Status::Empty;

    BackgroundRational width{request.positioning_area.width, 1};
    BackgroundRational height{request.positioning_area.height, 1};
    const bool intrinsic_size = request.intrinsic_size_known &&
        request.intrinsic_width > 0 && request.intrinsic_height > 0;
    if (request.size_mode == BackgroundImageSizeMode::Stretch) {
        if (request.intrinsic_size_known && !intrinsic_size) return Status::InvalidGeometry;
    } else if (request.size_mode == BackgroundImageSizeMode::Intrinsic) {
        if (!intrinsic_size) return Status::MissingIntrinsicSize;
        width = {request.intrinsic_width, 1};
        height = {request.intrinsic_height, 1};
    } else {
        if (!intrinsic_size) return Status::MissingIntrinsicSize;
        BackgroundRational scale_x, scale_y;
        int comparison = 0;
        if (!background_rational_divide({request.positioning_area.width, 1},
                                        {request.intrinsic_width, 1}, scale_x) ||
            !background_rational_divide({request.positioning_area.height, 1},
                                        {request.intrinsic_height, 1}, scale_y) ||
            !background_rational_compare(scale_x, scale_y, comparison)) return Status::Limit;
        const bool cover = request.size_mode == BackgroundImageSizeMode::Cover;
        const auto scale = (cover ? comparison >= 0 : comparison <= 0) ? scale_x : scale_y;
        if (!background_rational_multiply({request.intrinsic_width, 1}, scale, width) ||
            !background_rational_multiply({request.intrinsic_height, 1}, scale, height))
            return Status::Limit;
    }
    if (!valid_rational(width) || !valid_rational(height) ||
        width.numerator <= 0 || height.numerator <= 0) return Status::Empty;

    const auto initial_width = width;
    const auto initial_height = height;
    const bool round_x = repeat_x == BackgroundAxisRepeat::Round;
    const bool round_y = repeat_y == BackgroundAxisRepeat::Round;
    std::uint64_t round_count = 0;
    if (round_x) {
        const auto status = background_repeat_round_tile(
            {request.positioning_area.width, 1}, width, width, round_count);
        if (status == BackgroundRepeatGeometryResult::Empty) return Status::Empty;
        if (status != BackgroundRepeatGeometryResult::Ready) return Status::Limit;
    }
    if (round_y) {
        const auto status = background_repeat_round_tile(
            {request.positioning_area.height, 1}, height, height, round_count);
        if (status == BackgroundRepeatGeometryResult::Empty) return Status::Empty;
        if (status != BackgroundRepeatGeometryResult::Ready) return Status::Limit;
    }
    const auto x = positioned_origin(request.positioning_area.x, request.positioning_area.width,
                                    width, request.position_x_percent_q1000);
    const auto y = positioned_origin(request.positioning_area.y, request.positioning_area.height,
                                    height, request.position_y_percent_q1000);
    if (!valid_rational(x) || !valid_rational(y)) return Status::Limit;

    // In the current experimental parity slice, object-position is resolved
    // against the rounded-axis tile before the opposite auto axis is restored.
    if (request.size_mode == BackgroundImageSizeMode::Intrinsic && round_x != round_y) {
        const auto status = round_x
            ? background_repeat_scale_auto_axis(width, initial_width, initial_height, height)
            : background_repeat_scale_auto_axis(height, initial_height, initial_width, width);
        if (status != BackgroundRepeatGeometryResult::Ready) return Status::Limit;
    }

    BackgroundRepeatAxisPlan x_plan, y_plan;
    const auto x_status = plan_background_repeat_axis({
        repeat_mode(repeat_x), {request.positioning_area.x, 1},
        {request.positioning_area.width, 1}, {request.painting_area.x, 1},
        {request.painting_area.width, 1}, width, x}, x_plan, max_tiles);
    const auto y_status = plan_background_repeat_axis({
        repeat_mode(repeat_y), {request.positioning_area.y, 1},
        {request.positioning_area.height, 1}, {request.painting_area.y, 1},
        {request.painting_area.height, 1}, height, y}, y_plan, max_tiles);
    if (x_status == BackgroundRepeatGeometryResult::Empty ||
        y_status == BackgroundRepeatGeometryResult::Empty) return Status::Empty;
    if (x_status != BackgroundRepeatGeometryResult::Ready ||
        y_status != BackgroundRepeatGeometryResult::Ready) return Status::Limit;
    if (x_plan.count == 0 || y_plan.count == 0) return Status::Empty;
    if (x_plan.count > max_tiles || y_plan.count > max_tiles ||
        x_plan.count > max_tiles / y_plan.count ||
        x_plan.count * y_plan.count > kMaximumFractionalBackgroundTiles)
        return Status::Limit;

    FractionalBackgroundImagePlan candidate;
    auto tile_y = y_plan.start;
    for (std::uint64_t row = 0; row < y_plan.count; ++row) {
        auto tile_x = x_plan.start;
        for (std::uint64_t column = 0; column < x_plan.count; ++column) {
            auto& tile = candidate.tiles[candidate.count];
            if (!encode_tile(tile_x, tile_y, x_plan.tile, y_plan.tile,
                             tile.sampling_rect, tile.packet)) return Status::Limit;
            ++candidate.count;
            if (column + 1 < x_plan.count &&
                !background_rational_add(tile_x, x_plan.step, tile_x)) return Status::Limit;
        }
        if (row + 1 < y_plan.count &&
            !background_rational_add(tile_y, y_plan.step, tile_y)) return Status::Limit;
    }
    output = std::move(candidate);
    return Status::Ready;
}
} // namespace jellyframe::detail
