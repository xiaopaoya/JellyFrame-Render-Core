#pragma once

#include "render_core/fractional_sampling.h"
#include "render_core/geometry.h"

#include <cstdint>
#include <limits>

namespace jellyframe::detail {

struct SamplingRational {
    std::int64_t numerator = 0;
    std::int64_t denominator = 1;
};

inline std::uint64_t sampling_magnitude(std::int64_t value) noexcept {
    return value < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(value)
                     : static_cast<std::uint64_t>(value);
}

inline std::uint64_t sampling_gcd(std::uint64_t left, std::uint64_t right) noexcept {
    while (right != 0) {
        const auto remainder = left % right;
        left = right;
        right = remainder;
    }
    return left;
}

inline bool sampling_normalize(SamplingRational& value) noexcept {
    if (value.denominator <= 0) return false;
    const auto divisor = sampling_gcd(sampling_magnitude(value.numerator),
                                      static_cast<std::uint64_t>(value.denominator));
    if (divisor == 0) return false;
    value.numerator /= static_cast<std::int64_t>(divisor);
    value.denominator /= static_cast<std::int64_t>(divisor);
    return true;
}

inline bool sampling_checked_add(std::int64_t left, std::int64_t right,
                                 std::int64_t& result) noexcept {
    constexpr auto minimum = std::numeric_limits<std::int64_t>::min();
    constexpr auto maximum = std::numeric_limits<std::int64_t>::max();
    if ((right > 0 && left > maximum - right) ||
        (right < 0 && left < minimum - right)) return false;
    result = left + right;
    return true;
}

inline bool sampling_checked_multiply(std::int64_t left, std::int64_t right,
                                      std::int64_t& result) noexcept {
    constexpr auto minimum = std::numeric_limits<std::int64_t>::min();
    constexpr auto maximum = std::numeric_limits<std::int64_t>::max();
    if (left == 0 || right == 0) {
        result = 0;
        return true;
    }
    if ((left == -1 && right == minimum) || (right == -1 && left == minimum)) return false;
    if (left > 0) {
        if ((right > 0 && left > maximum / right) ||
            (right < 0 && right < minimum / left)) return false;
    } else {
        if ((right > 0 && left < minimum / right) ||
            (right < 0 && left < maximum / right)) return false;
    }
    result = left * right;
    return true;
}

inline bool sampling_add(SamplingRational left, SamplingRational right,
                         SamplingRational& result) noexcept {
    if (!sampling_normalize(left) || !sampling_normalize(right)) return false;
    const auto divisor = sampling_gcd(static_cast<std::uint64_t>(left.denominator),
                                      static_cast<std::uint64_t>(right.denominator));
    const auto left_scale = right.denominator / static_cast<std::int64_t>(divisor);
    const auto right_scale = left.denominator / static_cast<std::int64_t>(divisor);
    std::int64_t left_numerator = 0, right_numerator = 0, numerator = 0, denominator = 0;
    if (!sampling_checked_multiply(left.numerator, left_scale, left_numerator) ||
        !sampling_checked_multiply(right.numerator, right_scale, right_numerator) ||
        !sampling_checked_add(left_numerator, right_numerator, numerator) ||
        !sampling_checked_multiply(left.denominator, left_scale, denominator)) return false;
    result = {numerator, denominator};
    return sampling_normalize(result);
}

inline bool sampling_subtract(SamplingRational left, SamplingRational right,
                              SamplingRational& result) noexcept {
    if (right.numerator == std::numeric_limits<std::int64_t>::min()) return false;
    right.numerator = -right.numerator;
    return sampling_add(left, right, result);
}

inline bool sampling_ceil(SamplingRational value, std::int64_t& result) noexcept {
    if (!sampling_normalize(value)) return false;
    auto quotient = value.numerator / value.denominator;
    if (value.numerator % value.denominator > 0) ++quotient;
    result = quotient;
    return true;
}

inline SamplingRational sampling_rational(SamplingFraction value) noexcept {
    return {value.numerator, value.denominator};
}

// Work relative to the integer anchor so translation cannot change rational
// rounding or introduce a large origin into intermediate products. Arithmetic
// refuses on overflow rather than approximating a pixel boundary.
inline bool fractional_sampling_pixel_axis(int anchor, int extent, SamplingFraction offset,
                                          SamplingFraction size, int& first, int& count) noexcept {
    SamplingRational origin = sampling_rational(offset);
    SamplingRational length = sampling_rational(size);
    SamplingRational end, low, high;
    std::int64_t enclosing = 0, begin_pixel = 0, end_pixel = 0;
    if (!sampling_normalize(origin) || !sampling_normalize(length) || extent <= 0 ||
        origin.numerator < 0 || origin.numerator >= origin.denominator ||
        length.numerator <= 0 || !sampling_add(origin, length, end) ||
        !sampling_ceil(end, enclosing) || enclosing != extent ||
        !sampling_subtract(origin, {1, 2}, low) ||
        !sampling_subtract(end, {1, 2}, high) || !sampling_ceil(low, begin_pixel) ||
        !sampling_ceil(high, end_pixel)) return false;

    const auto position = static_cast<std::int64_t>(anchor) + begin_pixel;
    const auto pixel_count = end_pixel - begin_pixel;
    const auto end_position = position + pixel_count;
    if (position < std::numeric_limits<int>::min() || position > std::numeric_limits<int>::max() ||
        pixel_count < 0 || pixel_count > std::numeric_limits<int>::max() ||
        end_position < std::numeric_limits<int>::min() || end_position > std::numeric_limits<int>::max()) return false;
    first = static_cast<int>(position);
    count = static_cast<int>(pixel_count);
    return true;
}

inline bool fractional_sampling_pixel_bounds(Rect anchor, const FractionalSampling& sampling,
                                             Rect& output) noexcept {
    Rect pixels;
    if (!fractional_sampling_pixel_axis(anchor.x, anchor.width, sampling.x, sampling.width,
                                        pixels.x, pixels.width) ||
        !fractional_sampling_pixel_axis(anchor.y, anchor.height, sampling.y, sampling.height,
                                        pixels.y, pixels.height)) return false;
    output = pixels;
    return true;
}

} // namespace jellyframe::detail
