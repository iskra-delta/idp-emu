#include "partner_gdp.hpp"
#include "gdp_monitor.hpp"
#include "ef9367_font.hpp"
#include "scn2674_font.hpp"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <cstdio>
#include <cstdlib>

namespace {
constexpr uint8_t EF9367_CMD_PORT = 0x20;
constexpr uint8_t EF9367_CR1_PORT = 0x21;
constexpr uint8_t EF9367_CR2_PORT = 0x22;
constexpr uint8_t EF9367_CHSZ_PORT = 0x23;
constexpr uint8_t EF9367_DX_PORT = 0x25;
constexpr uint8_t EF9367_DY_PORT = 0x27;
constexpr uint8_t EF9367_XH_PORT = 0x28;
constexpr uint8_t EF9367_XL_PORT = 0x29;
constexpr uint8_t EF9367_YH_PORT = 0x2A;
constexpr uint8_t EF9367_YL_PORT = 0x2B;
constexpr uint8_t EF9367_STSNI_PORT = 0x2F;

constexpr uint8_t AVDC_BASE_PORT = 0x34;
constexpr uint8_t AVDC_LAST_PORT = 0x3F;
constexpr uint8_t AVDC_STATUS_PORT = 0x39;
constexpr uint16_t AVDC_UDG_BASE = 0x2000;

static inline uint64_t ef_bus_idle() {
    return EF9367_CS | EF9367_RD | EF9367_WR | EF9367_RESET |
           EF9367_IRQ | EF9367_MW | EF9367_VBLANK | EF9367_BLANK;
}

constexpr uint64_t EF_BOARD_INPUTS = EF9367_RBNK | EF9367_WBNK |
    EF9367_XORM | EF9367_FM0 | EF9367_FM1 | EF9367_SCRLM;

static inline uint8_t ef_bus_read(ef9367_t* chip, uint8_t port, uint64_t &chip_pins) {
    const uint8_t data = ef9367_read(chip, port);
    EF9367_SET_DATA(chip_pins, data);
    return data;
}

static inline void ef_bus_write(ef9367_t* chip, uint8_t port, uint8_t data,
                                uint64_t &chip_pins) {
    EF9367_SET_DATA(chip_pins, data);
    ef9367_write(chip, port, data);
}

static inline void ef_scroll_latch_write(ef9367_t* chip, uint8_t data,
                                         uint64_t &chip_pins) {
    EF9367_SET_DATA(chip_pins, data);
    chip->scroll_latch = data;
    chip->scroll_offset = (chip_pins & EF9367_SCRLM) ? 0 : (int8_t)data;
}

static inline uint64_t ef_board_pins_from_pio(uint8_t pa) {
    uint64_t pins = ef_bus_idle();
    if (pa & 0x01u) pins |= EF9367_RBNK;
    if (pa & 0x02u) pins |= EF9367_WBNK;
    if (pa & 0x04u) pins |= EF9367_XORM;
    if (pa & 0x08u) pins |= EF9367_FM0;
    if (pa & 0x10u) pins |= EF9367_FM1;
    if (pa & 0x80u) pins |= EF9367_SCRLM;
    return pins;
}

static inline uint64_t avdc_bus_idle() {
    return SCN2674_CS | SCN2674_RD | SCN2674_WR | SCN2674_RESET;
}

static inline uint8_t avdc_dots_per_character(uint8_t pio_b) {
    /* SCB2675B C1:C0: 00=10, 01=7, 10=8, 11=9 dots/CCLK. */
    static constexpr uint8_t divider[4] = { 10u, 7u, 8u, 9u };
    return divider[(pio_b >> 5) & 0x03u];
}

static inline uint32_t avdc_dot_clock_hz(uint8_t pio_b) {
    /* Port 32h (PIO B) bit 7 is the "24 / 16 MHz text video clock" (Partner
       user manual, Appendix D): 16 MHz for 80 columns, 24 MHz for 132.  With
       the firmware's AVDC timing give free-running lines just under
       64 us. CLKEN supplies the remaining delay to match GDPSYNC. */
    return (pio_b & 0x80u) ? 24000000u : 16000000u;
}

static inline bool gdp_trace_enabled() {
    static const bool enabled = []{
        const char* s = std::getenv("IDP_TRACE_EF");
        return s && s[0] && s[0] != '0';
    }();
    return enabled;
}

static inline bool avdc_trace_enabled() {
    static const bool enabled = []{
        const char* s = std::getenv("IDP_TRACE_AVDC");
        return s && s[0] && s[0] != '0';
    }();
    return enabled;
}

static inline bool render_trace_enabled() {
    static const bool enabled = []{
        const char* s = std::getenv("IDP_TRACE_RENDER");
        return s && s[0] && s[0] != '0';
    }();
    return enabled;
}

static inline uint8_t avdc_map_port_index(uint8_t port) {
    switch (port) {
        case 0x38: return 0x0; // init/data register
        case 0x39: return 0x1; // command/status
        case 0x3A: return 0x2; // screen start 1 low
        case 0x3B: return 0x3; // screen start 1 high
        case 0x3C: return 0x4; // cursor low
        case 0x3D: return 0x5; // cursor high
        case 0x3E: return 0x6; // screen start 2 low
        case 0x3F: return 0x7; // screen start 2 high
        default:   return 0xFF;
    }
}

static inline uint8_t avdc_bus_read(scn2674_t* chip, uint8_t port,
                                    uint64_t &chip_pins) {
    const uint8_t idx = avdc_map_port_index(port);
    if (idx == 0xFF) return 0xFF;
    const uint8_t data = scn2674_read(chip, (uint8_t)(0x34u + idx));
    chip_pins = scn2674_sample_pins(chip, avdc_bus_idle());
    SCN2674_SET_DATA(chip_pins, data);
    return data;
}

static inline void avdc_bus_write(scn2674_t* chip, uint8_t port, uint8_t data,
                                  uint64_t &chip_pins) {
    const uint8_t idx = avdc_map_port_index(port);
    if (idx == 0xFF) return;
    scn2674_write(chip, (uint8_t)(0x34u + idx), data);
    chip_pins = scn2674_sample_pins(chip, avdc_bus_idle());
    SCN2674_SET_DATA(chip_pins, data);
}

static inline uint8_t avdc_latch_read(scn2674_t* chip, bool attribute,
                                      uint64_t &chip_pins) {
    const uint8_t data = attribute ? chip->attr_latch : chip->char_latch;
    chip_pins = scn2674_sample_pins(chip, avdc_bus_idle());
    SCN2674_SET_DATA(chip_pins, data);
    return data;
}

static inline void avdc_latch_write(scn2674_t* chip, bool attribute,
                                    uint8_t data, uint64_t &chip_pins) {
    if (attribute) chip->attr_latch = data;
    else chip->char_latch = data;
    chip_pins = scn2674_sample_pins(chip, avdc_bus_idle());
    SCN2674_SET_DATA(chip_pins, data);
}

static inline uint64_t gdp_pio_signal_pins(bool gdp_irq_active,
                                           bool avdc_irq_active) {
    uint64_t pins = 0;
    if (!gdp_irq_active) pins |= Z80PIO_ASTB;
    if (!avdc_irq_active) pins |= Z80PIO_BSTB;
    Z80PIO_SET_PA(pins, 0);
    Z80PIO_SET_PB(pins, 0);
    return pins;
}

static inline uint8_t gdp_pio_read(z80pio_t* pio, uint8_t port,
                                   bool gdp_irq_active, bool avdc_irq_active,
                                   uint64_t &chip_pins) {
    uint64_t pins = gdp_pio_signal_pins(gdp_irq_active, avdc_irq_active) |
                    Z80PIO_CE | Z80PIO_IORQ | Z80PIO_RD;
    if (port & 0x01) pins |= Z80PIO_CDSEL;
    if (port & 0x02) pins |= Z80PIO_BASEL;
    chip_pins = pins = z80pio_tick(pio, pins);
    return Z80PIO_GET_DATA(pins);
}

static inline void gdp_pio_write(z80pio_t* pio, uint8_t port, uint8_t data,
                                 bool gdp_irq_active, bool avdc_irq_active,
                                 uint64_t &chip_pins) {
    uint64_t pins = gdp_pio_signal_pins(gdp_irq_active, avdc_irq_active) |
                    Z80PIO_CE | Z80PIO_IORQ;
    if (port & 0x01) pins |= Z80PIO_CDSEL;
    if (port & 0x02) pins |= Z80PIO_BASEL;
    Z80PIO_SET_DATA(pins, data);
    chip_pins = z80pio_tick(pio, pins);
}
}

