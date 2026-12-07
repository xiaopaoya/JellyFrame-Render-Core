#include "render_core/fractional_sampling.h"
#include "fractional_sampling_geometry.h"

#include <limits>
#include <new>
#include <stdexcept>

namespace jellyframe {
namespace {
std::uint64_t magnitude(std::int64_t value) noexcept {
    return value < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(value)
                     : static_cast<std::uint64_t>(value);
}
bool canonical(const SamplingFraction& value) noexcept {
    if (value.denominator <= 0) return false;
    auto a = magnitude(value.numerator);
    auto b = static_cast<std::uint64_t>(value.denominator);
    while (b) {
        const auto remainder = a % b;
        a = b;
        b = remainder;
    }
    return a == 1;
}
bool valid(const FractionalSampling& value) noexcept {
    return canonical(value.x) && canonical(value.y) &&
           canonical(value.width) && canonical(value.height) &&
           value.width.numerator > 0 && value.height.numerator > 0;
}
void write_i64(std::string& bytes, std::size_t at, std::int64_t value) noexcept {
    const auto bits = static_cast<std::uint64_t>(value);
    for (unsigned i = 0; i < 8; ++i)
        bytes[at+i] = static_cast<char>((bits >> (8*i)) & 255U);
}
std::int64_t read_i64(std::string_view bytes, std::size_t at) noexcept {
    std::uint64_t bits = 0;
    for (unsigned i = 0; i < 8; ++i)
        bits |= static_cast<std::uint64_t>(static_cast<unsigned char>(bytes[at+i])) << (8*i);
    const auto maximum = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
    // The complemented negative magnitude fits int64_t, including INT64_MIN.
    return bits <= maximum ? static_cast<std::int64_t>(bits)
                           : -1 - static_cast<std::int64_t>(~bits);
}
}

bool encode_fractional_sampling(const FractionalSampling& value,
                                std::string& output) noexcept {
    if (!valid(value)) return false;
    try {
        std::string draft(kFractionalSamplingPacketBytes, '\0');
        draft[0]='J'; draft[1]='F'; draft[2]='F'; draft[3]='S'; draft[4]=1;
        const SamplingFraction values[] = {value.x, value.y, value.width, value.height};
        for (std::size_t i = 0; i < 4; ++i) {
            write_i64(draft, 8+i*16, values[i].numerator);
            write_i64(draft, 16+i*16, values[i].denominator);
        }
        output.swap(draft);
        return true;
    } catch (const std::bad_alloc&) { return false; }
      catch (const std::length_error&) { return false; }
}

bool decode_fractional_sampling(std::string_view packet,
                                FractionalSampling& output) noexcept {
    if (packet.size() != kFractionalSamplingPacketBytes ||
        packet[0]!='J' || packet[1]!='F' || packet[2]!='F' || packet[3]!='S' ||
        packet[4]!=1 || packet[5]!=0 || packet[6]!=0 || packet[7]!=0) return false;
    FractionalSampling draft;
    SamplingFraction* values[] = {&draft.x, &draft.y, &draft.width, &draft.height};
    for (std::size_t i = 0; i < 4; ++i)
        *values[i] = {read_i64(packet, 8+i*16), read_i64(packet, 16+i*16)};
    if (!valid(draft)) return false;
    output = draft;
    return true;
}

bool fractional_sampling_bounds(Rect anchor, const FractionalSampling& sampling,
                                Rect& output) noexcept {
    if (!valid(sampling)) return false;
    return detail::fractional_sampling_pixel_bounds(anchor, sampling, output);
}

} // namespace jellyframe
