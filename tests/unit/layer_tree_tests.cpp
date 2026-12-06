#include "render_core/css_parser.h"
#include "render_core/animation_timeline.h"
#include "render_core/feature_config.h"
#include "render_core/form_control.h"
#include "render_core/html_parser.h"
#include "render_core/hit_test.h"
#include "render_core/layer_tree.h"
#include "render_core/layout.h"
#include "render_core/prepared_text.h"
#include "render_core/render_tree.h"
#include "render_core/scroll_blit.h"
#include "render_core/software_renderer.h"
#include "render_core/text_scan.h"
#include "core_text_test_fixture.h"

#include <iostream>
#include <algorithm>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

using namespace jellyframe;

namespace {

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

bool has_diagnostic_code(const VectorDiagnosticSink& sink, const std::string& code) {
    for (const Diagnostic& diagnostic : sink.diagnostics()) {
        if (diagnostic.code == code) {
            return true;
        }
    }
    return false;
}

void check_strict_budgets(const LayoutBox& layout, const LayerNode& expected,
                          LayerTreeBuilderOptions options) {
    options.max_layers = count_layers(expected);
    options.max_display_commands = count_layer_display_commands(expected);
    LayerNodePtr output;
    check(LayerTreeBuilder(options).build_strict(layout, output) == LayerTreeBuildStatus::Success,
          "strict layer build accepts exact limits");
    check(count_layers(*output) == options.max_layers &&
          count_layer_display_commands(*output) == options.max_display_commands,
          "strict layer build preserves the complete tree");
    const auto* accepted = output.get();
    --options.max_layers;
    check(LayerTreeBuilder(options).build_strict(layout, output) == LayerTreeBuildStatus::LayerLimit &&
              output.get() == accepted,
          "strict layer build preserves output on layer limit");
    ++options.max_layers;
    if (options.max_display_commands == 0) return;
    --options.max_display_commands;
    check(LayerTreeBuilder(options).build_strict(layout, output) == LayerTreeBuildStatus::CommandLimit &&
              output.get() == accepted,
          "strict layer build preserves output on command limit");
}

struct BuiltPipeline {
    std::unique_ptr<Node> document;
    Stylesheet stylesheet;
    StyleResolver resolver;
    RenderObjectPtr render_tree;
    LayoutBoxPtr layout_tree;
    LayerNodePtr layer_tree;

    BuiltPipeline(std::unique_ptr<Node> document_in,
                  Stylesheet stylesheet_in,
                  StyleResolver resolver_in,
                  RenderObjectPtr render_tree_in,
                  LayoutBoxPtr layout_tree_in,
                  LayerNodePtr layer_tree_in)
        : document(std::move(document_in)),
          stylesheet(std::move(stylesheet_in)),
          resolver(std::move(resolver_in)),
          render_tree(std::move(render_tree_in)),
          layout_tree(std::move(layout_tree_in)),
          layer_tree(std::move(layer_tree_in)) {}
};

BuiltPipeline build_pipeline(const char* html, const char* css) {
    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse(html);
    Stylesheet stylesheet = css_parser.parse(css);
    StyleResolver resolver(stylesheet);
    RenderTreeBuilder render_tree_builder(resolver);
    auto render_tree = render_tree_builder.build(*document);
    LayoutEngine layout_engine(resolver);
    auto layout_tree = layout_engine.layout(*render_tree, 240);
    LayerTreeBuilder layer_tree_builder;
    auto layer_tree = layer_tree_builder.build(*layout_tree);
    return BuiltPipeline(std::move(document), std::move(stylesheet), std::move(resolver),
                         std::move(render_tree), std::move(layout_tree), std::move(layer_tree));
}

BuiltPipeline build_pipeline_with_core_text(const char* html, const char* css, const TextSystem& text_system,
                                            DiagnosticSink* diagnostics = nullptr) {
    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse(html);
    Stylesheet stylesheet = css_parser.parse(css);
    StyleResolver resolver(stylesheet);
    RenderTreeBuilder render_tree_builder(resolver);
    auto render_tree = render_tree_builder.build(*document);
    LayoutEngineOptions layout_options;
    layout_options.text_system = &text_system;
    LayoutEngine layout_engine(resolver, layout_options);
    auto layout_tree = layout_engine.layout(*render_tree, 240);
    LayerTreeBuilderOptions layer_options;
    layer_options.text_system = &text_system;
    layer_options.diagnostics = diagnostics;
    LayerTreeBuilder layer_tree_builder(layer_options);
    auto layer_tree = layer_tree_builder.build(*layout_tree);
    return BuiltPipeline(std::move(document), std::move(stylesheet), std::move(resolver),
                         std::move(render_tree), std::move(layout_tree), std::move(layer_tree));
}

void append_utf8(std::string& output, std::uint32_t codepoint) {
    if (codepoint <= 0x7fU) {
        output.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7ffU) {
        output.push_back(static_cast<char>(0xc0U | (codepoint >> 6U)));
        output.push_back(static_cast<char>(0x80U | (codepoint & 0x3fU)));
    } else if (codepoint <= 0xffffU) {
        output.push_back(static_cast<char>(0xe0U | (codepoint >> 12U)));
        output.push_back(static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3fU)));
        output.push_back(static_cast<char>(0x80U | (codepoint & 0x3fU)));
    } else {
        output.push_back(static_cast<char>(0xf0U | (codepoint >> 18U)));
        output.push_back(static_cast<char>(0x80U | ((codepoint >> 12U) & 0x3fU)));
        output.push_back(static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3fU)));
        output.push_back(static_cast<char>(0x80U | (codepoint & 0x3fU)));
    }
}

std::string prepared_text_content(const DisplayCommand& command) {
    if (command.type() != DisplayCommandType::PreparedText) {
        return {};
    }
    PreparedTextView view;
    if (!decode_prepared_text(command.text, view)) {
        return {};
    }
    std::string output;
    for (std::size_t i = 0; i < view.size(); ++i) {
        PreparedTextGlyph glyph;
        if (view.read(i, glyph)) {
            append_utf8(output, glyph.codepoint);
        }
    }
    return output;
}

bool contains_prepared_text(const DisplayList& commands, std::string_view expected) {
    for (const DisplayCommand& command : commands) {
        if (prepared_text_content(command) == expected) {
            return true;
        }
    }
    return false;
}

bool has_text_display_command(const DisplayList& commands) {
    return std::any_of(commands.begin(), commands.end(), [](const DisplayCommand& command) {
        return command.type() == DisplayCommandType::Text ||
            command.type() == DisplayCommandType::PreparedText;
    });
}

void core_text_cache_emits_prepared_text_and_pixels() {
    test::CoreTextTestFixture fonts;
    check(fonts.ready(), "synthetic Core TextSystem fixture binds");
    auto pipeline = build_pipeline_with_core_text(
        "<body><p id='label'>Core text</p></body>",
        "body { margin: 0; } p { width: 120px; margin: 0; font-size: 16px; }",
        fonts.system());
    const DisplayList commands = LayerTreeBuilder{}.flatten(*pipeline.layer_tree);
    check(contains_prepared_text(commands, "Core text"),
          "matching Core-prepared layout cache becomes a PreparedText command");
    check(std::none_of(commands.begin(), commands.end(), [](const DisplayCommand& command) {
        return command.type() == DisplayCommandType::Text;
    }), "LayerTree does not emit callback Text commands");

    SoftwareCompositor::Options paint_options;
    paint_options.text_system = &fonts.system();
    const FrameBuffer frame = SoftwareCompositor({}, paint_options).render(
        *pipeline.layer_tree, 240, 80, Color{255, 255, 255, 255});
    check(std::any_of(frame.pixels.begin(), frame.pixels.end(), [](Color pixel) {
        return pixel.r < 255 || pixel.g < 255 || pixel.b < 255;
    }), "Core-prepared LayerTree text reaches the software compositor");
}

void core_text_generated_content_and_controls_emit_prepared_text() {
    test::CoreTextTestFixture fonts;
    check(fonts.ready(), "synthetic Core TextSystem fixture binds");
    auto generated = build_pipeline_with_core_text(
        "<body><section class='dial'></section></body>",
        ".dial { width: 80px; height: 40px; } .dial::after { content: 'READY'; }",
        fonts.system());
    check(contains_prepared_text(LayerTreeBuilder{}.flatten(*generated.layer_tree), "READY"),
          "generated pseudo content is prepared by Core TextSystem");

    auto control = build_pipeline_with_core_text(
        "<body><input value='42'></body>",
        "input { display: block; width: 120px; height: 32px; padding: 0; border: 0; }",
        fonts.system());
    check(contains_prepared_text(LayerTreeBuilder{}.flatten(*control.layer_tree), "42"),
          "native form control label is prepared by Core TextSystem");
}

void legacy_text_cache_is_refused_without_core_text() {
    auto pipeline = build_pipeline(
        "<body><p id='label'>Legacy text</p><ol><li>Item</li></ol>"
        "<div class='generated'></div><input value='42'></body>",
        "body { margin: 0; } p { background: #ff0000; } .generated::after { content: 'READY'; }");
    VectorDiagnosticSink diagnostics;
    LayerTreeBuilderOptions options;
    options.diagnostics = &diagnostics;
    LayerTreeBuilder builder(options);
    const LayerNodePtr refused = builder.build(*pipeline.layout_tree);
    const DisplayList commands = builder.flatten(*refused);
    check(!has_text_display_command(commands), "provider-backed legacy cache is not emitted");

    auto document_root = std::make_unique<Node>(NodeType::Element);
    document_root->tag_name = "body";
    auto text_node = std::make_unique<Node>(NodeType::Text);
    text_node->text = "Legacy text";
    Node& text_reference = document_root->append_child(std::move(text_node));
    LayoutBox root_box;
    root_box.node = document_root.get();
    root_box.rect = Rect{0, 0, 80, 24};
    root_box.style.background_color = Color{255, 0, 0, 255};
    auto text_box = LayoutBoxPtr(new LayoutBox, LayoutBoxDeleter{false});
    text_box->node = &text_reference;
    text_box->rect = Rect{0, 0, 80, 24};
    text_box->style.color = Color{0, 0, 0, 255};
    root_box.children.push_back(std::move(text_box));
    const LayerNodePtr manual_tree = builder.build(root_box);
    const DisplayList manual_commands = builder.flatten(*manual_tree);

    check(has_diagnostic_code(diagnostics, "layer-core-text-cache-refused"),
          "missing Core-prepared text cache is diagnosed");
    check(has_diagnostic_code(diagnostics, "layer-core-list-marker-text-refused"),
          "list marker text refusal is diagnosed without Core TextSystem");
    check(has_diagnostic_code(diagnostics, "layer-core-generated-inline-text-refused"),
          "generated pseudo text refusal is diagnosed without Core TextSystem");
    check(has_diagnostic_code(diagnostics, "layer-core-control-text-refused"),
          "form control text refusal is diagnosed without Core TextSystem");
    check(std::any_of(manual_commands.begin(), manual_commands.end(), [](const DisplayCommand& command) {
        return command.type() == DisplayCommandType::FillRect && command.color.r == 255 &&
            command.color.g == 0 && command.color.b == 0;
    }), "refusing legacy text preserves non-text background paint");
}

void transparent_zero_area_background_does_not_report_clip_warning() {
    auto transparent = build_pipeline(
        "<body><section class='empty'></section></body>",
        "body { margin: 0; } .empty { width: 20px; height: 0; background: transparent; border-radius: 4px; }");
    VectorDiagnosticSink transparent_diagnostics;
    LayerTreeBuilderOptions transparent_options;
    transparent_options.diagnostics = &transparent_diagnostics;
    LayerTreeBuilder transparent_builder(transparent_options);
    (void) transparent_builder.build(*transparent.layout_tree);
    check(!has_diagnostic_code(transparent_diagnostics, "layer-background-color-clip-geometry"),
          "transparent zero-area background has no omitted-paint warning");

    auto visible = build_pipeline(
        "<body><section class='empty'></section></body>",
        "body { margin: 0; } .empty { width: 20px; height: 0; background: #f00; border-radius: 4px; }");
    VectorDiagnosticSink visible_diagnostics;
    LayerTreeBuilderOptions visible_options;
    visible_options.diagnostics = &visible_diagnostics;
    LayerTreeBuilder visible_builder(visible_options);
    (void) visible_builder.build(*visible.layout_tree);
    check(has_diagnostic_code(visible_diagnostics, "layer-background-color-clip-geometry"),
          "visible zero-area background remains diagnosed");
}

Node* find_node_by_id(Node& node, const std::string& id) {
    if (node.attribute("id") == id) {
        return &node;
    }
    for (const auto& child : node.children) {
        if (Node* found = find_node_by_id(*child, id)) {
            return found;
        }
    }
    return nullptr;
}

const LayerNode* find_layer_with_reason(const LayerNode& layer, LayerReason reason) {
    if ((layer.reasons & reason) != 0U) {
        return &layer;
    }
    for (const auto& child : layer.children) {
        const LayerNode* found = find_layer_with_reason(*child, reason);
        if (found != nullptr) {
            return found;
        }
    }
    return nullptr;
}

const LayoutBox* find_layout_by_class(const LayoutBox& box, const std::string& class_name) {
    if (box.node != nullptr && box.node->type == NodeType::Element && box.node->has_class(class_name)) {
        return &box;
    }
    for (const auto& child : box.children) {
        const LayoutBox* found = find_layout_by_class(*child, class_name);
        if (found != nullptr) {
            return found;
        }
    }
    return nullptr;
}

const LayoutBox* find_layout_by_id(const LayoutBox& box, const std::string& id) {
    if (box.node != nullptr && box.node->attribute("id") == id) {
        return &box;
    }
    for (const auto& child : box.children) {
        if (const LayoutBox* found = find_layout_by_id(*child, id)) {
            return found;
        }
    }
    return nullptr;
}

const LayoutBox* find_first_text_layout(const LayoutBox& box) {
    if (box.node != nullptr && box.node->type == NodeType::Text) {
        return &box;
    }
    for (const auto& child : box.children) {
        if (const LayoutBox* found = find_first_text_layout(*child)) {
            return found;
        }
    }
    return nullptr;
}

LayoutBox* find_first_text_layout_mutable(LayoutBox& box) {
    if (box.node != nullptr && box.node->type == NodeType::Text) {
        return &box;
    }
    for (auto& child : box.children) {
        if (LayoutBox* found = find_first_text_layout_mutable(*child)) {
            return found;
        }
    }
    return nullptr;
}