// GDP board, sheets 3, 5, 8, 10, 12 and 14. The 24 MHz graphics
// oscillator is independent of the gated CMAC/AVDC clock.
struct partner_gdp::scanout {
    gdp_monitor monitor;
    static constexpr int cmac_latency = 3;
    static constexpr int dot_width(uint8_t ctl) { return (ctl & 0x80) ? 2 : 3; }
    static constexpr int word_period = 32; // 16 HCK, in 48 MHz units
    static constexpr int rc_delay = 1056; // R27 * CK50 = 220 ohm * 100 nF
    int64_t time = 0, sync_edge = 0;
    bool sync = false, vsync = false, hold = false, carry = false;
    int dot_phase = 0, pipeline_index = 0;
    std::array<gdp_monitor::video, cmac_latency> pipeline{};

    void reset_text() {
        hold = carry = false;
        dot_phase = pipeline_index = 0;
        pipeline = {};
    }

    void reset() {
        monitor.reset();
        reset_text();
        time = sync_edge = 0;
        sync = vsync = false;
    }

    static uint16_t row_entry(const scn2674_t &a, int row) {
        const int p = (a.start2_addr_start + 2 * row) & 0x3FFF;
        return a.vram[p] | (a.vram[(p + 1) & 0x3FFF] << 8);
    }

    // Unclocked debugger views walk the same source rows and split
    // boundaries as the controller. Live scanout takes its address from MAC.
    struct preview {
        uint16_t addr;
        uint8_t mode = 0;

        void advance(const scn2674_t &a, scn2674_scanline_t pos, int line) {
            if (pos.row_start) {
                mode = scn2674_row_mode(&a, pos.row);
                if (a.use_row_table) {
                    const uint16_t entry = row_entry(a, pos.row);
                    addr = entry & 0x3FFF;
                    if (a.double_height_width_enabled) mode = entry >> 14;
                    return;
                }
                if ((a.split_use_screen2[0] && pos.row == a.split_register[0]) ||
                    (a.split_use_screen2[1] &&
                     line == (a.split_register[1] + 1) * a.scanlines_per_field_row)) {
                    addr = a.start2_addr;
                    return;
                }
            }
            if (line && (a.gfx_enabled || pos.row_start))
                addr = scn2674_display_address_from(&a, addr, a.chars_per_row);
        }
    };

