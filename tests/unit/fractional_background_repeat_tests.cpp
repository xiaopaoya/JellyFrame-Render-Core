#include "../../src/fractional_background_repeat_geometry.h"

#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace jellyframe::detail;
using Mode = BackgroundRepeatAxisMode;
using Status = BackgroundRepeatGeometryResult;
using R = BackgroundRational;

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

bool equal(R a, R b) {
    int comparison = 0;
    return background_rational_compare(a, b, comparison) && comparison == 0;
}

BackgroundRepeatAxisInput input(Mode mode, R area, R tile, R position,
                               R paint_start = {0, 1}, R paint_extent = {72, 1},
                               R area_start = {0, 1}) {
    return {mode, area_start, area, paint_start, paint_extent, tile, position};
}

void normative_intervals() {
    struct Example {
        BackgroundRepeatAxisInput input;
        std::int64_t first;
        std::uint64_t count;
        R start, step, tile;
    };
    const Example examples[] = {
        {input(Mode::Repeat, {0,1}, {10,1}, {8,1}, {0,1}, {16,1}, {8,1}),
            -1,2,{-2,1},{10,1},{10,1}},
        {input(Mode::NoRepeat, {0,1}, {10,1}, {8,1}, {0,1}, {16,1}, {8,1}),
            0,1,{8,1},{10,1},{10,1}},
        {input(Mode::Space, {0,1}, {10,1}, {8,1}, {0,1}, {16,1}, {8,1}),
            0,1,{8,1},{10,1},{10,1}},
        {input(Mode::Space, {72,1}, {20,1}, {999,1}), 0,3,{0,1},{26,1},{20,1}},
        {input(Mode::Space, {72,1}, {16,1}, {-999,1}), 0,4,{0,1},{56,3},{16,1}},
        {input(Mode::Space, {50,1}, {12,1}, {0,1}, {0,1}, {50,1}),
            0,4,{0,1},{38,3},{12,1}},
        {input(Mode::Space, {72,1}, {20,1}, {100,1}, {0,1}, {88,1}, {8,1}),
            -1,5,{-18,1},{26,1},{20,1}},
        {input(Mode::Space, {64,1}, {18,1}, {-200,1}, {0,1}, {80,1}, {8,1}),
            -1,5,{-15,1},{23,1},{18,1}},
        {input(Mode::Space, {72,1}, {42,1}, {15,1}), 0,1,{15,1},{42,1},{42,1}},
        {input(Mode::Space, {72,1}, {90,1}, {7,2}, {0,1}, {88,1}, {8,1}),
            0,1,{7,2},{90,1},{90,1}},
        {input(Mode::Space, {72,1}, {36,1}, {77,1}), 0,2,{0,1},{36,1},{36,1}},
        {input(Mode::Round, {72,1}, {20,1}, {27,1}), -2,5,{-9,1},{18,1},{18,1}},
        {input(Mode::Round, {50,1}, {12,1}, {0,1}, {0,1}, {50,1}),
            0,4,{0,1},{25,2},{25,2}},
        {input(Mode::Round, {50,1}, {12,1}, {75,4}, {0,1}, {50,1}),
            -2,5,{-25,4},{25,2},{25,2}},
        {input(Mode::Round, {72,1}, {100,1}, {0,1}), 0,1,{0,1},{72,1},{72,1}},
        {input(Mode::Repeat, {72,1}, {12,1}, {-5,1}), 0,7,{-5,1},{12,1},{12,1}},
        {input(Mode::Repeat, {72,1}, {12,1}, {12,1}), -1,6,{0,1},{12,1},{12,1}},
        {input(Mode::Repeat, {72,1}, {25,2}, {7,3}, {0,1}, {50,1}),
            -1,5,{-61,6},{25,2},{25,2}},
        {input(Mode::NoRepeat, {72,1}, {90,1}, {-20,1}), 0,1,{-20,1},{90,1},{90,1}},
    };
    for (const auto& example : examples) {
        BackgroundRepeatAxisPlan plan;
        check(plan_background_repeat_axis(example.input, plan) == Status::Ready,
              "normative repeat interval is ready");
        check(plan.first_index == example.first && plan.count == example.count &&
              equal(plan.start, example.start) && equal(plan.step, example.step) &&
              equal(plan.tile, example.tile), "exact authored repeat intervals");
        for (const auto shift : {-2147483648LL, -17LL, 19LL, 2147483647LL}) {
            auto moved = example.input;
            check(background_rational_add(moved.positioning_start, {shift,1}, moved.positioning_start) &&
                  background_rational_add(moved.paint_start, {shift,1}, moved.paint_start) &&
                  background_rational_add(moved.position, {shift,1}, moved.position), "translated inputs fit");
            BackgroundRepeatAxisPlan translated;
            R expected_start;
            check(background_rational_add(plan.start, {shift,1}, expected_start) &&
                  plan_background_repeat_axis(moved, translated) == Status::Ready &&
                  equal(translated.start, expected_start) && equal(translated.tile, plan.tile) &&
                  equal(translated.step, plan.step) && translated.first_index == plan.first_index &&
                  translated.count == plan.count, "document translation preserves rational tile pattern");
        }
    }
}