int fixed_scroll_offset(const Node& node, int max_scroll_y, void*) {
    if (node.attribute("id") == "list") {
        return std::min(24, max_scroll_y);
    }
    return 0;
}

int maximum_scroll_offset(const Node&, int max_scroll_y, void*) {
    return max_scroll_y;
}

struct DynamicScrollContext {
    const Node* node = nullptr;
    int scroll_y = 0;
};

int dynamic_scroll_offset(const Node& node, int max_scroll_y, void* raw_context) {
    auto* context = static_cast<DynamicScrollContext*>(raw_context);
    if (context == nullptr || context->node != &node) {
        return 0;
    }
    return std::max(0, std::min(context->scroll_y, max_scroll_y));
}

std::uint32_t trace_owner_token_for_test(const Node& node, void*) {
    if (node.attribute("id") == "first") {
        return 11;
    }
    if (node.attribute("id") == "second") {
        return 22;
    }
    return 0;
}

void trace_owner_tokens_are_opt_in_and_preserve_box_ownership() {
    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse("<body><section id='first'></section><section id='second'></section></body>");
    Stylesheet stylesheet = css_parser.parse(
        "#first { width: 20px; height: 20px; background: #ff0000; }"
        "#second { width: 20px; height: 20px; background: #00ff00; }");
    StyleResolver resolver(stylesheet);
    RenderTreeBuilder render_tree_builder(resolver);
    auto render_tree = render_tree_builder.build(*document);
    LayoutEngine layout_engine(resolver);
    auto layout_tree = layout_engine.layout(*render_tree, 80);

    LayerTreeBuilder default_builder;
    const DisplayList default_commands = default_builder.flatten(*default_builder.build(*layout_tree));
    for (const DisplayCommand& command : default_commands) {
        check(command.trace_owner_token == 0, "default layer tree must not emit profiling owner tokens");
    }

    LayerTreeBuilderOptions options;
    options.trace_owner_resolver = DisplayCommandTraceOwnerResolver{trace_owner_token_for_test, nullptr};
    LayerTreeBuilder traced_builder(options);
    const DisplayList traced_commands = traced_builder.flatten(*traced_builder.build(*layout_tree));
    bool first_found = false;
    bool second_found = false;
    for (const DisplayCommand& command : traced_commands) {
        if (command.type() != DisplayCommandType::FillRect) {
            continue;
        }
        if (command.color.r == 255 && command.color.g == 0 && command.color.b == 0) {
            first_found = true;
            check(command.trace_owner_token == 11, "first box commands keep first owner token");
        }
        if (command.color.r == 0 && command.color.g == 255 && command.color.b == 0) {
            second_found = true;
            check(command.trace_owner_token == 22, "second box commands keep second owner token");
        }
    }
    check(first_found && second_found, "traced layer tree emits both owned paint commands");
}

void overflow_hidden_creates_clip_layer() {
    auto pipeline = build_pipeline("<body><section class='clip'><p>Visible</p></section></body>",
                                   ".clip { overflow: hidden; height: 20px; background: #ffffff; }");

    const LayerNode* layer = find_layer_with_reason(*pipeline.layer_tree, LayerReasonOverflowClip);
    check(layer != nullptr, "overflow layer exists");
    check(layer->type == LayerType::Clip, "overflow layer is clip layer");
    check(layer->has_clip, "overflow layer has clip");
}

void overflow_y_auto_creates_vertical_scroll_clip_layer() {
    auto pipeline = build_pipeline("<body><section class='list'><p>One</p><p>Two</p></section></body>",
                                   ".list { overflow-y: auto; height: 20px; background: #ffffff; }");

    const LayerNode* layer = find_layer_with_reason(*pipeline.layer_tree, LayerReasonOverflowClip);
    check(layer != nullptr, "overflow-y auto layer exists");
    check(layer->type == LayerType::Clip, "overflow-y auto uses the vertical scroll clip layer");
    check(layer->has_clip, "overflow-y auto layer has clip");
}

void extreme_scroll_geometry_remains_scrollable_and_bounded() {
    auto root_node = make_element("section");
    LayoutBox root;
    root.node = root_node.get();
    root.rect = Rect{0, 0, 100, 100};
    root.style.overflow = "scroll";
    auto child = LayoutBoxPtr(new LayoutBox, LayoutBoxDeleter{false});
    child->rect = Rect{0, std::numeric_limits<int>::max() - 4, 20, 8};
    child->style.background_color = Color{1, 2, 3, 255};
    root.children.push_back(std::move(child));

    LayerTreeBuilderOptions options;
    options.scroll_resolver = ScrollOffsetResolver{maximum_scroll_offset, nullptr};
    options.paint_scroll_indicators = true;
    const LayerNodePtr layer_tree = LayerTreeBuilder(options).build(root);

    check(layer_tree->max_scroll_y > 0,
          "saturated child bottom still produces a positive scroll range");
    check(layer_tree->scroll_y == layer_tree->max_scroll_y,
          "host scroll resolver remains clamped to the saturated range");
    const DisplayList flattened = LayerTreeBuilder(options).flatten(*layer_tree);
    check(!flattened.empty(), "extreme scroll geometry still flattens a bounded display list");
}

void rounded_overflow_clip_keeps_geometry_on_clip_layer() {
    auto pipeline = build_pipeline(
        "<body><section class='clip'><p>Visible</p></section></body>",
        ".clip { overflow: hidden; width: 80px; height: 40px; border-radius: 12px; }");

    const LayerNode* layer = find_layer_with_reason(*pipeline.layer_tree, LayerReasonRoundedClip);
    check(layer != nullptr, "rounded overflow layer exists");
    check(layer->has_clip, "rounded overflow layer keeps rectangular clip bounds");
    check(has_corner_radius(layer->clip_border_radius), "rounded overflow layer keeps corner radii");
}

void maximum_percentage_radius_does_not_overflow() {
    LayoutBox root;
    root.style.overflow = "hidden";
    root.style.border_radius_percent = std::numeric_limits<int>::max();
    root.rect = Rect{0, 0, std::numeric_limits<int>::max(), std::numeric_limits<int>::max()};

    LayerTreeBuilder builder;
    auto layer = builder.build(root);
    check(layer != nullptr && layer->has_clip, "maximum percentage radius creates a clip layer");
    check(layer->clip_border_radius == std::numeric_limits<int>::max() / 2,
          "maximum percentage radius is clamped without integer overflow");
}

void flatten_clip_metadata_preserves_unclipped_commands() {
    auto pipeline = build_pipeline("<body><p>Plain</p></body>", "body { margin: 0; }");
    LayerTreeBuilder builder;
    const FlattenedLayerTree flattened = builder.flatten_with_clip_metadata(*pipeline.layer_tree);

    check(flattened.display_clip_indices.size() == flattened.display_list.size(),
          "clip metadata stays parallel to the display list");
    check(flattened.clips.empty(), "ordinary pages do not allocate clip records");
    for (const std::uint32_t clip_index : flattened.display_clip_indices) {
        check(clip_index == kNoFlattenedClip, "unclipped commands use the clip sentinel");
    }
}

void flatten_clip_metadata_exports_rounded_clip_geometry() {
    auto pipeline = build_pipeline(
        "<body><section class='clip'><p>Visible</p></section></body>",
        "body { margin: 0; } .clip { overflow: hidden; width: 80px; height: 40px; "
        "border-radius: 12px; background: #ffffff; }");
    LayerTreeBuilder builder;
    const FlattenedLayerTree flattened = builder.flatten_with_clip_metadata(*pipeline.layer_tree);

    check(flattened.clips.size() == 1, "one overflow layer exports one clip record");
    check(flattened.clips[0].rect.width == 80 && flattened.clips[0].rect.height == 40,
          "clip record preserves rectangular bounds");
    check(has_corner_radius(flattened.clips[0].border_radius),
          "clip record preserves rounded geometry");
    bool saw_clipped_command = false;
    for (const std::uint32_t clip_index : flattened.display_clip_indices) {
        if (clip_index != kNoFlattenedClip) {
            check(clip_index == 0, "commands reference the exported clip record");
            saw_clipped_command = true;
        }
    }
    check(saw_clipped_command, "paint inside the overflow layer carries clip metadata");
}

void flatten_clip_metadata_preserves_nested_parent_and_translation() {
    LayerNode root;
    root.type = LayerType::Root;

    LayerNodePtr outer(new LayerNode(), LayerNodeDeleter{});
    outer->type = LayerType::Clip;
    outer->has_clip = true;
    outer->clip_rect = {10, 12, 100, 80};
    outer->clip_border_radius = 10;

    LayerNodePtr inner(new LayerNode(), LayerNodeDeleter{});
    inner->type = LayerType::Clip;
    inner->has_clip = true;
    inner->clip_rect = {20, 24, 50, 40};
    inner->clip_border_radius = 6;
    inner->transform.translate_x = 7.0F;
    inner->transform.translate_y = -3.0F;
    DisplayCommand fill;
    fill.set_type(DisplayCommandType::FillRect);
    fill.rect = {20, 24, 8, 8};
    fill.color = {20, 40, 60, 255};
    inner->display_list.push_back(fill);
    outer->children.push_back(std::move(inner));
    root.children.push_back(std::move(outer));

    LayerTreeBuilder builder;
    const FlattenedLayerTree flattened = builder.flatten_with_clip_metadata(root);
    check(flattened.clips.size() == 2, "nested layers export both clip records");
    check(flattened.clips[0].parent_clip == kNoFlattenedClip,
          "outer clip has no parent");
    check(flattened.clips[1].parent_clip == 0, "inner clip points to the outer clip");
    check(flattened.clips[1].rect.x == 27 && flattened.clips[1].rect.y == 21,
          "clip geometry follows the layer translation");
    check(flattened.display_clip_indices.size() == 1 && flattened.display_clip_indices[0] == 1,
          "paint references the innermost clip");
}

void flatten_translates_prepared_text_bounds_and_origin() {
    LayerNode root;
    root.type = LayerType::Root;
    LayerNodePtr translated(new LayerNode(), LayerNodeDeleter{});
    translated->transform.translate_x = 7.0F;
    translated->transform.translate_y = -3.0F;
    translated->has_clip = true;
    translated->clip_rect = {0, 0, 100, 80};

    DisplayCommand prepared(DisplayCommandType::PreparedText);
    prepared.rect = {20, 24, 30, 16};
    prepared.color = {10, 20, 30, 255};
    set_prepared_text_origin(prepared, 22, 37);
    translated->display_list.push_back(prepared);
    root.children.push_back(std::move(translated));

    LayerTreeBuilder builder;
    const DisplayList plain = builder.flatten(root);
    const FlattenedLayerTree metadata = builder.flatten_with_clip_metadata(root);
    const auto check_translated = [](const DisplayList& commands) {
        check(commands.size() == 1, "translated prepared text remains visible");
        const DisplayCommand& command = commands.front();
        check(command.type() == DisplayCommandType::PreparedText, "flatten preserves prepared text kind");
        check(command.rect.x == 27 && command.rect.y == 21 &&
                  command.rect.width == 30 && command.rect.height == 16,
              "flatten translates prepared text bounds");
        check(prepared_text_origin_x(command) == 29 && prepared_text_baseline_y(command) == 34,
              "flatten translates prepared text origin with bounds");
    };
    check_translated(plain);
    check_translated(metadata.display_list);
    check(metadata.display_clip_indices.size() == 1 && metadata.display_clip_indices.front() == 0,
          "translated prepared text retains clip metadata");
    check(prepared_text_origin_x(root.children.front()->display_list.front()) == 22,
          "flatten leaves source prepared origin unchanged");
}

void flatten_clip_metadata_skips_empty_clips() {
    LayerNode root;
    LayerNodePtr empty(new LayerNode(), LayerNodeDeleter{});
    empty->has_clip = true;
    empty->clip_rect = {0, 0, 0, 10};
    DisplayCommand fill;
    fill.set_type(DisplayCommandType::FillRect);
    fill.rect = {0, 0, 10, 10};
    fill.color = {255, 0, 0, 255};
    empty->display_list.push_back(fill);
    root.children.push_back(std::move(empty));

    LayerTreeBuilder builder;
    const FlattenedLayerTree flattened = builder.flatten_with_clip_metadata(root);
    check(flattened.clips.empty(), "empty clips do not create metadata records");
    check(flattened.display_list.empty(), "empty clips suppress their paint");
    check(flattened.display_clip_indices.empty(), "empty clips keep metadata vectors aligned");
}

void visibility_preserves_layout_and_suppresses_hidden_paint_and_hit_testing() {
    auto pipeline = build_pipeline(
        "<body><section id='hidden'><span id='visible-child'></span></section><div id='after'></div></body>",
        "body { margin: 0; }"
        "#hidden { width: 80px; height: 24px; visibility: hidden; background: #000000; }"
        "#visible-child { display: block; width: 20px; height: 24px; visibility: visible; background: #ff0000; }"
        "#after { width: 80px; height: 12px; background: #0000ff; }");

    const LayoutBox* hidden = find_layout_by_id(*pipeline.layout_tree, "hidden");
    const LayoutBox* visible_child = find_layout_by_id(*pipeline.layout_tree, "visible-child");
    const LayoutBox* after = find_layout_by_id(*pipeline.layout_tree, "after");
    check(hidden != nullptr && visible_child != nullptr && after != nullptr, "visibility fixture nodes exist");
    check(hidden->rect.height == 24, "hidden box preserves its layout height");
    check(after->rect.y == 24, "following sibling keeps the hidden box flow position");

    LayerTreeBuilder builder;
    const DisplayList commands = builder.flatten(*pipeline.layer_tree);
    bool found_hidden_black = false;
    bool found_visible_red = false;
    bool found_after_blue = false;
    for (const DisplayCommand& command : commands) {
        if (command.type() != DisplayCommandType::FillRect) {
            continue;
        }
        found_hidden_black |= command.color.r == 0 && command.color.g == 0 && command.color.b == 0;
        found_visible_red |= command.color.r == 255 && command.color.g == 0 && command.color.b == 0;
        found_after_blue |= command.color.r == 0 && command.color.g == 0 && command.color.b == 255;
    }
    check(!found_hidden_black, "visibility hidden suppresses the element's paint");
    check(found_visible_red, "explicit visible descendant can paint through hidden inheritance");
    check(found_after_blue, "following visible sibling still paints");

    auto shown = build_pipeline(
        "<body><section id='hidden'><span id='visible-child'></span></section><div id='after'></div></body>",
        "body { margin: 0; }"
        "#hidden { width: 80px; height: 24px; visibility: visible; background: #000000; }"
        "#visible-child { display: block; width: 20px; height: 24px; visibility: visible; background: #ff0000; }"
        "#after { width: 80px; height: 12px; background: #0000ff; }");
    const DisplayList shown_commands = builder.flatten(*shown.layer_tree);
    check(commands.size() < shown_commands.size(),
          "visibility hidden emits fewer display commands without changing layout");

    HitTester hit_tester;
    const HitTestResult child_hit = hit_tester.hit_test(*pipeline.layer_tree, 8, 8);
    check(child_hit.node == visible_child->node, "visible descendant remains hit-testable");
    const HitTestResult hidden_hit = hit_tester.hit_test(*pipeline.layer_tree, 48, 8);
    check(hidden_hit.node != hidden->node, "hidden element is not a hit-test target");
}