    // Sample the character ROM or writable glyph RAM now. A CPU write after
    // this CCLK must not change a dot already in the CMAC pipeline.
    static gdp_monitor::video fetch_cell(const scn2674_t &a, uint8_t ctl,
                                         uint8_t ch, uint8_t attr, int raster_line, int scan, int line,
                                         uint8_t mode, bool cursor, bool &previous_dot) {
        gdp_monitor::video v;
        // IC26 latches LA0..3, so both fields use the same glyph rows.
        // Approximate the observed CRT persistence with one field of text.
        v.single_field = a.interlace_enabled && !a.interlace_sync_and_video;
        v.odd = a.odd_field;
        // Carry the active line through the CMAC delay. Scroll, splits and
        // double-height characters can all change LA independently of it.
        if (v.single_field && !a.gfx_enabled)
            v.interlaced_text_line = int16_t(raster_line);
        v.warning = (ctl & 4) && (attr & 0xC0);
        const int width = avdc_dots_per_character(ctl);
        const int scale = dot_width(ctl) * (mode ? 2 : 1);
        const bool udg = !a.gfx_enabled && (attr & 4);

        unsigned bits = 0;
        if (udg) {
            // Partner UDG bit 0 is leftmost. The ninth dot repeats bit 0,
            // and the fixed one-dot stretch stays inside the cell.
            bits = a.vram[AVDC_UDG_BASE + (ch & 0x7F) * 16 + (line & 15)];
            if (bits & 1) bits |= 0x300;
            bits |= bits << 1;
            previous_dot = false;
        } else {
            const uint8_t src = a.gfx_enabled ? ch :
                (line < 11 ? a.glyph_rom[ch][line] : 0);
            if (src) {
                for (int i = 0; i < 8; ++i)
                    if (src & (0x80 >> i)) bits |= 1u << i;
                if (a.gfx_enabled && (src & 1)) bits |= 0x300;
            }
            const bool last = (bits >> (width - 1)) & 1;
            if (ctl & 1) bits |= (bits << 1) | unsigned(previous_dot);
            previous_dot = (ctl & 1) && last;
        }
        if ((attr & 2) && scan == a.underline_line) bits = 0x3FF;
        if ((ctl & 0x0C) == 0x0C) bits = 0; // monochrome ABLANK
        if (!bits && !cursor && !(attr & 0xE0) && !(ctl & 0x10)) return v;
        v.count = uint8_t(width);
        v.spacing = uint8_t(scale);
        v.dots = uint16_t(bits);
        v.color = !(ctl & 4);
        v.fg = (attr & 0x10) ? gdp_monitor::bright : gdp_monitor::normal;
        v.bg = (ctl & 0x10) ? gdp_monitor::dark : gdp_monitor::black;
        if (attr & 0x20) {
            if (!v.color && !v.bg) {
                v.bg = (attr & 0x10) ? gdp_monitor::normal : gdp_monitor::dark;
                v.fg = gdp_monitor::black;
            } else {
                std::swap(v.fg, v.bg);
            }
        }
        if (attr & 1) {
            const auto blink = a.character_blink_on ? gdp_monitor::bright : gdp_monitor::normal;
            if (v.fg) v.fg = blink;
            if (v.bg) v.bg = blink;
        }
        if (cursor) std::swap(v.fg, v.bg);
        if (v.color) {
            v.rgb_fg = 0xF0 | ((attr & 0x10) >> 2) | ((ctl >> 3) & 3);
            v.rgb_bg = ((attr & 0x80) >> 5) | ((attr & 0x20) >> 4) | ((attr & 0x40) >> 6);
            if (cursor) {
                v.rgb_fg = ctl & 2 ? 0xFF : v.rgb_fg ^ 15;
                v.rgb_bg = ctl & 2 ? 0xFF : v.rgb_bg ^ 15;
            }
        }
        return v;
    }

    gdp_monitor::video character(const scn2674_t &a, uint64_t pins, uint8_t ctl) {
        if (pins & SCN2674_BLANK) {
            carry = false;
            return {};
        }
        const auto col = a.raster_char;
        if ((pins & SCN2674_DOUBLE_WIDTH) && (col & 1)) return {};
        const bool buffered = a.buffer_mode == SCN2674_ROW_BUFFER;
        const uint8_t ch = buffered ? a.row_chars[col] : a.vram[a.memory_addr];
        const uint8_t attr = buffered ? a.row_attrs[col] : a.attr_vram[a.memory_addr];
        return fetch_cell(a, ctl, ch, attr, a.raster_line, a.current_scan, a.current_line_address,
                          a.current_double_mode, pins & SCN2674_CURSOR, carry);
    }

