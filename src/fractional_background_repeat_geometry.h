#pragma once

#include <cstdint>
#include <limits>

namespace jellyframe::detail {

struct BackgroundRational {
    std::int64_t numerator = 0;
    std::int64_t denominator = 1;
};

// Private CSS Backgrounds 3 sections 2.4/2.9 geometry. Coordinates and extents
// share one rational space; no raster rounding or resource queries occur here.
// Checked operations return false if a required 64-bit intermediate cannot be
// represented. Callers must treat this as a limit, never use a partial result.

enum class BackgroundRepeatGeometryResult : std::uint8_t { Empty, Ready, Invalid, Limit };
enum class BackgroundRepeatAxisMode : std::uint8_t { NoRepeat, Repeat, Space, Round };

struct BackgroundRepeatAxisInput {
    BackgroundRepeatAxisMode mode = BackgroundRepeatAxisMode::NoRepeat;
    BackgroundRational positioning_start{};
    BackgroundRational positioning_extent{};
    BackgroundRational paint_start{};
    BackgroundRational paint_extent{};
    BackgroundRational tile{};
    // Absolute authored tile origin, resolved AFTER round sizing. Space with
    // at least two fitted tiles ignores this value.
    BackgroundRational position{};
};

struct BackgroundRepeatAxisPlan {
    // Index zero is position (repeat/round/singleton), or positioning_start
    // (space with two or more fitted tiles). start belongs to first_index.
    std::int64_t first_index = 0;
    std::uint64_t count = 0;
    BackgroundRational step{};
    BackgroundRational tile{};
    BackgroundRational start{};
};

inline std::uint64_t background_rational_magnitude(std::int64_t value) noexcept {
    return value < 0 ? static_cast<std::uint64_t>(-(value + 1)) + 1U : static_cast<std::uint64_t>(value);
}

inline std::uint64_t background_rational_gcd(std::uint64_t a, std::uint64_t b) noexcept {
    while (b != 0) { const std::uint64_t r = a % b; a = b; b = r; }
    return a;
}

inline bool background_rational_make(std::int64_t n, std::int64_t d, BackgroundRational& out) noexcept {
    if (d <= 0) return false;
    if (n == 0) { out = {}; return true; }
    const std::uint64_t g = background_rational_gcd(background_rational_magnitude(n), static_cast<std::uint64_t>(d));
    out = {n / static_cast<std::int64_t>(g), d / static_cast<std::int64_t>(g)};
    return true;
}

inline bool background_i64_add(std::int64_t a, std::int64_t b, std::int64_t& out) noexcept {
    if ((b > 0 && a > std::numeric_limits<std::int64_t>::max() - b) ||
        (b < 0 && a < std::numeric_limits<std::int64_t>::min() - b)) return false;
    out = a + b; return true;
}

inline bool background_i64_mul(std::int64_t a, std::int64_t b, std::int64_t& out) noexcept {
    if (a == 0 || b == 0) { out = 0; return true; }
    if ((a == -1 && b == std::numeric_limits<std::int64_t>::min()) ||
        (b == -1 && a == std::numeric_limits<std::int64_t>::min())) return false;
    if (a > 0 ? (b > 0 ? a > std::numeric_limits<std::int64_t>::max() / b : b < std::numeric_limits<std::int64_t>::min() / a)
              : (b > 0 ? a < std::numeric_limits<std::int64_t>::min() / b : a < std::numeric_limits<std::int64_t>::max() / b)) return false;
    out = a * b; return true;
}

inline bool background_rational_valid(BackgroundRational v) noexcept { return v.denominator > 0; }

inline bool background_rational_add(BackgroundRational a, BackgroundRational b, BackgroundRational& out) noexcept {
    if (!background_rational_valid(a) || !background_rational_valid(b)) return false;
    const std::uint64_t g = background_rational_gcd(static_cast<std::uint64_t>(a.denominator), static_cast<std::uint64_t>(b.denominator));
    const std::int64_t am = b.denominator / static_cast<std::int64_t>(g), bm = a.denominator / static_cast<std::int64_t>(g);
    std::int64_t x, y, n, d;
    return background_i64_mul(a.numerator, am, x) && background_i64_mul(b.numerator, bm, y) &&
        background_i64_add(x, y, n) && background_i64_mul(a.denominator, am, d) && background_rational_make(n, d, out);
}

inline bool background_rational_subtract(BackgroundRational a, BackgroundRational b, BackgroundRational& out) noexcept {
    if (!background_rational_valid(a) || !background_rational_valid(b)) return false;
    const auto g = background_rational_gcd(static_cast<std::uint64_t>(a.denominator), static_cast<std::uint64_t>(b.denominator));
    const auto am = b.denominator / static_cast<std::int64_t>(g), bm = a.denominator / static_cast<std::int64_t>(g);
    std::int64_t x, y, d;
    if (!background_i64_mul(a.numerator, am, x) || !background_i64_mul(b.numerator, bm, y) ||
        !background_i64_mul(a.denominator, am, d) ||
        (y > 0 && x < std::numeric_limits<std::int64_t>::min() + y) ||
        (y < 0 && x > std::numeric_limits<std::int64_t>::max() + y)) return false;
    return background_rational_make(x - y, d, out);
}

inline bool background_rational_multiply(BackgroundRational a, BackgroundRational b, BackgroundRational& out) noexcept {
    if (!background_rational_valid(a) || !background_rational_valid(b)) return false;
    const auto g1 = background_rational_gcd(background_rational_magnitude(a.numerator), static_cast<std::uint64_t>(b.denominator));
    const auto g2 = background_rational_gcd(background_rational_magnitude(b.numerator), static_cast<std::uint64_t>(a.denominator));
    std::int64_t n, d;
    return background_i64_mul(a.numerator / static_cast<std::int64_t>(g1), b.numerator / static_cast<std::int64_t>(g2), n) &&
        background_i64_mul(a.denominator / static_cast<std::int64_t>(g2), b.denominator / static_cast<std::int64_t>(g1), d) &&
        background_rational_make(n, d, out);
}

inline bool background_rational_divide(BackgroundRational a, BackgroundRational b, BackgroundRational& out) noexcept {
    if (!background_rational_valid(a) || !background_rational_valid(b) || b.numerator == 0) return false;
    auto an = background_rational_magnitude(a.numerator), bn = background_rational_magnitude(b.numerator);
    auto ad = static_cast<std::uint64_t>(a.denominator), bd = static_cast<std::uint64_t>(b.denominator);
    const auto gn = background_rational_gcd(an, bn), gd = background_rational_gcd(ad, bd);
    an /= gn; bn /= gn; ad /= gd; bd /= gd;
    const bool negative = (a.numerator < 0) != (b.numerator < 0);
    const auto positive_max = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
    const auto nmax = positive_max + (negative ? 1U : 0U);
    if ((an != 0 && bd > nmax / an) || (bn != 0 && ad > positive_max / bn)) return false;
    const auto n = an * bd, d = ad * bn;
    const std::int64_t signed_n = negative && n != 0 ? -static_cast<std::int64_t>(n - 1U) - 1 : static_cast<std::int64_t>(n);
    return background_rational_make(signed_n, static_cast<std::int64_t>(d), out);
}

inline bool background_rational_floor(BackgroundRational v, std::int64_t& out) noexcept {
    if (!background_rational_valid(v)) return false;
    const auto q = v.numerator / v.denominator, r = v.numerator % v.denominator;
    out = q - (r < 0 ? 1 : 0); return true;
}

inline bool background_rational_ceil(BackgroundRational v, std::int64_t& out) noexcept {
    if (!background_rational_valid(v)) return false;
    const auto q = v.numerator / v.denominator, r = v.numerator % v.denominator;
    out = q + (r > 0 ? 1 : 0); return true;
}

inline bool background_rational_compare(BackgroundRational a, BackgroundRational b, int& result) noexcept {
    if (!background_rational_valid(a) || !background_rational_valid(b)) return false;
    if ((a.numerator < 0) != (b.numerator < 0)) { result = a.numerator < 0 ? -1 : 1; return true; }
    // Continued-fraction comparison avoids cross-product overflow.
    bool reverse = a.numerator < 0;
    auto an = background_rational_magnitude(a.numerator), bn = background_rational_magnitude(b.numerator);
    auto ad = static_cast<std::uint64_t>(a.denominator), bd = static_cast<std::uint64_t>(b.denominator);
    for (;;) {
        const auto aq = an / ad, bq = bn / bd;
        if (aq != bq) { result = (aq < bq) != reverse ? -1 : 1; return true; }
        const auto ar = an % ad, br = bn % bd;
        if (ar == 0 || br == 0) { result = ar == br ? 0 : ((ar == 0) != reverse ? -1 : 1); return true; }
        an = ad; ad = ar; bn = bd; bd = br; reverse = !reverse;
    }
}

inline BackgroundRepeatGeometryResult background_repeat_round_tile(BackgroundRational extent,
    BackgroundRational initial_tile, BackgroundRational& rounded_tile, std::uint64_t& count) noexcept {
    if (!background_rational_valid(extent) || !background_rational_valid(initial_tile) ||
        extent.numerator < 0 || initial_tile.numerator <= 0) return BackgroundRepeatGeometryResult::Invalid;
    if (extent.numerator == 0) return BackgroundRepeatGeometryResult::Empty;
    BackgroundRational ratio;
    if (!background_rational_divide(extent, initial_tile, ratio)) return BackgroundRepeatGeometryResult::Limit;
    std::int64_t whole;
    if (!background_rational_floor(ratio, whole)) return BackgroundRepeatGeometryResult::Invalid;
    BackgroundRational integral{whole, 1}, fraction;
    if (!background_rational_subtract(ratio, integral, fraction)) return BackgroundRepeatGeometryResult::Limit;
    int cmp;
    if (!background_rational_compare(fraction, {1, 2}, cmp)) return BackgroundRepeatGeometryResult::Limit;
    if (cmp >= 0 && whole < std::numeric_limits<std::int64_t>::max()) ++whole;
    if (whole < 1) whole = 1;
    BackgroundRational rounded;
    if (!background_rational_divide(extent, {whole, 1}, rounded)) return BackgroundRepeatGeometryResult::Limit;
    count = static_cast<std::uint64_t>(whole);
    rounded_tile = rounded;
    return BackgroundRepeatGeometryResult::Ready;
}

inline BackgroundRepeatGeometryResult plan_background_repeat_axis(const BackgroundRepeatAxisInput& in,
    BackgroundRepeatAxisPlan& out, std::uint64_t max_tiles = 65) noexcept {
    out = {};
    if (in.mode != BackgroundRepeatAxisMode::NoRepeat && in.mode != BackgroundRepeatAxisMode::Repeat &&
        in.mode != BackgroundRepeatAxisMode::Space && in.mode != BackgroundRepeatAxisMode::Round)
        return BackgroundRepeatGeometryResult::Invalid;
    const auto valid_positive = [](BackgroundRational v) { return background_rational_valid(v) && v.numerator > 0; };
    if (!background_rational_valid(in.positioning_extent) || !background_rational_valid(in.paint_extent) || !background_rational_valid(in.tile) ||
        !background_rational_valid(in.positioning_start) || !background_rational_valid(in.paint_start) ||
        !background_rational_valid(in.position)) return BackgroundRepeatGeometryResult::Invalid;
    if (in.positioning_extent.numerator < 0 || in.paint_extent.numerator < 0 || in.tile.numerator < 0)
        return BackgroundRepeatGeometryResult::Invalid;
    if (in.paint_extent.numerator == 0 || in.tile.numerator == 0)
        return BackgroundRepeatGeometryResult::Empty;
    BackgroundRational paint_end;
    if (!background_rational_add(in.paint_start, in.paint_extent, paint_end)) return BackgroundRepeatGeometryResult::Limit;
    BackgroundRational step, start, tile;
    if (!background_rational_make(in.tile.numerator, in.tile.denominator, tile) ||
        !background_rational_make(in.position.numerator, in.position.denominator, start)) return BackgroundRepeatGeometryResult::Invalid;
    step = tile;
    std::uint64_t fit = 1;
    bool periodic = in.mode != BackgroundRepeatAxisMode::NoRepeat;
    if (in.mode == BackgroundRepeatAxisMode::Round) {
        const auto r = background_repeat_round_tile(in.positioning_extent, in.tile, tile, fit);
        if (r != BackgroundRepeatGeometryResult::Ready) return r;
        step = tile; start = in.position;
    } else if (in.mode == BackgroundRepeatAxisMode::Space) {
        BackgroundRational ratio;
        if (!background_rational_divide(in.positioning_extent, tile, ratio)) return BackgroundRepeatGeometryResult::Limit;
        std::int64_t n;
        if (!background_rational_floor(ratio, n)) return BackgroundRepeatGeometryResult::Invalid;
        if (n >= 2) {
            fit = static_cast<std::uint64_t>(n);
            BackgroundRational span;
            if (!background_rational_subtract(in.positioning_extent, tile, span) ||
                !background_rational_divide(span, {n - 1, 1}, step)) return BackgroundRepeatGeometryResult::Limit;
            start = in.positioning_start;
        } else { periodic = false; start = in.position; }
    } else if (in.mode == BackgroundRepeatAxisMode::NoRepeat) {
        step = tile; start = in.position;
    } else if (in.mode != BackgroundRepeatAxisMode::Repeat) { return BackgroundRepeatGeometryResult::Invalid; }
    if (!valid_positive(step)) return BackgroundRepeatGeometryResult::Invalid;

    std::int64_t first = 0, end = 1;
    if (periodic) {
        BackgroundRational delta, threshold, upper, q;
        std::int64_t last;
        if (!background_rational_subtract(in.paint_start, start, delta) ||
            !background_rational_subtract(delta, tile, threshold) ||
            !background_rational_divide(threshold, step, q) || !background_rational_floor(q, last) ||
            last == std::numeric_limits<std::int64_t>::max()) return BackgroundRepeatGeometryResult::Limit;
        first = last + 1;
        if (!background_rational_subtract(paint_end, start, upper) ||
            !background_rational_divide(upper, step, q) || !background_rational_ceil(q, end)) return BackgroundRepeatGeometryResult::Limit;
    } else {
        BackgroundRational tile_end;
        int before, after;
        if (!background_rational_add(start, tile, tile_end)) return BackgroundRepeatGeometryResult::Limit;
        if (!background_rational_compare(tile_end, in.paint_start, before) ||
            !background_rational_compare(start, paint_end, after)) return BackgroundRepeatGeometryResult::Invalid;
        if (before <= 0 || after >= 0) return BackgroundRepeatGeometryResult::Empty;
    }
    if (end <= first) return BackgroundRepeatGeometryResult::Empty;
    // Unsigned subtraction represents the entire signed index span without UB.
    const std::uint64_t count = static_cast<std::uint64_t>(end) - static_cast<std::uint64_t>(first);
    if (count > max_tiles) return BackgroundRepeatGeometryResult::Limit;
    BackgroundRational offset, actual_start;
    if (!background_rational_multiply(step, {first, 1}, offset) ||
        !background_rational_add(start, offset, actual_start)) return BackgroundRepeatGeometryResult::Limit;
    out = {first, count, step, tile, actual_start};
    return BackgroundRepeatGeometryResult::Ready;
}

inline BackgroundRepeatGeometryResult background_repeat_scale_auto_axis(BackgroundRational rounded_axis,
    BackgroundRational original_axis, BackgroundRational original_auto_axis, BackgroundRational& result) noexcept {
    if (!background_rational_valid(rounded_axis) || !background_rational_valid(original_axis) ||
        !background_rational_valid(original_auto_axis) || rounded_axis.numerator <= 0 ||
        original_axis.numerator <= 0 || original_auto_axis.numerator <= 0) return BackgroundRepeatGeometryResult::Invalid;
    BackgroundRational ratio, scaled;
    if (!background_rational_divide(original_auto_axis, original_axis, ratio) ||
        !background_rational_multiply(rounded_axis, ratio, scaled)) return BackgroundRepeatGeometryResult::Limit;
    result = scaled;
    return BackgroundRepeatGeometryResult::Ready;
}

} // namespace jellyframe::detail