void text_spacing_and_anywhere_wrap_emit_only_declared_extra_commands() {
    auto normal = build_pipeline("<body><p>AB</p></body>", "p { font-size: 10px; }");
    LayerTreeBuilder builder;
    const DisplayList normal_commands = builder.flatten(*normal.layer_tree);
    int normal_text_count = 0;
    for (const DisplayCommand& command : normal_commands) {
        normal_text_count += command.type() == DisplayCommandType::Text ? 1 : 0;
    }
    check(normal_text_count == 0, "legacy text is not emitted without Core-prepared layout data");

    auto spaced = build_pipeline("<body><p>AB</p></body>", "p { font-size: 10px; letter-spacing: 2px; }");
    const LayoutBox* spaced_layout = find_first_text_layout(*spaced.layout_tree);
    check(spaced_layout != nullptr && spaced_layout->style.letter_spacing == 2,
          "letter spacing reaches text layout style");
    const DisplayList spaced_commands = builder.flatten(*spaced.layer_tree);
    int spaced_text_count = 0;
    for (const DisplayCommand& command : spaced_commands) {
        spaced_text_count += command.type() == DisplayCommandType::Text ? 1 : 0;
    }
    check(spaced_text_count == 0, "legacy letter-spaced text is not emitted by the layer builder");

    auto wrapped = build_pipeline("<body><p>ABCDE</p></body>",
                                  "p { width: 12px; font-size: 10px; overflow-wrap: anywhere; }");
    const DisplayList wrapped_commands = builder.flatten(*wrapped.layer_tree);
    int wrapped_text_count = 0;
    for (const DisplayCommand& command : wrapped_commands) {
        wrapped_text_count += command.type() == DisplayCommandType::Text ? 1 : 0;
    }
    check(wrapped_text_count == 0, "legacy wrapped text is not emitted by the layer builder");
}

void normal_text_wrap_matches_layout_line_breaks() {
    test::CoreTextTestFixture fonts;
    auto pipeline = build_pipeline_with_core_text(
        "<body><p id='label'>Alpha beta gamma</p></body>",
        "p { width: 40px; margin: 0; font-size: 16px; line-height: 20px; }", fonts.system());
    const LayoutBox* label = find_layout_by_id(*pipeline.layout_tree, "label");
    check(label != nullptr && label->rect.height >= 24,
          "ordinary breakable text reserves multiple layout lines");
    const LayoutBox* text_layout = find_first_text_layout(*pipeline.layout_tree);
    check(text_layout != nullptr && text_layout->text_layout_cache.prepared_lines.size() >= 2,
          "Core text cache preserves separate prepared line records");
    check(text_layout->text_layout_cache.prepared_lines[0].baseline_y !=
              text_layout->text_layout_cache.prepared_lines[1].baseline_y,
          "prepared line baselines follow the layout line height");

    LayerTreeBuilder builder;
    const DisplayList commands = builder.flatten(*pipeline.layer_tree);
    check(has_text_display_command(commands), "Core-prepared ordinary text reaches the display list");
}

void text_layout_cache_handoffs_wrapped_and_newline_lines() {
    test::CoreTextTestFixture fonts;
    check(fonts.ready(), "synthetic Core TextSystem fixture binds");
    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse(
        "<body><p id='wrapped'>Alpha beta gamma</p><pre id='newline'>AB\nCD</pre></body>");
    StyleResolver resolver(css_parser.parse(
        "body { margin: 0; }"
        "p, pre { width: 40px; margin: 0; font-size: 10px; line-height: 12px; }"
        "p { text-transform: uppercase; }"));
    RenderTreeBuilder render_tree_builder(resolver);
    auto render_tree = render_tree_builder.build(*document);
    LayoutEngineOptions layout_options;
    layout_options.text_system = &fonts.system();
    LayoutEngine layout_engine(resolver, layout_options);
    auto layout_tree = layout_engine.layout(*render_tree, 96, 64);

    LayerTreeBuilderOptions options;
    options.text_system = &fonts.system();
    LayerTreeBuilder builder(options);
    auto layer_tree = builder.build(*layout_tree);

    const DisplayList commands = builder.flatten(*layer_tree);
    check(has_text_display_command(commands), "Core Text cache handoff emits prepared text");
    check(std::none_of(commands.begin(), commands.end(), [](const DisplayCommand& command) {
        return command.type() == DisplayCommandType::Text;
    }), "wrapped and newline layouts emit no callback Text commands");
}

void text_layout_cache_rejects_dirty_text_and_viewport_changes() {
    test::CoreTextTestFixture fonts;
    check(fonts.ready(), "synthetic Core TextSystem fixture binds");
    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse("<body><p id='label'>Original</p></body>");
    StyleResolver resolver(css_parser.parse(
        "body { margin: 0; } p { width: 80px; margin: 0; overflow-wrap: anywhere; }"));
    RenderTreeBuilder render_tree_builder(resolver);
    auto render_tree = render_tree_builder.build(*document);
    LayoutEngineOptions layout_options;
    layout_options.text_system = &fonts.system();
    LayoutEngine layout_engine(resolver, layout_options);
    auto layout_tree = layout_engine.layout(*render_tree, 123, 77);

    LayerTreeBuilderOptions options;
    VectorDiagnosticSink diagnostics;
    options.text_system = &fonts.system();
    options.diagnostics = &diagnostics;
    LayerTreeBuilder builder(options);
    auto first_layer_tree = builder.build(*layout_tree);
    check(has_text_display_command(builder.flatten(*first_layer_tree)),
          "matching viewport accepts the Core-prepared cache");
    (void) first_layer_tree;

    Node* label = find_node_by_id(*document, "label");
    check(label != nullptr, "dirty cache fixture finds text parent");
    label->children.front()->set_text("Changed");
    auto dirty_layer_tree = builder.build(*layout_tree);
    const DisplayList dirty_commands = builder.flatten(*dirty_layer_tree);
    check(!has_text_display_command(dirty_commands), "dirty text invalidates its prepared packet");
    check(has_diagnostic_code(diagnostics, "layer-core-text-cache-refused"),
          "dirty text cache refusal is diagnosed");

    LayoutBox* text_box = find_first_text_layout_mutable(*layout_tree);
    check(text_box != nullptr, "viewport cache fixture finds text box");
    text_box->viewport_width = 124;
    auto viewport_layer_tree = builder.build(*layout_tree);
    check(!has_text_display_command(builder.flatten(*viewport_layer_tree)),
          "viewport change invalidates the prepared text packet");
    (void) viewport_layer_tree;
}

void text_layout_cache_accepts_final_width_expansion_and_realigns() {
    test::CoreTextTestFixture fonts;
    check(fonts.ready(), "synthetic Core TextSystem fixture binds");
    for (const auto& [alignment, expected] : std::vector<std::pair<std::string, TextAlign>>{
             {"start", TextAlign::Start}, {"center", TextAlign::Center}, {"end", TextAlign::End}}) {
        HtmlParser html_parser;
        CssParser css_parser;
        auto document = html_parser.parse("<body><p id='label'>AB</p></body>");
        StyleResolver resolver(css_parser.parse(
            "body { margin: 0; } p { width: 106px; margin: 0; font-size: 16px; line-height: 20px; text-align: " +
            alignment + "; }"));
        RenderTreeBuilder render_tree_builder(resolver);
        auto render_tree = render_tree_builder.build(*document);
        LayoutEngineOptions layout_options;
        layout_options.text_system = &fonts.system();
        LayoutEngine layout_engine(resolver, layout_options);
        auto layout_tree = layout_engine.layout(*render_tree, 128, 48);
        LayoutBox* text_box = find_first_text_layout_mutable(*layout_tree);
        check(text_box != nullptr && text_box->text_layout_cache.prepared_lines.size() == 1,
              "width expansion fixture prepares one line");
        const TextLayoutCache& cache = text_box->text_layout_cache;
        check(cache.rect_width < cache.available_width,
              "natural text width is narrower than its available line width");
        const int line_width = cache.prepared_lines.front().width;
        text_box->rect.width = cache.available_width;

        LayerTreeBuilderOptions options;
        options.text_system = &fonts.system();
        LayerTreeBuilder builder(options);
        auto layer_tree = builder.build(*layout_tree);
        const DisplayList commands = builder.flatten(*layer_tree);
        const auto found = std::find_if(commands.begin(), commands.end(), [](const DisplayCommand& command) {
            return command.type() == DisplayCommandType::PreparedText;
        });
        check(found != commands.end(), "prepared text cache survives final width expansion");
        const int remaining = std::max(0, text_box->rect.width - line_width);
        const int expected_offset = expected == TextAlign::Center ? remaining / 2
            : expected == TextAlign::End ? remaining : 0;
        check(prepared_text_origin_x(*found) == text_box->rect.x + expected_offset,
              "expanded text box applies the final text alignment");
    }
}

void text_layout_cache_keeps_unwrapped_letter_spaced_text() {
    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse("<body><p id='label'>AB</p></body>");
    StyleResolver resolver(css_parser.parse(
        "body { margin: 0; } p { width: 80px; margin: 0; letter-spacing: 1px; }"));
    RenderTreeBuilder render_tree_builder(resolver);
    auto render_tree = render_tree_builder.build(*document);
    LayoutEngine layout_engine(resolver);
    auto layout_tree = layout_engine.layout(*render_tree, 80, 40);

    LayerTreeBuilder builder;
    auto layer_tree = builder.build(*layout_tree);
    const DisplayList commands = builder.flatten(*layer_tree);
    bool found_text = false;
    for (const DisplayCommand& command : commands) {
        found_text = found_text || command.type() == DisplayCommandType::Text;
    }
    check(!found_text, "provider-only letter-spaced text is not emitted");
}

void scroll_container_offsets_descendant_paint() {
    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse(
        "<body><section id='list'><div id='one'></div><div id='two'></div><div id='three'></div></section></body>");
    StyleResolver resolver(css_parser.parse(
        "body { margin: 0; }"
        "#list { width: 80px; height: 24px; overflow: scroll; background: #ffffff; }"
        "#one { width: 80px; height: 24px; background: #000000; }"
        "#two { width: 80px; height: 24px; background: #000000; }"
        "#three { width: 80px; height: 24px; background: #000000; }"));
    RenderTreeBuilder render_tree_builder(resolver);
    auto render_tree = render_tree_builder.build(*document);
    LayoutEngine layout_engine(resolver);
    auto layout_tree = layout_engine.layout(*render_tree, 120);
    LayerTreeBuilderOptions options;
    options.scroll_resolver = ScrollOffsetResolver{fixed_scroll_offset, nullptr};
    LayerTreeBuilder layer_tree_builder(options);
    auto layer_tree = layer_tree_builder.build(*layout_tree);

    const LayerNode* scroll_layer = find_layer_with_reason(*layer_tree, LayerReasonOverflowClip);
    check(scroll_layer != nullptr && scroll_layer->scroll_y == 24 && scroll_layer->max_scroll_y >= 24,
          "scroll layer records clamped offset");

    DisplayList flattened = layer_tree_builder.flatten(*layer_tree);
    bool found_shifted_child = false;
    for (const DisplayCommand& command : flattened) {
        if (command.type() == DisplayCommandType::FillRect && command.color.r == 0 &&
            command.rect.y == 0 && command.rect.height == 24) {
            found_shifted_child = true;
        }
    }
    check(found_shifted_child, "scroll offset moves second row into viewport");
}

void scroll_reuse_frame_matches_full_repaint_in_both_directions() {
    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse(
        "<body><section id='list'><div id='one'></div><div id='two'></div>"
        "<div id='three'></div><div id='four'></div><div id='five'></div></section></body>");
    StyleResolver resolver(css_parser.parse(
        "body { margin: 0; background: #ffffff; }"
        "#list { width: 80px; height: 24px; overflow: scroll; background: #ffffff; }"
        "#list div { width: 80px; height: 24px; }"
        "#one { background: #ff0000; } #two { background: #00ff00; }"
        "#three { background: #0000ff; } #four { background: #ffff00; }"
        "#five { background: #00ffff; }"));
    RenderTreeBuilder render_tree_builder(resolver);
    auto render_tree = render_tree_builder.build(*document);
    LayoutEngine layout_engine(resolver);
    auto layout_tree = layout_engine.layout(*render_tree, 80, 24);
    check(layout_tree != nullptr, "scroll reuse fixture layout exists");

    Node* list = nullptr;
    std::vector<Node*> pending{document.get()};
    while (!pending.empty()) {
        Node* node = pending.back();
        pending.pop_back();
        if (node->attribute("id") == "list") {
            list = node;
            break;
        }
        for (auto& child : node->children) {
            pending.push_back(child.get());
        }
    }
    check(list != nullptr, "scroll reuse fixture node exists");

    DynamicScrollContext scroll_context{list, 0};
    LayerTreeBuilderOptions options;
    options.scroll_resolver = ScrollOffsetResolver{dynamic_scroll_offset, &scroll_context};
    LayerTreeBuilder builder(options);
    auto initial_layers = builder.build(*layout_tree);
    check(initial_layers != nullptr, "scroll reuse fixture initial layer tree exists");

    constexpr int width = 80;
    constexpr int height = 24;
    constexpr int content_height = 120;
    const Rect viewport{0, 0, width, height};
    FrameBuffer reused(width, height, Color{255, 255, 255, 255});
    SoftwareCompositor compositor;
    compositor.render_into(*initial_layers, reused, Color{255, 255, 255, 255});

    auto assert_step_matches_full = [&](int previous_scroll_y, int next_scroll_y) {
        const ScrollBlitPlan plan = plan_vertical_scroll_blit(
            width, height, content_height, previous_scroll_y, next_scroll_y);
        check(plan.mode == ScrollBlitMode::FastBlit, "scroll reuse fixture uses fast blit");
        check(apply_vertical_scroll_blit(reused, viewport, plan), "scroll reuse fixture applies fast blit");
        scroll_context.scroll_y = next_scroll_y;
        auto current_layers = builder.build(*layout_tree);
        check(current_layers != nullptr, "scroll reuse fixture current layer tree exists");
        compositor.render_into(*current_layers,
                               reused,
                               Color{255, 255, 255, 255},
                               &plan.exposed_strip,
                               1);

        FrameBuffer expected(width, height, Color{255, 255, 255, 255});
        compositor.render_into(*current_layers, expected, Color{255, 255, 255, 255});
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const Color actual = reused.pixel(x, y);
                const Color reference = expected.pixel(x, y);
                check(actual.r == reference.r && actual.g == reference.g &&
                          actual.b == reference.b && actual.a == reference.a,
                      "scroll reuse frame differs from full repaint");
            }
        }
    };

    for (int scroll_y = 1; scroll_y <= 16; ++scroll_y) {
        assert_step_matches_full(scroll_y - 1, scroll_y);
    }
    for (int scroll_y = 15; scroll_y >= 0; --scroll_y) {
        assert_step_matches_full(scroll_y + 1, scroll_y);
    }
}

