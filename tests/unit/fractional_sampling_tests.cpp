#include "render_core/fractional_sampling.h"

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
}

int fractional_sampling_tests_main() {
    try {codec(); pixel_bounds(); return 0;}
    catch (const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
#ifdef JELLYFRAME_FRACTIONAL_SAMPLING_STANDALONE
int main() {return fractional_sampling_tests_main();}
#endif