    // One CPU tick covers twelve 48 MHz periods. Retain the time of each
    // edge within the tick so a non-integral CCLK never jitters by a CPU tick.
    uint64_t tick(const ef9367_t &ef, uint64_t ef_pins,
                  scn2674_t &a, uint64_t pins, uint8_t ctl) {
        time += 12;
        const int64_t ck = time - ef.ck_phase * 4;
        // Sheet 12, GDPSYNC selected at SH11. The RC separator
        // rejects line pulses and bridges the gaps in broad sync. Use
        // one time constant for either Schmitt transition. Preserve the
        // original leading-edge times when forwarding pulses to the CRT.
        const bool pulse = ef_pins & EF9367_SYNC;
        const bool sync_start = pulse && !sync;
        if (pulse != sync) {
            if (!pulse && !vsync) monitor.horizontal_sync(sync_edge);
            sync_edge = ck;
            sync = pulse;
        }
        if (sync != vsync && time - sync_edge >= rc_delay) {
            vsync = sync;
            if (vsync) monitor.vertical_sync(sync_edge);
        }

        // IC67/69 shift one previously fetched word onto GVID. Only
        // the EF address generator chooses which RAM row and column.
        if (ef.ck_phase < 3 && !(ef_pins & EF9367_BLANK)) {
            const int line = ef.scan_ctr / EF9367_LINE_CK - ef9367_first_line(&ef);
            const int word = ef.scan_ctr % EF9367_LINE_CK - EF9367_FETCH_CK;
            const int row = ef9367_display_row(&ef, 2 * line + ef.odd_field);
            const uint8_t *p = ef.fb[ef.read_bank & 1] + row * 128 + 2 * word;
            monitor.graphics(ck + word_period, uint16_t(p[0] | (p[1] << 8)));
        }

        // IC1 sets CLKEN low on AHSYNC. GDPSYNC clears the latch,
        // releasing DCLK. The character divider freezes along with DCLK.
        int elapsed = 12;
        if (hold) {
            if (!sync_start) return pins;
            hold = false;
            elapsed = int(time - ck);
        }
        const int spacing = dot_width(ctl);
        const int phase = dot_phase + elapsed;
        dot_phase = phase % spacing;
        a.cclk_dot_phase += phase / spacing;
        if (a.cclk_dot_phase < a.dots_per_character) {
            if (bool(pins & SCN2674_IRQ) != bool(a.irq_status & 0x1F))
                return scn2674_sample_pins(&a, avdc_bus_idle());
            return pins;
        }
        a.cclk_dot_phase -= a.dots_per_character;
        const int64_t edge = time - a.cclk_dot_phase * spacing - dot_phase;
        const auto input = avdc_bus_idle() | (vsync ? 0 : SCN2674_ACLL_LOW);
        const auto output = scn2674_tick_cclk(&a, input);
        // Partner compatibility: CP/M leaves the table running. Rearm its
        // programmed origin once at retrace, so the AVDC owns every fetch
        // and any subsequent software write can still redirect the table.
        if (a.use_row_table && (output & SCN2674_VBLANK) && !(pins & SCN2674_VBLANK))
            a.start2_addr = a.start2_addr_start;
        if ((output & SCN2674_HSYNC) && !(pins & SCN2674_HSYNC)) {
            if (!sync || (sync_start && edge < ck)) {
                hold = !sync_start;
                const int residual = hold ? 0 : int(time - ck);
                dot_phase = residual % spacing;
                a.cclk_dot_phase = residual / spacing;
            }
        }

        // Advance video and blanking through three real CCLK stages.
        auto &slot = pipeline[pipeline_index];
        if (slot.count || slot.warning) monitor.text(edge, slot);
        slot = character(a, output, ctl);
        pipeline_index = (pipeline_index + 1) % cmac_latency;
        return output;
    }

    // Debugger inspection of a stopped, unclocked board (e.g. MCP set_port
    // immediately after reset). There is no completed field to present yet.
    void snapshot(const scn2674_t &a, const ef9367_t &ef, uint8_t ctl) {
        monitor.begin_snapshot();
        if (!(ef.cr1 & 4)) {
            for (int i = 0; i < 512; ++i) {
                const auto *p = ef.fb[ef.read_bank & 1] + ef9367_display_row(&ef, i) * 128;
                for (int x = 0; x < 1024; x += 16, p += 2)
                    monitor.snapshot_word((display::FB_W - 1024) / 2 + x,
                        (display::FB_H - 512) / 2 + i, uint16_t(p[0] | (p[1] << 8)));
            }
        }
        const int width = avdc_dots_per_character(ctl) * dot_width(ctl);
        const int lines = a.scanlines_per_field_row;
        const int left = display::FB_W - (a.chars_per_row * width + 1) / 2;
        const int top = display::FB_H / 2 - a.rows_per_screen * lines;
        preview view{a.start1_addr};
        for (int line = 0; line < a.rows_per_screen * lines; ++line) {
            const auto pos = scn2674_scanline(&a, line);
            view.advance(a, pos, line);
            const auto glyph = scn2674_line_address(&a, pos, view.mode, a.odd_field);
            bool last = false;
            for (int col = 0; col < a.chars_per_row; col += view.mode ? 2 : 1) {
                const auto addr = scn2674_display_address_from(&a, view.addr, col);
                const bool cursor = a.cursor_enabled && a.cursor_blink_on &&
                    addr == a.cursor_addr && pos.scan >= a.cursor_first_line &&
                    pos.scan <= a.cursor_last_line;
                const auto sample = fetch_cell(a, ctl, a.vram[addr], a.attr_vram[addr],
                    line, pos.scan, glyph, view.mode, cursor, last);
                const int y = top + line * 2;
                if (!sample.single_field || !sample.odd)
                    monitor.snapshot_text(left + col * width, y, sample);
                if (!sample.single_field || sample.odd)
                    monitor.snapshot_text(left + col * width, y + 1, sample);
            }
        }
    }
};

partner_gdp::~partner_gdp() = default;

partner_gdp::partner_gdp(const std::string &rtc_nvram_path)
    : partner(rtc_nvram_path), video_(std::make_unique<scanout>())
{
    set_sio_port_lock(sio_port_id::sio1_a, true, "Internal GDP keyboard (fixed)");
    sio_device_config squid;
    squid.kind = sio_device_kind::internal_squid;
    (void)set_sio_device_config(sio_port_id::sio1_b, squid);
    ef9367_init(&ef9367_);
    scn2674_init(&avdc_);
    z80pio_init(&gdp_video_pio_);
    (void)ef9367_load_charset_rom(
        &ef9367_,
        ef9367_builtin_font::rom,
        ef9367_builtin_font::rom_size);
    (void)scn2674_load_charset_rom(
        &avdc_,
        scn2674_builtin_font::rom,
        scn2674_builtin_font::rom_size);
    // GDP output is rendered by the EF9367/SCN2674 hardware. This parser is
    // retained only for debug text extraction; CP/M performs the terminal
    // emulation selected in CMOS.
    terminal_ = make_terminal_emulator(terminal_profile::vt100_ansi);
}

