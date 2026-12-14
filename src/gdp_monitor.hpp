#pragma once

#include "gui/display.hpp"
#include <algorithm>
#include <bit>
#include <cstdint>
#include <vector>

// Input times are in 48 MHz units. The aperture represents the monitor's
// horizontal and vertical position adjustments, shared by every source.
// Only sync edges and serialized video reach this side of the connector.
class gdp_monitor {
public:
    static constexpr int horizontal_delay = 702; // 14.625 us after sync assertion
    static constexpr int vertical_delay = 9;     // lines after vertical sync
    static constexpr int black = 0, dark = 88, normal = 168, bright = 232;

    struct video {
        uint16_t dots = 0;
        uint8_t count = 0, spacing = 0;
        uint8_t fg = 0, bg = 0;
        uint8_t rgb_fg = 0, rgb_bg = 0;
        bool color = false, warning = false;
        bool single_field = false, odd = false;
        int16_t interlaced_text_line = -1;
    };

private:
    struct span {
        int16_t x, y;
        video signal;
    };
    // Keep a full 64 us line, including video outside the normal aperture.
    // Align the extra left margin to a byte for the packed graphics plane.
    static constexpr int left_margin = (horizontal_delay / 2 + 7) & ~7;
    static constexpr int top_margin = 2 * vertical_delay;
    static constexpr int width = 1536;
    static constexpr int height = display::FB_H + top_margin;
    static constexpr int stride = width / 8;
    std::vector<uint8_t> raster = std::vector<uint8_t>(width * height);
    struct field {
        std::vector<uint8_t> graphics = std::vector<uint8_t>(stride * height);
        std::vector<span> text;
        bool warning = false;
        int graphics_x = display::FB_W, graphics_y = display::FB_H;

        void clear() {
            std::fill(graphics.begin(), graphics.end(), 0);
            text.clear();
            warning = false;
            graphics_x = display::FB_W;
            graphics_y = display::FB_H;
        }

        void word(int x, int y, unsigned bits) {
            x += left_margin;
            y += top_margin;
            if (y < 0 || y >= height || x <= -16 || x >= width) return;
            graphics_x = std::min(graphics_x, x - left_margin);
            graphics_y = std::min(graphics_y, y - top_margin);
            if (!bits) return;
            if (x < 0) {
                bits >>= -x;
                x = 0;
            }
            bits <<= x & 7;
            auto *line = graphics.data() + y * stride;
            for (int byte = x / 8; bits && byte < stride; ++byte, bits >>= 8)
                line[byte] |= uint8_t(bits);
        }

        void add(int x, int y, video signal) {
            x += 2 * left_margin;
            y += top_margin;
            warning |= signal.warning;
            if (!signal.count || x + signal.count * signal.spacing <= 0 || x >= width * 2)
                return;

            // Keep the first active line at its porch-defined position. In
            // sync-only text mode each glyph scan occupies two successive
            // lines of the same field. Mix each with its own GDP scan line.
            const bool tall = signal.interlaced_text_line >= 0;
            if (tall) y += 2 * signal.interlaced_text_line;
            for (int i = 0; i <= int(tall); ++i, y += 2) {
                if (y >= 0 && y < height)
                    text.push_back({int16_t(x), int16_t(y), signal});
            }
        }