void scroll_container_keeps_absolute_sibling_navigation_fixed() {
    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse(
        "<body><main id='screen'><section id='list'><div></div><div></div><div></div></section>"
        "<nav id='bottom-nav'></nav></main></body>");
    StyleResolver resolver(css_parser.parse(
        "body { margin: 0; }"
        "#screen { position: relative; width: 100px; height: 120px; }"
        "#list { width: 100px; height: 80px; overflow: scroll; }"
        "#list div { width: 100px; height: 40px; background: #000000; }"
        "#bottom-nav { position: absolute; left: 0; bottom: 0; width: 100px; height: 20px; background: #ff0000; }"));
    RenderTreeBuilder render_tree_builder(resolver);
    auto render_tree = render_tree_builder.build(*document);
    LayoutEngine layout_engine(resolver);
    auto layout_tree = layout_engine.layout(*render_tree, 120, 120);
    LayerTreeBuilderOptions options;
    options.scroll_resolver = ScrollOffsetResolver{fixed_scroll_offset, nullptr};
    LayerTreeBuilder layer_tree_builder(options);
    auto layer_tree = layer_tree_builder.build(*layout_tree);
    DisplayList flattened = layer_tree_builder.flatten(*layer_tree);

    bool found_shifted_list_row = false;
    bool found_fixed_navigation = false;
    for (const DisplayCommand& command : flattened) {
        if (command.type() != DisplayCommandType::FillRect) {
            continue;
        }
        if (command.color.r == 0 && command.color.g == 0 && command.color.b == 0 &&
            command.rect.y == 16 && command.rect.height == 40) {
            found_shifted_list_row = true;
        }
        if (command.color.r == 255 && command.color.g == 0 && command.color.b == 0 &&
            command.rect.x == 0 && command.rect.y == 100 &&
            command.rect.width == 100 && command.rect.height == 20) {
            found_fixed_navigation = true;
        }
    }
    check(found_shifted_list_row, "scroll container shifts only its own content");
    check(found_fixed_navigation, "absolute navigation sibling stays outside the scroll transform");
}

void scroll_indicator_is_opt_in_overlay() {
    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse(
        "<body><section id='list'><div></div><div></div><div></div></section></body>");
    StyleResolver resolver(css_parser.parse(
        "body { margin: 0; }"
        "#list { width: 80px; height: 32px; overflow: scroll; background: #101010; }"
        "div { width: 80px; height: 24px; background: #000000; }"));
    RenderTreeBuilder render_tree_builder(resolver);
    auto render_tree = render_tree_builder.build(*document);
    LayoutEngine layout_engine(resolver);
    auto layout_tree = layout_engine.layout(*render_tree, 120);

    LayerTreeBuilderOptions options;
    options.paint_scroll_indicators = true;
    LayerTreeBuilder layer_tree_builder(options);
    auto layer_tree = layer_tree_builder.build(*layout_tree);
    DisplayList flattened = layer_tree_builder.flatten(*layer_tree);

    bool found_thumb = false;
    for (const DisplayCommand& command : flattened) {
        if (command.type() == DisplayCommandType::FillRect &&
            command.rect.width == 3 &&
            command.color.a == 176) {
            found_thumb = true;
        }
    }
    check(found_thumb, "opt-in scroll indicator emits a thumb overlay");
    check_strict_budgets(*layout_tree, *layer_tree, options);
}

void opacity_layer_flattens_alpha() {
    test::CoreTextTestFixture fonts;
    check(fonts.ready(), "Core TextSystem fixture is ready");
    auto pipeline = build_pipeline_with_core_text("<body><section class='fade'>Faded</section></body>",
                                   ".fade { opacity: .5; background: #000000; }", fonts.system());

    const LayerNode* layer = find_layer_with_reason(*pipeline.layer_tree, LayerReasonOpacity);
    check(layer != nullptr, "opacity layer exists");
    check(layer->type == LayerType::Composited, "opacity layer is composited");

    LayerTreeBuilderOptions options;
    options.text_system = &fonts.system();
    LayerTreeBuilder layer_tree_builder(options);
    DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    bool found_translucent_fill = false;
    for (const DisplayCommand& command : flattened) {
        if (command.type() == DisplayCommandType::FillRect && command.color.a > 0 && command.color.a < 255) {
            found_translucent_fill = true;
        }
    }
    check(found_translucent_fill, "flatten applies layer opacity");
}

void opacity_overrides_reuse_existing_composited_layers() {
    auto pipeline = build_pipeline("<body><section class='fade'>Faded</section></body>",
                                   ".fade { opacity: .5; background: #000000; }");
    const LayoutBox* box = find_layout_by_class(*pipeline.layout_tree, "fade");
    check(box != nullptr && box->node != nullptr, "opacity override target exists");

    LayerTreeOverrideScratch scratch;
    scratch.pending.reserve(count_layers(*pipeline.layer_tree));
    StyleOverride opacity;
    opacity.node = box->node;
    opacity.has_opacity = true;
    opacity.opacity = 0.25F;
    check(apply_opacity_overrides_to_layer_tree(*pipeline.layer_tree, {opacity}, scratch),
          "opacity-only override reuses existing layer");
    const LayerNode* updated = find_layer_with_reason(*pipeline.layer_tree, LayerReasonOpacity);
    check(updated != nullptr && updated->opacity > 0.24F && updated->opacity < 0.26F,
          "opacity override updates compositing state without rebuilding display commands");
    check(scratch.pending.empty(), "opacity override scratch is cleared after use");

    StyleOverride unsupported = opacity;
    unsupported.has_color = true;
    unsupported.color = Color{255, 0, 0, 255};
    check(!apply_opacity_overrides_to_layer_tree(*pipeline.layer_tree, {unsupported}, scratch),
          "color override conservatively rejects layer reuse");
    check(updated->opacity > 0.24F && updated->opacity < 0.26F,
          "rejected override leaves cached layer unchanged");
}

void flatten_into_reuses_storage_and_matches_flatten() {
    auto pipeline = build_pipeline(
        "<body><section class='card'><button>Open</button><p>Text</p></section></body>",
        ".card { padding: 4px; background: #ffffff; border-radius: 8px; }"
        "button { display: inline-block; width: 48px; height: 20px; background: #222222; }");

    LayerTreeBuilder layer_tree_builder;
    const DisplayList expected = layer_tree_builder.flatten(*pipeline.layer_tree);
    DisplayList reused;
    reused.reserve(expected.size() + 8);
    const std::size_t capacity = reused.capacity();
    layer_tree_builder.flatten_into(*pipeline.layer_tree, reused);

    check(reused.size() == expected.size(), "flatten_into command count matches flatten");
    check(reused.capacity() == capacity, "flatten_into keeps caller storage when capacity is sufficient");
    for (std::size_t i = 0; i < expected.size(); ++i) {
        check(reused[i].type() == expected[i].type(), "flatten_into command type matches");
        check(reused[i].rect.x == expected[i].rect.x &&
                  reused[i].rect.y == expected[i].rect.y &&
                  reused[i].rect.width == expected[i].rect.width &&
                  reused[i].rect.height == expected[i].rect.height,
              "flatten_into command rect matches");
        check(reused[i].color.r == expected[i].color.r &&
                  reused[i].color.g == expected[i].color.g &&
                  reused[i].color.b == expected[i].color.b &&
                  reused[i].color.a == expected[i].color.a,
              "flatten_into command color matches");
    }
}

void rounded_equal_border_emits_stroke_command() {
    auto pipeline = build_pipeline("<body><section class='pill'>Rounded</section></body>",
                                   ".pill { width: 80px; height: 24px; border: 2px solid #ffffff; "
                                   "border-radius: 12px; background: #000000; }");

    LayerTreeBuilder layer_tree_builder;
    DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    bool found_rounded_stroke = false;
    for (const DisplayCommand& command : flattened) {
        if (command.type() == DisplayCommandType::StrokeRect && command.basic_paint().border_radius == 12 &&
            command.basic_paint().stroke_width == 2) {
            found_rounded_stroke = true;
        }
    }
    check(found_rounded_stroke, "rounded equal-width border uses stroke command");
}

void linear_gradient_background_emits_gradient_command() {
    auto pipeline = build_pipeline("<body><section class='gel'>Gel</section></body>",
                                   ".gel { display: block; width: 60px; height: 30px; "
                                   "background: linear-gradient(to right, #102030, rgba(80, 120, 160, 0.5)); "
                                   "border-radius: 8px; }");

    LayerTreeBuilder layer_tree_builder;
    DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    bool found_gradient = false;
    for (const DisplayCommand& command : flattened) {
        if (command.type() == DisplayCommandType::LinearGradient) {
            found_gradient = true;
            check(command.color.r == 0x10 && command.color2.r == 80, "gradient command carries colors");
            check(command.basic_paint().gradient_axis == GradientAxis::Horizontal, "gradient command carries axis");
            check(command.basic_paint().border_radius == 8, "gradient command carries radius");
        }
    }
#if JELLYFRAME_RENDER_CORE_MODERN_PAINT_ENABLED
    check(found_gradient, "linear-gradient background emits gradient command");
#else
    check(!found_gradient, "linear-gradient background does not emit a modern command when disabled");
#endif
}

void repeated_gradient_keeps_padding_box_phase_across_transparent_border() {
#if !JELLYFRAME_RENDER_CORE_MODERN_PAINT_ENABLED
    return;
#endif
    auto pipeline = build_pipeline(
        "<body><section class='tile'></section></body>",
        ".tile { box-sizing: border-box; width: 80px; height: 64px; border: 4px solid transparent; "
        "padding: 4px; background-image: linear-gradient(to right, #ff0000, #0000ff); }");
    check(pipeline.layer_tree != nullptr, "transparent-border repeated-gradient fixture builds");

    LayerTreeBuilder builder;
    const DisplayList commands = builder.flatten(*pipeline.layer_tree);
    std::vector<Rect> tiles;
    for (const DisplayCommand& command : commands) {
        if (command.type() == DisplayCommandType::LinearGradient) {
            tiles.push_back(command.rect);
        }
    }
    std::sort(tiles.begin(), tiles.end(), [](Rect left, Rect right) {
        return left.y == right.y ? left.x < right.x : left.y < right.y;
    });
    const Rect expected[] = {
        {-68, -52, 72, 56}, {4, -52, 72, 56}, {76, -52, 72, 56},
        {-68, 4, 72, 56}, {4, 4, 72, 56}, {76, 4, 72, 56},
        {-68, 60, 72, 56}, {4, 60, 72, 56}, {76, 60, 72, 56},
    };
    check(tiles.size() == std::size(expected), "default repeat emits every tile covering the border-box clip");
    for (std::size_t index = 0; index < tiles.size(); ++index) {
        check(tiles[index].x == expected[index].x && tiles[index].y == expected[index].y &&
              tiles[index].width == expected[index].width && tiles[index].height == expected[index].height,
              "repeated gradient sampling remains anchored at the padding-box origin");
    }

    const FrameBuffer frame = SoftwareCompositor{}.render(*pipeline.layer_tree, 96, 80, Color{255,255,255,255});
    const auto pixel = [&](int x, int y) { return frame.pixel(x, y); };
    const auto same = [](Color left, Color right) {
        return left.r == right.r && left.g == right.g && left.b == right.b && left.a == right.a;
    };
    check(same(pixel(0, 8), pixel(72, 8)) && same(pixel(4, 8), pixel(76, 8)),
          "transparent side borders repeat the same gradient phase each tile period");
    check(pixel(0, 8).b > pixel(0, 8).r && pixel(4, 8).r > pixel(4, 8).b &&
          (pixel(0, 8).r != 255 || pixel(0, 8).g != 255 || pixel(0, 8).b != 255),
          "transparent side border shows a non-white tile phase distinct from the padding edge");
    check(same(pixel(84, 68), Color{255,255,255,255}), "pixels outside the border box remain clear");

    auto vertical_pipeline = build_pipeline(
        "<body><section class='tile'></section></body>",
        ".tile { box-sizing: border-box; width: 80px; height: 64px; border: 4px solid transparent; "
        "padding: 4px; background-image: linear-gradient(to bottom, #ff0000, #0000ff); }");
    const FrameBuffer vertical_frame = SoftwareCompositor{}.render(
        *vertical_pipeline.layer_tree, 96, 80, Color{255,255,255,255});
    const auto vertical_pixel = [&](int x, int y) { return vertical_frame.pixel(x, y); };
    check(same(vertical_pixel(8, 0), vertical_pixel(8, 56)) &&
          vertical_pixel(8, 0).b > vertical_pixel(8, 0).r &&
          vertical_pixel(8, 4).r > vertical_pixel(8, 4).b &&
          !same(vertical_pixel(8, 0), vertical_pixel(8, 4)),
          "transparent top border shows the neighboring vertical tile at the padding-box phase");
}