void partner_gdp::reset()
{
    partner::reset();
    raw_serial_.clear();
    ef9367_reset(&ef9367_);
    ef9367_clear_framebuffers(&ef9367_);
    scn2674_reset(&avdc_);
    z80pio_reset(&gdp_video_pio_);
    text_col_ = 0;
    text_row_ = 0;
    expect_abs_x_ = false;
    expect_abs_y_ = false;
    io_cnt_ = {};
    avdc_port_wr_cnt_.fill(0);
    avdc_cmd_cnt_.fill(0);
    avdc_char_wr_cnt_ = 0;
    avdc_char_nonspace_wr_cnt_ = 0;
    avdc_char_hist_.fill(0);
    gdp_scroll_ = 0;
    video_->reset();
    key_fifo_.clear();
    keyboard_.reset();
    avdc_pins_ = scn2674_sample_pins(&avdc_, avdc_bus_idle());
    avdc_clock_ctl_ = 0xFFu;
    avdc_restrict_ = false;
    gdp_pixel_latch_ = true;
    uint64_t pio_idle = Z80PIO_ASTB | Z80PIO_BSTB;
    Z80PIO_SET_PA(pio_idle, 0);
    gdp_video_pio_pins_ = z80pio_tick(&gdp_video_pio_, pio_idle);
    gdp_video_pio_signal_pins_ = pio_idle;
    gdp_video_pio_needs_idle_tick_ = false;
    ef9367_pins_ = ef_bus_idle();
    ef9367_idle_pins_ = ef_bus_idle();
    ef9367_board_pa_ = 0xFFu;
    avdc_irq_edge_ = false;
    if (terminal_)
        terminal_->reset();
}

uint64_t partner_gdp::sio_serial_clock_hz(sio_port_id port) const
{
    /* The GDP keyboard cable on SIO 1 channel A is an asynchronous 300-baud
       line (Partner WFG/2FG/1FG user manual, Appendix A: "Serijski kanal za
       tipkovnico - asinhroni, 300 Baudov"). The
       firmware programs every channel x16 (boot ROM table at 02B6h,
       WR4 = 44h), so the channel needs a 4.8 kHz clock; the other channels
       keep 153.6 kHz (9600 baud). The boot's keyboard beeps -- console text
       decoded by the keyboard as commands -- are paced by this line. */
    if (port == sio_port_id::sio1_a)
        return 4800u;
    return partner::sio_serial_clock_hz(port);
}

void partner_gdp::tick()
{
    partner::tick();

    // The motherboard virtual-device pass already consumes attached channels
    // and discards completed output from every unlocked disconnected channel.
    // Only the fixed GDP keyboard cable is intentionally left for this board.
    uint8_t keyboard_command = 0;
    if (z80sio_line_take_tx(&sio, Z80SIO_CHANNEL_A, &keyboard_command))
        keyboard_.host_write(keyboard_command);

    // Feed queued keyboard input strictly through SIO RX path. Keyboard bytes
    // are hardware-serial input and must be consumed by firmware ISR/driver.
    if (!key_fifo_.empty() &&
        z80sio_rx_enabled(&sio, Z80SIO_CHANNEL_A)) {
        // On Partner GDP the keyboard is a serial device on the first SIO,
        // channel A. Keep the key path on that real channel so the SIO's RX
        // interrupt machinery remains responsible for delivering characters.
        if (z80sio_line_receive(&sio, Z80SIO_CHANNEL_A, key_fifo_.front(),
                                get_tick_count(), 4000000,
                                sio_serial_clock_hz(sio_port_id::sio1_a))) {
            key_fifo_.pop_front();
            request_sio_service();
        }
    }

    const uint8_t pa = Z80PIO_GET_PA(gdp_video_pio_pins_);
    const bool previous_mw = (ef9367_pins_ & EF9367_MW) != 0u;
    if (pa != ef9367_board_pa_) {
        ef9367_idle_pins_ = ef_board_pins_from_pio(pa);
        ef9367_set_board_inputs(&ef9367_, ef9367_idle_pins_);
        ef9367_board_pa_ = pa;
    }
    ef9367_pins_ = ef9367_tick_idle(&ef9367_, ef9367_idle_pins_);
    const bool current_mw = (ef9367_pins_ & EF9367_MW) != 0u;
    if (!previous_mw && current_mw) {
        /* GDP sheet 7: IC22 derives LOAD from the EF9367 memory-request
           cycle, IC1 latches DOUT, and IC15 returns its Q output on CPU D7.
           The board sense is active-low, as confirmed by CGRAF.COM's
           IN (36h), CPL, AND 80h sequence. */
        gdp_pixel_latch_ = !ef9367_read_current_pixel(&ef9367_);
    }

    const uint8_t text_ctl = Z80PIO_GET_PB(gdp_video_pio_pins_);
    const uint8_t clock_ctl = (uint8_t)(text_ctl & 0xE0u);
    if (clock_ctl != avdc_clock_ctl_) {
        scn2674_set_clock(&avdc_, 4000000u, avdc_dot_clock_hz(text_ctl),
                          avdc_dots_per_character(text_ctl));
        avdc_clock_ctl_ = clock_ctl;
    }
    const bool previous_avdc_irq = (avdc_pins_ & SCN2674_IRQ) != 0;
    const bool previous_blank = (avdc_pins_ & SCN2674_BLANK) != 0;
    const bool previous_last_line = (avdc_pins_ & SCN2674_LAST_LINE) != 0;
    avdc_pins_ = video_->tick(ef9367_, ef9367_pins_, avdc_, avdc_pins_, text_ctl);
    const bool current_avdc_irq = (avdc_pins_ & SCN2674_IRQ) != 0;
    const bool current_blank = (avdc_pins_ & SCN2674_BLANK) != 0;
    /* GDP sheet 11/14: IC26 (74S374) samples multiplexed DADD13/LL on
       BLANK's trailing edge.  Its RESTRICT output is returned as port 36h
       bit 4 and stays high for the complete last scan line. */
    if (previous_blank && !current_blank)
        avdc_restrict_ = previous_last_line;
    avdc_irq_edge_ = current_avdc_irq && !previous_avdc_irq;

    const bool gdp_irq_active = (ef9367_pins_ & EF9367_IRQ) == 0;
    const bool avdc_irq_active = (avdc_pins_ & SCN2674_IRQ) != 0;
    uint64_t pio_idle = gdp_pio_signal_pins(gdp_irq_active, avdc_irq_active);
    if (gdp_video_pio_needs_idle_tick_ ||
        pio_idle != gdp_video_pio_signal_pins_) {
        gdp_video_pio_pins_ = z80pio_tick(&gdp_video_pio_, pio_idle);
        gdp_video_pio_signal_pins_ = pio_idle;
        gdp_video_pio_needs_idle_tick_ = false;
    } else {
        /* The daisy-chain pass uses the chip's public pin snapshot for the
           shared CPU bus. Restore the stable board-side pins just as the
           former unconditional idle tick did. */
        gdp_video_pio_.pins = gdp_video_pio_pins_;
    }
}

