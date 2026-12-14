#include "panel_scn2674.hpp"
#include "../partner.hpp"
#include "../partner_gdp.hpp"
#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace {

void draw_editor(partner_gdp &gdp, panels::avdc_editor &editor, bool paused)
{
    const auto &a = gdp.get_avdc();
    const uint8_t pio = gdp.get_gdp_pio_port_b();
    if (ImGui::Button("Capture settings") || !editor.captured) {
        std::copy_n(a.ir, editor.saved.size(), editor.saved.begin());
        editor.clock_bits = pio & 0xE0;
        editor.captured = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Restore")) {
        for (uint8_t i = 0; i < editor.saved.size(); ++i)
            if (a.ir[i] != editor.saved[i]) gdp.debug_write_avdc_ir(i, editor.saved[i]);
        if ((pio & 0xE0) != editor.clock_bits)
            gdp.write_debug_io(0x32, (pio & 0x1F) | editor.clock_bits);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("Hex + Enter to write");
    if (paused) ImGui::TextDisabled("Paused. Resume to scan the edited picture.");

    static constexpr const char *names[] = {
        "Line count, sync and buffer mode", "Interlace and equalizing constant",
        "Row table, horizontal sync and back porch", "Vertical front and back porches",
        "Blink and rows per screen", "Characters per row", "Cursor first and last lines",
        "Vertical sync, cursor blink and underline", "Display buffer start, low byte",
        "Display buffer limits", "Display pointer, low byte", "Scroll reset and display pointer",
        "Scroll start and split 1", "Scroll end and split 2", "Double modes and scroll offset"
    };
    const float unit = ImGui::GetFontSize();
    for (uint8_t i = 0; i < 15; ++i) {
        if (i % 3) ImGui::SameLine((i % 3) * 11.5f * unit);
        ImGui::PushID(int(i));
        ImGui::AlignTextToFramePadding();
        ImGui::Text("IR%02u", unsigned(i));
        ImGui::SetItemTooltip("%s", names[i]);
        ImGui::SameLine();
        char hex[3];
        std::snprintf(hex, sizeof(hex), "%02X", unsigned(a.ir[i]));
        ImGui::SetNextItemWidth(3.1f * unit);
        if (ImGui::InputText("##byte", hex, sizeof(hex),
                             ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_CharsUppercase |
                             ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_EnterReturnsTrue)
            && hex[0])
            gdp.debug_write_avdc_ir(i, uint8_t(std::strtoul(hex, nullptr, 16)));
        ImGui::SetItemTooltip("%s\nCaptured %02X", names[i], unsigned(editor.saved[i]));
        ImGui::SameLine();
        if (ImGui::SmallButton("-")) gdp.debug_write_avdc_ir(i, uint8_t(a.ir[i] - 1));
        ImGui::SameLine();
        if (ImGui::SmallButton("+")) gdp.debug_write_avdc_ir(i, uint8_t(a.ir[i] + 1));
        ImGui::PopID();
    }

    int clock = pio >> 7, divider = (pio >> 5) & 3;
    const char *clocks[] = {"16 MHz", "24 MHz"};
    const char *widths[] = {"10 dots", "7 dots", "8 dots", "9 dots"};
    ImGui::SetNextItemWidth(7 * unit);
    const bool clock_changed = ImGui::Combo("DCLK", &clock, clocks, 2);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(7 * unit);
    const bool divider_changed = ImGui::Combo("Cell", &divider, widths, 4);
    ImGui::SameLine();
    ImGui::Text("PIO B %02X", unsigned(pio));
    if (clock_changed || divider_changed)
        gdp.write_debug_io(0x32, (pio & 0x1F) | (clock << 7) | (divider << 5));
}

void draw_timing(const scn2674_t &a)
{
    const int h = 2 * (a.equalizing_constant + 2 * a.hsync_width);
    const int active = a.rows_per_screen * a.scanlines_per_field_row;
    const int v = active + a.vfront_porch + a.vsync_width + a.vback_porch;
    const double cclk = double(a.dot_clock_hz) / std::max(1, int(a.dots_per_character));
    const double lines = v + (a.interlace_enabled ? 0.5 : 0.0);
    ImGui::Text("Active   %u x %u cells    %d dots x %d lines per field",
                a.chars_per_row, a.rows_per_screen, a.chars_per_row * a.dots_per_character, active);
    ImGui::Text("Free running   %d CCLK x %.1f lines    %.3f kHz    %.2f Hz",
                h, lines, cclk / h / 1000, cclk / h / lines);
    if (a.hfront_porch < (a.use_row_table ? 4 : 3) || !a.hback_porch)
        ImGui::TextColored({1, 0.72f, 0.25f, 1}, "Horizontal porch below the specified minimum");
}

} // namespace

