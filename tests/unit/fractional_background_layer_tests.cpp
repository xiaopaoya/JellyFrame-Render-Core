#include "render_core/layer_tree.h"
#include "render_core/fractional_sampling.h"
#include "render_core/fractional_image_sampling.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace jellyframe;

namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct ResolverState {
    bool resolve(std::uint16_t id, ResolvedImageResource& result) {
        if (id != 1) return false;
        result.image_handle = id;
        result.intrinsic_size = {ImageIntrinsicSizeState::Known, 8, 8};
        return true;
    }
};

bool resolve_background(const Node&, ImageResolveKind kind, std::uint16_t id,
                        ResolvedImageResource& result, void* context) {
    return kind == ImageResolveKind::Background &&
        static_cast<ResolverState*>(context)->resolve(id, result);
}

void fractional_repeat_emits_owned_sampling_tiles() {
    Node node{NodeType::Element};
    node.tag_name = "section";
    LayoutBox box;
    box.node = &node;
    box.rect = {0, 0, 20, 10};
    box.style.background_color = {255, 255, 0, 255};
    box.style.background_layer_count = 1;

    auto& layer = box.style.background_layers[0];
    layer.kind = BackgroundLayerKind::Url;
    layer.image.resource_id = 1;
    layer.image.repeat_x = BackgroundImageRepeat::Repeat;
    layer.image.repeat_y = BackgroundImageRepeat::NoRepeat;
    layer.image.position_x_percent = 33;
    layer.image.position_y_percent = 50;

    ResolverState resolver;
    LayerTreeBuilderOptions options;
    options.image_resolver = {resolve_background, &resolver};
    LayerTreeBuilder builder(options);
    auto tree = builder.build(box);
    check(tree != nullptr, "fractional background builds a layer tree");
    const auto commands = builder.flatten(*tree);
    check(commands.size() > 2, "fractional repeat emits more than one image tile");
    check(commands.front().type() == DisplayCommandType::FillRect,
          "background color remains underneath its image tiles");

    for (std::size_t index = 1; index < commands.size(); ++index) {
        const auto& command = commands[index];
        FractionalSampling sampling;
        check(command.type() == DisplayCommandType::Image &&
              decode_fractional_sampling(command.text, sampling),
              "every fractional tile carries an owned JFFS packet");
        check(command.sampling_rect.width == 9 && command.sampling_rect.height == 8 &&
              sampling.x.numerator == 24 && sampling.x.denominator == 25 &&
              sampling.width.numerator == 8 && sampling.width.denominator == 1,
              "each repeated image preserves its rational phase and natural tile size");
        check(command.image_paint().background_paint_clip.width == 20 &&
              command.image_paint().background_paint_clip.height == 10,
              "fractional image tiles retain the common painting clip");
    }

    layer.image.repeat_x = BackgroundImageRepeat::NoRepeat;
    auto single_tree = builder.build(box);
    const auto single_commands = builder.flatten(*single_tree);
    FractionalSampling single_sampling;
    check(single_commands.size() == 2 &&
          decode_fractional_sampling(single_commands[1].text, single_sampling) &&
          single_commands[1].sampling_rect.x == 3 &&
          single_sampling.x.numerator == 24 && single_sampling.x.denominator == 25,
          "single no-repeat backgrounds also preserve fractional placement");
}

