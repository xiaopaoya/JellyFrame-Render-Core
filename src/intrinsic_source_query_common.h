#pragma once

#include "css_dimension_precision.h"
#include "render_core/dom.h"
#include "render_core/style.h"

namespace jellyframe::detail::intrinsic_source_query_common {

inline bool zero_edges(const EdgeSizes& edges) {
    return edges.top == 0 && edges.right == 0 && edges.bottom == 0 && edges.left == 0;
}

inline bool has_authored_size(const Style& style) {
    if (style.width >= 0 || style.height >= 0 || style.min_width >= 0 ||
        style.min_height >= 0 || style.max_width >= 0 || style.max_height >= 0 ||
        style.width_percent >= 0 || style.height_percent >= 0 ||
        style.min_width_percent >= 0 || style.min_height_percent >= 0 ||
        style.max_width_percent >= 0 || style.max_height_percent >= 0) return true;

    for (SizeProperty property : {SizeProperty::Width, SizeProperty::Height,
             SizeProperty::MinWidth, SizeProperty::MinHeight,
             SizeProperty::MaxWidth, SizeProperty::MaxHeight}) {
        SizeKind kind = SizeKind::Pixels;
        std::int64_t value = 0;
        std::int64_t percentage = 0;
        if (style.computed_sizes.read_typed(property, kind, value, percentage)) return true;
    }
    return false;
}

inline bool has_valid_size_sentinels(const Style& style) {
    for (int value : {style.width, style.height, style.min_width, style.min_height,
                      style.max_width, style.max_height, style.width_percent,
                      style.height_percent, style.min_width_percent,
                      style.min_height_percent, style.max_width_percent,
                      style.max_height_percent}) {
        if (value < -1) return false;
    }
    return true;
}

inline unsigned char transform_ascii(unsigned char ch, TextTransform transform) {
    if (transform == TextTransform::Uppercase && ch >= 'a' && ch <= 'z')
        return static_cast<unsigned char>(ch - 'a' + 'A');
    if (transform == TextTransform::Lowercase && ch >= 'A' && ch <= 'Z')
        return static_cast<unsigned char>(ch - 'A' + 'a');
    return ch;
}

inline bool replaced_or_native(const Node& node) {
    const auto& tag = node.tag_name;
    return tag == "input" || tag == "button" || tag == "select" || tag == "textarea" ||
        tag == "img" || tag == "picture" || tag == "video" || tag == "audio" ||
        tag == "canvas" || tag == "object" || tag == "embed" || tag == "iframe" ||
        tag == "hr";
}

} // namespace jellyframe::detail::intrinsic_source_query_common
