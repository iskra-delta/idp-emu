// Build the Partner G portrait data from the full-size Commons JPEG.
// See README.md for the source, build command and file format.
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#include "stb_image.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <numeric>
#include <vector>

namespace {
constexpr int columns = 112, rows = 36, width = columns * 4, height = rows * 8;
static_assert(0x40 + columns * rows <= 0x1000, "Screen exceeds Partner G text RAM");
constexpr int levels = 17, slots = 128;
constexpr int bayer[] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
constexpr int attributes[] = {0x04, 0x14, 0x24, 0x34};
// Negative scale represents a lit background and black foreground.
constexpr float scale[] = {168.f / 232, 1, -88.f / 232, -168.f / 232};

using Block = std::array<float, 32>;
using Glyph = std::uint32_t;
struct Cell {
    Block target;
    float norm, error = 1e10f;
    int glyph = 0, attr = 0;
};
std::vector<Cell> cells(columns * rows);

void sample(const unsigned char *rgb, int w) {
    // Crop in units of the source width to keep the samples square.
    constexpr float zoom = .69f, top = .24f, gamma = .94f, dither = .85f;
    auto left = [=](int x) { return int(std::round(w * (.5f + zoom * (x - width / 2) / width))); };
    auto edge = [=](int y) { return int(std::round(w * (top + zoom * y / width))); };
    static float light[height][width];
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            float sum = 0;
            for (int j = edge(y); j < edge(y + 1); ++j) {
                for (int i = left(x); i < left(x + 1); ++i) {
                    const auto *p = rgb + 3 * (j * w + i);
                    // Keep the blue inlays dark against the gold.
                    float v = .83f*p[0] + .27f*p[1] - .10f*p[2] + .32f*std::min(0, p[0]-p[2]);
                    sum += std::clamp((v - 55) / 198, 0.f, 1.f);
                }
            }
            int area = (left(x + 1) - left(x)) * (edge(y + 1) - edge(y));
            light[y][x] = std::pow(sum / area, gamma);
        }
    }
    // Boost contrast against the local mean before ordered dithering.
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            float sum = 0;
            for (int j = y - 4; j <= y + 4; ++j)
                for (int i = x - 4; i <= x + 4; ++i)
                    sum += light[std::clamp(j, 0, height-1)][std::clamp(i, 0, width-1)];
            float v = light[y][x];
            int k = y % 8 * 4 + x % 4;
            cells[y/8 * columns + x/4].target[k] =
                std::clamp(v + 1.05f * (v - sum / 81), 0.f, 1.f) + dither * (bayer[k % 16] - 7.5f) / 16;
        }
    }
}

Block pattern(Glyph bits) {
    Block v;
    for (int i = 0; i < 32; ++i) v[i] = (bits >> i) & 1;
    return v;
}

// For an error block e, dot(e, weight(e)) penalizes differences at
// individual dots, in overlapping 2x2 patches and across the whole cell.
Block weight(const Block &v) {
    Block out = v;
    for (auto &n : out) n *= .14f;
    for (int y = 0; y < 7; ++y) {
        for (int x = 0; x < 3; ++x) {
            int i = 4*y + x;
            float patch = (v[i] + v[i+1] + v[i+4] + v[i+5]) * .35f;
            for (int j : {i, i+1, i+4, i+5}) out[j] += patch;
        }
    }
    float total = std::accumulate(v.begin(), v.end(), 0.f) * .11f;
    for (auto &n : out) n += total;
    return out;
}

float dot(const Block &a, const Block &b) {
    return std::inner_product(a.begin(), a.end(), b.begin(), 0.f);
}

// Each glyph now has 32 dots. Start at the thresholded target and flip
// the dot that most reduces weighted error until no single flip helps.
Glyph closest(const Block &target) {
    static const auto basis = [] {
        std::array<Block, 32> weights;
        for (int i = 0; i < 32; ++i) weights[i] = weight(pattern(1u << i));
        return weights;
    }();
    Glyph bits = 0;
    for (int i = 0; i < 32; ++i)
        if (target[i] > .5f) bits |= 1u << i;
    for (;;) {
        Block error = pattern(bits);
        for (int i = 0; i < 32; ++i) error[i] -= target[i];
        auto weighted = weight(error);
        float lowest = -1e-5f;
        Glyph flip = 0;
        for (int i = 0; i < 32; ++i) {
            float delta = basis[i][i] + ((bits >> i) & 1 ? -2 : 2) * weighted[i];
            if (delta < lowest) {
                lowest = delta;
                flip = 1u << i;
            }
        }
        if (!flip) return bits;
        bits ^= flip;
    }
}

