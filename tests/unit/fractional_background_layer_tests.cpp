#include "render_core/layer_tree.h"
#include "render_core/fractional_sampling.h"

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
} // namespace

int main() {
    try {
        fractional_repeat_emits_owned_sampling_tiles();
        std::cout << "Fractional LayerTree background image integration passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
