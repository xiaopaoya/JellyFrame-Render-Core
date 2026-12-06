#include "render_core/fractional_image_sampling.h"

int main() {
    using namespace jellyframe;

    FractionalSampling sampling{{1, 3}, {1, 2}, {20, 3}, {5, 2}};
    std::string packet;
    if (!encode_fractional_sampling(sampling, packet)) return 1;

    FractionalSampling decoded;
    if (!decode_fractional_sampling(packet, decoded)) return 2;

    DisplayCommand command(DisplayCommandType::Image);
    command.rect = {4, 3, 5, 3};
    command.sampling_rect = {2, 3, 7, 3};
    command.text = packet;
    DisplayCommand translated = command;
    if (!translate_display_command(translated, 3, 2) ||
        translated.sampling_rect.x != 5 || translated.sampling_rect.y != 5 ||
        translated.rect.x != 7 || translated.rect.y != 5) return 3;
    DisplayCommand changed_anchor = command;
    ++changed_anchor.sampling_rect.x;
    if (display_commands_equal(command, changed_anchor)) return 4;

    ImagePaintFractionalRequest request{};
    request.rect = translated.rect;
    request.sampling_rect = translated.sampling_rect;
    request.sampling = decoded;
    request.clip = {8, 5, 1, 1};
    request.image_handle = 17;
    request.object_fit = ObjectFit::Cover;
    request.object_position.x_percent = 25;
    request.image_rendering = ImageRendering::Auto;
    FrameBuffer target(16, 16, {0, 0, 0, 0});
    FractionalImageSamplingPlan plan;
    if (!prepare_fractional_image_sampling(request, 5, 3, target, plan)) return 5;
    return request.rect.x == 7 && request.sampling_rect.x == 5 &&
        request.clip.x == 8 && request.image_handle == 17 &&
        plan.clip.x == 8 && plan.clip.y == 5 ? 0 : 6;
}