void try_glyph(int glyph, Glyph bits) {
    const auto q = weight(pattern(bits));
    const auto inverse = weight(pattern(~bits));
    const float ink_norm = dot(q, pattern(bits));
    const float paper_norm = dot(inverse, pattern(~bits));
    for (auto &cell : cells) {
        float ink = dot(q, cell.target);
        float paper = dot(inverse, cell.target);
        for (int a = 0; a < 4; ++a) {
            float s = scale[a];
            float cost = s > 0 ? cell.norm + s*s*ink_norm - 2*s*ink
                               : cell.norm + s*s*paper_norm + 2*s*paper;
            if (cost < cell.error) {
                cell.error = cost;
                cell.glyph = glyph;
                cell.attr = a;
            }
        }
    }
}

using Font = std::array<Glyph, slots>;
Font fit() {
    for (auto &cell : cells) cell.norm = dot(cell.target, weight(cell.target));

    // Keep a complete density ramp. Seed remaining slots with poorly matched details.
    Font font{};
    for (int g = 0; g < levels; ++g) {
        for (int i = 0; i < 32; ++i)
            if (bayer[i % 16] >= 16-g) font[g] |= 1u << i;
        try_glyph(g, font[g]);
    }
    for (int g = levels; g < slots;) {
        auto &worst = *std::max_element(cells.begin(), cells.end(),
            [](const Cell &a, const Cell &b) { return a.error < b.error; });
        if (worst.error <= 0) break;
        Glyph bits = closest(worst.target);
        if (std::find(font.begin(), font.begin()+g, bits) != font.begin()+g) {
            worst.error = 0;
            continue;
        }
        font[g] = bits;
        try_glyph(g++, bits);
    }

    // Alternate fitting each glyph to its cells and reassigning cells and attributes.
    for (int pass = 0; pass < 9; ++pass) {
        Block sums[slots]{};
        float counts[slots]{};
        for (auto &cell : cells) {
            float s = scale[cell.attr];
            counts[cell.glyph] += s*s;
            for (int i = 0; i < 32; ++i)
                sums[cell.glyph][i] += s * (cell.target[i] + std::min(s, 0.f));
            cell.error = 1e10f;
        }
        for (int g = levels; g < slots; ++g) {
            if (!counts[g]) continue;
            for (float &v : sums[g]) v /= counts[g];
            font[g] = closest(sums[g]);
        }
        for (int g = 0; g < slots; ++g) try_glyph(g, font[g]);
    }
    return font;
}
} // namespace

int main(int argc, char **argv) {
    if (argc != 3) {
        std::cerr << "Usage: encode Golden_mask_of_Tutankhamun.jpg tut.pic\n";
        return 1;
    }
    int w, h, channels;
    auto *rgb = stbi_load(argv[1], &w, &h, &channels, 3);
    if (!rgb || w != 2500 || h != 3333) {
        std::cerr << "Expected the full-size 2500 x 3333 JPEG.\n";
        stbi_image_free(rgb);
        return 1;
    }
    sample(rgb, w);
    stbi_image_free(rgb);
    auto font = fit();
    std::ofstream out(argv[2], std::ios::binary);
    for (Glyph bits : font) {
        for (int y = 0; y < 8; ++y) {
            int line = 0;
            for (int x = 0; x < 4; ++x)
                if (bits & (1u << (4*y + x))) line |= 1 << (2*x);
            out.put(static_cast<char>(line));
        }
    }
    for (const auto &cell : cells) {
        out.put(static_cast<char>(cell.glyph));
        out.put(static_cast<char>(attributes[cell.attr]));
    }
    out.close();
    if (!out) {
        std::cerr << "Could not write " << argv[2] << '\n';
        return 1;
    }
}
