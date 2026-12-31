#pragma once

#include <climits>
#include <cstddef>
#include <cstdint>
#include <vector>

// Software display filters for tightly packed RGB565 frames.
// The original sample anchors the upper left of each output block.
namespace BasicFilter {
constexpr int count = 10;

namespace detail {
using Pixel = std::uint16_t;

// Quantize once, rounding down in each of R5, G6 and B5.
inline Pixel mean(Pixel a, Pixel b) {
    return Pixel((a & b) + (((a ^ b) & 0xf7deu) >> 1));
}
inline std::uint32_t separated(Pixel p) {
    // Two unused bits above each component accommodate up to four samples.
    return (p & 0xf81fu) | ((p & 0x07e0u) << 16);
}
inline Pixel quarter(std::uint32_t sum) {
    return Pixel(((sum >> 2) & 0xf81fu) | ((sum >> 18) & 0x07e0u));
}
inline Pixel area(Pixel a, Pixel b, Pixel c, Pixel d) {
    return quarter(separated(a) + separated(b) + separated(c) + separated(d));
}
inline Pixel dark(Pixel p, int level) {
    if (level == 0) return 0;
    if (level == 1) return Pixel((p & 0xf7deu) >> 1);
    return quarter(3u * separated(p));
}

// A 2xSaI-style decision on one edge of a 4x4 neighbourhood. The same
// function handles the left edge by transposing the neighbourhood.
// Outer row: farA, aboveA, aboveB, farB
// Centre:             a,      b
// Next row:  sideA,   c,      d,  sideB
inline Pixel edge(Pixel a, Pixel b, Pixel c, Pixel d,
                  Pixel farA, Pixel aboveA, Pixel aboveB, Pixel farB,
                  Pixel sideA, Pixel sideB) {
    if (a == b) return a;
    // A diagonal reaching the outer row earns a solid half-pixel if
    // the adjacent colour continues on the opposite side of the edge.
    if (a == d && b != c && a == aboveA && b == sideB) return a;
    if (b == c && a != d && b == aboveB && a == sideA) return b;
    // Carry thin, staggered edges through a right or left turn.
    if (a == c && a == aboveB && b != aboveA && b == farB) return a;
    if (b == d && b == aboveA && a != aboveB && a == farA) return b;
    return mean(a, b);
}

inline Pixel corner(Pixel a, Pixel b, Pixel c, Pixel d,
                    const Pixel* north, const Pixel* row, const Pixel* south,
                    const Pixel* farRow, int left, int x, int right, int beyond) {
    if (a != d) return b == c ? b : area(a, b, c, d);
    if (b != c || a == b) return a;
    // Checkerboard. Each pair of matching exterior neighbours suggests
    // background. Prefer the other colour to keep a narrow stroke connected.
    auto vote = [a,b](Pixel m, Pixel n) {
        return m == n ? int(m == b) - int(m == a) : 0;
    };
    int score = vote(row[left], north[x]) + vote(north[right], row[beyond])
              + vote(south[left], farRow[x]) + vote(farRow[right], south[beyond]);
    return score > 0 ? a : score < 0 ? b : mean(a,b);
}
} // namespace detail

// Mode 0 and invalid inputs leave both dimensions and the scratch buffer alone.
// Modes 1..9 return buffer.data(), valid until that vector is changed again.
inline const uint16_t* apply(int mode, const uint16_t* src, int& w, int& h,
                             std::vector<uint16_t>& buffer) {
    if (!src || mode <= 0 || mode >= count || w <= 0 || h <= 0 ||
        w > INT_MAX / 2 || h > INT_MAX / 2 ||
        std::size_t(w) > buffer.max_size() / 4 / std::size_t(h))
        return src;
    const std::size_t stride = std::size_t(w) * 2;
    std::vector<uint16_t> copy;
    if (src == buffer.data()) {
        copy = buffer;
        src = copy.data();
    }
    buffer.resize(stride * std::size_t(h) * 2);
    const bool interpolate = mode == 2 || mode >= 6;
    const int shade = mode >= 6 ? mode - 6 : mode - 3;
    for (int y = 0; y < h; ++y) {
        const auto* row = src + std::size_t(y)*w;
        const auto* north = y > 0 ? row - w : row;
        const auto* south = y + 1 < h ? row + w : row;
        const auto* farRow = y + 2 < h ? south + w : south;
        auto* top = buffer.data() + 2*std::size_t(y)*stride;
        auto* bottom = top + stride;
        for (int x = 0; x < w; ++x) {
            const int r = x + 1 < w ? x + 1 : x;
            const int i = 2*x;
            const auto a = row[x], b = row[r];
            top[i] = a;
            if (mode == 9) {
                const int l = x ? x - 1 : x, rr = x + 2 < w ? x + 2 : r;
                const auto c = south[x], d = south[r];
                top[i+1] = detail::edge(a,b,c,d,north[l],north[x],north[r],north[rr],south[l],south[rr]);
                bottom[i] = detail::edge(a,c,b,d,north[l],row[l],south[l],farRow[l],north[r],farRow[r]);
                bottom[i+1] = detail::corner(a,b,c,d,north,row,south,farRow,l,x,r,rr);
            } else if (mode == 1) {
                top[i+1] = bottom[i] = bottom[i+1] = a;
            } else {
                top[i+1] = interpolate ? detail::mean(a,b) : a;
                if (mode == 2) {
                    bottom[i] = detail::mean(a,south[x]);
                    bottom[i+1] = detail::area(a,b,south[x],south[r]);
                } else {
                    bottom[i] = detail::dark(a,shade);
                    bottom[i+1] = detail::dark(top[i+1],shade);
                }
            }
        }
    }
    w *= 2;
    h *= 2;
    return buffer.data();
}
} // namespace BasicFilter