uint64_t partner_gdp::clock_expansion_daisy_chain(uint64_t bus_pins)
{
    return z80pio_daisychain(&gdp_video_pio_, bus_pins);
}

partner_gdp::graphics_window partner_gdp::get_graphics_window() const
{
    // Use the first word of the captured field, including zero words.
    // During blanking there may be no graphics samples to crop to.
    constexpr int width = 1024;
    const int height = 2 * ef9367_active_lines(&ef9367_);
    const int step = ef9367_.mode_512_lines ? 1 : 2;
    int x = video_->monitor.graphics_x(), y = video_->monitor.graphics_y();
    if (x == display::FB_W) x = (display::FB_W - width) / 2;
    if (y == display::FB_H) y = (display::FB_H - height) / 2;
    return {std::clamp(x, 0, display::FB_W - width),
            std::clamp(y, 0, display::FB_H - height), width, height / step, step};
}

void partner_gdp::debug_write_avdc_ir(uint8_t index, uint8_t value)
{
    if (index > 14) return;
    // An edit may land between two writes in a guest initialization loop.
    const uint8_t saved = avdc_.ir_ptr;
    io_write(0x39, 0x10 | index);
    io_write(0x38, value);
    if (avdc_.ir_ptr != saved) io_write(0x39, 0x10 | saved);
}

void partner_gdp::render_to(display &disp)
{
    const auto ctl = get_gdp_pio_port_b();
    if (!video_->time)
        video_->snapshot(avdc_, ef9367_, ctl);
    video_->monitor.present(disp);
    if (render_trace_enabled()) {
        std::fprintf(stderr, "[render-avdc] field=%u line=%u char=%u ef_ck=%u hold=%d "
                     "hfp=%u hbp=%u vfp=%u vbp=%u\n",
                     avdc_.field_count, avdc_.raster_line, avdc_.raster_char,
                     ef9367_.scan_ctr, video_->hold, avdc_.hfront_porch, avdc_.hback_porch,
                     avdc_.vfront_porch, avdc_.vback_porch);
    }
}

bool partner_gdp::key_input(uint8_t ch)
{
    if (ch == '\n') {
        ch = '\r';
    }

    if (key_fifo_.size() >= KEY_FIFO_CAPACITY) {
        return false;
    }
    key_fifo_.push_back(ch);
    keyboard_.local_keypress();
    return true;
}

bool partner_gdp::keyboard_input_ready() const
{
    return z80sio_rx_enabled(&sio, Z80SIO_CHANNEL_A);
}

size_t partner_gdp::pending_key_count() const
{
    return key_fifo_.size() +
        (z80sio_line_rx_busy(&sio, Z80SIO_CHANNEL_A) ? 1u : 0u) +
        (z80sio_rx_ready(&sio, Z80SIO_CHANNEL_A) ? 1u : 0u);
}

std::string partner_gdp::dump_terminal_text() const
{
    return terminal_ ? terminal_->dump_text() : std::string{};
}

std::string partner_gdp::dump_avdc_text() const
{
    const int rows = std::clamp((int)avdc_.rows_per_screen, 1, 128);
    const int columns = std::clamp((int)avdc_.chars_per_row, 1, 256);
    std::string text;
    scanout::preview view{avdc_.start1_addr};
    for (int line = 0; line < rows * avdc_.scanlines_per_field_row; ++line) {
        const auto pos = scn2674_scanline(&avdc_, line);
        view.advance(avdc_, pos, line);
        if (!pos.row_start) continue;
        std::string output;
        output.reserve((size_t)columns);
        for (int column = 0; column < columns; column += view.mode ? 2 : 1) {
            const uint8_t ch = avdc_.vram[scn2674_display_address_from(&avdc_, view.addr, column)];
            output.push_back(ch >= 0x20u && ch < 0x7Fu ? (char)ch : ' ');
        }
        while (!output.empty() && output.back() == ' ')
            output.pop_back();
        text += output;
        text.push_back('\n');
    }
    while (!text.empty() && text.back() == '\n')
        text.pop_back();
    return text;
}

std::string partner_gdp::dump_raw_serial_text() const
{
    return raw_serial_;
}

void partner_gdp::gdp_newline()
{
    text_col_ = 0;
    text_row_++;
    if (text_row_ >= text_rows_)
        text_row_ = text_rows_ - 1;
    if (terminal_)
    {
        terminal_->put_char('\n');
        terminal_->put_char('\r');
    }
}

