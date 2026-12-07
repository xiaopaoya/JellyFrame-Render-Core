#pragma once

#include "render_core/software_renderer.h"

#define JELLYFRAME_RENDER_CORE_FRACTIONAL_IMAGE_SAMPLING_API_VERSION 1

#define JELLYFRAME_RENDER_CORE_FRACTIONAL_IMAGE_SAMPLING_API_VERSION 1

namespace jellyframe {

struct FractionalImageSamplingAxis {
    int anchor = 0;
    int source_size = 0;
    std::int64_t start = 0;
    std::int64_t step = 0;
    std::int64_t denominator = 1;
};

struct FractionalImageSamplingPlan {
    Rect clip;
    FractionalImageSamplingAxis x, y;
    bool smooth = false;
};

// Preflight the complete command geometry before the caller reads source data.
// Failure preserves output and performs no allocation or target writes.
bool prepare_fractional_image_sampling(const ImagePaintFractionalRequest& request,
    int source_width, int source_height, const FrameBuffer& target,
    FractionalImageSamplingPlan& output) noexcept;

struct FractionalImageAxisSample {
    int first = 0;
    int second = 0;
    unsigned weight = 0;
    bool inside = false;
};

// Sampling accepts arbitrary pixel coordinates safely, but callers should
// normally visit only the admitted plan.clip to avoid unnecessary source reads.
FractionalImageAxisSample sample_fractional_image_axis(
    const FractionalImageSamplingAxis& axis, int pixel, bool smooth) noexcept;

Color filter_fractional_image(Color top_left, Color top_right,
    Color bottom_left, Color bottom_right, unsigned x_weight, unsigned y_weight) noexcept;

template <typename Reader>
Color sample_fractional_image(const FractionalImageSamplingPlan& plan,
                              int x, int y, Reader read) {
    const auto sx = sample_fractional_image_axis(plan.x, x, plan.smooth);
    const auto sy = sample_fractional_image_axis(plan.y, y, plan.smooth);
    if (!sx.inside || !sy.inside) return {0, 0, 0, 0};
    if (!plan.smooth) return read(sx.first, sy.first);
    return filter_fractional_image(read(sx.first, sy.first), read(sx.second, sy.first),
        read(sx.first, sy.second), read(sx.second, sy.second), sx.weight, sy.weight);
}

} // namespace jellyframe
