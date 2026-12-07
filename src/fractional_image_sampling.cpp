#include "render_core/fractional_image_sampling.h"
#include "fractional_sampling_geometry.h"

#include <algorithm>
#include <limits>

namespace jellyframe {
namespace {
using detail::SamplingRational;

bool multiply(SamplingRational left, SamplingRational right,
              SamplingRational& output) noexcept {
    if (!detail::sampling_normalize(left) || !detail::sampling_normalize(right)) return false;
    const auto cross_left = detail::sampling_gcd(detail::sampling_magnitude(left.numerator),
        static_cast<std::uint64_t>(right.denominator));
    const auto cross_right = detail::sampling_gcd(detail::sampling_magnitude(right.numerator),
        static_cast<std::uint64_t>(left.denominator));
    left.numerator /= static_cast<std::int64_t>(cross_left);
    right.denominator /= static_cast<std::int64_t>(cross_left);
    right.numerator /= static_cast<std::int64_t>(cross_right);
    left.denominator /= static_cast<std::int64_t>(cross_right);
    SamplingRational candidate;
    if (!detail::sampling_checked_multiply(left.numerator, right.numerator, candidate.numerator) ||
        !detail::sampling_checked_multiply(left.denominator, right.denominator, candidate.denominator) ||
        !detail::sampling_normalize(candidate)) return false;
    output = candidate;
    return true;
}

bool divide(SamplingRational numerator, SamplingRational denominator,
            SamplingRational& output) noexcept {
    if (!detail::sampling_normalize(numerator) || !detail::sampling_normalize(denominator) ||
        denominator.numerator == 0 ||
        denominator.numerator == std::numeric_limits<std::int64_t>::min()) return false;
    const bool negative = denominator.numerator < 0;
    SamplingRational reciprocal{negative ? -denominator.denominator : denominator.denominator,
                                detail::sampling_magnitude(denominator.numerator) >
                                    static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())
                                    ? 0 : static_cast<std::int64_t>(detail::sampling_magnitude(denominator.numerator))};
    if (reciprocal.denominator <= 0) return false;
    return multiply(numerator, reciprocal, output);
}

bool compare(SamplingRational left, SamplingRational right, int& result) noexcept {
    if (!detail::sampling_normalize(left) || !detail::sampling_normalize(right)) return false;
    std::int64_t a = 0, b = 0;
    if (!detail::sampling_checked_multiply(left.numerator, right.denominator, a) ||
        !detail::sampling_checked_multiply(right.numerator, left.denominator, b)) return false;
    result = a < b ? -1 : a > b ? 1 : 0;
    return true;
}

bool make_axis(int anchor, int destination_begin, int destination_size, int source_size,
               SamplingRational origin, SamplingRational draw_size,
               FractionalImageSamplingAxis& output) noexcept {
    SamplingRational step, shift, start;
    if (!divide({source_size, 1}, draw_size, step) ||
        !detail::sampling_subtract({1, 2}, origin, shift) ||
        !multiply(shift, step, start)) return false;

    const auto common = detail::sampling_gcd(
        static_cast<std::uint64_t>(step.denominator),
        static_cast<std::uint64_t>(start.denominator));
    const auto step_factor = start.denominator / static_cast<std::int64_t>(common);
    const auto start_factor = step.denominator / static_cast<std::int64_t>(common);
    FractionalImageSamplingAxis candidate;
    candidate.anchor = anchor;
    candidate.source_size = source_size;
    if (!detail::sampling_checked_multiply(step.denominator, step_factor, candidate.denominator) ||
        !detail::sampling_checked_multiply(step.numerator, step_factor, candidate.step) ||
        !detail::sampling_checked_multiply(start.numerator, start_factor, candidate.start)) return false;

    const std::int64_t first_delta = static_cast<std::int64_t>(destination_begin) - anchor;
    const std::int64_t last_delta = first_delta + destination_size - 1;
    for (const auto delta : {first_delta, last_delta}) {
        std::int64_t product = 0, value = 0;
        if (!detail::sampling_checked_multiply(delta, candidate.step, product) ||
            !detail::sampling_checked_add(candidate.start, product, value)) return false;
    }
    output = candidate;
    return true;
}

bool position_origin(SamplingRational offset, SamplingRational outer,
                     SamplingRational draw, int percent,
                     SamplingRational& output) noexcept {
    SamplingRational remaining, shift;
    return detail::sampling_subtract(outer, draw, remaining) &&
        multiply(remaining, {percent, 100}, shift) &&
        detail::sampling_add(offset, shift, output);
}

unsigned fraction_weight(std::uint64_t remainder, std::uint64_t denominator) noexcept {
    unsigned value = 0;
    for (unsigned bit = 0; bit < 8; ++bit) {
        value <<= 1;
        if (remainder >= denominator - remainder) {
            remainder -= denominator - remainder;
            ++value;
        } else {
            remainder += remainder;
        }
    }
    return value + (remainder >= denominator - remainder ? 1U : 0U);
}

Rect intersect_checked(Rect left, Rect right) noexcept {
    const auto x = std::max<std::int64_t>(left.x, right.x);
    const auto y = std::max<std::int64_t>(left.y, right.y);
    const auto right_edge = std::min<std::int64_t>(
        static_cast<std::int64_t>(left.x) + left.width,
        static_cast<std::int64_t>(right.x) + right.width);
    const auto bottom_edge = std::min<std::int64_t>(
        static_cast<std::int64_t>(left.y) + left.height,
        static_cast<std::int64_t>(right.y) + right.height);
    if (right_edge <= x || bottom_edge <= y) return {static_cast<int>(x), static_cast<int>(y), 0, 0};
    return {static_cast<int>(x), static_cast<int>(y),
        static_cast<int>(right_edge - x), static_cast<int>(bottom_edge - y)};
}
} // namespace

