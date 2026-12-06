#pragma once

#include "render_core/geometry.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#define JELLYFRAME_RENDER_CORE_FRACTIONAL_SAMPLING_API_VERSION 1

namespace jellyframe {

struct SamplingFraction {
    std::int64_t numerator = 0;
    std::int64_t denominator = 1;
};

struct FractionalSampling {
    SamplingFraction x{}, y{}, width{}, height{};
};

constexpr std::size_t kFractionalSamplingPacketBytes = 72;

// Image and gradient commands carry this owned binary packet in text. Empty
// text retains legacy integer sampling. Hosts must advertise transport support
// and preserve both text (including embedded NULs) and sampling_rect.
// x/y are exact offsets from sampling_rect's integer origin; anchor validation
// belongs to the consumer. All fractions are reduced with positive denominators,
// zero is 0/1, and width/height must be strictly positive.
// Version 1: "JFFS", u16 version=1, u16 reserved=0, then x/y/width/height
// as (i64 numerator, i64 denominator), all little endian. Signed numerators
// use two's complement wire encoding independent of host representation.
// Both functions preserve output on failure. Decoding publishes owned values
// only after validating the complete, exactly 72-byte packet.
bool encode_fractional_sampling(const FractionalSampling& value,
                                std::string& output) noexcept;
bool decode_fractional_sampling(std::string_view packet,
                                FractionalSampling& output) noexcept;

// Exact half-open pixel-center coverage. Bounds accepts nonnegative x/y
// offsets smaller than one pixel and requires ceil(offset + size) to match the
// corresponding integer anchor extent. Failure preserves output.
bool fractional_sampling_bounds(Rect anchor, const FractionalSampling& sampling,
                                Rect& output) noexcept;

} // namespace jellyframe
