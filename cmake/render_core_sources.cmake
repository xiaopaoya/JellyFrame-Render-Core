# Shared Render Core source manifest.
#
# Consumers set JELLYFRAME_RENDER_CORE_SOURCE_ROOT to the Render Core checkout
# before including this file. Keep feature-family boundaries here; do not
# duplicate this list in a port or tool-specific build script.

if(NOT DEFINED JELLYFRAME_RENDER_CORE_SOURCE_ROOT)
    get_filename_component(JELLYFRAME_RENDER_CORE_SOURCE_ROOT
        "${CMAKE_CURRENT_LIST_DIR}/.."
        ABSOLUTE)
endif()

set(JELLYFRAME_RENDER_CORE_CORE_DOCUMENT_SOURCES
    src/arena.cpp
    src/css_parser.cpp
    src/css_aspect_ratio.cpp
    src/computed_size_storage.cpp
    src/css_selector_tokens.cpp
    src/document_script.cpp
    src/document_style.cpp
    src/dom.cpp
    src/dom_owner.cpp
    src/event.cpp
    src/form_control.cpp
    src/html_parser.cpp
    src/html_tokenizer.cpp
    src/html_tree_builder.cpp
    src/input.cpp
    src/text_normalization.cpp
    src/text_scan.cpp
    src/intrinsic_source_query.cpp
    src/intrinsic_source_query_height.cpp
    src/shaping_resource.cpp
    src/shaping_lookup_executor.cpp
    src/shaping_catalog.cpp
    src/shaping_catalog_sha256.cpp
    src/shaping_normalization.cpp
    src/text_system.cpp
)

set(JELLYFRAME_RENDER_CORE_CORE_PAINT_SOURCES
    src/animation_invalidation.cpp
    src/background_image_geometry.cpp
    src/background_repeat_geometry.cpp
    src/background_gradient_geometry.cpp
    src/fractional_sampling.cpp
    src/fractional_background_image_geometry.cpp
    src/fractional_image_sampling.cpp
    src/animation_timeline.cpp
    src/bitmap_font.cpp
    src/bitmap_font_resource.cpp
    src/font_resource.cpp
    src/prepared_text.cpp
    src/display_invalidation.cpp
    src/dirty_region.cpp
    src/embedded_framebuffer.cpp
    src/frame_loop.cpp
    src/frame_update.cpp
    src/hit_test.cpp
    src/layer_tree.cpp
    src/core_text_paragraph.cpp
    src/core_text_cluster_map.cpp
    src/layout_text_service.cpp
    src/inline_fragment_lines.cpp
    src/shared_inline.cpp
    src/layout.cpp
    src/pipeline_statistics.cpp
    src/render_tree.cpp
    src/scroll_blit.cpp
    src/software_renderer.cpp
    src/text_system_paint.cpp
    src/style.cpp
    src/style_repaint.cpp
    src/text_backend.cpp
)

# These two families are mandatory, but keeping their source ownership explicit
# prevents the baseline library from becoming another unreviewable catch-all.
# Optional families below may depend on either boundary but must not append
# sources directly to this list.
set(JELLYFRAME_RENDER_CORE_BASE_SOURCES
    src/shaped_text_service.cpp
    src/shaped_text_painter.cpp
    src/shaping_binding.cpp
    src/shaped_text_packet.cpp
    ${JELLYFRAME_RENDER_CORE_CORE_DOCUMENT_SOURCES}
    ${JELLYFRAME_RENDER_CORE_CORE_PAINT_SOURCES}
)

set(JELLYFRAME_RENDER_CORE_GRAPHICS_CANVAS2D_SOURCES
    src/canvas2d.cpp
)

set(JELLYFRAME_RENDER_CORE_MODERN_PAINT_SOURCES
    src/modern_paint.cpp
)

set(JELLYFRAME_RENDER_CORE_FLEX_GRID_SOURCES
    src/flex_grid_paint.cpp
    src/flex_length_precision.cpp
    src/flex_auto_min.cpp
)

set(JELLYFRAME_RENDER_CORE_ADVANCED_FORMS_SOURCES
    src/form_submission.cpp
)

set(JELLYFRAME_RENDER_CORE_CSS_COUNTERS_SOURCES
    src/css_counter_runtime.cpp
)