bool prepare_fractional_image_sampling(const ImagePaintFractionalRequest& request,
    int source_width, int source_height, const FrameBuffer& target,
    FractionalImageSamplingPlan& output) noexcept {
    if (source_width <= 0 || source_height <= 0 || target.width <= 0 || target.height <= 0 ||
        static_cast<std::size_t>(target.width) >
            target.pixels.size() / static_cast<std::size_t>(target.height) ||
        request.rect.width <= 0 || request.rect.height <= 0 ||
        request.clip.width < 0 || request.clip.height < 0 ||
        static_cast<std::int64_t>(request.rect.x) + request.rect.width > std::numeric_limits<int>::max() ||
        static_cast<std::int64_t>(request.rect.y) + request.rect.height > std::numeric_limits<int>::max() ||
        static_cast<unsigned>(request.object_fit) > static_cast<unsigned>(ObjectFit::ScaleDown) ||
        static_cast<unsigned>(request.image_rendering) > static_cast<unsigned>(ImageRendering::CrispEdges)) {
        return false;
    }

    const SamplingFraction fractions[] = {request.sampling.x, request.sampling.y,
        request.sampling.width, request.sampling.height};
    for (const auto fraction : fractions) {
        SamplingRational normalized{fraction.numerator, fraction.denominator};
        if (!detail::sampling_normalize(normalized) ||
            normalized.numerator != fraction.numerator ||
            normalized.denominator != fraction.denominator) return false;
    }

    Rect support;
    if (!fractional_sampling_bounds(request.sampling_rect, request.sampling, support)) return false;
    SamplingRational width{request.sampling.width.numerator, request.sampling.width.denominator};
    SamplingRational height{request.sampling.height.numerator, request.sampling.height.denominator};
    SamplingRational draw_width = width, draw_height = height;
    if (request.object_fit == ObjectFit::None) {
        draw_width = {source_width, 1};
        draw_height = {source_height, 1};
    } else if (request.object_fit != ObjectFit::Fill) {
        SamplingRational scale_x, scale_y;
        int comparison = 0;
        if (!divide(width, {source_width, 1}, scale_x) ||
            !divide(height, {source_height, 1}, scale_y) ||
            !compare(scale_x, scale_y, comparison)) return false;
        const bool cover = request.object_fit == ObjectFit::Cover;
        SamplingRational scale = (cover ? comparison >= 0 : comparison <= 0) ? scale_x : scale_y;
        if (request.object_fit == ObjectFit::ScaleDown) {
            if (!compare(scale, {1, 1}, comparison)) return false;
            if (comparison > 0) scale = {1, 1};
        }
        if (!multiply({source_width, 1}, scale, draw_width) ||
            !multiply({source_height, 1}, scale, draw_height)) return false;
    }

    SamplingRational origin_x, origin_y;
    FractionalImageSamplingPlan candidate;
    if (!position_origin({request.sampling.x.numerator, request.sampling.x.denominator},
                         width, draw_width, request.object_position.x_percent, origin_x) ||
        !position_origin({request.sampling.y.numerator, request.sampling.y.denominator},
                         height, draw_height, request.object_position.y_percent, origin_y) ||
        !make_axis(request.sampling_rect.x, request.rect.x, request.rect.width, source_width,
                   origin_x, draw_width, candidate.x) ||
        !make_axis(request.sampling_rect.y, request.rect.y, request.rect.height, source_height,
                   origin_y, draw_height, candidate.y)) return false;

    const Rect command_clip = intersect_checked(
        intersect_checked(request.clip, {0, 0, target.width, target.height}),
        {request.rect.x, request.rect.y, request.rect.width, request.rect.height});
    candidate.clip = intersect_checked(command_clip, support);
    candidate.smooth = request.image_rendering == ImageRendering::Auto;
    output = candidate;
    return true;
}