void sizing_and_arithmetic() {
    R result{91,7};
    std::uint64_t count = 123;
    check(background_repeat_round_tile({50,1}, {12,1}, result, count) == Status::Ready &&
          equal(result, {25,2}) && count == 4, "round retains half-pixel tile width");
    check(background_repeat_round_tile({50,1}, {20,1}, result, count) == Status::Ready &&
          equal(result, {50,3}) && count == 3, "round exact half count rounds upward");
    check(background_repeat_round_tile({5,1}, {100,1}, result, count) == Status::Ready &&
          equal(result, {5,1}) && count == 1, "round count remains positive for oversized tile");
    result = {17,3}; count = 123;
    check(background_repeat_round_tile({0,1}, {20,1}, result, count) == Status::Empty &&
          equal(result, {17,3}) && count == 123, "empty sizing preserves both outputs");
    check(background_repeat_round_tile({72,1}, {0,1}, result, count) == Status::Invalid &&
          equal(result, {17,3}) && count == 123, "invalid sizing preserves both outputs");
    check(background_repeat_round_tile({std::numeric_limits<std::int64_t>::max(),1},
          {1,std::numeric_limits<std::int64_t>::max()}, result, count) == Status::Limit &&
          equal(result, {17,3}) && count == 123, "sizing overflow preserves both outputs");
    check(background_repeat_scale_auto_axis({18,1}, {20,1}, {15,1}, result) == Status::Ready &&
          equal(result, {27,2}), "natural eight-six ratio restores opposite auto axis");
    check(background_repeat_scale_auto_axis({18,1}, {20,1}, {48,1}, result) == Status::Ready &&
          equal(result, {216,5}), "explicit original ratio can also represent observed no-intrinsic scaling");
    const auto minimum = std::numeric_limits<std::int64_t>::min();
    const auto maximum = std::numeric_limits<std::int64_t>::max();
    check(background_rational_make(minimum, 2, result) && equal(result, {minimum/2,1}),
          "normalization handles minimum signed numerator");
    check(background_rational_divide({minimum,1}, {minimum,1}, result) && equal(result, {1,1}),
          "division cancels minimum signed magnitudes before multiplication");
    check(background_rational_multiply({maximum,2}, {2,maximum}, result) && equal(result, {1,1}),
          "multiplication cancels opposite factors before bounded products");
    result = {17,3};
    check(!background_rational_add({maximum,1}, {1,1}, result) && equal(result, {17,3}),
          "overflow preserves arithmetic output");
    check(!background_rational_subtract({minimum,1}, {1,1}, result) && equal(result, {17,3}),
          "subtraction underflow preserves output");
    check(!background_rational_multiply({minimum,1}, {-1,1}, result) && equal(result, {17,3}),
          "minimum-times-minus-one refuses without overflow");
    check(!background_rational_divide({minimum,1}, {-1,1}, result) && equal(result, {17,3}),
          "minimum divided by minus-one refuses without overflow");
    check(!background_rational_divide({1,1}, {0,1}, result) && equal(result, {17,3}),
          "division by zero preserves output");
    int comparison = 0;
    check(background_rational_compare({maximum,maximum-1}, {maximum-1,maximum-2}, comparison) &&
          comparison < 0, "comparison does not overflow rational cross products");
    check(background_rational_compare({minimum,maximum}, {-1,1}, comparison) && comparison < 0,
          "negative comparison includes minimum signed value");
    for (std::int64_t n = -101; n <= 101; ++n) {
        for (std::int64_t d = 1; d <= 17; ++d) {
            std::int64_t low, high;
            check(background_rational_floor({n,d},low) && background_rational_ceil({n,d},high) &&
                  low*d <= n && (low+1)*d > n && high*d >= n && (high-1)*d < n,
                  "signed floor/ceil satisfy exact integer inequalities");
        }
    }
}