void panels::render_scn2674(partner &emu, avdc_editor &editor, bool paused, bool *p_open)
{
    if (!ImGui::Begin("SCN2674 AVDC", p_open,
                      ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::End();
        return;
    }

    auto *gdp = dynamic_cast<partner_gdp*>(&emu);
    if (!gdp)
    {
        ImGui::TextUnformatted("Available for GDP machine only.");
        ImGui::End();
        return;
    }

    const scn2674_t &avdc = gdp->get_avdc();

    draw_editor(*gdp, editor, paused);
    ImGui::SeparatorText("Programmed timing");
    draw_timing(avdc);
    ImGui::Text("Mode: display=%s gfx=%s cursor=%s rowtbl=%s",
                avdc.display_enabled ? "ON" : "OFF",
                avdc.gfx_enabled ? "ON" : "OFF",
                avdc.cursor_enabled ? "ON" : "OFF",
                avdc.use_row_table ? "ON" : "OFF");

    static constexpr const char *buffers[] = {"independent", "transparent", "shared", "row"};
    ImGui::Text("Buffer %s    DMA %s    bus phase %u", buffers[avdc.buffer_mode],
                avdc.row_transfer ? "active" : "idle", avdc.bus_phase);
    ImGui::Text("Row %u    scan %u    LA %u    double %u    field %s",
                avdc.current_row, avdc.current_scan, avdc.current_line_address,
                avdc.current_double_mode, avdc.odd_field ? "odd" : "even");
    ImGui::Text("Config: rows=%u cols=%u scanlines/char=%u scroll_lines=%u",
                (unsigned)avdc.rows_per_screen,
                (unsigned)avdc.chars_per_row,
                (unsigned)avdc.scanlines_per_char_row,
                (unsigned)avdc.scroll_lines);
    ImGui::Text("Clock: DCLK=%u Hz divider=%u CCLK=%.3f MHz phase=%u",
                (unsigned)avdc.dot_clock_hz,
                (unsigned)avdc.dots_per_character,
                avdc.dots_per_character
                    ? (double)avdc.dot_clock_hz /
                      (double)avdc.dots_per_character / 1000000.0
                    : 0.0,
                (unsigned)avdc.cclk_dot_phase);
    ImGui::Text("Raster: H=%u V=%u field=%u %s%s",
                (unsigned)avdc.raster_char,
                (unsigned)avdc.raster_line,
                (unsigned)avdc.field_count,
                avdc.interlace_enabled ? "interlaced " : "non-interlaced",
                avdc.interlace_enabled
                    ? (avdc.interlace_sync_and_video
                        ? "sync+video" : "sync-only")
                    : "");

    ImGui::Text("Horizontal (CCLK)   front %u   sync %u   back %u",
                avdc.hfront_porch, avdc.hsync_width, avdc.hback_porch);
    ImGui::Text("Vertical (lines)    front %u   sync %u   back %u",
                avdc.vfront_porch, avdc.vsync_width, avdc.vback_porch);
    ImGui::Text("Pointers: start1=%04X start2=%04X start2_start=%04X",
                avdc.start1_addr & 0x3FFFu,
                avdc.start2_addr & 0x3FFFu,
                avdc.start2_addr_start & 0x3FFFu);
    ImGui::Text("Sequencer: RSR=%04X MAC=%04X next=%04X reload=%d",
                avdc.row_start_addr & 0x3FFFu,
                avdc.memory_addr & 0x3FFFu,
                avdc.next_row_addr & 0x3FFFu,
                avdc.start1_reload_pending ? 1 : 0);
    ImGui::Text("Cursor/Display: cursor=%04X display_ptr=%04X addr_latch=%04X",
                avdc.cursor_addr & 0x3FFFu,
                avdc.display_ptr_addr & 0x3FFFu,
                avdc.addr_latch & 0x3FFFu);

    ImGui::Text("Status: ST=%02X IRQ=%02X CMD=%02X IR_PTR=%u busy=%u",
                avdc.status, avdc.irq_status, avdc.cmd,
                (unsigned)avdc.ir_ptr, (unsigned)avdc.busy_ticks);
    ImGui::Text("Split: useS2=[%d,%d] split=[%u,%u] start=%d end=%d",
                avdc.split_use_screen2[0] ? 1 : 0,
                avdc.split_use_screen2[1] ? 1 : 0,
                (unsigned)avdc.split_register[0],
                (unsigned)avdc.split_register[1],
                avdc.scroll_start ? 1 : 0,
                avdc.scroll_end ? 1 : 0);
    ImGui::Text("Buffers: first=%04X last=%04X glyph_rom=%s",
                avdc.display_buffer_first_addr & 0x0FFFu,
                avdc.display_buffer_last_addr & 0x3FFFu,
                avdc.glyph_rom_loaded ? "loaded" : "none");

    if (!ImGui::CollapsingHeader("Row table preview")) {
        ImGui::End();
        return;
    }

    const int rows = (int)avdc.rows_per_screen;
    const int cols = (int)avdc.chars_per_row;
    const uint16_t rowtbl = avdc.start2_addr_start & 0x3FFFu;
    ImGui::Text("Row table @ %04X  cols=%d  rows=%d", rowtbl, cols, rows);
    const int first_show = std::max(0, rows - 4);
    for (int r = first_show; r < rows; r++)
    {
        // Read row table entry (little-endian).
        const uint16_t p = (uint16_t)((rowtbl + r * 2) & 0x3FFFu);
        const uint16_t entry = (uint16_t)(avdc.vram[p] | ((uint16_t)avdc.vram[(p+1)&0x3FFFu] << 8));
        const uint16_t addr = entry & 0x3FFFu;
        // Read first 40 chars of this row from VRAM.
        char buf[41]{};
        for (int c = 0; c < 40 && c < cols; c++)
        {
            const uint8_t ch = avdc.vram[(addr + c) & 0x3FFFu];
            buf[c] = (ch >= 0x20 && ch < 0x7F) ? (char)ch : '.';
        }
        buf[40] = '\0';
        ImGui::Text("row%02d tbl=%04X addr=%04X \"%s\"", r, p, addr, buf);
    }

    ImGui::End();
}
