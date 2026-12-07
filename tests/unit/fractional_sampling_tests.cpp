#include "render_core/software_renderer.h"
#include "render_core/layer_tree.h"
#include "render_core/fractional_image_sampling.h"

#include <iostream>
#include <limits>
#include <stdexcept>

using namespace jellyframe;
namespace {
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
bool equal(const FractionalSampling& a, const FractionalSampling& b) {
    const SamplingFraction av[] = {a.x,a.y,a.width,a.height};
    const SamplingFraction bv[] = {b.x,b.y,b.width,b.height};
    for (unsigned i=0;i<4;++i)
        if (av[i].numerator!=bv[i].numerator || av[i].denominator!=bv[i].denominator) return false;
    return true;
}
void codec() {
    const FractionalSampling value{{std::numeric_limits<std::int64_t>::min(),1},
                                  {-3,2},{5,3},{7,4}};
    const unsigned char expected[] = {
        0x4a,0x46,0x46,0x53,1,0,0,0,
        0,0,0,0,0,0,0,0x80, 1,0,0,0,0,0,0,0,
        0xfd,0xff,0xff,0xff,0xff,0xff,0xff,0xff, 2,0,0,0,0,0,0,0,
        5,0,0,0,0,0,0,0, 3,0,0,0,0,0,0,0,
        7,0,0,0,0,0,0,0, 4,0,0,0,0,0,0,0};
    static_assert(sizeof(expected)==kFractionalSamplingPacketBytes,"wire fixture size");
    std::string bytes;
    check(encode_fractional_sampling(value,bytes),"encode signed extremes");
    for (std::size_t i=0;i<sizeof(expected);++i)
        check(static_cast<unsigned char>(bytes[i])==expected[i],"exact little endian fixture");
    FractionalSampling out;
    check(decode_fractional_sampling(bytes,out) && equal(value,out),"decode exact values");
    const std::string unaligned=std::string("X")+bytes;
    check(decode_fractional_sampling(std::string_view(unaligned).substr(1),out) && equal(value,out),"unaligned bytes");
    auto refuse=[&](const std::string& bad) {
        out=value;
        check(!decode_fractional_sampling(bad,out) && equal(out,value),"refusal preserves decoded output");
    };
    for (std::size_t n=0;n<bytes.size();++n) refuse(bytes.substr(0,n));
    for (std::size_t n=73;n<=144;++n) refuse(bytes+std::string(n-72,'\0'));
    for (std::size_t i=0;i<8;++i) {auto bad=bytes;bad[i]^=2;refuse(bad);}
    for (std::size_t i=0;i<4;++i) {
        for (const SamplingFraction invalid : {SamplingFraction{0,2}, {2,2}, {1,0}, {1,-1},
                                              {std::numeric_limits<std::int64_t>::min(),2}}) {
            auto input=value;
            SamplingFraction* fields[]={&input.x,&input.y,&input.width,&input.height};
            *fields[i]=invalid;
            auto destination=bytes;
            check(!encode_fractional_sampling(input,destination) && destination==bytes,"invalid encode preserves output");
        }
        // Mutate valid wire fields to a noncanonical 2/2 without using the encoder.
        auto bad=bytes;
        for (unsigned j=0;j<16;++j) bad[8+i*16+j]=0;
        bad[8+i*16]=2;bad[16+i*16]=2;refuse(bad);
        bad[16+i*16]=0;refuse(bad);
        bad[16+i*16]=static_cast<char>(0xff);bad[23+i*16]=static_cast<char>(0x80);refuse(bad);
    }
    for (std::size_t i=2;i<4;++i) {
        for (int numerator : {0,-1}) {
            auto input=value;
            (i==2 ? input.width : input.height)={numerator,1};
            auto destination=bytes;
            check(!encode_fractional_sampling(input,destination) && destination==bytes,"nonpositive extent refused");
            auto bad=bytes;
            for(unsigned j=0;j<8;++j) bad[8+i*16+j]=numerator ? static_cast<char>(0xff) : 0;
            for(unsigned j=0;j<8;++j) bad[16+i*16+j]=0;
            bad[16+i*16]=1;refuse(bad);
        }
    }
    const FractionalSampling offsets{{-1,3},{0,1},{std::numeric_limits<std::int64_t>::max(),1},{1,1}};
    check(encode_fractional_sampling(offsets,bytes) && decode_fractional_sampling(bytes,out) && equal(offsets,out),
          "origin-independent signed offsets and maximum positive extent roundtrip");
    auto copied=bytes;bytes.clear();
    check(decode_fractional_sampling(copied,out) && equal(offsets,out),"packet owns binary data");
}

void pixel_bounds() {
    Rect output{91, 92, 93, 94};
    const Rect anchor{10, 20, 2, 2};
    check(fractional_sampling_bounds(anchor, {{1, 2}, {1, 2}, {1, 1}, {1, 1}}, output),
          "half-pixel tile has one covered pixel per axis");
    check(output.x == 10 && output.y == 20 && output.width == 1 && output.height == 1,
          "pixel centers on the starting edge are included");
    check(fractional_sampling_bounds(anchor, {{2, 3}, {2, 3}, {1, 1}, {1, 1}}, output),
          "fractional offsets preserve exact half-open coverage");
    check(output.x == 11 && output.y == 21 && output.width == 1 && output.height == 1,
          "pixel centers on the ending edge are excluded");

    const Rect previous = output;
    check(!fractional_sampling_bounds(anchor, {{1, 2}, {1, 2}, {1, 2}, {1, 1}}, output) &&
          output.x == previous.x && output.y == previous.y &&
          output.width == previous.width && output.height == previous.height,
          "anchor mismatch refuses without publishing partial bounds");
    check(!fractional_sampling_bounds({std::numeric_limits<int>::max(), 0, 2, 1},
          {{1, 2}, {0, 1}, {3, 2}, {1, 1}}, output) &&
          output.x == previous.x && output.y == previous.y &&
          output.width == previous.width && output.height == previous.height,
          "coordinate overflow refuses without changing bounds");
    check(!fractional_sampling_bounds(anchor,
          {{std::numeric_limits<std::int64_t>::max(), 1}, {0, 1}, {1, 1}, {1, 1}}, output) &&
          output.x == previous.x && output.y == previous.y &&
          output.width == previous.width && output.height == previous.height,
          "out-of-range fractional origin refuses atomically");
    check(!fractional_sampling_bounds(anchor,
          {{-1, 3}, {1, 2}, {4, 3}, {3, 2}}, output) &&
          output.x == previous.x && output.y == previous.y &&
          output.width == previous.width && output.height == previous.height,
          "negative sample origin is refused by the pixel-bounds contract");
    check(!fractional_sampling_bounds(anchor,
          {{1, 2}, {1, 2}, {std::numeric_limits<std::int64_t>::max(), 1}, {1, 1}}, output) &&
          output.x == previous.x && output.y == previous.y &&
          output.width == previous.width && output.height == previous.height,
          "overflowing rational addition refuses atomically");
}

struct ImagePainterCapture {
    int integer_calls = 0;
    int fractional_calls = 0;
    bool accept_fractional = true;
    ImagePaintFractionalRequest fractional_request;
};

bool integer_image_paint(FrameBuffer& target, const ImagePaintRequest& request, void* context) {
    auto& capture = *static_cast<ImagePainterCapture*>(context);
    ++capture.integer_calls;
    for (int y = request.destination.y; y < request.destination.y + request.destination.height; ++y)
        for (int x = request.destination.x; x < request.destination.x + request.destination.width; ++x)
            target.pixel(x, y) = {211, 13, 17, 255};
    return true;
}

bool fractional_image_paint(FrameBuffer& target, const ImagePaintFractionalRequest& request,
                            void* context) {
    auto& capture = *static_cast<ImagePainterCapture*>(context);
    ++capture.fractional_calls;
    capture.fractional_request = request;
    if (!capture.accept_fractional) return false;
    for (int y = request.clip.y; y < request.clip.y + request.clip.height; ++y)
        for (int x = request.clip.x; x < request.clip.x + request.clip.width; ++x)
            target.pixel(x, y) = {19, 31, 47, 255};
    return true;
}

bool all_pixels_are(const FrameBuffer& frame, Color expected) {
    for (int y = 0; y < frame.height; ++y)
        for (int x = 0; x < frame.width; ++x)
            if (frame.pixel(x, y).r != expected.r || frame.pixel(x, y).g != expected.g ||
                frame.pixel(x, y).b != expected.b || frame.pixel(x, y).a != expected.a) return false;
    return true;
}

void fractional_image_painter_dispatch() {
    const Color initial{3, 5, 7, 255};
    ImagePainterCapture capture;
    ImagePainter painter;
    painter.paint = integer_image_paint;
    painter.context = &capture;
    painter.paint_fractional_clipped = fractional_image_paint;
    SoftwareRasterizer rasterizer(painter);

    FrameBuffer target(24, 24, initial);
    DisplayCommand command(DisplayCommandType::Image);
    command.rect = {2, 3, 7, 6};
    command.image_paint().image_handle = 42;
    rasterizer.rasterize(command, target, {0, 0, 24, 24});
    check(capture.integer_calls == 1 && capture.fractional_calls == 0,
          "empty packet keeps the existing integer image callback");

    const FractionalSampling sampling{{1, 3}, {1, 4}, {20, 3}, {23, 4}};
    command.sampling_rect = command.rect;
    check(encode_fractional_sampling(sampling, command.text), "fractional packet encodes for paint");
    target.clear(initial);
    rasterizer.rasterize(command, target, {6, 8, 2, 2}, 3, 4);
    check(capture.integer_calls == 1 && capture.fractional_calls == 1,
          "fractional packets dispatch only to the fractional callback");
    const auto& request = capture.fractional_request;
    check(request.rect.x == 5 && request.rect.y == 7 && request.rect.width == 7 && request.rect.height == 6,
          "fractional callback receives translated destination geometry");
    check(request.sampling_rect.x == 5 && request.sampling_rect.y == 7 &&
          request.sampling.x.numerator == 1 && request.sampling.x.denominator == 3 &&
          request.sampling.width.numerator == 20 && request.sampling.width.denominator == 3,
          "fractional callback receives its translated anchor and exact packet values");
    check(request.clip.x == 6 && request.clip.y == 8 && request.clip.width == 2 && request.clip.height == 2,
          "fractional callback clip limits writes without rescaling the destination");
    check(target.pixel(6, 8).r == 19 && target.pixel(7, 9).b == 47 &&
          target.pixel(5, 8).r == initial.r,
          "fractional callback writes only the admitted crop");

    const FractionalSampling rounded_sampling{{1, 2}, {1, 2}, {1, 1}, {1, 1}};
    check(encode_fractional_sampling(rounded_sampling, command.text), "rounded fractional packet encodes");
    command.sampling_rect = {2, 3, 2, 2};
    command.rect = command.sampling_rect;
    command.image_paint().border_radius = 1;
    target.clear(initial);
    rasterizer.rasterize(command, target, {0, 0, 24, 24});
    check(capture.fractional_calls == 2 && request.clip.width == 1 && request.clip.height == 1,
          "rounded fractional callback receives the exact covered pixel area");
    const Color rounded_pixel = target.pixel(2, 3);
    check(rounded_pixel.r != initial.r || rounded_pixel.g != initial.g || rounded_pixel.b != initial.b,
          "rounded fractional image composites the admitted sample");
    command.image_paint().border_radius = 0;

    const int calls_before_failure = capture.fractional_calls;
    target.clear(initial);
    capture.accept_fractional = false;
    rasterizer.rasterize(command, target, {0, 0, 24, 24});
    check(capture.fractional_calls == calls_before_failure + 1 && all_pixels_are(target, initial),
          "fractional callback refusal preserves the destination");

    capture.accept_fractional = true;
    const auto valid_packet = command.text;
    command.text = "JFFS-bad";
    const int calls_before_malformed = capture.fractional_calls;
    target.clear(initial);
    rasterizer.rasterize(command, target, {0, 0, 24, 24});
    check(capture.fractional_calls == calls_before_malformed && all_pixels_are(target, initial),
          "malformed fractional packets are refused before painting");
    command.text = valid_packet;

    ImagePainter legacy_only = painter;
    legacy_only.paint_fractional_clipped = nullptr;
    SoftwareRasterizer missing_fractional_painter(legacy_only);
    target.clear(initial);
    const int integer_calls_before_missing = capture.integer_calls;
    missing_fractional_painter.rasterize(command, target, {0, 0, 24, 24});
    check(capture.integer_calls == integer_calls_before_missing && all_pixels_are(target, initial),
          "missing fractional callback never falls back to integer resampling");
}

void fractional_image_layer_translation() {
    DisplayCommand image(DisplayCommandType::Image);
    image.rect = {4, 3, 5, 3};
    image.sampling_rect = {2, 3, 7, 3};
    const FractionalSampling sampling{{1, 3}, {1, 2}, {20, 3}, {5, 2}};
    check(encode_fractional_sampling(sampling, image.text), "encode fractional layer image");

    DisplayCommand moved_anchor = image;
    ++moved_anchor.sampling_rect.x;
    check(!display_commands_equal(image, moved_anchor), "different sampling anchors change image equality");

    DisplayCommand would_overflow = image;
    would_overflow.sampling_rect.x = std::numeric_limits<int>::max() - image.sampling_rect.width;
    const DisplayCommand original = would_overflow;
    check(!translate_display_command(would_overflow, 1, 0) &&
          display_commands_equal(would_overflow, original), "overflow leaves the whole command unchanged");

    LayerNode layer;
    layer.bounds = {0, 0, 10, 10};
    layer.has_clip = true;
    layer.clip_rect = {5, 3, 3, 3};
    layer.transform.translate_x = 3.0F;
    layer.transform.translate_y = 2.0F;
    layer.display_list.push_back(image);
    const auto flattened = LayerTreeBuilder{}.flatten_with_clip_metadata(layer);
    check(flattened.display_list.size() == 1 && flattened.clips.size() == 1,
          "flattening retains the image and its separate clip");
    const auto& command = flattened.display_list.front();
    check(command.rect.x == 7 && command.rect.y == 5 &&
          command.sampling_rect.x == 5 && command.sampling_rect.y == 5 &&
          command.sampling_rect.width == 7 && command.text == image.text,
          "flattening translates both coordinate spaces and preserves exact sampling bytes");

    ImagePainter painter;
    painter.paint_fractional_clipped = [](FrameBuffer& target,
                                          const ImagePaintFractionalRequest& request, void*) {
        for (int y = request.clip.y; y < request.clip.y + request.clip.height; ++y) {
            for (int x = request.clip.x; x < request.clip.x + request.clip.width; ++x) {
                target.pixel(x, y) = {static_cast<std::uint8_t>(x - request.sampling_rect.x + 1),
                                      static_cast<std::uint8_t>(y - request.sampling_rect.y + 1), 0, 255};
            }
        }
        return true;
    };
    const Color background{0, 0, 0, 255};
    const auto retained = SoftwareCompositor(painter).render(layer, 16, 16, background);
    FrameBuffer replayed(16, 16, background);
    SoftwareRasterizer(painter).rasterize(command, replayed, flattened.clips.front().rect);
    check(retained.pixel(8, 5).r == 4 && replayed.pixel(8, 5).r == 4,
          "clipping preserves the sample phase inside the flattened layer");
    for (int y = 0; y < retained.height; ++y) {
        for (int x = 0; x < retained.width; ++x) {
            check(retained.pixel(x, y).r == replayed.pixel(x, y).r &&
                  retained.pixel(x, y).g == replayed.pixel(x, y).g,
                  "retained and flattened layer paths agree pixel by pixel");
        }
    }
}

void fractional_image_sampling_plan() {
    const auto read = [](int x, int y) {
        return Color{static_cast<std::uint8_t>(x * 23), static_cast<std::uint8_t>(y * 37), 80, 255};
    };
    FrameBuffer target(24, 24, {0, 0, 0, 0});
    ImagePaintFractionalRequest request{{2, 3, 9, 7}, {2, 3, 9, 7},
        {{1, 3}, {1, 4}, {25, 3}, {25, 4}}, {0, 0, 24, 24}, 1,
        ObjectFit::Fill, {50, 50}, ImageRendering::Pixelated};
    FractionalImageSamplingPlan plan;
    check(prepare_fractional_image_sampling(request, 8, 6, target, plan),
          "prepare exact nearest sampling plan");
    for (int y = plan.clip.y; y < plan.clip.y + plan.clip.height; ++y) {
        for (int x = plan.clip.x; x < plan.clip.x + plan.clip.width; ++x) {
            const int source_x = ((6 * (x - 2) + 1) * 8) / 50;
            const int source_y = ((4 * (y - 3) + 1) * 6) / 25;
            const Color actual = sample_fractional_image(plan, x, y, read);
            const Color expected = read(source_x, source_y);
            check(actual.r == expected.r && actual.g == expected.g && actual.b == expected.b,
                  "nearest sampler matches independent rational source coordinates");
        }
    }

    for (const auto fit : {ObjectFit::Fill, ObjectFit::Contain, ObjectFit::Cover,
                           ObjectFit::None, ObjectFit::ScaleDown}) {
        request.object_fit = fit;
        request.object_position = {-50, 150};
        check(prepare_fractional_image_sampling(request, 8, 6, target, plan),
              "all supported object-fit modes prepare successfully");
        auto cropped_request = request;
        cropped_request.clip = {5, 5, 4, 3};
        FractionalImageSamplingPlan cropped;
        check(prepare_fractional_image_sampling(cropped_request, 8, 6, target, cropped),
              "cropped sampling plan prepares");
        for (int y = cropped.clip.y; y < cropped.clip.y + cropped.clip.height; ++y) {
            for (int x = cropped.clip.x; x < cropped.clip.x + cropped.clip.width; ++x) {
                const Color actual = sample_fractional_image(cropped, x, y, read);
                const Color expected = sample_fractional_image(plan, x, y, read);
                check(actual.r == expected.r && actual.g == expected.g &&
                      actual.b == expected.b && actual.a == expected.a,
                      "cropping never changes sample phase");
            }
        }
    }

    request.object_fit = ObjectFit::Fill;
    request.image_rendering = ImageRendering::Auto;
    check(prepare_fractional_image_sampling(request, 2, 1, target, plan),
          "prepare smooth sample plan");
    const auto middle = sample_fractional_image(plan, 6, 3, [](int x, int) {
        return x == 0 ? Color{255, 0, 0, 255} : Color{0, 0, 255, 0};
    });
    check(middle.r == 255 && middle.g == 0 && middle.b == 0 && middle.a == 128,
          "smooth filtering uses premultiplied alpha without transparent color bleed");

    FractionalImageSamplingPlan unchanged;
    unchanged.clip = {91, 92, 93, 94};
    auto invalid = request;
    invalid.sampling.x.denominator = 0;
    check(!prepare_fractional_image_sampling(invalid, 8, 6, target, unchanged) &&
          unchanged.clip.x == 91 && unchanged.clip.height == 94,
          "invalid sampling refuses atomically");
}
}

int fractional_sampling_tests_main() {
    try {
        codec();
        pixel_bounds();
        fractional_image_painter_dispatch();
        fractional_image_layer_translation();
        fractional_image_sampling_plan();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
#ifdef JELLYFRAME_FRACTIONAL_SAMPLING_STANDALONE
int main() {return fractional_sampling_tests_main();}
#endif
