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
    };

    struct palette {
        float r = 0.92f, g = 0.94f, b = 0.96f, bg = 0;
    };

private:
    struct span {
        int16_t x, y;
        video signal;
    };
    static constexpr int stride = (display::FB_W + 7) / 8;
    struct field {
        std::vector<uint8_t> graphics = std::vector<uint8_t>(stride * display::FB_H);
        std::vector<span> text;
        palette tint;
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
            if (y < 0 || y >= display::FB_H || x <= -16 || x >= display::FB_W) return;
            graphics_x = std::min(graphics_x, x);
            graphics_y = std::min(graphics_y, y);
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
            warning |= signal.warning;
            if (signal.count && x + signal.count * signal.spacing > 0 &&
                x < display::FB_W * 2 && y >= 0 && y < display::FB_H)
                text.push_back({int16_t(x), int16_t(y), signal});
        }

        void draw(display &disp, bool repeat, bool latest) const {
            for (int y = 0; y < display::FB_H; ++y) {
                for (int byte = 0; byte < stride; ++byte) {
                    unsigned bits = graphics[y * stride + byte];
                    while (bits) {
                        const int x = byte * 8 + std::countr_zero(bits);
                        disp.set_level_pixel(x, y, normal);
                        if (repeat) disp.set_level_pixel(x, y + 1, normal);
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
                const bool rgb = v.color && disp.get_phosphor_type() == display::phosphor_type::color;
                const bool blend = !rgb && !v.bg;
                for (int i = 0; i < v.count; ++i) {
                    const bool on = v.dots & (1u << i);
                    const int level = rgb ? (on ? v.rgb_fg : v.rgb_bg) : (on ? v.fg : v.bg);
                    if (!level) continue;
                    const int left = s.x + i * v.spacing;
                    const int right = left + v.spacing;
                    // Transparent dots share fractional coverage. Opaque
                    // spans use a common rounded boundary on both sides.
                    const int start = std::max(0, (left + !blend) / 2);
                    const int end = std::min(display::FB_W, (right + 1) / 2);
                    for (int py = top; py <= bottom && py < display::FB_H; ++py) {
                        for (int px = start; px < end; ++px) {
                            if (rgb) {
                                disp.set_index_pixel(px, py, level & 15);
                                continue;
                            }
                            // GDP drives bit 1 of the two-bit mono DAC.
                            const bool lit = graphics[s.y * stride + px / 8] & (1 << (px & 7));
                            int value = lit ? (level == dark || level == bright ? bright : normal)
                                            : level;
                            if (blend) {
                                const int coverage = std::min(right, 2 * px + 2) - std::max(left, 2 * px);
                                const int below = lit ? normal : black;
                                value = std::min(bright, disp.data()[py * display::FB_W + px] +
                                                 (value - below) * coverage / 2);
                            }
                            disp.set_level_pixel(px, py, uint8_t(value));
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

    void vertical_sync(int64_t time, palette tint) {
        // A pulse halfway between horizontal edges marks the other field.
        const auto phase = time - last_h;
        const bool half = line_period && phase * 4 > line_period && phase * 4 < 3 * line_period;
        if (started) {
            weaving = odd || half;
            latest = odd;
            std::swap(completed[odd], writing);
        }
        writing.clear();
        writing.tint = tint;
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
    void begin_snapshot(palette tint) {
        reset();
        completed[0].tint = tint;
        weaving = true;
    }
    void snapshot_word(int x, int row, uint16_t bits) { completed[0].word(x, row, bits); }
    void snapshot_text(int x, int row, video v) { completed[0].add(x, row, v); }

    int graphics_x() const { return completed[0].graphics_x; }
    int graphics_y() const { return completed[0].graphics_y; }

    void present(display &disp) const {
        disp.set_content_origin(0, 0);
        disp.set_content_area(display::FB_W, display::FB_H);
        disp.set_preserve_aspect(true);
        disp.clear();
        const auto &p = completed[0].tint;
        disp.set_text_palette_rgb(p.r, p.g, p.b, p.bg, p.bg, p.bg, false, false);
        disp.set_background_warning(completed[0].warning || (weaving && completed[1].warning));
        completed[0].draw(disp, !weaving, !latest);
        if (weaving) completed[1].draw(disp, false, latest);
    }
};