void partner_gdp::gdp_put_char(uint8_t ch)
{
    if (ch < 0x20)
    {
        if (ch == '\r' || ch == '\n')
            gdp_newline();
        return;
    }

    if (terminal_)
        terminal_->put_char(ch);
    raw_serial_.push_back((char)ch);
    text_col_++;
    if (text_col_ >= text_cols_)
        gdp_newline();
}

void partner_gdp::gdp_command(uint8_t cmd)
{
    switch (cmd)
    {
    case 0x08:
        if (text_col_ > 0)
            text_col_--;
        if (terminal_)
            terminal_->put_char(cmd);
        break;
    case 0x04: // CLS
    case 0x06: // CLS + XY=0
    case 0x07: // CLEAR
        text_col_ = 0;
        text_row_ = 0;
        if (terminal_)
            terminal_->reset();
        break;
    case 0x05: // X=Y=0; the text capture only tracks the column here
        text_col_ = 0;
        break;
    case 0x0D: // X=0
        text_col_ = 0;
        break;
    case 0x0E: // Y=0
        text_row_ = 0;
        break;
    case 0x03:
        // ROM sends 03 00 05 01 as absolute positioning preamble.
        expect_abs_x_ = true;
        expect_abs_y_ = false;
        break;
    case 0x00:
        if (expect_abs_x_)
        {
            expect_abs_x_ = false;
            expect_abs_y_ = true;
        }
        else if (expect_abs_y_)
        {
            expect_abs_y_ = false;
        }
        break;
    case 0x0A:
    case 0x0B:
        // EF9367 block-draw commands advance the write position.
        text_col_++;
        if (text_col_ >= text_cols_)
            gdp_newline();
        break;
    default:
        break;
    }
}

uint8_t partner_gdp::io_read(uint16_t port)
{
    port &= 0xFF;
    const bool gdp_irq_active = (ef9367_pins_ & EF9367_IRQ) == 0;
    const bool avdc_irq_active = (avdc_pins_ & SCN2674_IRQ) != 0;

    if ((port >= 0x20 && port <= 0x2F))
    {
        io_cnt_.ef_rd++;
        return ef_bus_read(&ef9367_, (uint8_t)port, ef9367_pins_);
    }

    if (port == 0x30) {
        io_cnt_.pio_rd++;
        const uint8_t data = gdp_pio_read(&gdp_video_pio_, 0,
                                          gdp_irq_active, avdc_irq_active,
                                          gdp_video_pio_pins_);
        gdp_video_pio_needs_idle_tick_ = true;
        return data;
    }

    if (port >= 0x31 && port <= 0x33) {
        io_cnt_.pio_rd++;
        const uint8_t data = gdp_pio_read(
            &gdp_video_pio_, (uint8_t)(port - 0x30),
            gdp_irq_active, avdc_irq_active, gdp_video_pio_pins_);
        gdp_video_pio_needs_idle_tick_ = true;
        return data;
    }

    if (port == 0x36) {
        return (uint8_t)((avdc_restrict_ ? 0x10u : 0x00u) |
                         (gdp_pixel_latch_ ? 0x80u : 0x00u));
    }

    if (port >= AVDC_BASE_PORT && port <= AVDC_LAST_PORT)
    {
        if (port == 0x34) return avdc_latch_read(&avdc_, false, avdc_pins_);
        if (port == 0x35) return avdc_latch_read(&avdc_, true, avdc_pins_);
        if (port == 0x36 || port == 0x37) return 0xFF;
        io_cnt_.avdc_rd++;
        return avdc_bus_read(&avdc_, (uint8_t)port, avdc_pins_);
    }

    return partner::io_read(port);
}

