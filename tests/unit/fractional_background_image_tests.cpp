#include "fractional_background_image_geometry.h"
#include "render_core/fractional_sampling.h"

#include <iostream>
#include <stdexcept>

using namespace jellyframe::detail;
using jellyframe::FractionalSampling;

namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

FractionalBackgroundImagePlan plan(BackgroundImageGeometryRequest image,
    BackgroundAxisRepeat x, BackgroundAxisRepeat y, std::size_t limit = 64) {
    FractionalBackgroundImagePlan result;
    check(plan_fractional_background_image(image, x, y, limit, result) ==
          FractionalBackgroundImageStatus::Ready, "fractional image tile plan succeeds");
    return result;
}

void fractional_position_preserves_the_authored_phase() {
    BackgroundImageGeometryRequest request;
    request.positioning_area = {0, 0, 20, 10};
    request.painting_area = request.positioning_area;
    request.intrinsic_size_known = true;
    request.intrinsic_width = 6;
    request.intrinsic_height = 4;
    request.size_mode = BackgroundImageSizeMode::Intrinsic;
    request.position_x_percent_q1000 = 33000;
    request.position_y_percent_q1000 = 50000;

    const auto result = plan(request, BackgroundAxisRepeat::NoRepeat,
                             BackgroundAxisRepeat::NoRepeat);
    check(result.count == 1, "no-repeat produces one visible image tile");
    const auto& tile = result.tiles[0];
    check(tile.sampling_rect.x == 4 && tile.sampling_rect.y == 3 &&
          tile.sampling_rect.width == 7 && tile.sampling_rect.height == 4,
          "fractional authored placement keeps an integer sampling anchor");
    FractionalSampling sampling;
    check(!tile.packet.empty() && jellyframe::decode_fractional_sampling(tile.packet, sampling),
          "fractional tile owns a canonical sampling packet");
    check(sampling.x.numerator == 31 && sampling.x.denominator == 50 &&
          sampling.y.numerator == 0 && sampling.y.denominator == 1 &&
          sampling.width.numerator == 6 && sampling.width.denominator == 1,
          "packet retains exact image phase and natural dimensions");
}

void repeat_space_and_round_use_rational_periods() {
    BackgroundImageGeometryRequest request;
    request.positioning_area = {0, 0, 19, 10};
    request.painting_area = request.positioning_area;
    request.intrinsic_size_known = true;
    request.intrinsic_width = 6;
    request.intrinsic_height = 4;
    request.size_mode = BackgroundImageSizeMode::Intrinsic;

    const auto spaced = plan(request, BackgroundAxisRepeat::Space,
                             BackgroundAxisRepeat::NoRepeat);
    check(spaced.count == 3, "space repeat generates its fitted row");
    check(spaced.tiles[1].sampling_rect.x == 6 && !spaced.tiles[1].packet.empty(),
          "fractional space gap is carried in adjacent sampling geometry");

    request.positioning_area.width = 20;
    request.painting_area.width = 20;
    const auto rounded = plan(request, BackgroundAxisRepeat::Round,
                              BackgroundAxisRepeat::NoRepeat);
    check(rounded.count == 3, "round repeat uses the nearest positive tile count");
    FractionalSampling rounded_sampling;
    check(jellyframe::decode_fractional_sampling(rounded.tiles[0].packet, rounded_sampling) &&
          rounded_sampling.width.numerator == 20 && rounded_sampling.width.denominator == 3 &&
          rounded_sampling.height.numerator == 40 && rounded_sampling.height.denominator == 9 &&
          rounded.tiles[0].sampling_rect.y == 2,
          "round repeat positions its aspect-ratio-scaled image after sizing");
}

void round_auto_axis_position_uses_the_resolved_aspect_ratio() {
    BackgroundImageGeometryRequest request;
    request.positioning_area = {8, 8, 73, 81};
    request.painting_area = request.positioning_area;
    request.intrinsic_size_known = true;
    request.intrinsic_width = 20;
    request.intrinsic_height = 80;
    request.size_mode = BackgroundImageSizeMode::Intrinsic;
    request.position_x_percent_q1000 = 33000;
    request.position_y_percent_q1000 = 50000;

    const auto result = plan(request, BackgroundAxisRepeat::Round,
                             BackgroundAxisRepeat::NoRepeat);
    check(result.count == 5, "round width fits four fractional tiles with positioned edge tiles");
    FractionalSampling sampling;
    check(jellyframe::decode_fractional_sampling(result.tiles[0].packet, sampling) &&
          sampling.width.numerator == 73 && sampling.width.denominator == 4 &&
          sampling.height.numerator == 73 && sampling.height.denominator == 1 &&
          result.tiles[0].sampling_rect.y == 12,
          "auto height and percentage position use the rounded width's aspect ratio");

    request.positioning_area = {8, 8, 81, 73};
    request.painting_area = request.positioning_area;
    request.intrinsic_width = 80;
    request.intrinsic_height = 20;
    request.position_x_percent_q1000 = 50000;
    request.position_y_percent_q1000 = 33000;

    const auto vertical_round = plan(request, BackgroundAxisRepeat::NoRepeat,
                                     BackgroundAxisRepeat::Round);
    check(jellyframe::decode_fractional_sampling(vertical_round.tiles[0].packet, sampling) &&
          sampling.width.numerator == 73 && sampling.width.denominator == 1 &&
          sampling.height.numerator == 73 && sampling.height.denominator == 4 &&
          vertical_round.tiles[0].sampling_rect.x == 12,
          "auto width and percentage position use the rounded height's aspect ratio");
}

void image_fit_and_limits_are_atomic() {
    BackgroundImageGeometryRequest request;
    request.positioning_area = {0, 0, 15, 11};
    request.painting_area = request.positioning_area;
    request.intrinsic_size_known = true;
    request.intrinsic_width = 7;
    request.intrinsic_height = 3;
    request.size_mode = BackgroundImageSizeMode::Cover;

    const auto cover = plan(request, BackgroundAxisRepeat::NoRepeat,
                            BackgroundAxisRepeat::NoRepeat);
    FractionalSampling sampling;
    check(jellyframe::decode_fractional_sampling(cover.tiles[0].packet, sampling) &&
          sampling.width.numerator == 77 && sampling.width.denominator == 3 &&
          sampling.height.numerator == 11 && sampling.height.denominator == 1,
          "cover preserves rational natural aspect ratio");

    FractionalBackgroundImagePlan unchanged;
    unchanged.count = 9;
    request.painting_area.width = 1000;
    check(plan_fractional_background_image(request, BackgroundAxisRepeat::Repeat,
          BackgroundAxisRepeat::Repeat, 4, unchanged) == FractionalBackgroundImageStatus::Limit &&
          unchanged.count == 9, "tile-limit refusal preserves output atomically");
}
} // namespace

int main() {
    try {
        fractional_position_preserves_the_authored_phase();
        repeat_space_and_round_use_rational_periods();
        round_auto_axis_position_uses_the_resolved_aspect_ratio();
        image_fit_and_limits_are_atomic();
        std::cout << "Fractional background image geometry tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