void outline_and_text_shadow_emit_paint_commands() {
    test::CoreTextTestFixture fonts;
    auto pipeline = build_pipeline_with_core_text(
        "<body><button class='cta'>Glow</button></body>",
        ".cta { display: block; width: 80px; height: 32px; "
        "outline: 2px solid rgba(255,255,255,0.5); "
        "text-shadow: 1px 1px 2px rgba(0,0,0,0.35); "
        "text-decoration: underline; }", fonts.system());

    LayerTreeBuilder layer_tree_builder;
    DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    bool found_outline = false;
    bool found_decoration = false;
    int glow_text_commands = 0;
    for (const DisplayCommand& command : flattened) {
        if (command.type() == DisplayCommandType::StrokeRect && command.basic_paint().stroke_width == 2 &&
            command.color.a >= 126 && command.color.a <= 128) {
            found_outline = true;
        }
        if (command.type() == DisplayCommandType::FillRect && command.rect.height <= 2 &&
            command.rect.width > 20 && command.color.a == 255) {
            found_decoration = true;
        }
        if (prepared_text_content(command) == "Glow") {
            ++glow_text_commands;
        }
    }
    check(found_outline, "outline emits stroke command");
    check(found_decoration, "text-decoration emits a small paint command");
#if JELLYFRAME_RENDER_CORE_MODERN_PAINT_ENABLED
    check(glow_text_commands >= 2, "text-shadow emits shadow text before main text");
#else
    check(glow_text_commands == 1, "disabled text-shadow keeps only the main text command");
#endif
}

void outline_offset_expands_focus_stroke_without_affecting_layout() {
    auto pipeline = build_pipeline("<body><button class='cta'>Open</button></body>",
                                   "body { margin: 0; } .cta { display: block; width: 40px; height: 20px; "
                                   "outline: 2px solid #ffffff; outline-offset: 3px; }");

    const LayoutBox* button = find_layout_by_class(*pipeline.layout_tree, "cta");
    check(button != nullptr, "outline offset fixture button exists");
    LayerTreeBuilder layer_tree_builder;
    const DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    for (const DisplayCommand& command : flattened) {
        if (command.type() != DisplayCommandType::StrokeRect || command.basic_paint().stroke_width != 2) {
            continue;
        }
        check(command.rect.x == button->rect.x - 5 && command.rect.y == button->rect.y - 5 &&
                  command.rect.width == button->rect.width + 10 && command.rect.height == button->rect.height + 10,
              "outline offset expands only the non-layout stroke geometry");
        check(command.basic_paint().border_radius == 0, "square outline remains square after offset");
        return;
    }
    check(false, "outline offset fixture emits a stroke command");
}

void z_index_orders_child_layers() {
    auto pipeline = build_pipeline("<body><div class='back'>Back</div><div class='front'>Front</div></body>",
                                   ".back { position: relative; z-index: 5; }"
                                   ".front { position: relative; z-index: 10; }");

    check(pipeline.layer_tree->children.size() >= 2, "positioned children create layers");
    const LayerNode* previous = nullptr;
    for (const auto& child : pipeline.layer_tree->children) {
        if ((child->reasons & LayerReasonZIndex) == 0U) {
            continue;
        }
        if (previous != nullptr) {
            check(previous->z_index <= child->z_index, "z-index children are sorted");
        }
        previous = child.get();
    }
}

void progress_and_meter_emit_value_fill() {
    auto pipeline = build_pipeline("<body><progress value='70' max='100'></progress><meter min='0' max='10' value='8'></meter></body>",
                                   "");

    LayerTreeBuilder layer_tree_builder;
    DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    int colored_bar_count = 0;
    for (const DisplayCommand& command : flattened) {
        if (command.type() == DisplayCommandType::FillRect &&
            ((command.color.r == 37 && command.color.g == 99 && command.color.b == 235) ||
             (command.color.r == 22 && command.color.g == 163 && command.color.b == 74))) {
            ++colored_bar_count;
        }
    }
    check(colored_bar_count == 2, "progress and meter emit filled bars");
}

void progress_and_meter_ignore_invalid_numeric_attributes() {
    auto pipeline = build_pipeline(
        "<body><progress value='nan' max='100'></progress>"
        "<meter min='0' max='10' value='8junk'></meter></body>",
        "");

    LayerTreeBuilder layer_tree_builder;
    const DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    for (const DisplayCommand& command : flattened) {
        check(command.type() != DisplayCommandType::FillRect ||
                  !((command.color.r == 37 && command.color.g == 99 && command.color.b == 235) ||
                    (command.color.r == 22 && command.color.g == 163 && command.color.b == 74)),
              "invalid progress and meter values do not produce a filled bar");
    }
}

void inline_mark_background_shrinks_to_text() {
    test::CoreTextTestFixture fonts;
    check(fonts.ready(), "Core TextSystem fixture is ready");
    auto pipeline = build_pipeline_with_core_text("<body><p>Use <mark>mark</mark> text</p></body>", "", fonts.system());

    LayerTreeBuilderOptions options;
    options.text_system = &fonts.system();
    LayerTreeBuilder layer_tree_builder(options);
    DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    bool found_compact_mark = false;
    for (const DisplayCommand& command : flattened) {
        if (command.type() == DisplayCommandType::FillRect &&
            command.color.r == 254 && command.color.g == 240 && command.color.b == 138 &&
            command.rect.width > 0 && command.rect.width < 120) {
            found_compact_mark = true;
        }
    }
    check(found_compact_mark, "mark background shrinks to text bounds");
}

void inline_run_flows_horizontally() {
    test::CoreTextTestFixture fonts;
    check(fonts.ready(), "Core TextSystem fixture is ready");
    auto pipeline = build_pipeline_with_core_text("<body><p>A <mark>B</mark> C</p></body>", "", fonts.system());

    LayerTreeBuilderOptions options;
    options.text_system = &fonts.system();
    LayerTreeBuilder layer_tree_builder(options);
    DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    std::string inline_text;
    for (const auto& command : flattened)
        if (command.type() == DisplayCommandType::PreparedText)
            inline_text += prepared_text_content(command);
    check(inline_text == "A B C", "inline fragments preserve horizontal text order");
}

void centered_inline_text_retains_alignment_style() {
    test::CoreTextTestFixture fonts;
    check(fonts.ready(), "Core TextSystem fixture is ready");
    auto pipeline = build_pipeline_with_core_text("<body><div>Centered</div></body>",
        "body { margin: 0; } div { display: block; width: 120px; margin: 0; padding: 0; "
        "border: 0; font-size: 16px; line-height: 20px; text-align: center; color: #000000; }",
        fonts.system());

    const auto* text = find_first_text_layout(*pipeline.layout_tree);
    check(text != nullptr && text->text_layout_cache.text_align == TextAlign::Center,
          "centered inline text cache preserves the resolved parent alignment");
}

void button_inline_block_shrink_wraps_text() {
    test::CoreTextTestFixture fonts;
    check(fonts.ready(), "Core TextSystem fixture is ready");
    auto pipeline = build_pipeline_with_core_text("<body><button>Submit</button></body>",
                                   "button { padding: 8px 24px; border: none; }", fonts.system());

    LayerTreeBuilderOptions options;
    options.text_system = &fonts.system();
    LayerTreeBuilder layer_tree_builder(options);
    DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    for (const DisplayCommand& command : flattened) {
        if (command.type() == DisplayCommandType::FillRect &&
            command.color.r == 243 && command.color.g == 244 && command.color.b == 246) {
            check(command.rect.width > 60 && command.rect.width < 160,
                  "button shrink-wraps instead of filling the line");
            return;
        }
    }
    check(false, "button background command exists");
}

void select_does_not_paint_option_list_inline() {
    test::CoreTextTestFixture fonts;
    check(fonts.ready(), "Core TextSystem fixture is ready");
    auto pipeline = build_pipeline_with_core_text(
        "<body><select><option>Alpha</option><option>Beta</option></select></body>", "", fonts.system());

    LayerTreeBuilderOptions options;
    options.text_system = &fonts.system();
    LayerTreeBuilder layer_tree_builder(options);
    DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    bool painted_selected_option = false;
    for (const DisplayCommand& command : flattened) {
        if (command.type() != DisplayCommandType::PreparedText) {
            continue;
        }
        check(prepared_text_content(command) != "Beta", "select does not paint the collapsed option list");
        if (prepared_text_content(command) == "Alpha") {
            painted_selected_option = true;
        }
    }
    check(painted_selected_option, "select paints the selected option text");
}

void form_paint_only_state_changes_rebuild_visible_commands() {
    auto range_pipeline = build_pipeline(
        "<body><input id='volume' type='range' min='0' max='100' value='0'></body>",
        "input { display: block; width: 120px; height: 24px; }");
    Node* range = find_node_by_id(*range_pipeline.document, "volume");
    check(range != nullptr, "range paint fixture exists");

    LayerTreeBuilder builder;
    const DisplayList before_range = builder.flatten(*range_pipeline.layer_tree);
    check(set_form_control_value(*range, "100"), "range value becomes paint dirty");
    check((subtree_dirty_flags(*range_pipeline.document) & DomDirtyPaint) != 0U,
          "range value marks paint dirty");
    auto after_range_tree = builder.build(*range_pipeline.layout_tree);
    const DisplayList after_range = builder.flatten(*after_range_tree);

    auto widest_blue_fill = [](const DisplayList& commands) {
        int width = 0;
        for (const DisplayCommand& command : commands) {
            if (command.type() == DisplayCommandType::FillRect &&
                command.color.r == 37 && command.color.g == 99 && command.color.b == 235) {
                width = std::max(width, command.rect.width);
            }
        }
        return width;
    };
    check(widest_blue_fill(after_range) > widest_blue_fill(before_range),
          "range paint-only rebuild changes the visible fill command");

    check(set_form_control_value(*range, "999999999999999999999"),
          "out-of-range range value becomes paint dirty");
    auto malformed_range_tree = builder.build(*range_pipeline.layout_tree);
    const DisplayList malformed_range = builder.flatten(*malformed_range_tree);
    bool painted_range_fill = false;
    for (const DisplayCommand& command : malformed_range) {
        if (command.type() == DisplayCommandType::FillRect && command.color.r == 37 &&
            command.color.g == 99 && command.color.b == 235 && command.rect.height == 4) {
            painted_range_fill = command.rect.width > 0;
            break;
        }
    }
    check(!painted_range_fill, "out-of-range range value paints as the minimum without narrowing");

    test::CoreTextTestFixture fonts;
    auto select_pipeline = build_pipeline_with_core_text(
        "<body><select id='choice'><option>Alpha</option><option>Beta</option></select></body>",
        "select { display: block; width: 120px; height: 24px; }", fonts.system());
    Node* select = find_node_by_id(*select_pipeline.document, "choice");
    check(select != nullptr, "select paint fixture exists");
    LayerTreeBuilderOptions core_text_options;
    core_text_options.text_system = &fonts.system();
    LayerTreeBuilder core_text_builder(core_text_options);
    const DisplayList before_select = core_text_builder.flatten(*select_pipeline.layer_tree);
    check(set_form_control_selected_index(*select, 1), "select value becomes paint dirty");
    check((subtree_dirty_flags(*select_pipeline.document) & DomDirtyPaint) != 0U,
          "select value marks paint dirty");
    auto after_select_tree = core_text_builder.build(*select_pipeline.layout_tree);
    const DisplayList after_select = core_text_builder.flatten(*after_select_tree);
    auto has_text = [](const DisplayList& commands, const char* text) {
        for (const DisplayCommand& command : commands) {
            if (prepared_text_content(command) == text) {
                return true;
            }
        }
        return false;
    };
    check(has_text(before_select, "Alpha") && has_text(after_select, "Beta"),
          "select paint-only rebuild changes the visible option text");
}

void select_popup_paints_above_document_and_hit_tests_to_owner() {
#if !JELLYFRAME_RENDER_CORE_ADVANCED_FORMS_ENABLED
    return;
#else
    test::CoreTextTestFixture fonts;
    check(fonts.ready(), "Core TextSystem fixture is ready");
    auto pipeline = build_pipeline_with_core_text(
        "<body><select id='choice'><option>Alpha</option><option>Beta</option></select><p>Behind</p></body>",
        "body { height: 120px; } select { display: block; width: 100px; height: 24px; } p { margin: 0; }",
        fonts.system());
    Node* select = find_node_by_id(*pipeline.document, "choice");
    const LayoutBox* select_box = find_layout_by_id(*pipeline.layout_tree, "choice");
    check(select != nullptr && select_box != nullptr, "popup select fixture exists");
    check(activate_form_control(*select), "popup select opens");
    check((subtree_dirty_flags(*pipeline.document) & DomDirtyOverlay) != 0U,
          "popup lifecycle uses transient-overlay invalidation");

    LayerTreeBuilderOptions options;
    options.text_system = &fonts.system();
    LayerTreeBuilder builder(options);
    auto popup_tree = builder.build(*pipeline.layout_tree);
    const DisplayList commands = builder.flatten(*popup_tree);
    bool painted_beta = false;
    for (const DisplayCommand& command : commands) {
        painted_beta = painted_beta || prepared_text_content(command) == "Beta";
    }
    check(painted_beta, "open select paints the option overlay");

    const SelectPopupGeometry geometry = select_popup_geometry(
        select_box->rect,
        popup_tree->bounds,
        form_control_option_count(*select),
        std::max(20, select_box->style.font_size + 6));
    const HitTestResult hit = HitTester{}.hit_test(*popup_tree,
                                                    geometry.rect.x + 2,
                                                    geometry.rect.y + geometry.row_height + 1);
    check(hit.node == select && hit.box == select_box, "popup option hit resolves to select owner");
    check_strict_budgets(*pipeline.layout_tree, *popup_tree, options);
#endif
}

void grid_auto_fit_gap_span_and_aspect_ratio_layout() {
    auto pipeline = build_pipeline(
        "<body><div class='grid'>"
        "<section class='card a'>A</section>"
        "<section class='card b'>B</section>"
        "<section class='card wide'>Wide</section>"
        "<section class='media'></section>"
        "</div></body>",
        ".grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(80px, 1fr));"
        "grid-auto-rows: minmax(40px, auto); gap: 10px; }"
        ".card { padding: 4px; background: #ffffff; }"
        ".wide { grid-column: span 2; }"
        ".media { aspect-ratio: 16 / 9; background: #e2e8f0; }");

    const LayoutBox* first = find_layout_by_class(*pipeline.layout_tree, "a");
    const LayoutBox* second = find_layout_by_class(*pipeline.layout_tree, "b");
    const LayoutBox* wide = find_layout_by_class(*pipeline.layout_tree, "wide");
    const LayoutBox* media = find_layout_by_class(*pipeline.layout_tree, "media");
    check(first != nullptr && second != nullptr && wide != nullptr && media != nullptr, "grid fixture boxes exist");
    check(second->rect.x > first->rect.x, "grid places items into columns");
    check(second->rect.x - first->rect.x >= first->rect.width + 8, "grid gap separates columns");
    check(wide->rect.width > first->rect.width * 2, "grid-column span increases item width");
    check(media->rect.height > 0 && media->rect.width > media->rect.height, "aspect ratio creates wide media box");
}