if(NOT DEFINED JELLYFRAME_ENABLE_CANVAS2D)
    set(JELLYFRAME_ENABLE_CANVAS2D ON)
endif()
if(NOT DEFINED JELLYFRAME_ENABLE_MODERN_PAINT)
    set(JELLYFRAME_ENABLE_MODERN_PAINT ON)
endif()
if(NOT DEFINED JELLYFRAME_ENABLE_FLEX_GRID)
    set(JELLYFRAME_ENABLE_FLEX_GRID ON)
endif()
if(NOT DEFINED JELLYFRAME_ENABLE_ADVANCED_FORMS)
    set(JELLYFRAME_ENABLE_ADVANCED_FORMS ON)
endif()
option(JELLYFRAME_ENABLE_CSS_COUNTERS
    "Enable the bounded ordinary block-flow CSS counter subset" OFF)
option(JELLYFRAME_ENABLE_TEXT_SHAPING
    "ABI4-only installed shaped-text binding API" OFF)
if(JELLYFRAME_ENABLE_TEXT_SHAPING)
    message(FATAL_ERROR "The installed text.shaping API requires an ABI4 Core source checkout")
endif()
option(JELLYFRAME_ENABLE_SHAPED_PACKET_V2
    "Expose the opt-in standalone JFSP v2 packet codec" OFF)
option(JELLYFRAME_ENABLE_CONTEXTUAL_TEXT
    "Compile the opt-in contextual shaping, paragraph planning and paint API" OFF)
if(JELLYFRAME_ENABLE_CONTEXTUAL_TEXT)
    if(NOT JELLYFRAME_ENABLE_SHAPED_PACKET_V2)
        message(FATAL_ERROR "Contextual text requires the JFSP v2 codec")
    endif()
    set(JELLYFRAME_RENDER_CORE_CONTEXTUAL_TEXT_ENABLED 1)
    list(APPEND JELLYFRAME_RENDER_CORE_BASE_SOURCES
        src/contextual_text.cpp src/contextual_text_painter.cpp src/contextual_text_paragraph.cpp
        src/core_text_inline_source_map.cpp src/contextual_text_inline_geometry.cpp)
else()
    set(JELLYFRAME_RENDER_CORE_CONTEXTUAL_TEXT_ENABLED 0)
endif()
option(JELLYFRAME_ENABLE_CONTEXTUAL_LAYOUT
    "Enable contextual shaping in admitted DOM block layout" OFF)
if(JELLYFRAME_ENABLE_CONTEXTUAL_LAYOUT)
    if(NOT JELLYFRAME_ENABLE_CONTEXTUAL_TEXT)
        message(FATAL_ERROR "Contextual layout requires contextual text")
    endif()
    set(JELLYFRAME_RENDER_CORE_CONTEXTUAL_LAYOUT_ENABLED 1)
    list(APPEND JELLYFRAME_RENDER_CORE_BASE_SOURCES src/contextual_text_layout.cpp)
else()
    set(JELLYFRAME_RENDER_CORE_CONTEXTUAL_LAYOUT_ENABLED 0)
endif()
if(JELLYFRAME_ENABLE_SHAPED_PACKET_V2)
    set(JELLYFRAME_RENDER_CORE_SHAPED_PACKET_V2_ENABLED 1)
else()
    set(JELLYFRAME_RENDER_CORE_SHAPED_PACKET_V2_ENABLED 0)
endif()
if(JELLYFRAME_ENABLE_FLEX_GRID)
    set(JELLYFRAME_RENDER_CORE_FLEX_GRID_ENABLED 1)
else()
    set(JELLYFRAME_RENDER_CORE_FLEX_GRID_ENABLED 0)
endif()
if(JELLYFRAME_ENABLE_ADVANCED_FORMS)
    set(JELLYFRAME_RENDER_CORE_ADVANCED_FORMS_ENABLED 1)
    set(JELLYFRAME_RENDER_CORE_ADVANCED_FORMS_IMPLEMENTATION
        ${JELLYFRAME_RENDER_CORE_ADVANCED_FORMS_SOURCES})
else()
    set(JELLYFRAME_RENDER_CORE_ADVANCED_FORMS_ENABLED 0)
    set(JELLYFRAME_RENDER_CORE_ADVANCED_FORMS_IMPLEMENTATION
        src/form_submission_disabled.cpp)