void fractional_space_keeps_integral_tiles_on_integer_path() {
    Node node{NodeType::Element};
    node.tag_name = "section";
    LayoutBox box;
    box.node = &node;
    box.rect = {0, 0, 25, 8};
    box.style.background_color = {255, 255, 0, 255};
    box.style.background_layer_count = 1;
    auto& layer = box.style.background_layers[0];
    layer.kind = BackgroundLayerKind::Url;
    layer.image.resource_id = 1;
    layer.image.repeat_x = BackgroundImageRepeat::Space;
    layer.image.repeat_y = BackgroundImageRepeat::NoRepeat;

    ResolverState resolver;
    LayerTreeBuilderOptions options;
    options.image_resolver = {resolve_background, &resolver};
    LayerTreeBuilder builder(options);
    const auto tree = builder.build(box);
    check(tree != nullptr, "fractional space background builds a layer tree");
    const auto commands = builder.flatten(*tree);
    check(commands.size() == 4 && commands.front().type() == DisplayCommandType::FillRect,
          "fractional space emits the background followed by its three tiles");

    const auto& first = commands[1];
    const auto& middle = commands[2];
    const auto& last = commands[3];
    check(first.type() == DisplayCommandType::Image && first.rect.x == 0 &&
          first.rect.width == 8 && first.text.empty(),
          "integral first space tile keeps its own integer destination");
    FractionalSampling sampling;
    check(middle.type() == DisplayCommandType::Image &&
          decode_fractional_sampling(middle.text, sampling) &&
          middle.rect.width == 25 && middle.sampling_rect.x == 8 &&
          sampling.x.numerator == 1 && sampling.x.denominator == 2,
          "the half-pixel space tile retains its fractional sample packet");
    check(last.type() == DisplayCommandType::Image && last.rect.x == 17 &&
          last.rect.width == 8 && last.text.empty(),
          "integral last space tile keeps its own integer destination");
}

struct RasterCapture {
    int calls = 0;
};

bool paint_fractional_background(FrameBuffer& target,
    const ImagePaintFractionalRequest& request, void* context) {
    auto& capture = *static_cast<RasterCapture*>(context);
    ++capture.calls;
    FractionalImageSamplingPlan plan;
    if (!prepare_fractional_image_sampling(request, 8, 8, target, plan)) return false;
    const auto source = [](int x, int y) {
        return Color{static_cast<std::uint8_t>(x * 24),
                     static_cast<std::uint8_t>(y * 24), 0, 255};
    };
    for (int y = plan.clip.y; y < plan.clip.y + plan.clip.height; ++y) {
        for (int x = plan.clip.x; x < plan.clip.x + plan.clip.width; ++x) {
            target.pixel(x, y) = sample_fractional_image(plan, x, y, source);
        }
    }
    return true;
}

void emitted_background_tiles_replay_pixels() {
    Node node{NodeType::Element};
    node.tag_name = "section";
    LayoutBox box;
    box.node = &node;
    box.rect = {0, 0, 20, 10};
    box.style.background_color = {255, 255, 0, 255};
    box.style.background_layer_count = 1;
    auto& layer = box.style.background_layers[0];
    layer.kind = BackgroundLayerKind::Url;
    layer.image.resource_id = 1;
    layer.image.repeat_x = BackgroundImageRepeat::Repeat;
    layer.image.repeat_y = BackgroundImageRepeat::NoRepeat;
    layer.image.position_x_percent = 33;

    ResolverState resolver;
    LayerTreeBuilderOptions builder_options;
    builder_options.image_resolver = {resolve_background, &resolver};
    LayerTreeBuilder builder(builder_options);
    const auto tree = builder.build(box);
    RasterCapture capture;
    ImagePainter painter;
    painter.context = &capture;
    painter.paint_fractional_clipped = paint_fractional_background;
    const auto pixels = SoftwareCompositor(painter).render(
        *tree, 20, 10, {0, 0, 0, 255});
    check(capture.calls == 3,
          "rasterizer skips the repeat tile whose fractional coverage contains no pixel centers");
    check(pixels.pixel(19, 5).r == 168 && pixels.pixel(19, 5).g == 120 &&
          pixels.pixel(19, 5).b == 0,
          "fractional repeat preserves the previous tile phase at the clipped edge");
}
} // namespace

int main() {
    try {
        fractional_repeat_emits_owned_sampling_tiles();
        fractional_space_keeps_integral_tiles_on_integer_path();
        emitted_background_tiles_replay_pixels();
        std::cout << "Fractional LayerTree background image integration passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