void partner_gdp::io_write(uint16_t port, uint8_t data)
{
    port &= 0xFF;
    const bool gdp_irq_active = (ef9367_pins_ & EF9367_IRQ) == 0;
    const bool avdc_irq_active = (avdc_pins_ & SCN2674_IRQ) != 0;

    if (port == EF9367_CMD_PORT)
    {
        io_cnt_.ef_wr++;
        /* Command 05h resets X and Y to 0 (EF9367 datasheet), also on the
           Partner: the boot ROM's intro text is therefore drawn at Y = 0,
           the bottom of the screen, as on the real machine. */
        ef_bus_write(&ef9367_, (uint8_t)port, data, ef9367_pins_);
        if (gdp_trace_enabled()) {
            std::fprintf(stderr,
                "[gdp-ef] pc=%04x cmd=%02x x=%u y=%u dx=%u dy=%u chsz=%02x cr1=%02x cr2=%02x scroll=%02x\n",
                cpu.pc, data, ef9367_.x, ef9367_.y, ef9367_.dx, ef9367_.dy,
                ef9367_.ch_size, ef9367_.cr1, ef9367_.cr2, gdp_scroll_);
        }
        // EF command space is 0x00..0x1F and 0x80..0xFF.
        // Printable glyph path is 0x20..0x7F.
        if ((data < 0x20) || (data >= 0x80))
            gdp_command(data);
        else
            gdp_put_char(data);
        return;
    }

    switch (port)
    {
    case EF9367_CR1_PORT:
        io_cnt_.ef_wr++;
        ef_bus_write(&ef9367_, (uint8_t)port, data, ef9367_pins_);
        if (gdp_trace_enabled()) {
            std::fprintf(stderr, "[gdp-ef] pc=%04x cr1<=%02x\n", cpu.pc, data);
        }
        return;
    case EF9367_CR2_PORT:
        io_cnt_.ef_wr++;
        ef_bus_write(&ef9367_, (uint8_t)port, data, ef9367_pins_);
        if (gdp_trace_enabled()) {
            std::fprintf(stderr, "[gdp-ef] pc=%04x cr2<=%02x\n", cpu.pc, data);
        }
        return;
    case EF9367_CHSZ_PORT:
        io_cnt_.ef_wr++;
        ef_bus_write(&ef9367_, (uint8_t)port, data, ef9367_pins_);
        if (gdp_trace_enabled()) {
            std::fprintf(stderr, "[gdp-ef] pc=%04x chsz<=%02x\n", cpu.pc, data);
        }
        return;
    case EF9367_DX_PORT: io_cnt_.ef_wr++; ef_bus_write(&ef9367_, (uint8_t)port, data, ef9367_pins_); return;
    case EF9367_DY_PORT: io_cnt_.ef_wr++; ef_bus_write(&ef9367_, (uint8_t)port, data, ef9367_pins_); return;
    case EF9367_XH_PORT:
        io_cnt_.ef_wr++; ef_bus_write(&ef9367_, (uint8_t)port, data, ef9367_pins_);
        return;
    case EF9367_XL_PORT:
        io_cnt_.ef_wr++;
        ef_bus_write(&ef9367_, (uint8_t)port, data, ef9367_pins_);
        text_col_ = (int)(ef9367_.x / 8u);
        if (text_col_ < 0) text_col_ = 0;
        if (text_col_ >= text_cols_) text_col_ = text_cols_ - 1;
        return;
    case EF9367_YH_PORT:
        io_cnt_.ef_wr++; ef_bus_write(&ef9367_, (uint8_t)port, data, ef9367_pins_);
        return;
    case EF9367_YL_PORT:
        io_cnt_.ef_wr++;
        ef_bus_write(&ef9367_, (uint8_t)port, data, ef9367_pins_);
        if (gdp_trace_enabled()) {
            std::fprintf(stderr, "[gdp-ef] pc=%04x y<=%u\n", cpu.pc, ef9367_.y);
        }
        text_row_ = (int)(ef9367_.y / 12u);
        if (text_row_ < 0) text_row_ = 0;
        if (text_row_ >= text_rows_) text_row_ = text_rows_ - 1;
        return;
    default:
        break;
    }

    if (port >= 0x30 && port <= 0x33)
    {
        io_cnt_.pio_wr++;
        gdp_pio_write(&gdp_video_pio_, (uint8_t)(port - 0x30), data,
                      gdp_irq_active, avdc_irq_active,
                      gdp_video_pio_pins_);
        gdp_video_pio_needs_idle_tick_ = true;
        const uint64_t board_pins =
            ef_board_pins_from_pio(Z80PIO_GET_PA(gdp_video_pio_pins_));
        ef9367_set_board_inputs(&ef9367_, board_pins);
        ef9367_pins_ = (ef9367_pins_ & ~EF_BOARD_INPUTS) |
                       (board_pins & EF_BOARD_INPUTS);
        return;
    }

    // GDP board external scroll latch (not EF9367 internal register).
    if (port == 0x36)
    {
        gdp_scroll_ = data;
        ef_scroll_latch_write(&ef9367_, data, ef9367_pins_);
        return;
    }

    if (port >= AVDC_BASE_PORT && port <= AVDC_LAST_PORT)
    {
        io_cnt_.avdc_wr++;
        const uint8_t pidx = (uint8_t)(port & 0x0F);
        avdc_port_wr_cnt_[pidx]++;
        if (port == 0x39) {
            avdc_cmd_cnt_[data]++;
        }
        if (port == 0x34) {
            avdc_char_wr_cnt_++;
            avdc_char_hist_[data]++;
            if (data > 0x20) {
                avdc_char_nonspace_wr_cnt_++;
            }
            if (avdc_trace_enabled()) {
                std::fprintf(stderr,
                    "[avdc] pc=%04x port=%02x char=%02x cur=%04x lat=%04x dirty=%d ptr=%04x s1=%04x s2=%04x\n",
                    cpu.pc, port, data, avdc_.cursor_addr, avdc_.addr_latch, avdc_.addr_latch_dirty ? 1 : 0,
                    avdc_.display_ptr_addr, avdc_.start1_addr, avdc_.start2_addr);
            }
            avdc_latch_write(&avdc_, false, data, avdc_pins_);
            return;
        }
        if (port == 0x35) {
            if (avdc_trace_enabled()) {
                std::fprintf(stderr,
                    "[avdc] pc=%04x port=%02x attr=%02x cur=%04x lat=%04x dirty=%d ptr=%04x s1=%04x s2=%04x\n",
                    cpu.pc, port, data, avdc_.cursor_addr, avdc_.addr_latch, avdc_.addr_latch_dirty ? 1 : 0,
                    avdc_.display_ptr_addr, avdc_.start1_addr, avdc_.start2_addr);
            }
            avdc_latch_write(&avdc_, true, data, avdc_pins_);
            return;
        }
        if (port == 0x36 || port == 0x37) {
            return;
        }
        if (avdc_trace_enabled()) {
            std::fprintf(stderr,
                "[avdc] pc=%04x port=%02x data=%02x cur=%04x lat=%04x dirty=%d ptr=%04x s1=%04x s2=%04x\n",
                cpu.pc, port, data, avdc_.cursor_addr, avdc_.addr_latch, avdc_.addr_latch_dirty ? 1 : 0,
                avdc_.display_ptr_addr, avdc_.start1_addr, avdc_.start2_addr);
        }
        if (port == 0x39 && data == 0) video_->reset_text();
        avdc_bus_write(&avdc_, (uint8_t)port, data, avdc_pins_);
        return;
    }

    partner::io_write(port, data);
}