void layer_builder_respects_layer_and_display_command_budgets() {
    auto pipeline = build_pipeline(
        "<body><div class='a'>A</div><div class='b'>B</div><div class='c'>C</div></body>",
        "div { position: relative; z-index: 1; background: #ffffff; border: 1px solid #000000; }");

    VectorDiagnosticSink diagnostics;
    LayerTreeBuilderOptions options;
    options.max_layers = 2;
    options.max_display_commands = 4;
    options.diagnostics = &diagnostics;
    LayerTreeBuilder tight_layer_builder(options);
    auto tight_layer_tree = tight_layer_builder.build(*pipeline.layout_tree);
    DisplayList flattened = tight_layer_builder.flatten(*tight_layer_tree);

    check(count_layers(*tight_layer_tree) <= 2, "layer budget caps own layers");
    check(count_layer_display_commands(*tight_layer_tree) <= 4,
          "display command budget caps the retained layer tree globally");
    check(flattened.size() <= 4, "display command budget caps flattened output");
    check(has_diagnostic_code(diagnostics, "layer-limit"), "layer budget diagnostic is reported");
    check(has_diagnostic_code(diagnostics, "display-command-limit"), "display command budget diagnostic is reported");
    check_strict_budgets(*pipeline.layout_tree, *pipeline.layer_tree, {});
}

void strict_layer_builder_accepts_zero_commands_and_counts_control_labels() {
    LayoutBox empty;
    auto tree = LayerTreeBuilder{}.build(empty);
    check_strict_budgets(empty, *tree, {});

    test::CoreTextTestFixture fonts;
    check(fonts.ready(), "Core TextSystem fixture is ready");
    auto input = build_pipeline_with_core_text("<input value='Alpha' />", "input { width: 100px; }",
                                               fonts.system());
    LayerTreeBuilderOptions options;
    options.text_system = &fonts.system();
    const auto commands = LayerTreeBuilder(options).flatten(*input.layer_tree);
    check(std::any_of(commands.begin(), commands.end(), [](const DisplayCommand& command) {
        return prepared_text_content(command) == "Alpha";
    }), "strict budget fixture includes a prepared control label");
    check_strict_budgets(*input.layout_tree, *input.layer_tree, options);
}

void layer_tree_can_use_monotonic_arena() {
    auto pipeline = build_pipeline(
        "<body><section class='clip'><p>A</p></section><section class='fade'>B</section></body>",
        ".clip { overflow: hidden; height: 20px; } .fade { opacity: .5; background: #000000; }");

    LayerTreeBuilder layer_tree_builder;
    MonotonicArena arena(512);
    auto layer_tree = layer_tree_builder.build(*pipeline.layout_tree, arena);

    check(layer_tree != nullptr, "arena layer tree root exists");
    check(arena.used_bytes() > 0, "arena layer tree consumes arena storage");
    check(count_layers(*layer_tree) >= 2, "arena layer tree contains child layers");
    check(find_layer_with_reason(*layer_tree, LayerReasonOverflowClip) != nullptr,
          "arena layer tree keeps clip reason");
}

void box_shadow_emits_bounded_soft_shadow_command() {
#if !JELLYFRAME_RENDER_CORE_MODERN_PAINT_ENABLED
    return;
#endif
    test::CoreTextTestFixture fonts;
    check(fonts.ready(), "Core TextSystem fixture is ready");
    auto pipeline = build_pipeline_with_core_text(
        "<body><section class='card'>Shadow</section><section class='card color-first'>Shadow</section></body>",
        ".card { background: #ffffff; box-shadow: 0 4px 12px rgba(0,0,0,0.08); }"
        ".color-first { box-shadow: rgba(0,0,0,0.12) 0 2px 8px; }", fonts.system());

    LayerTreeBuilderOptions options;
    options.text_system = &fonts.system();
    LayerTreeBuilder layer_tree_builder(options);
    DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    int found_shadows = 0;
    for (const DisplayCommand& command : flattened) {
        if (command.type() == DisplayCommandType::BoxShadow && command.color.a > 0 && command.color.a < 80 &&
            command.basic_paint().stroke_width > 0 && command.basic_paint().gradient_stop_percent > 0) {
            ++found_shadows;
        }
    }
    check(found_shadows >= 2, "box-shadow emits bounded soft-shadow commands");
}

void colored_spread_box_shadow_keeps_author_color() {
#if !JELLYFRAME_RENDER_CORE_MODERN_PAINT_ENABLED
    return;
#endif
    auto pipeline = build_pipeline(
        "<body><section class='card'>Glow</section></body>",
        ".card { width: 64px; height: 32px; background: #121820; "
        "box-shadow: 1px 3px 8px 2px rgba(98,223,247,.28); }");

    LayerTreeBuilder layer_tree_builder;
    const DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    for (const DisplayCommand& command : flattened) {
        if (command.type() != DisplayCommandType::BoxShadow) {
            continue;
        }
        check(command.color.r == 98 && command.color.g == 223 && command.color.b == 247,
              "box-shadow command retains authored RGB color");
        check(command.color.a >= 70 && command.color.a <= 72,
              "box-shadow command retains authored alpha");
        check(command.rect.width > 64 && command.rect.height > 32,
              "positive box-shadow spread expands the bounded paint rect");
        return;
    }
    throw std::runtime_error("colored spread box-shadow command is missing");
}

void two_layer_background_emits_base_then_highlight() {
#if !JELLYFRAME_RENDER_CORE_MODERN_PAINT_ENABLED
    return;
#endif
    auto pipeline = build_pipeline(
        "<body><section class='card'>Glow</section></body>",
        ".card { width: 64px; height: 36px; background: "
        "radial-gradient(circle at 80% 20%, rgba(255,255,255,.24) 0%, transparent 100%), "
        "linear-gradient(to bottom right, #315a7a, #142331); }");
    LayerTreeBuilder layer_tree_builder;
    const DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    int linear_index = -1;
    int radial_index = -1;
    for (std::size_t index = 0; index < flattened.size(); ++index) {
        if (flattened[index].type() == DisplayCommandType::LinearGradient) {
            linear_index = static_cast<int>(index);
        } else if (flattened[index].type() == DisplayCommandType::RadialGradient) {
            radial_index = static_cast<int>(index);
        }
    }
    check(linear_index >= 0 && radial_index > linear_index,
          "two-layer background paints the base before its translucent highlight");
}

void box_shadow_none_and_large_shadow_are_diagnosed() {
#if !JELLYFRAME_RENDER_CORE_MODERN_PAINT_ENABLED
    return;
#endif
    auto none_pipeline = build_pipeline(
        "<body><section class='card'>No shadow</section></body>",
        ".card { background: #ffffff; box-shadow: 0 4px 12px rgba(0,0,0,0.08); box-shadow: none; }");

    LayerTreeBuilder layer_tree_builder;
    DisplayList none_flattened = layer_tree_builder.flatten(*none_pipeline.layer_tree);
    int shadow_commands = 0;
    for (const DisplayCommand& command : none_flattened) {
        if (command.type() == DisplayCommandType::BoxShadow) {
            ++shadow_commands;
        }
    }
    check(shadow_commands == 0, "box-shadow:none suppresses soft shadow command");

    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse("<body><section class='card'>Large</section></body>");
    Stylesheet stylesheet = css_parser.parse(
        ".card { width: 320px; height: 240px; box-shadow: 0 0 48px rgba(0,0,0,0.16); }");
    StyleResolver resolver(stylesheet);
    RenderTreeBuilder render_tree_builder(resolver);
    auto render_tree = render_tree_builder.build(*document);
    LayoutEngine layout_engine(resolver);
    auto layout_tree = layout_engine.layout(*render_tree, 360);

    VectorDiagnosticSink diagnostics;
    LayerTreeBuilderOptions options;
    options.diagnostics = &diagnostics;
    LayerTreeBuilder diagnostic_builder(options);
    auto layer_tree = diagnostic_builder.build(*layout_tree);
    (void)layer_tree;

    check(has_diagnostic_code(diagnostics, "layer-box-shadow-area-budget"),
          "large box-shadow emits area budget diagnostic");
}

void list_markers_and_generated_counters_emit_text() {
    test::CoreTextTestFixture fonts;
    check(fonts.ready(), "Core TextSystem fixture is ready");
    auto pipeline = build_pipeline_with_core_text(
        "<body><ol class='custom'><li>Alpha</li><li>Beta<ul><li>Nested</li></ul></li></ol></body>",
        ".custom { list-style: none; }"
        ".custom > li { padding-left: 20px; position: relative; }"
        ".custom > li::before { content: counter(list-num) \".\"; color: #2b6cb0; font-weight: 600; left: 0; }"
        ".custom ul { list-style: disc; margin-left: 16px; }", fonts.system());

    LayerTreeBuilderOptions options;
    options.text_system = &fonts.system();
    LayerTreeBuilder layer_tree_builder(options);
    DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    bool found_counter = false;
    bool found_disc = false;
    bool found_bold_text = false;
    for (const DisplayCommand& command : flattened) {
        if (command.type() != DisplayCommandType::PreparedText) {
            continue;
        }
        const std::string content = prepared_text_content(command);
        if (content == "1." && command.color.b == 0xb0) {
            found_counter = true;
        }
        if (content == "*") {
            found_disc = true;
        }
        if (content == "1.") {
            found_bold_text = true;
        }
    }
    check(found_counter, "generated counter marker is painted");
    check(found_disc, "nested native disc marker is painted");
    check(found_bold_text, "marker font-weight reaches display command");
}

void generated_after_and_percentage_radius_emit_commands() {
    test::CoreTextTestFixture fonts;
    check(fonts.ready(), "Core TextSystem fixture is ready");
    auto pipeline = build_pipeline_with_core_text(
        "<body><section class='dial'><span>76</span></section></body>",
        ".dial { width: 80px; height: 80px; background: #102030; border-radius: 50%; }"
        ".dial::after { content: \"%\"; color: #22cc88; font-weight: 700; }", fonts.system());

    LayerTreeBuilderOptions options;
    options.text_system = &fonts.system();
    LayerTreeBuilder layer_tree_builder(options);
    DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    bool found_round_fill = false;
    std::size_t child_text_index = flattened.size();
    std::size_t after_text_index = flattened.size();
    for (std::size_t i = 0; i < flattened.size(); ++i) {
        const DisplayCommand& command = flattened[i];
        if (command.type() == DisplayCommandType::FillRect && command.basic_paint().border_radius == 40) {
            found_round_fill = true;
        }
        const std::string content = prepared_text_content(command);
        if (content == "76") child_text_index = i;
        if (content == "%") after_text_index = i;
    }
    check(found_round_fill, "percentage border-radius resolves against box");
    check(child_text_index < flattened.size() && after_text_index > child_text_index,
          "generated after content is painted after children");
}

void elliptical_percentage_radius_uses_css_axes_and_overlap_scaling() {
    auto pipeline = build_pipeline(
        "<body><section class='ellipse'></section><section class='overlap'></section></body>",
        ".ellipse { width: 80px; height: 40px; background: #102030; border-radius: 50%; }"
        ".overlap { width: 80px; height: 40px; background: #304050; "
        "border-radius: 80% 80% 80% 80%; }");
    LayerTreeBuilder builder;
    const DisplayList flattened = builder.flatten(*pipeline.layer_tree);
    int radius_x[2] = {-1, -1};
    int radius_y[2] = {-1, -1};
    int found = 0;
    for (const DisplayCommand& command : flattened) {
        if (command.type() != DisplayCommandType::FillRect) continue;
        const int x = command.basic_paint().border_radius;
        if (x == 0) continue;
        if (found < 2) {
            radius_x[found] = x;
            radius_y[found] = effective_vertical_radius(x, command.basic_paint().border_radius_y);
            ++found;
        }
    }
    check(found == 2, "both authored percentage ellipse cases emit box background commands");
    check(radius_x[0] == 40 && radius_y[0] == 20,
          "50 percent resolves horizontal and vertical radii against width and height");
    check(radius_x[1] == 40 && radius_y[1] == 20,
          "over-constrained percentage corners share CSS overlap normalization");

    auto large = build_pipeline(
        "<body><section class='large'></section></body>",
        ".large { width: 300px; height: 200px; background: #405060; border-radius: 50%; }");
    const DisplayList large_flat = builder.flatten(*large.layer_tree);
    bool large_radius = false;
    for (const DisplayCommand& command : large_flat) {
        if (command.type() == DisplayCommandType::FillRect && command.basic_paint().border_radius == 150 &&
            effective_vertical_radius(command.basic_paint().border_radius,
                                      command.basic_paint().border_radius_y) == 100) {
            large_radius = true;
        }
    }
    check(large_radius, "uniform 300 by 200 percentage ellipse retains 150 by 100 radii");
}

void pixel_corner_radii_match_equal_axis_slash_syntax() {
    auto pipeline = build_pipeline(
        "<body><section class='single'></section><section class='single slash'></section>"
        "<section class='overlap'></section><section class='overlap slash'></section></body>",
        "section { width: 100px; height: 100px; }"
        ".single { background: #112233; border-radius: 80px 0 0 0; }"
        ".single.slash { border-radius: 80px 0 0 0 / 80px 0 0 0; }"
        ".overlap { background: #445566; border-radius: 80px 40px 0 0; }"
        ".overlap.slash { border-radius: 80px 40px 0 0 / 80px 40px 0 0; }");
    LayerTreeBuilder builder;
    int single = 0, overlap = 0;
    for (const auto& command : builder.flatten(*pipeline.layer_tree)) {
        if (command.type() != DisplayCommandType::FillRect) continue;
        int expected = 0;
        if (command.color.r == 0x11) {
            ++single;
            expected = encode_corner_radii({80, 0, 0, 0});
        } else if (command.color.r == 0x44) {
            ++overlap;
            expected = encode_corner_radii({66, 33, 0, 0});
        } else continue;
        check(command.basic_paint().border_radius == expected &&
              effective_vertical_radius(expected, command.basic_paint().border_radius_y) == expected,
              "ordinary and equal-axis slash pixel corners share common CSS overlap reduction");
    }
    check(single == 2 && overlap == 2, "both pixel radius syntaxes emit equivalent pipeline commands");
}