FractionalImageAxisSample sample_fractional_image_axis(
    const FractionalImageSamplingAxis& axis, int pixel, bool smooth) noexcept {
    if (axis.source_size <= 0 || axis.denominator <= 0) return {};
    const auto delta = static_cast<std::int64_t>(pixel) - axis.anchor;
    std::int64_t offset = 0, numerator = 0;
    if (!detail::sampling_checked_multiply(delta, axis.step, offset) ||
        !detail::sampling_checked_add(axis.start, offset, numerator) || numerator < 0) return {};
    const auto quotient = numerator / axis.denominator;
    if (quotient >= axis.source_size) return {};
    const int nearest = static_cast<int>(quotient);
    if (!smooth) return {nearest, nearest, 0, true};
    const auto remainder = numerator % axis.denominator;
    int weight = static_cast<int>(fraction_weight(static_cast<std::uint64_t>(remainder),
        static_cast<std::uint64_t>(axis.denominator))) - 128;
    int base = nearest;
    if (weight < 0) {
        --base;
        weight += 256;
    }
    return {std::clamp(base, 0, axis.source_size - 1),
        std::clamp(base + 1, 0, axis.source_size - 1), static_cast<unsigned>(weight), true};
}

Color filter_fractional_image(Color a, Color b, Color c, Color d,
                               unsigned x_weight, unsigned y_weight) noexcept {
    const unsigned wx = std::min(x_weight, 256U);
    const unsigned wy = std::min(y_weight, 256U);
    const std::uint64_t weights[] = {(256U-wx)*(256U-wy), wx*(256U-wy),
        (256U-wx)*wy, wx*wy};
    const Color values[] = {a, b, c, d};
    std::uint64_t alpha = 0, red = 0, green = 0, blue = 0;
    for (unsigned index = 0; index < 4; ++index) {
        const auto premultiplied = values[index].a * weights[index];
        alpha += premultiplied;
        red += premultiplied * values[index].r;
        green += premultiplied * values[index].g;
        blue += premultiplied * values[index].b;
    }
    if (alpha == 0) return {0, 0, 0, 0};
    return {static_cast<std::uint8_t>((red + alpha / 2) / alpha),
        static_cast<std::uint8_t>((green + alpha / 2) / alpha),
        static_cast<std::uint8_t>((blue + alpha / 2) / alpha),
        static_cast<std::uint8_t>((alpha + 32768U) / 65536U)};
}
} // namespace jellyframe