        void draw(uint8_t *pixels, bool color, bool repeat, bool latest) const {
            for (int y = 0; y < height; ++y) {
                for (int byte = 0; byte < stride; ++byte) {
                    unsigned bits = graphics[y * stride + byte];
                    while (bits) {
                        const int x = byte * 8 + std::countr_zero(bits);
                        pixels[y * width + x] = normal;
                        if (repeat && y + 1 < height) pixels[(y + 1) * width + x] = normal;
                        bits &= bits - 1;
                    }
                }
            }

            for (const auto &s : text) {
                const auto &v = s.signal;
                // A field-only stroke expires at the next retrace. Do not
                // weave its predecessor or double it on a progressive raster.
                if (v.single_field && !latest) continue;
                const int top = s.y + (repeat && v.single_field && v.odd);
                const int bottom = top + (repeat && !v.single_field);
                const bool rgb = v.color && color;
                for (int i = 0; i < v.count; ++i) {
                    const bool on = v.dots & (1u << i);
                    const int level = rgb ? (on ? v.rgb_fg : v.rgb_bg) : (on ? v.fg : v.bg);
                    if (!level) continue;
                    const int left = s.x + i * v.spacing;
                    const int right = left + v.spacing;
                    // Foreground and background dots share fractional edge
                    // pixels equally. Only indexed colour needs whole pixels.
                    const int start = std::max(0, (left + rgb) / 2);
                    const int end = std::min(width, (right + 1) / 2);
                    for (int py = top; py <= bottom && py < height; ++py) {
                        for (int px = start; px < end; ++px) {
                            if (rgb) {
                                pixels[py * width + px] = 0xF0 | (level & 15);
                                continue;
                            }
                            // GDP drives bit 1 of the two-bit mono DAC.
                            const bool lit = graphics[s.y * stride + px / 8] & (1 << (px & 7));
                            const int value = lit ? (level == dark || level == bright ? bright : normal)
                                                  : level;
                            const int coverage = std::min(right, 2 * px + 2) - std::max(left, 2 * px);
                            const int below = lit ? normal : black;
                            auto &pixel = pixels[py * width + px];
                            pixel = uint8_t(std::min(bright, pixel + (value - below) * coverage / 2));
                        }
                    }
                }
            }
        }
    };

    field completed[2], writing;
    int64_t last_h = 0, last_v = 0, line_period = 0;
    int y = 0;
    bool odd = false, latest = false, weaving = false, started = false;

public:
    void reset() {
        completed[0].clear();
        completed[1].clear();
        writing.clear();
        started = latest = odd = weaving = false;
        last_h = last_v = line_period = y = 0;
    }

    void horizontal_sync(int64_t time) {
        // There are no ordinary H pulses during broad sync. Coast
        // through those lines at the last measured line period.
        if (last_h > last_v) line_period = time - last_h;
        last_h = time;
        if (!line_period) return;
        const int lines = int((time - last_v + line_period / 2) / line_period);
        y = 2 * (lines - vertical_delay) + odd;
    }

    void vertical_sync(int64_t time) {
        // A pulse halfway between horizontal edges marks the other field.
        const auto phase = time - last_h;
        const bool half = line_period && phase * 4 > line_period && phase * 4 < 3 * line_period;
        if (started) {
            weaving = odd || half;
            latest = odd;
            std::swap(completed[odd], writing);
        }
        writing.clear();
        started = true;
        odd = half;
        last_v = time;
        y = -1;
    }

    void graphics(int64_t time, uint16_t bits) {
        if (started)
            writing.word(int(time - last_h - horizontal_delay) / 2, y, bits);
    }

    void text(int64_t time, video signal) {
        if (started) writing.add(int(time - last_h - horizontal_delay), y, signal);
    }

    // Inspection before any clocks have run. Neither buffer is fed back
    // into the live beam or the signal generators.
    void begin_snapshot() {
        reset();
        weaving = true;
    }
    void snapshot_word(int x, int row, uint16_t bits) { completed[0].word(x, row, bits); }
    void snapshot_text(int x, int row, video v) { completed[0].add(x, row, v); }

    int graphics_x() const { return completed[0].graphics_x; }
    int graphics_y() const { return completed[0].graphics_y; }

    void present(display &disp) {
        disp.set_content_origin(0, 0);
        disp.set_content_area(display::FB_W, display::FB_H);
        disp.set_preserve_aspect(true);
        std::fill(raster.begin(), raster.end(), 0);
        disp.set_background_warning(completed[0].warning || (weaving && completed[1].warning));
        // All supported monitors use the monochrome DAC, including tinted CRTs.
        constexpr bool color = false;
        completed[0].draw(raster.data(), color, !weaving, !latest);
        if (weaving) completed[1].draw(raster.data(), color, false, latest);
        disp.present_gdp_raster(raster.data(), width, height, left_margin, top_margin);
    }
};