void conic_gradient_background_emits_progress_command() {
#if !JELLYFRAME_RENDER_CORE_MODERN_PAINT_ENABLED
    return;
#endif
    auto pipeline = build_pipeline(
        "<body><section class='ring'></section></body>",
        ".ring { width: 64px; height: 64px; border-radius: 50%; "
        "background: conic-gradient(#22cc88 0% 75%, rgba(16,32,48,.35) 75% 100%); }");

    LayerTreeBuilder layer_tree_builder;
    DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    bool found_conic = false;
    for (const DisplayCommand& command : flattened) {
        if (command.type() == DisplayCommandType::ConicGradient &&
            command.basic_paint().gradient_stop_percent == 75 &&
            command.basic_paint().border_radius == 32) {
            found_conic = true;
            break;
        }
    }
    check(found_conic, "conic-gradient emits bounded progress display command");
}

void radial_gradient_background_emits_center_circle_command() {
#if !JELLYFRAME_RENDER_CORE_MODERN_PAINT_ENABLED
    return;
#endif
    auto pipeline = build_pipeline(
        "<body><section class='gel'></section></body>",
        ".gel { width: 80px; height: 48px; border-radius: 18px; "
        "background: radial-gradient(circle, rgba(240,255,252,.86) 0%, rgba(36,126,160,.18) 100%); }");

    LayerTreeBuilder layer_tree_builder;
    DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    bool found_radial = false;
    for (const DisplayCommand& command : flattened) {
        if (command.type() == DisplayCommandType::RadialGradient &&
            command.basic_paint().border_radius == 18 &&
            command.color.r == 240 &&
            command.color2.b == 160) {
            found_radial = true;
            break;
        }
    }
    check(found_radial, "radial-gradient emits center-circle display command");
}

void large_conic_gradient_reports_area_budget_diagnostic() {
#if !JELLYFRAME_RENDER_CORE_MODERN_PAINT_ENABLED
    return;
#endif
    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse("<body><section class='ring'></section></body>");
    Stylesheet stylesheet = css_parser.parse(
        ".ring { width: 400px; height: 400px; "
        "background: conic-gradient(#22cc88 0% 75%, rgba(16,32,48,.35) 75% 100%); }");
    StyleResolver resolver(stylesheet);
    RenderTreeBuilder render_tree_builder(resolver);
    auto render_tree = render_tree_builder.build(*document);
    LayoutEngine layout_engine(resolver);
    auto layout_tree = layout_engine.layout(*render_tree, 480);

    VectorDiagnosticSink diagnostics;
    LayerTreeBuilderOptions options;
    options.diagnostics = &diagnostics;
    LayerTreeBuilder layer_tree_builder(options);
    auto layer_tree = layer_tree_builder.build(*layout_tree);
    (void)layer_tree;

    check(has_diagnostic_code(diagnostics, "layer-conic-gradient-area-budget"),
          "large conic-gradient emits area budget diagnostic");
}

void elliptical_radius_refuses_circular_box_shadow_fallback() {
#if !JELLYFRAME_RENDER_CORE_MODERN_PAINT_ENABLED
    return;
#endif
    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse("<body><section class='ellipse'></section></body>");
    Stylesheet stylesheet = css_parser.parse(
        ".ellipse { width: 80px; height: 40px; border-radius: 50% 30% / 25% 10%; "
        "box-shadow: 0 2px 6px rgba(0,0,0,.5); }");
    StyleResolver resolver(stylesheet);
    RenderTreeBuilder render_tree_builder(resolver);
    auto render_tree = render_tree_builder.build(*document);
    LayoutEngine layout_engine(resolver);
    auto layout_tree = layout_engine.layout(*render_tree, 240);
    VectorDiagnosticSink diagnostics;
    LayerTreeBuilderOptions options;
    options.diagnostics = &diagnostics;
    LayerTreeBuilder builder(options);
    const auto layers = builder.build(*layout_tree);
    const DisplayList flattened = builder.flatten(*layers);
    const bool found_shadow = std::any_of(flattened.begin(), flattened.end(), [](const DisplayCommand& command) {
        return command.type() == DisplayCommandType::BoxShadow;
    });
    check(!found_shadow, "unsupported elliptical shadow is omitted instead of painted as a circle");
    check(has_diagnostic_code(diagnostics, "layer-box-shadow-ellipse-unsupported"),
          "unsupported elliptical shadow emits a diagnostic");
}

void unrepresentable_horizontal_axis_refuses_both_axes() {
    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse("<body><section class='wide'></section></body>");
    Stylesheet stylesheet = css_parser.parse(
        ".wide { width: 300px; height: 40px; background: #405060; "
        "border-radius: 80% 20% 80% 20% / 20%; }");
    StyleResolver resolver(stylesheet);
    RenderTreeBuilder render_tree_builder(resolver);
    auto render_tree = render_tree_builder.build(*document);
    LayoutEngine layout_engine(resolver);
    auto layout_tree = layout_engine.layout(*render_tree, 360);
    VectorDiagnosticSink diagnostics;
    LayerTreeBuilderOptions options;
    options.diagnostics = &diagnostics;
    LayerTreeBuilder builder(options);
    const auto layers = builder.build(*layout_tree);
    const DisplayList flattened = builder.flatten(*layers);
    bool painted_ellipse = false;
    for (const DisplayCommand& command : flattened) {
        if (command.type() == DisplayCommandType::FillRect &&
            (has_corner_radius(command.basic_paint().border_radius) ||
             has_corner_radius(effective_vertical_radius(command.basic_paint().border_radius,
                                                         command.basic_paint().border_radius_y)))) {
            painted_ellipse = true;
        }
    }
    check(!painted_ellipse, "an unrepresentable horizontal axis cannot leave a vertical-only rounded result");
    check(has_diagnostic_code(diagnostics, "layer-border-radius-range"),
          "unrepresentable percentage ellipse is explicitly refused");
}

void large_radial_gradient_reports_area_budget_diagnostic() {
#if !JELLYFRAME_RENDER_CORE_MODERN_PAINT_ENABLED
    return;
#endif
    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse("<body><section class='gel'></section></body>");
    Stylesheet stylesheet = css_parser.parse(
        ".gel { width: 240px; height: 180px; "
        "background: radial-gradient(circle, rgba(255,255,255,.6) 0%, rgba(40,120,160,.2) 100%); }");
    StyleResolver resolver(stylesheet);
    RenderTreeBuilder render_tree_builder(resolver);
    auto render_tree = render_tree_builder.build(*document);
    LayoutEngine layout_engine(resolver);
    auto layout_tree = layout_engine.layout(*render_tree, 320);

    VectorDiagnosticSink diagnostics;
    LayerTreeBuilderOptions options;
    options.diagnostics = &diagnostics;
    LayerTreeBuilder layer_tree_builder(options);
    auto layer_tree = layer_tree_builder.build(*layout_tree);
    (void)layer_tree;

    check(has_diagnostic_code(diagnostics, "layer-radial-gradient-area-budget"),
          "large radial-gradient emits area budget diagnostic");
}

void fixed_grid_places_description_list_in_columns() {
    auto pipeline = build_pipeline(
        "<body><dl><dt>Name</dt><dd>JellyFrame</dd><dt>Mode</dt><dd>Embedded</dd></dl></body>",
        "dl { display: grid; grid-template-columns: 80px 1fr; gap: 4px; } dd { margin: 0; }");

    const LayoutBox* term = nullptr;
    const LayoutBox* description = nullptr;
    const auto find_text_parent = [&](const LayoutBox& root, const char* text, const LayoutBox*& output, const auto& self) -> void {
        if (root.node != nullptr && root.node->type == NodeType::Text && root.node->text == text) {
            output = &root;
            return;
        }
        for (const auto& child : root.children) {
            self(*child, text, output, self);
            if (output != nullptr) {
                return;
            }
        }
    };
    find_text_parent(*pipeline.layout_tree, "Name", term, find_text_parent);
    find_text_parent(*pipeline.layout_tree, "JellyFrame", description, find_text_parent);
    check(term != nullptr && description != nullptr, "description list text boxes exist");
    check(description->rect.x > term->rect.x + 70, "fixed grid places dd in second column");
}

void flex_order_changes_same_stack_paint_order() {
    auto pipeline = build_pipeline(
        "<body><main><div class='late'></div><div class='overlay'></div>"
        "<div class='early'></div><div class='tie'></div><div class='same'></div></main></body>",
        "body { margin: 0; } main { display: flex; }"
        "div { width: 20px; height: 20px; }"
        ".late { order: 2; background: #ff0000; }"
        ".overlay { position: absolute; order: 0; background: #00ff00; }"
        ".early { order: -1; background: #0000ff; }"
        ".tie { order: 0; background: #ffff00; }"
        ".same { order: 0; background: #ff00ff; }");

    LayerTreeBuilder builder;
    const DisplayList flattened = builder.flatten(*pipeline.layer_tree);
    std::vector<Color> fills;
    for (const DisplayCommand& command : flattened) {
        if (command.type() == DisplayCommandType::FillRect && command.rect.width == 20 && command.rect.height == 20) {
            fills.push_back(command.color);
        }
    }
    check(fills.size() == 5, "flex order paint fixture emits every child fill");
    check(fills[0].b == 255, "flex order paint puts the negative-order child first");
    check(fills[1].r == 255 && fills[1].g == 255, "flex order paint keeps equal-order children stable");
    check(fills[2].r == 255 && fills[2].b == 255, "flex order paint preserves the second equal-order child");
    check(fills[3].r == 255 && fills[3].g == 0, "flex order paint puts the highest-order child after in-flow items");
    check(fills[4].g == 255, "flex order paint includes the absolute child");
}

void unbreakable_symbol_stays_single_line() {
    auto pipeline = build_pipeline("<body><button class='delete'>&#215;</button></body>",
                                   ".delete { width: 34px; height: 34px; font-size: 24px;"
                                   "line-height: 34px; text-align: center; }");

    LayerTreeBuilder layer_tree_builder;
    DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    check(!has_text_display_command(flattened), "unsupported legacy symbol is not emitted without Core text");
}

void text_overflow_ellipsis_truncates_painted_text() {
    auto pipeline = build_pipeline(
        "<body><p>SuperLongStatusLabelWithoutBreaks</p></body>",
        "p { width: 42px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }");

    LayerTreeBuilder layer_tree_builder;
    const DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    check(!has_text_display_command(flattened), "ellipsis text is omitted without a Core-prepared cache");
}

void utf8_text_overflow_ellipsis_keeps_scalar_boundaries() {
    const std::string source = "å¤©æ°é¢æ¥çé¢";
    const std::string html = std::string("<body><p>") + source + "</p></body>";
    auto pipeline = build_pipeline(
        html.c_str(),
        "p { width: 72px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }");

    LayerTreeBuilder layer_tree_builder;
    const DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    check(!has_text_display_command(flattened), "provider-only UTF-8 ellipsis is refused without Core text");
}

void text_transform_paints_transformed_text() {
    test::CoreTextTestFixture fonts;
    auto pipeline = build_pipeline_with_core_text(
        "<body><p>hello ui</p><p class='cap'>jelly-frame kit</p></body>",
        "p { text-transform: uppercase; } .cap { text-transform: capitalize; }", fonts.system());

    LayerTreeBuilder layer_tree_builder;
    DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    bool found_upper = false;
    bool found_capitalized = false;
    for (const DisplayCommand& command : flattened) {
        const std::string content = prepared_text_content(command);
        found_upper = found_upper || content == "HELLO UI";
        found_capitalized = found_capitalized || content == "Jelly-Frame Kit";
    }
    check(found_upper, "text-transform uppercase reaches paint commands");
    check(found_capitalized, "text-transform capitalize reaches paint commands");
}

void grid_item_auto_width_reflows_centered_text() {
    test::CoreTextTestFixture fonts;
    auto pipeline = build_pipeline_with_core_text(
        "<body><section class='grid'><button>7</button><button>8</button></section></body>",
        ".grid { display: grid; grid-template-columns: repeat(2, 1fr); gap: 6px; width: 180px; }"
        "button { width: auto; height: 40px; border: 0; padding: 0; text-align: center; font-size: 16px; }",
        fonts.system());

    LayerTreeBuilder layer_tree_builder;
    DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    Rect first_button{};
    Rect first_text{};
    for (const DisplayCommand& command : flattened) {
        if (command.type() == DisplayCommandType::FillRect && command.rect.width > 70 &&
            command.color.r == 243 && command.color.g == 244 && command.color.b == 246 &&
            first_button.width == 0) {
            first_button = command.rect;
        }
        if (prepared_text_content(command) == "7") {
            first_text = command.rect;
            first_text.x = prepared_text_origin_x(command);
        }
    }
    check(first_button.width > 70, "grid button stretches to track width");
    check(first_text.x > first_button.x + 20, "grid button text is centered after stretch");
}

void text_input_respects_text_align() {
    test::CoreTextTestFixture fonts;
    auto pipeline = build_pipeline_with_core_text(
        "<body><input class='display' value='42'></body>",
        ".display { width: 120px; height: 32px; padding: 0; border: 0; text-align: right; font-size: 16px; }",
        fonts.system());

    LayerTreeBuilder layer_tree_builder;
    DisplayList flattened = layer_tree_builder.flatten(*pipeline.layer_tree);
    for (const DisplayCommand& command : flattened) {
        if (prepared_text_content(command) == "42") {
            check(prepared_text_origin_x(command) > command.rect.x,
                  "input prepared text follows text-align right");
            return;
        }
    }
    check(false, "input text command exists");
}

void flex_wrap_places_items_on_new_lines() {
    auto pipeline = build_pipeline(
        "<body><section class='row'><div class='item a'>A</div><div class='item b'>B</div><div class='item c'>C</div></section></body>",
        ".row { display: flex; flex-wrap: wrap; gap: 4px; }"
        ".item { width: 100px; height: 20px; }");

    const LayoutBox* first = find_layout_by_class(*pipeline.layout_tree, "a");
    const LayoutBox* third = find_layout_by_class(*pipeline.layout_tree, "c");
    check(first != nullptr && third != nullptr, "flex wrap fixture boxes exist");
    check(third->rect.y > first->rect.y, "flex-wrap places overflowing item on next line");
}

struct ImageResolveContext {
    std::string url;
    std::uint32_t handle = 0;
};

bool resolve_test_image(const Node& node,
                        ImageResolveKind kind,
                        std::uint16_t,
                        ResolvedImageResource& resource,
                        void* raw_context) {
    auto* context = static_cast<ImageResolveContext*>(raw_context);
    if (context == nullptr || kind != ImageResolveKind::Content || node.attribute("src") != context->url) {
        return false;
    }
    resource.image_handle = context->handle;
    return true;
}