endif()
if(JELLYFRAME_ENABLE_CSS_COUNTERS)
    set(JELLYFRAME_RENDER_CORE_CSS_COUNTERS_ENABLED 1)
    set(JELLYFRAME_RENDER_CORE_CSS_COUNTERS_IMPLEMENTATION
        ${JELLYFRAME_RENDER_CORE_CSS_COUNTERS_SOURCES})
else()
    set(JELLYFRAME_RENDER_CORE_CSS_COUNTERS_ENABLED 0)
    set(JELLYFRAME_RENDER_CORE_CSS_COUNTERS_IMPLEMENTATION)
endif()
if(JELLYFRAME_ENABLE_FLEX_GRID)
    set(JELLYFRAME_RENDER_CORE_FLEX_GRID_IMPLEMENTATION
        ${JELLYFRAME_RENDER_CORE_FLEX_GRID_SOURCES})
else()
    set(JELLYFRAME_RENDER_CORE_FLEX_GRID_IMPLEMENTATION)
endif()
if(JELLYFRAME_ENABLE_MODERN_PAINT)
    set(JELLYFRAME_RENDER_CORE_MODERN_PAINT_ENABLED 1)
    set(JELLYFRAME_RENDER_CORE_MODERN_PAINT_IMPLEMENTATION
        ${JELLYFRAME_RENDER_CORE_MODERN_PAINT_SOURCES})
else()
    set(JELLYFRAME_RENDER_CORE_MODERN_PAINT_ENABLED 0)
    set(JELLYFRAME_RENDER_CORE_MODERN_PAINT_IMPLEMENTATION)
endif()

# Keep feature-family source selection explicit. A family must have a safe
# compile-time fallback before it is removed from a profile.
if(JELLYFRAME_ENABLE_CANVAS2D)
    set(JELLYFRAME_RENDER_CORE_CANVAS2D_ENABLED 1)
    set(JELLYFRAME_RENDER_CORE_CANVAS2D_IMPLEMENTATION
        ${JELLYFRAME_RENDER_CORE_GRAPHICS_CANVAS2D_SOURCES})
else()
    set(JELLYFRAME_RENDER_CORE_CANVAS2D_ENABLED 0)
    set(JELLYFRAME_RENDER_CORE_CANVAS2D_IMPLEMENTATION
        src/canvas2d_disabled.cpp)
endif()

set(JELLYFRAME_RENDER_CORE_SOURCES
    ${JELLYFRAME_RENDER_CORE_BASE_SOURCES}
    ${JELLYFRAME_RENDER_CORE_FLEX_GRID_IMPLEMENTATION}
    ${JELLYFRAME_RENDER_CORE_ADVANCED_FORMS_IMPLEMENTATION}
    ${JELLYFRAME_RENDER_CORE_CSS_COUNTERS_IMPLEMENTATION}
    ${JELLYFRAME_RENDER_CORE_MODERN_PAINT_IMPLEMENTATION}
    ${JELLYFRAME_RENDER_CORE_CANVAS2D_IMPLEMENTATION}
)

set(JELLYFRAME_RENDER_CORE_SOURCES_ABSOLUTE)
set(_jellyframe_seen_render_core_sources)
foreach(_jellyframe_source IN LISTS JELLYFRAME_RENDER_CORE_SOURCES)
    list(FIND _jellyframe_seen_render_core_sources
        "${_jellyframe_source}" _jellyframe_source_index)
    if(NOT _jellyframe_source_index EQUAL -1)
        message(FATAL_ERROR
            "Render Core source is listed more than once: ${_jellyframe_source}")
    endif()
    if(NOT EXISTS "${JELLYFRAME_RENDER_CORE_SOURCE_ROOT}/${_jellyframe_source}")
        message(FATAL_ERROR
            "Render Core source does not exist: ${JELLYFRAME_RENDER_CORE_SOURCE_ROOT}/${_jellyframe_source}")
    endif()
    list(APPEND JELLYFRAME_RENDER_CORE_SOURCES_ABSOLUTE
        "${JELLYFRAME_RENDER_CORE_SOURCE_ROOT}/${_jellyframe_source}")
    list(APPEND _jellyframe_seen_render_core_sources "${_jellyframe_source}")
endforeach()

unset(_jellyframe_source)
unset(_jellyframe_source_index)
unset(_jellyframe_seen_render_core_sources)