void limits_and_empty_intervals() {
    BackgroundRepeatAxisPlan plan;
    auto empty_round = input(Mode::Round, {0,1}, {10,1}, {8,1}, {0,1}, {16,1}, {8,1});
    check(plan_background_repeat_axis(empty_round,plan) == Status::Empty && plan.count == 0,
          "zero positioning extent makes round's resolved tile empty");
    auto in = input(Mode::Repeat, {64,1}, {1,1}, {0,1}, {0,1}, {64,1});
    check(plan_background_repeat_axis(in,plan,64) == Status::Ready && plan.count == 64,
          "caller tile allowance is exact at sixty-four");
    in.paint_extent = {65,1};
    check(plan_background_repeat_axis(in,plan,64) == Status::Limit && plan.count == 0,
          "one extra visible tile refuses without partial output");
    check(plan_background_repeat_axis(in,plan,65) == Status::Ready && plan.count == 65,
          "caller may inspect a sixty-five-tile diagnostic plan");
    check(plan_background_repeat_axis(in,plan,0) == Status::Limit && plan.count == 0,
          "zero tile allowance refuses a nonempty plan");
    in = input(Mode::Repeat, {8191,1}, {1,1}, {0,1}, {-2147483648LL,1}, {4294967295LL,1});
    check(plan_background_repeat_axis(in,plan,64) == Status::Limit && plan.count == 0,
          "huge painting range refuses with bounded arithmetic and no iteration");
    in = input(Mode::Space, {72,1}, {20,1}, {0,1}, {20,1}, {6,1});
    check(plan_background_repeat_axis(in,plan) == Status::Empty && plan.count == 0,
          "painting area wholly inside a space gap has no phantom fallback tile");
    in = input(Mode::NoRepeat, {72,1}, {10,1}, {-10,1});
    check(plan_background_repeat_axis(in,plan) == Status::Empty, "touching tile end is not overlap");
    in.position = {72,1};
    check(plan_background_repeat_axis(in,plan) == Status::Empty, "touching paint end is not overlap");
    in.tile = {0,1};
    check(plan_background_repeat_axis(in,plan) == Status::Empty, "zero tile is empty");
    in.tile = {-1,1};
    check(plan_background_repeat_axis(in,plan) == Status::Invalid, "negative tile refuses");
    in.tile = {1,0};
    check(plan_background_repeat_axis(in,plan) == Status::Invalid, "zero denominator refuses");
    in = input(static_cast<Mode>(255), {72,1}, {12,1}, {0,1});
    check(plan_background_repeat_axis(in,plan) == Status::Invalid, "unknown repeat mode refuses");
    in.paint_extent = {0,1};
    check(plan_background_repeat_axis(in,plan) == Status::Invalid, "empty range cannot admit invalid mode");
}
} // namespace

int background_repeat_geometry_tests_main() {
    try {
        normative_intervals();
        sizing_and_arithmetic();
        limits_and_empty_intervals();
        std::cout << "Rational background repeat geometry controls passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Background repeat geometry failed: " << error.what() << '\n';
        return 1;
    }
}

#ifdef JELLYFRAME_FRACTIONAL_BACKGROUND_REPEAT_STANDALONE
int main() { return background_repeat_geometry_tests_main(); }
#endif