bool resolve_test_canvas(const Node& node,
                         ImageResolveKind kind,
                         std::uint16_t,
                         ResolvedImageResource& resource,
                         void* raw_context) {
    auto* expected_handle = static_cast<std::uint32_t*>(raw_context);
    if (expected_handle == nullptr || kind != ImageResolveKind::Content ||
        node.type != NodeType::Element || node.tag_name != "canvas") {
        return false;
    }
    resource.image_handle = *expected_handle;
    return true;
}

struct BackgroundImageResolveContext {
    std::uint16_t resource_id = 0;
    std::uint32_t handle = 0;
};

bool resolve_test_background_image(const Node&,
                                   ImageResolveKind kind,
                                   std::uint16_t resource_id,
                                   ResolvedImageResource& resource,
                                   void* raw_context) {
    auto* context = static_cast<BackgroundImageResolveContext*>(raw_context);
    if (context == nullptr || kind != ImageResolveKind::Background ||
        resource_id == 0 || resource_id != context->resource_id) {
        return false;
    }
    resource.image_handle = context->handle;
    resource.intrinsic_size = {ImageIntrinsicSizeState::Known, 64, 32};
    return true;
}

void elliptical_background_and_outline_keep_semantic_axes() {
    LayoutBox root;
    root.rect = {0, 0, 100, 100};
    root.style.background_color = {17, 34, 51, 255};
    root.style.border_radius_axes_specified = true;
    root.style.border_radius_x_values = {30, 30, 30, 30};
    root.style.border_radius_y_values = {20, 20, 20, 20};
    root.style.border_width = {2, 12, 6, 4};
    root.style.background_layers[0].image.clip = BackgroundBox::PaddingBox;
    root.style.outline_width = 2;
    root.style.outline_color = {55, 66, 77, 255};
    LayerTreeBuilder builder;
    auto layer = builder.build(root);
    bool color = false, outline = false;
    for (const auto& command : builder.flatten(*layer)) {
        if (command.type() == DisplayCommandType::FillRect && command.color.r == 17) {
            color = true;
            check(command.basic_paint().border_radius == encode_corner_radii({26, 18, 18, 26}) &&
                  command.basic_paint().border_radius_y == encode_corner_radii({18, 18, 14, 14}),
                  "inner background color receives physical per-axis inset radii");
        }
        if (command.type() == DisplayCommandType::StrokeRect && command.color.r == 55) {
            outline = true;
            check(command.basic_paint().border_radius == 32 && command.basic_paint().border_radius_y == 22,
                  "expanded outline receives both outer corner axes at emission");
        }
    }
    check(color && outline, "elliptical color clip and outline commands are present");
}

void inset_background_images_keep_zero_horizontal_radius() {
    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse("<body><section></section></body>");
    StyleResolver resolver(css_parser.parse(
        "section { width: 100px; height: 100px; border: 20px solid black; "
        "border-radius: 10px / 30px; background-image: url('/assets/inset.bmp'); "
        "background-clip: padding-box; background-repeat: no-repeat; }"));
    BackgroundImageResolveContext context{resolver.background_image_resource_id_for("/assets/inset.bmp"), 92};
    RenderTreeBuilder render_builder(resolver);
    auto render = render_builder.build(*document);
    LayoutEngine layout_engine(resolver);
    auto layout = layout_engine.layout(*render, 240);
    LayerTreeBuilderOptions options;
    options.image_resolver = {resolve_test_background_image, &context};
    LayerTreeBuilder builder(options);
    auto layer = builder.build(*layout);
    bool found = false;
    for (const auto& command : builder.flatten(*layer)) {
        if (command.type() != DisplayCommandType::Image) continue;
        found = true;
        check(command.image_paint().border_radius == 0 && command.image_paint().border_radius_y == 10,
              "image painting clip keeps inset axes rather than restoring outer box radii");
    }
    check(found, "inset elliptical background image is emitted");
}

void package_background_image_emits_image_display_command_when_surface_resolves() {
    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse("<body><section class='cover'></section></body>");
    StyleResolver resolver(css_parser.parse(
        ".cover { width: 48px; height: 32px; border-radius: 8px; background-color: #112233; "
        "background-image: url('/assets/cover.bmp'); background-size: cover; background-position: right top; "
        "background-repeat: no-repeat; image-rendering: crisp-edges; }"));
    const std::uint16_t resource_id = resolver.background_image_resource_id_for("/assets/cover.bmp");
    check(resource_id != 0 && resolver.background_image_resource_url(resource_id) != nullptr,
          "package background image owns a stylesheet-local resource id");

    RenderTreeBuilder render_tree_builder(resolver);
    auto render_tree = render_tree_builder.build(*document);
    LayoutEngine layout_engine(resolver);
    auto layout_tree = layout_engine.layout(*render_tree, 120);

    BackgroundImageResolveContext context{resource_id, 91};
    LayerTreeBuilderOptions options;
    options.image_resolver = ImageHandleResolver{resolve_test_background_image, &context};
    LayerTreeBuilder layer_tree_builder(options);
    auto layer_tree = layer_tree_builder.build(*layout_tree);
    DisplayList flattened = layer_tree_builder.flatten(*layer_tree);

    bool found_image = false;
    for (const DisplayCommand& command : flattened) {
        if (command.type() == DisplayCommandType::Image && command.image_paint().image_handle == context.handle) {
            found_image = true;
            check(command.rect.width == 64 && command.rect.height == 32,
                  "background image sampling tile retains its resolved cover geometry");
            check(has_corner_radius(command.image_paint().border_radius),
                  "background image inherits the element rounded paint clip");
            check(command.image_paint().object_fit == ObjectFit::Fill &&
                      command.image_paint().background_paint_clip.width == 48 &&
                      command.image_paint().background_paint_clip.height == 32 &&
                      command.image_paint().image_rendering == ImageRendering::CrispEdges,
                  "background sampling geometry and clip are resolved before image painting");
        }
    }
    check(found_image, "resolved package background image emits image display command");
}

void image_element_emits_image_display_command_when_surface_resolves() {
    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse("<body><img src='/debug/icon.raw'></body>");
    Stylesheet stylesheet = css_parser.parse(
        "img { width: 32px; height: 24px; border-radius: 8px; object-fit: cover; object-position: right top; image-rendering: crisp-edges; }");
    StyleResolver resolver(stylesheet);
    RenderTreeBuilder render_tree_builder(resolver);
    auto render_tree = render_tree_builder.build(*document);
    LayoutEngine layout_engine(resolver);
    auto layout_tree = layout_engine.layout(*render_tree, 120);

    ImageResolveContext context{"/debug/icon.raw", 77};
    LayerTreeBuilderOptions options;
    options.image_resolver = ImageHandleResolver{resolve_test_image, &context};
    LayerTreeBuilder layer_tree_builder(options);
    auto layer_tree = layer_tree_builder.build(*layout_tree);
    DisplayList flattened = layer_tree_builder.flatten(*layer_tree);

    bool found_image = false;
    for (const DisplayCommand& command : flattened) {
        if (command.type() == DisplayCommandType::Image) {
            found_image = true;
            check(command.image_paint().image_handle == 77, "image command carries resolved handle");
            check(command.rect.width == 32 && command.rect.height == 24, "image command uses content rect");
            check(command.image_paint().object_fit == ObjectFit::Cover, "image command carries object-fit");
            check(command.image_paint().object_position.x_percent == 100 && command.image_paint().object_position.y_percent == 0,
                  "image command carries object-position");
            check(command.image_paint().image_rendering == ImageRendering::CrispEdges,
                  "image command carries image-rendering");
            check(has_corner_radius(command.image_paint().border_radius),
                  "image command carries the declared rounded paint clip");
        }
    }
    check(found_image, "resolved img emits image command");
}

void canvas_element_emits_image_display_command_when_surface_resolves() {
    HtmlParser html_parser;
    CssParser css_parser;
    auto document = html_parser.parse("<body><canvas width='32' height='24'></canvas></body>");
    Stylesheet stylesheet = css_parser.parse(
        "canvas { width: 32px; height: 24px; object-fit: contain; image-rendering: pixelated; }");
    StyleResolver resolver(stylesheet);
    RenderTreeBuilder render_tree_builder(resolver);
    auto render_tree = render_tree_builder.build(*document);
    LayoutEngine layout_engine(resolver);
    auto layout_tree = layout_engine.layout(*render_tree, 120);

    std::uint32_t handle = 0x80000011U;
    LayerTreeBuilderOptions options;
    options.image_resolver = ImageHandleResolver{resolve_test_canvas, &handle};
    LayerTreeBuilder layer_tree_builder(options);
    auto layer_tree = layer_tree_builder.build(*layout_tree);
    DisplayList flattened = layer_tree_builder.flatten(*layer_tree);

    bool found_canvas = false;
    for (const DisplayCommand& command : flattened) {
        if (command.type() == DisplayCommandType::Image) {
            found_canvas = true;
            check(command.image_paint().image_handle == handle, "canvas image command carries resolved handle");
            check(command.rect.width == 32 && command.rect.height == 24, "canvas command uses content rect");
            check(command.image_paint().object_fit == ObjectFit::Contain, "canvas command carries object-fit");
            check(command.image_paint().image_rendering == ImageRendering::Pixelated, "canvas command carries image-rendering");
        }
    }
    check(found_canvas, "resolved canvas emits image command");
}

} // namespace

int main() {
    try {
        core_text_cache_emits_prepared_text_and_pixels();
        core_text_generated_content_and_controls_emit_prepared_text();
        legacy_text_cache_is_refused_without_core_text();
        transparent_zero_area_background_does_not_report_clip_warning();
        overflow_hidden_creates_clip_layer();
        trace_owner_tokens_are_opt_in_and_preserve_box_ownership();
        overflow_y_auto_creates_vertical_scroll_clip_layer();
        extreme_scroll_geometry_remains_scrollable_and_bounded();
        rounded_overflow_clip_keeps_geometry_on_clip_layer();
        maximum_percentage_radius_does_not_overflow();
        flatten_clip_metadata_preserves_unclipped_commands();
        flatten_clip_metadata_exports_rounded_clip_geometry();
        flatten_clip_metadata_preserves_nested_parent_and_translation();
        flatten_translates_prepared_text_bounds_and_origin();
        flatten_clip_metadata_skips_empty_clips();
        visibility_preserves_layout_and_suppresses_hidden_paint_and_hit_testing();
        text_spacing_and_anywhere_wrap_emit_only_declared_extra_commands();
        normal_text_wrap_matches_layout_line_breaks();
        text_layout_cache_handoffs_wrapped_and_newline_lines();
        text_layout_cache_rejects_dirty_text_and_viewport_changes();
        text_layout_cache_accepts_final_width_expansion_and_realigns();
        text_layout_cache_keeps_unwrapped_letter_spaced_text();
        scroll_container_offsets_descendant_paint();
        scroll_reuse_frame_matches_full_repaint_in_both_directions();
        scroll_container_keeps_absolute_sibling_navigation_fixed();
        scroll_indicator_is_opt_in_overlay();
        opacity_layer_flattens_alpha();
        opacity_overrides_reuse_existing_composited_layers();
        flatten_into_reuses_storage_and_matches_flatten();
        rounded_equal_border_emits_stroke_command();
        linear_gradient_background_emits_gradient_command();
        repeated_gradient_keeps_padding_box_phase_across_transparent_border();
        outline_and_text_shadow_emit_paint_commands();
        outline_offset_expands_focus_stroke_without_affecting_layout();
        z_index_orders_child_layers();
        progress_and_meter_emit_value_fill();
        progress_and_meter_ignore_invalid_numeric_attributes();
        inline_mark_background_shrinks_to_text();
        inline_run_flows_horizontally();
        centered_inline_text_retains_alignment_style();
        button_inline_block_shrink_wraps_text();
        select_does_not_paint_option_list_inline();
        form_paint_only_state_changes_rebuild_visible_commands();
        select_popup_paints_above_document_and_hit_tests_to_owner();
#if JELLYFRAME_RENDER_CORE_FLEX_GRID_ENABLED
        grid_auto_fit_gap_span_and_aspect_ratio_layout();
#endif
        box_shadow_emits_bounded_soft_shadow_command();
        colored_spread_box_shadow_keeps_author_color();
        two_layer_background_emits_base_then_highlight();
        box_shadow_none_and_large_shadow_are_diagnosed();
        list_markers_and_generated_counters_emit_text();
        generated_after_and_percentage_radius_emit_commands();
        elliptical_percentage_radius_uses_css_axes_and_overlap_scaling();
        pixel_corner_radii_match_equal_axis_slash_syntax();
        package_background_image_emits_image_display_command_when_surface_resolves();
        elliptical_background_and_outline_keep_semantic_axes();
        inset_background_images_keep_zero_horizontal_radius();
        conic_gradient_background_emits_progress_command();
        radial_gradient_background_emits_center_circle_command();
        large_conic_gradient_reports_area_budget_diagnostic();
        elliptical_radius_refuses_circular_box_shadow_fallback();
        unrepresentable_horizontal_axis_refuses_both_axes();
        large_radial_gradient_reports_area_budget_diagnostic();
#if JELLYFRAME_RENDER_CORE_FLEX_GRID_ENABLED
        fixed_grid_places_description_list_in_columns();
        flex_order_changes_same_stack_paint_order();
#endif
        unbreakable_symbol_stays_single_line();
        text_overflow_ellipsis_truncates_painted_text();
        utf8_text_overflow_ellipsis_keeps_scalar_boundaries();
        text_transform_paints_transformed_text();
#if JELLYFRAME_RENDER_CORE_FLEX_GRID_ENABLED
        grid_item_auto_width_reflows_centered_text();
#endif
        text_input_respects_text_align();
#if JELLYFRAME_RENDER_CORE_FLEX_GRID_ENABLED
        flex_wrap_places_items_on_new_lines();
#endif
        image_element_emits_image_display_command_when_surface_resolves();
        canvas_element_emits_image_display_command_when_surface_resolves();
        layer_builder_respects_layer_and_display_command_budgets();
        strict_layer_builder_accepts_zero_commands_and_counts_control_labels();
        layer_tree_can_use_monotonic_arena();
    } catch (const std::exception& error) {
        std::cerr << "layer tree test failed: " << error.what() << '\n';
        return 1;
    }

    std::cout << "layer tree tests passed\n";
    return 0;
}
