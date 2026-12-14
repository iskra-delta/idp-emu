#include "partner_gdp.hpp"
#include "gui/display.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <memory>

class partner_gdp_test_shim : public partner_gdp
{
public:
    using partner_gdp::partner_gdp;

    uint8_t read_port(uint16_t port)
    {
        return io_read(port);
    }

    void write_port(uint16_t port, uint8_t value)
    {
        io_write(port, value);
    }

    scn2674_t &mutable_avdc()
    {
        return const_cast<scn2674_t &>(get_avdc());
    }

    ef9367_t &mutable_ef9367()
    {
        return const_cast<ef9367_t &>(get_ef9367());
    }
};

static size_t frame_pixels(const display &frame)
{
    size_t pixels = 0;
    const uint8_t *data = frame.data();
    for (size_t i = 0; i < (size_t)display::FB_W * display::FB_H; ++i) {
        if (data[i] != 0u)
            pixels++;
    }
    return pixels;
}

static bool test_sparse_ef_render_signature()
{
    partner_gdp_test_shim emu;
    emu.reset();
    ef9367_t &ef = emu.mutable_ef9367();
    ef.cr1 = 0u;
    ef.read_bank = 0u;
    ef.mode_512_lines = true;
    ef.scroll_offset = 13;
    std::memset(ef.fb[0], 0, sizeof(ef.fb[0]));
    for (size_t index = 0; index < sizeof(ef.fb[0]); index += 97u)
        ef.fb[0][index] = (uint8_t)(0x81u ^ (uint8_t)(index * 37u));

    display frame;
    emu.render_to(frame);
    uint64_t signature = 1469598103934665603ULL;
    for (size_t index = 0;
         index < (size_t)display::FB_W * (size_t)display::FB_H; ++index) {
        const uint8_t level = frame.data()[index];
        // GDP pixels have the level of regular text (IDP-115).
        if (level != 0u && level != 168u) {
            std::printf("test_partner_gdp_memacc: FAIL EF pixel level=%d\n", level);
            return false;
        }
        // The signature covers the positions of the lit pixels; it dates from
        // when their level was 144.
        signature ^= level != 0u ? 144u : 0u;
        signature *= 1099511628211ULL;
    }
    // The 1080-pixel raster (IDP-37) places the 1024-pixel EF plane at x = 28
    // instead of 16; the EF pixels themselves are unchanged.
    constexpr uint64_t expected = 2306719655159572339ULL;
    if (signature != expected) {
        std::printf("test_partner_gdp_memacc: FAIL sparse EF render signature=%llu\n",
                    (unsigned long long)signature);
        return false;
    }
    return true;
}

// IDP-104: on a real Partner the 512-line EF9367 plane sits in the middle of
// the AVDC text area. TEST.COM on the games disk frames it with a border of E
// characters on all 26 rows of 11 scan lines and leaves equal gaps above and
// below the graphics. Both are centered vertically in the raster.
static bool test_text_and_graphics_centered()
{
    partner_gdp_test_shim emu;
    emu.reset();
    emu.write_port(0x33, 0x07);
    emu.write_port(0x33, 0x0F);
    emu.write_port(0x32, 0x65);   // the BIOS's 80-column mode

    scn2674_t &avdc = emu.mutable_avdc();
    avdc.rows_per_screen = 26u;
    avdc.chars_per_row = 80u;
    avdc.scanlines_per_char_row = 11u;
    avdc.scanlines_per_field_row = 11u;
    avdc.start1_addr = 0u;
    avdc.display_buffer_first_addr = 0u;
    avdc.display_buffer_last_addr = 0x3FFFu;
    avdc.use_row_table = false;
    avdc.gfx_enabled = false;
    avdc.interlace_enabled = false;
    avdc.cursor_enabled = false;
    // Every scan line of character 21h lit, in the first column of every row.
    for (int line = 0; line < 11; ++line)
        avdc.glyph_rom[0x21u][line] = 0xFFu;
    for (int i = 0; i < 26 * 80; ++i) {
        avdc.vram[i] = (i % 80) == 0 ? 0x21u : 0x20u;
        avdc.attr_vram[i] = 0u;
    }

    ef9367_t &ef = emu.mutable_ef9367();
    ef.cr1 = 0u;
    ef.read_bank = 0u;
    ef.mode_512_lines = true;
    ef.scroll_offset = 0;
    std::memset(ef.fb[0], 0xFF, sizeof(ef.fb[0]));

    auto frame = std::make_unique<display>();
    emu.render_to(*frame);
    const auto extent = [&](int x, int &first, int &last) {
        first = -1;
        last = -1;
        for (int y = 0; y < display::FB_H; ++y) {
            if (frame->data()[(size_t)y * display::FB_W + x] != 0u) {
                if (first < 0)
                    first = y;
                last = y;
            }
        }
    };
    int text_first = 0;
    int text_last = 0;
    int gfx_first = 0;
    int gfx_last = 0;
    extent(4, text_first, text_last);                    // text only
    extent(display::FB_W / 2, gfx_first, gfx_last);     // graphics only
    // 26 rows of 11 lines, doubled: 572 lines in the 624-line raster.
    const bool text_ok = text_first >= 26 && text_last <= 26 + 572 - 1 &&
        (text_first - 0) == (display::FB_H - 1 - text_last);
    const bool gfx_ok = gfx_first == 56 && gfx_last == 56 + 512 - 1;
    const int gap_above = gfx_first - text_first;
    const int gap_below = text_last - gfx_last;
    if (!text_ok || !gfx_ok || gap_above != gap_below) {
        std::printf("test_partner_gdp_memacc: FAIL text spans lines %d-%d, "
                    "graphics %d-%d; gap above %d, below %d\n",
                    text_first, text_last, gfx_first, gfx_last, gap_above,
                    gap_below);
        return false;
    }
    return true;
}

// One character cell in the BIOS's 80-column monochrome mode, with its left
// half of dots lit, over a graphics plane that is empty or completely lit.
struct attribute_cell {
    int text = -1;         // level of a lit dot
    int background = -1;   // level of an unlit dot
    bool warning = false;  // the screen background is dark red
    int graphics = -1;     // level of the screen away from the text
    int brightest = -1;    // highest level in the picture
};

static attribute_cell render_attribute_cell(uint8_t attribute, bool graphics,
                                            uint8_t pio_b = 0x64,
                                            bool cursor = false)
{
    // The emulator embeds its RAM: keep it off Windows' 1 MiB stack.
    const auto machine = std::make_unique<partner_gdp_test_shim>();
    partner_gdp_test_shim &emu = *machine;
    emu.reset();
    emu.write_port(0x33, 0x07);
    emu.write_port(0x33, 0x0F);
    emu.write_port(0x32, pio_b);

    scn2674_t &avdc = emu.mutable_avdc();
    avdc.rows_per_screen = 26u;
    avdc.chars_per_row = 80u;
    avdc.scanlines_per_char_row = 11u;
    avdc.scanlines_per_field_row = 11u;
    avdc.start1_addr = 0u;
    avdc.display_buffer_first_addr = 0u;
    avdc.display_buffer_last_addr = 0x3FFFu;
    avdc.use_row_table = false;
    avdc.gfx_enabled = false;
    avdc.interlace_enabled = false;
    avdc.cursor_enabled = false;
    std::memset(avdc.vram, 0x20, sizeof(avdc.vram));
    std::memset(avdc.attr_vram, 0, sizeof(avdc.attr_vram));
    for (int line = 0; line < 11; ++line) {
        avdc.glyph_rom[0x21u][line] = 0xF0u;
        avdc.glyph_rom[0x22u][line] = 0xFFu;
    }
    // Row 13, column 40: the middle of the screen, inside the graphics plane.
    avdc.vram[13 * 80 + 40] = 0x21u;
    avdc.attr_vram[13 * 80 + 40] = attribute;
    // Light text on both sides shares edge pixels with the cell.
    avdc.vram[13 * 80 + 39] = 0x22u;
    avdc.attr_vram[13 * 80 + 39] = 0x10u;
    avdc.vram[13 * 80 + 41] = 0x22u;
    avdc.attr_vram[13 * 80 + 41] = 0x10u;
    avdc.cursor_enabled = cursor;
    avdc.cursor_blink_on = true;
    avdc.cursor_first_line = 0u;
    avdc.cursor_last_line = 10u;
    avdc.cursor_addr = 13 * 80 + 40;

    ef9367_t &ef = emu.mutable_ef9367();
    ef.cr1 = 0u;
    ef.read_bank = 0u;
    ef.mode_512_lines = true;
    ef.scroll_offset = 0;
    std::memset(ef.fb[0], graphics ? 0xFF : 0x00, sizeof(ef.fb[0]));

    auto frame = std::make_unique<display>();
    emu.render_to(*frame);
    // A cell is 13.5 pixels wide and 22 lines high; the text starts at line
    // 26. Take a pixel well inside the lit and the unlit half.
    const size_t line = (size_t)(26 + 13 * 22 + 11) * display::FB_W;
    return {frame->data()[line + 540 + 3], frame->data()[line + 540 + 9],
            frame->background_warning(), frame->data()[line + 200],
            *std::max_element(frame->data(),
                              frame->data() + display::FB_W * display::FB_H)};
}

// IDP-110: the four usable upper attribute nibbles in monochrome mode.
// IDP-115: a lit GDP pixel under a character adds level 2 of the four levels
// (black 0, dark 1, regular 2, light 3) with a logical OR.
static bool test_text_attribute_colors()
{
    constexpr int DARK = 88;
    constexpr int REGULAR = 168;
    constexpr int LIGHT = 232;
    struct expectation {
        uint8_t attribute;
        int text;
        int background;
        int text_over_graphics;
        int background_over_graphics;
    };
    for (const expectation want : {
             expectation{0x00, REGULAR, 0, REGULAR, REGULAR},
             expectation{0x10, LIGHT, 0, LIGHT, REGULAR},
             expectation{0x20, 0, DARK, REGULAR, LIGHT},
             expectation{0x30, 0, REGULAR, REGULAR, REGULAR}}) {
        const attribute_cell cell = render_attribute_cell(want.attribute, false);
        if (cell.text != want.text || cell.background != want.background) {
            std::printf("test_partner_gdp_memacc: FAIL attribute %02Xh: text "
                        "%d on %d, expected %d on %d\n", want.attribute,
                        cell.text, cell.background, want.text, want.background);
            return false;
        }
        // The cursor has no color of its own: it swaps these two.
        const attribute_cell cursor =
            render_attribute_cell(want.attribute, false, 0x64, true);
        if (cursor.text != want.background || cursor.background != want.text) {
            std::printf("test_partner_gdp_memacc: FAIL cursor on attribute "
                        "%02Xh: text %d on %d, expected %d on %d\n",
                        want.attribute, cursor.text, cursor.background,
                        want.background, want.text);
            return false;
        }
        const attribute_cell over = render_attribute_cell(want.attribute, true);
        const attribute_cell cursor_over =
            render_attribute_cell(want.attribute, true, 0x64, true);
        if (over.text != want.text_over_graphics ||
            over.background != want.background_over_graphics ||
            cursor_over.text != want.background_over_graphics ||
            cursor_over.background != want.text_over_graphics) {
            std::printf("test_partner_gdp_memacc: FAIL attribute %02Xh over "
                        "graphics: text %d on %d, with the cursor %d on %d\n",
                        want.attribute, over.text, over.background,
                        cursor_over.text, cursor_over.background);
            return false;
        }
        // No other level appears anywhere, such as the sum of the two.
        if (cell.brightest > LIGHT || over.brightest > LIGHT) {
            std::printf("test_partner_gdp_memacc: FAIL attribute %02Xh: level %d "
                        "is brighter than light green\n", want.attribute,
                        std::max(cell.brightest, over.brightest));
            return false;
        }
        if (over.graphics != REGULAR) {
            std::printf("test_partner_gdp_memacc: FAIL graphics have level %d, "
                        "not that of regular text\n", over.graphics);
            return false;
        }
    }
    return true;
}

static void configure_test_text_raster(partner_gdp_test_shim &emu)
{
    // PIO B: mode 0 outputs, monochrome, 8 dots/character at 16 MHz.
    emu.write_port(0x33, 0x07);
    emu.write_port(0x33, 0x0F);
    emu.write_port(0x32, 0x44);

    scn2674_t &avdc = emu.mutable_avdc();
    avdc.rows_per_screen = 1u;
    avdc.chars_per_row = 2u;
    avdc.scanlines_per_char_row = 1u;
    avdc.scanlines_per_field_row = 1u;
    avdc.start1_addr = 0u;
    avdc.display_buffer_first_addr = 0u;
    avdc.display_buffer_last_addr = 0x3FFFu;
    avdc.use_row_table = false;
    avdc.gfx_enabled = false;
    avdc.interlace_enabled = false;
    avdc.cursor_enabled = false;
}

// The test raster (configure_test_text_raster) is one row of one scan line,
// doubled; the text area is centered vertically, so its first line is here.
static const uint8_t *test_text_line(const display &frame)
{
    return frame.data() + (size_t)((display::FB_H - 2) / 2) * display::FB_W;
}

// IDP-110: in monochrome mode a displayed attribute with an upper nibble of 4
// to F turns the black background of the whole screen dark red.
static bool test_invalid_text_attributes_warn()
{
    for (int attribute = 0; attribute <= 0xFF; ++attribute) {
        const attribute_cell cell =
            render_attribute_cell((uint8_t)attribute, false);
        if (cell.warning != (attribute >= 0x40)) {
            std::printf("test_partner_gdp_memacc: FAIL attribute %02Xh: red "
                        "background %s\n", attribute, cell.warning ? "on" : "off");
            return false;
        }
        // The two top bits do not change the character itself.
        const attribute_cell valid =
            render_attribute_cell((uint8_t)(attribute & 0x3F), false);
        if (cell.text != valid.text || cell.background != valid.background) {
            std::printf("test_partner_gdp_memacc: FAIL attribute %02Xh is not "
                        "drawn as %02Xh\n", attribute, attribute & 0x3F);
            return false;
        }
        // Port 32h bit 2 off: color mode, where these bits are colors.
        if (render_attribute_cell((uint8_t)attribute, false, 0x60).warning) {
            std::printf("test_partner_gdp_memacc: FAIL attribute %02Xh: red "
                        "background in color mode\n", attribute);
            return false;
        }
    }

    const auto machine = std::make_unique<partner_gdp_test_shim>();
    partner_gdp_test_shim &emu = *machine;
    emu.reset();
    configure_test_text_raster(emu);
    scn2674_t &avdc = emu.mutable_avdc();
    avdc.chars_per_row = 80u;
    std::memset(avdc.vram, 0x20, sizeof(avdc.vram));
    std::memset(avdc.attr_vram, 0, sizeof(avdc.attr_vram));
    const auto picture = std::make_unique<display>();
    display &frame = *picture;
    const auto warns = [&]() {
        emu.render_to(frame);
        return frame.background_warning();
    };
    // Only the first 80 characters are displayed.
    avdc.attr_vram[80] = 0x40u;
    avdc.attr_vram[0x2000] = 0xF0u;
    if (warns()) {
        std::puts("test_partner_gdp_memacc: FAIL an attribute that is not "
                  "displayed turned the background red");
        return false;
    }
    avdc.attr_vram[79] = 0x40u;   // a space
    if (!warns()) {
        std::puts("test_partner_gdp_memacc: FAIL a space with an invalid "
                  "attribute did not turn the background red");
        return false;
    }
    // A screen of spaces still shows their background.
    avdc.attr_vram[79] = 0x30u;
    if (warns() || frame_pixels(frame) == 0u) {
        std::puts("test_partner_gdp_memacc: FAIL the green background of a "
                  "space is missing");
        return false;
    }
    avdc.attr_vram[79] = 0x00u;
    if (warns()) {
        std::puts("test_partner_gdp_memacc: FAIL the background stayed red "
                  "after the attribute was corrected");
        return false;
    }
    return true;
}

static size_t render_test_frame(partner_gdp_test_shim &emu)
{
    auto frame = std::make_unique<display>();
    emu.render_to(*frame);
    return frame_pixels(*frame);
}

static bool test_user_defined_characters_and_dot_stretch()
{
    partner_gdp_test_shim emu;
    emu.reset();
    configure_test_text_raster(emu);
    scn2674_t &avdc = emu.mutable_avdc();

    // Attribute bit 2 selects the Partner's 2 KiB character RAM.  Each of
    // the 128 UDGs occupies sixteen bytes at 0x2000 + char*16 + line.
    avdc.vram[0] = 0x21u;
    avdc.vram[1] = 0x22u;
    avdc.attr_vram[0] = 0x04u;
    avdc.attr_vram[1] = 0x04u;
    avdc.vram[0x2000u + 0x21u * 16u] = 0x02u;
    avdc.vram[0x2000u + 0x22u * 16u] = 0x02u;
    const size_t udg_pixels = render_test_frame(emu);
    if (udg_pixels == 0u) {
        std::puts("test_partner_gdp_memacc: FAIL UDG character RAM was not rendered");
        return false;
    }

    // UDGs are always stretched once.  Port 32h bit 0 (dot stretch, user
    // manual Appendix D) must not stretch them a second time.
    emu.write_port(0x32, 0x45);
    if (render_test_frame(emu) != udg_pixels) {
        std::puts("test_partner_gdp_memacc: FAIL a UDG was stretched twice");
        return false;
    }
    return true;
}

static bool test_port_32h_dot_stretch()
{
    partner_gdp_test_shim emu;
    emu.reset();
    configure_test_text_raster(emu);
    scn2674_t &avdc = emu.mutable_avdc();

    // ROM characters: port 32h bit 0 widens every lit dot by one dot.  The
    // test raster shows glyph row 0, so give it isolated dots.
    avdc.glyph_rom[0x21u][0] = 0x24u;
    avdc.vram[0] = 0x21u;
    avdc.vram[1] = 0x21u;
    avdc.attr_vram[0] = 0x00u;
    avdc.attr_vram[1] = 0x00u;
    emu.write_port(0x32, 0x44);
    const size_t normal_pixels = render_test_frame(emu);
    emu.write_port(0x32, 0x45);
    const size_t stretched_pixels = render_test_frame(emu);
    if (normal_pixels == 0u || stretched_pixels <= normal_pixels) {
        std::puts("test_partner_gdp_memacc: FAIL port 32h bit 0 did not stretch ROM text");
        return false;
    }

    // Attribute bit 3 is "protect" and does not change the display, with
    // the stretch off or on.
    avdc.attr_vram[0] = 0x08u;
    avdc.attr_vram[1] = 0x08u;
    emu.write_port(0x32, 0x44);
    if (render_test_frame(emu) != normal_pixels) {
        std::puts("test_partner_gdp_memacc: FAIL attribute bit 3 changed unstretched text");
        return false;
    }
    emu.write_port(0x32, 0x45);
    if (render_test_frame(emu) != stretched_pixels) {
        std::puts("test_partner_gdp_memacc: FAIL attribute bit 3 changed stretched text");
        return false;
    }

    // The CMAC shift register does not restart at each character: a dot lit
    // in the last column carries into the first dot of the next (blank)
    // cell.  With eight dots per character ROM bit 0 is the last column.
    avdc.vram[0] = 0x21u;
    avdc.vram[1] = 0x20u;
    avdc.attr_vram[0] = 0x00u;
    avdc.attr_vram[1] = 0x00u;
    avdc.glyph_rom[0x21u][0] = 0x01u;
    emu.write_port(0x32, 0x44); // 8 dots/character, stretch off
    const size_t no_carry_pixels = render_test_frame(emu);
    emu.write_port(0x32, 0x45); // 8 dots/character, stretch on
    const size_t carry_pixels = render_test_frame(emu);
    if (carry_pixels <= no_carry_pixels) {
        std::puts("test_partner_gdp_memacc: FAIL dot stretch stopped at a character boundary");
        return false;
    }
    return true;
}

/* 80 columns x 9 dots at 16 MHz span exactly the 1080-pixel raster, so the
   first and last columns are drawn completely; 132 x 8 dots at 24 MHz span
   1056 pixels and are centered (x = 12 to 1067).  A ROM glyph lights eight
   dots and leaves the ninth column blank, so in 80 columns the last lit
   pixel is x = 1078 (the eighth dot ends at 1078.5). */
static bool test_text_columns_fit_the_raster()
{
    struct mode {
        uint8_t pio_b;
        int columns;
        int first_x;
        int last_x;
    };
    static const mode modes[] = {
        {0x64u, 80, 0, display::FB_W - 2},
        {0xC4u, 132, 12, display::FB_W - 13},
    };
    for (const mode &m : modes) {
        partner_gdp_test_shim emu;
        emu.reset();
        configure_test_text_raster(emu);
        emu.write_port(0x32, m.pio_b);
        scn2674_t &avdc = emu.mutable_avdc();
        avdc.chars_per_row = (uint16_t)m.columns;
        for (int col = 0; col < m.columns; ++col) {
            avdc.vram[col] = 0x20u;
            avdc.attr_vram[col] = 0u;
        }
        // A full row of eight dots in the first and the last column.
        avdc.glyph_rom[0x21u][0] = 0xFFu;
        avdc.vram[0] = 0x21u;
        avdc.vram[m.columns - 1] = 0x21u;
        auto frame = std::make_unique<display>();
        emu.render_to(*frame);
        int first = -1;
        int last = -1;
        int lit = 0;
        const uint8_t *line = test_text_line(*frame);
        for (int x = 0; x < display::FB_W; ++x) {
            if (line[x] != 0u) {
                if (first < 0)
                    first = x;
                last = x;
                lit++;
            }
        }
        const int cell_pixels = m.columns == 80 ? 24 : 16; // 2 x 8 dots
        if (first != m.first_x || last != m.last_x || lit < cell_pixels) {
            std::printf("test_partner_gdp_memacc: FAIL %d-column text spans "
                        "x=%d..%d (%d lit), expected %d..%d\n",
                        m.columns, first, last, lit, m.first_x, m.last_x);
            return false;
        }
    }
    return true;
}

static bool test_80_column_dot_rasterization()
{
    partner_gdp_test_shim emu;
    emu.reset();
    configure_test_text_raster(emu);
    // Partner 80-column mode: monochrome, 9 dots/character at 16 MHz, with
    // the port 32h dot stretch (bit 0) off so isolated dots stay one dot.
    emu.write_port(0x32, 0x64);
    scn2674_t &avdc = emu.mutable_avdc();

    // Two adjacent dots in a user-defined glyph must retain the standard
    // monochrome level. Overlapping 3/2-pixel spans used to add one boundary
    // twice, producing values in the indexed-colour range (visible as white
    // stripes amongst green text).
    avdc.vram[0] = 0x21u;
    avdc.attr_vram[0] = 0x04u;
    avdc.vram[0x2000u + 0x21u * 16u] = 0x0Cu;
    auto glyph_frame = std::make_unique<display>();
    emu.render_to(*glyph_frame);
    const uint8_t *glyph_pixels = glyph_frame->data();
    for (size_t i = 0; i < (size_t)display::FB_W * display::FB_H; ++i) {
        if (glyph_pixels[i] >= 240u) {
            std::puts("test_partner_gdp_memacc: FAIL overlapping 80-column dots changed text colour");
            return false;
        }
    }

    // 720 CMAC dots occupy 1080 pixels in 80-column mode. Fractional coverage
    // must give every isolated source dot the same 3/2-pixel energy instead
    // of alternating between one and two full pixels with horizontal phase.
    // UDG dots are always stretched to two dots, so use ROM character bits
    // 6..1 (output dots 1..6) as isolated dots.
    avdc.attr_vram[0] = 0u;
    int reference_energy = -1;
    for (int source_bit = 6; source_bit >= 1; --source_bit) {
        avdc.glyph_rom[0x21u][0] = (uint8_t)(1u << source_bit);
        auto isolated_frame = std::make_unique<display>();
        emu.render_to(*isolated_frame);
        int energy = 0;
        int covered_pixels = 0;
        for (int x = 0; x < display::FB_W; ++x) {
            const int value = test_text_line(*isolated_frame)[x];
            energy += value;
            covered_pixels += value != 0;
        }
        if (reference_energy < 0)
            reference_energy = energy;
        if (energy != reference_energy || covered_pixels != 2) {
            std::printf("test_partner_gdp_memacc: FAIL unequal 80-column dot coverage "
                        "(bit=%d energy=%d reference=%d pixels=%d)\n",
                        source_bit, energy, reference_energy, covered_pixels);
            return false;
        }
    }
    avdc.attr_vram[0] = 0x04u;

    // idp-udg-spec (team Slack): UDG data 1 shows as 110000001 in nine-dot
    // mode -- bit 0 stretched over dots 0-1 and repeated in the ninth
    // column. That is three dots' energy at the 80-column dot clock.
    avdc.vram[0x2000u + 0x21u * 16u] = 0x01u;
    auto nine_dot_frame = std::make_unique<display>();
    emu.render_to(*nine_dot_frame);
    int nine_dot_energy = 0;
    for (int x = 0; x < display::FB_W; ++x)
        nine_dot_energy += test_text_line(*nine_dot_frame)[x];
    if (nine_dot_energy != reference_energy * 3) {
        std::printf("test_partner_gdp_memacc: FAIL 80-column UDG data 1 "
                    "(energy=%d expected=%d)\n",
                    nine_dot_energy, reference_energy * 3);
        return false;
    }

    // 132-column operation uses eight dots, so the ninth-column repeat of
    // bit 0 is not shown; only the stretched dots 0-1 remain.
    emu.write_port(0x32, 0xC4); // 132 columns: 8 dots/character at 24 MHz
    auto udg_132_frame = std::make_unique<display>();
    emu.render_to(*udg_132_frame);
    int udg_132_lit = 0;
    for (int x = 0; x < display::FB_W; ++x)
        udg_132_lit += test_text_line(*udg_132_frame)[x] != 0u;
    if (udg_132_lit != 2) {
        std::printf("test_partner_gdp_memacc: FAIL UDG ninth dot leaked "
                    "into 132-column mode (lit=%d)\n", udg_132_lit);
        return false;
    }

    // The fixed character-ROM path is not mirrored. Its bit 0 is displayed
    // in column 8; the ninth column is blank, as on the real machine. With
    // the stretch off that is one dot.
    emu.write_port(0x32, 0x64);
    avdc.attr_vram[0] = 0u;
    avdc.glyph_rom[0x21u][0] = 0x01u;
    const auto rom_row_energy = [&](int &lit, int &span) {
        auto rom_frame = std::make_unique<display>();
        emu.render_to(*rom_frame);
        int energy = 0;
        int first = display::FB_W;
        int last = -1;
        lit = 0;
        for (int x = 0; x < display::FB_W; ++x) {
            const int value = test_text_line(*rom_frame)[x];
            energy += value;
            if (value != 0) {
                first = std::min(first, x);
                last = x;
                lit++;
            }
        }
        span = last >= first ? last - first + 1 : 0;
        return energy;
    };
    int rom_lit = 0;
    int rom_span = 0;
    int rom_energy = rom_row_energy(rom_lit, rom_span);
    if (rom_energy != reference_energy) {
        std::printf("test_partner_gdp_memacc: FAIL fixed-ROM ninth column is "
                    "not blank (energy=%d expected=%d)\n",
                    rom_energy, reference_energy);
        return false;
    }
    // With the stretch on, column 8 extends into column 9 only: two
    // contiguous dots and nothing in the next cell.
    emu.write_port(0x32, 0x65);
    rom_energy = rom_row_energy(rom_lit, rom_span);
    if (rom_energy != reference_energy * 2 || rom_lit != rom_span) {
        std::printf("test_partner_gdp_memacc: FAIL stretched fixed-ROM column 8 "
                    "(energy=%d expected=%d lit=%d span=%d)\n",
                    rom_energy, reference_energy * 2, rom_lit, rom_span);
        return false;
    }
    emu.write_port(0x32, 0x64);

    // A reverse-video cursor covers nine DCLKs, a contiguous block of
    // 13.5 output pixels including the half-covered edge.
    avdc.vram[0] = 0x20u;
    avdc.attr_vram[0] = 0u;
    avdc.cursor_addr = 0u;
    avdc.cursor_enabled = true;
    avdc.cursor_blink_on = true;
    avdc.cursor_first_line = 0u;
    avdc.cursor_last_line = 0u;
    auto cursor_frame = std::make_unique<display>();
    emu.render_to(*cursor_frame);
    const uint8_t *cursor_pixels = test_text_line(*cursor_frame);
    int first = display::FB_W;
    int last = -1;
    int lit = 0;
    for (int x = 0; x < display::FB_W; ++x) {
        if (cursor_pixels[x] != 0u) {
            first = std::min(first, x);
            last = x;
            lit++;
        }
    }
    if (lit != 14 || lit != last - first + 1 ||
        cursor_pixels[first] + cursor_pixels[last] != 168 + 84) {
        std::printf("test_partner_gdp_memacc: FAIL 80-column cursor has gaps (lit=%d span=%d)\n",
                    lit, last >= first ? last - first + 1 : 0);
        return false;
    }
    return true;
}

static size_t page_bits(const ef9367_t &ef, int page)
{
    size_t bits = 0;
    for (uint8_t byte : ef.fb[page & 1]) {
        for (; byte != 0; byte &= (uint8_t)(byte - 1u)) {
            bits++;
        }
    }
    return bits;
}

static void draw_test_pixel(partner_gdp_test_shim &emu, uint16_t x, uint16_t y)
{
    emu.write_port(0x21, 0x03); // pen selected and down
    emu.write_port(0x28, (uint8_t)(x >> 8));
    emu.write_port(0x29, (uint8_t)x);
    emu.write_port(0x2A, (uint8_t)(y >> 8));
    emu.write_port(0x2B, (uint8_t)y);
    emu.write_port(0x20, 0x80); // zero-length small vector plots X,Y
}

static bool gdp_wait_ready_like_cgraf(partner_gdp_test_shim &emu)
{
    size_t guard = 1000u;
    while ((emu.read_port(0x2F) & 0x04u) == 0u && guard-- != 0u)
        emu.tick();
    return guard != 0u;
}

static bool read_gdp_pixel_like_cgraf(partner_gdp_test_shim &emu,
                                      uint16_t x, uint16_t y,
                                      uint8_t &board_value)
{
    if (!gdp_wait_ready_like_cgraf(emu))
        return false;
    emu.write_port(0x28, (uint8_t)(x >> 8));
    emu.write_port(0x29, (uint8_t)x);
    emu.write_port(0x2A, (uint8_t)(y >> 8));
    emu.write_port(0x2B, (uint8_t)y);
    emu.write_port(0x20, 0x0F);
    if ((emu.read_port(0x2F) & 0x04u) != 0u)
        return false;
    if (!gdp_wait_ready_like_cgraf(emu))
        return false;
    board_value = emu.read_port(0x36);
    return true;
}

/* Render UDG 21h (cell 0) and 22h (cell 1) with the given first-line bytes
   at the 24 MHz dot clock, where one dot is one framebuffer pixel, with
   `pio_b` selecting the character width (C4h = 8 dots, E4h = 9 dots).
   Return the lit dot columns relative to the left edge of cell 0 as a bit
   mask (bit n = dot n). Cell 0 starts at the first pixel lit by data 01h,
   whose bit 0 lights the leftmost dot. */
static uint32_t render_udg_dots_24mhz(uint8_t pio_b, uint8_t cell0,
                                      uint8_t cell1)
{
    partner_gdp_test_shim emu;
    emu.reset();
    configure_test_text_raster(emu);
    emu.write_port(0x32, pio_b);
    scn2674_t &avdc = emu.mutable_avdc();
    avdc.vram[0] = 0x21u;
    avdc.vram[1] = 0x22u;
    avdc.attr_vram[0] = 0x04u;
    avdc.attr_vram[1] = 0x04u;

    auto first_lit = [&]() {
        auto frame = std::make_unique<display>();
        emu.render_to(*frame);
        for (int x = 0; x < display::FB_W; ++x)
            if (test_text_line(*frame)[x] != 0u)
                return x;
        return -1;
    };
    avdc.vram[0x2000u + 0x21u * 16u] = 0x01u;
    avdc.vram[0x2000u + 0x22u * 16u] = 0x00u;
    const int origin = first_lit();
    if (origin < 0)
        return 0xFFFFFFFFu;

    avdc.vram[0x2000u + 0x21u * 16u] = cell0;
    avdc.vram[0x2000u + 0x22u * 16u] = cell1;
    auto frame = std::make_unique<display>();
    emu.render_to(*frame);
    uint32_t mask = 0u;
    for (int x = 0; x < display::FB_W; ++x) {
        if (test_text_line(*frame)[x] == 0u)
            continue;
        const int dot = x - origin;
        if (dot < 0 || dot >= 20)
            return 0xFFFFFFFFu; // lit outside the two cells
        mask |= 1u << dot;
    }
    return mask;
}

/* Dot mask from a row written left to right as on screen, e.g. "110011001"
   for dots 0, 1, 4, 5 and 8. */
static uint32_t screen_dots(const char *row)
{
    uint32_t mask = 0u;
    for (int i = 0; row[i] != '\0'; ++i)
        if (row[i] == '1')
            mask |= 1u << i;
    return mask;
}

static bool test_udg_rows_match_slack_spec()
{
    /* Hardware-tested UDG rows from the team Slack (idp-udg-spec,
       2021-10-26, and the bit tests of 2021-10-19). Bit 0 is the leftmost
       dot, every lit dot is stretched one dot to the right, and nine-dot
       mode repeats the first dot (bit 0) in the ninth column. */
    struct spec_row {
        uint8_t pio_b;
        uint8_t data;
        const char *screen;
    };
    static const spec_row rows[] = {
        {0xC4u, 0x11u, "11001100"},  // eight dots: 00010001
        {0xE4u, 0x11u, "110011001"}, // nine dots:  00010001
        {0xE4u, 0x01u, "110000001"},
        {0xE4u, 0x02u, "011000000"},
        {0xE4u, 0x03u, "111000001"},
        {0xE4u, 0x04u, "001100000"},
        {0xE4u, 0x05u, "111100001"},
        // A one-dot gap needs two bits three apart.
        {0xC4u, 0x09u, "11011000"},
    };
    // UDGs look the same whether port 32h bit 0 (dot stretch) is set or not.
    for (uint8_t stretch = 0u; stretch <= 1u; ++stretch)
    for (const spec_row &row : rows) {
        const uint32_t dots = render_udg_dots_24mhz(
            (uint8_t)(row.pio_b | stretch), row.data, 0u);
        const uint32_t expected = screen_dots(row.screen);
        if (dots != expected) {
            std::printf("test_partner_gdp_memacc: FAIL UDG data %02X with "
                        "%s dots rendered %04X, expected %s (%04X)\n",
                        row.data, row.pio_b == 0xE4u ? "nine" : "eight",
                        (unsigned)dots, row.screen, (unsigned)expected);
            return false;
        }
    }
    return true;
}

static bool test_udg_frogger_art_is_continuous()
{
    /* Partner-tested idp-games Frogger (src/frogger/frogger.c) draws on
       bits 0, 2, 4 and 6: art pixel k of a cell is bit 2k, and the UDG
       stretch makes it two dots wide. The first truck (glyphs 0 and 1) in
       gfx/frogger-2.png has these rows, with X = lit art pixel:

         glyph 0 row 1 = 50h  ..XX | glyph 1 row 1 = 55h  XXXX
         glyph 0 row 2 = 10h  ..X. | glyph 1 row 2 = 11h  X.X.
         glyph 0 row 5 = 54h  .XXX | glyph 1 row 5 = 55h  XXXX

       In 132-column mode (eight dots) each art pixel covers two dots, with
       no gaps inside a run. */
    struct frogger_row {
        uint8_t cell0;
        uint8_t cell1;
        const char *screen;
    };
    static const frogger_row rows[] = {
        {0x50u, 0x55u, "0000111111111111"},
        {0x10u, 0x11u, "0000110011001100"},
        {0x54u, 0x55u, "0011111111111111"},
    };
    for (uint8_t stretch = 0u; stretch <= 1u; ++stretch)
    for (const frogger_row &row : rows) {
        const uint32_t dots =
            render_udg_dots_24mhz((uint8_t)(0xC4u | stretch), row.cell0,
                                  row.cell1);
        const uint32_t expected = screen_dots(row.screen);
        if (dots != expected) {
            std::printf("test_partner_gdp_memacc: FAIL Frogger UDG row "
                        "%02X %02X rendered %04X, expected %s\n",
                        row.cell0, row.cell1, (unsigned)dots, row.screen);
            return false;
        }
    }
    return true;
}

static bool test_gdp_pixel_read_latch()
{
    partner_gdp_test_shim emu;
    emu.reset();

    /* Program GDP-local PIO A as the ROM does: 512-line format, read page 0,
       write page 0. The IC1 latch powers up to the inactive/high sense. */
    emu.write_port(0x31, 0x07);
    emu.write_port(0x31, 0x0F);
    emu.write_port(0x30, 0x18);
    if ((emu.read_port(0x36) & 0x80u) == 0u) {
        std::puts("test_partner_gdp_memacc: FAIL pixel latch reset polarity");
        return false;
    }

    draw_test_pixel(emu, 100u, 100u);
    uint8_t value = 0u;
    if (!read_gdp_pixel_like_cgraf(emu, 100u, 100u, value) ||
        (value & 0x80u) != 0u) {
        std::puts("test_partner_gdp_memacc: FAIL set GDP pixel did not drive active-low D7");
        return false;
    }

    /* IC1 retains the sampled value until another 0Fh access completes. */
    for (int i = 0; i < 32; ++i)
        emu.tick();
    if ((emu.read_port(0x36) & 0x80u) != 0u) {
        std::puts("test_partner_gdp_memacc: FAIL GDP pixel latch did not retain D7");
        return false;
    }

    if (!read_gdp_pixel_like_cgraf(emu, 101u, 100u, value) ||
        (value & 0x80u) == 0u) {
        std::puts("test_partner_gdp_memacc: FAIL clear GDP pixel did not release active-low D7");
        return false;
    }

    /* Direct access follows WBNK. Page 0 contains the set pixel, page 1 is
       still clear even though RBNK continues to display page 0. */
    emu.write_port(0x30, 0x1A);
    if (!read_gdp_pixel_like_cgraf(emu, 100u, 100u, value) ||
        (value & 0x80u) == 0u) {
        std::puts("test_partner_gdp_memacc: FAIL direct pixel read ignored WBNK");
        return false;
    }
    emu.write_port(0x30, 0x18);
    if (!read_gdp_pixel_like_cgraf(emu, 100u, 100u, value) ||
        (value & 0x80u) != 0u) {
        std::puts("test_partner_gdp_memacc: FAIL direct pixel read did not return page 0");
        return false;
    }
    return true;
}

static bool test_gdp_pio_idle_stability()
{
    partner_gdp_test_shim emu;
    emu.reset();
    emu.write_port(0x31, 0x07);
    emu.write_port(0x31, 0x0F);
    emu.write_port(0x30, 0x18);
    emu.write_port(0x33, 0x07);
    emu.write_port(0x33, 0x0F);
    emu.write_port(0x32, 0x44);
    emu.tick();
    const z80pio_t settled = emu.get_gdp_pio();
    if ((settled.pins & (Z80PIO_CE | Z80PIO_IORQ)) != 0u ||
        emu.get_gdp_pio_port_a() != 0x18u ||
        emu.get_gdp_pio_port_b() != 0x44u) {
        std::puts("test_partner_gdp_memacc: FAIL GDP PIO did not settle after I/O");
        return false;
    }
    for (int tick = 0; tick < 512; ++tick)
        emu.tick();
    if (std::memcmp(&settled, &emu.get_gdp_pio(), sizeof(settled)) != 0) {
        std::puts("test_partner_gdp_memacc: FAIL stable GDP PIO changed during idle clocks");
        return false;
    }
    return true;
}

static bool test_disconnected_sio_is_drained_by_motherboard()
{
    partner_gdp_test_shim emu;
    emu.reset();
    emu.write_port(0xE1, 0x18); // SIO2 channel A reset
    for (int tick = 0; tick < 4; ++tick)
        emu.tick();
    emu.write_port(0xE1, 0x04);
    emu.write_port(0xE1, 0x44); // x16, one stop bit
    emu.write_port(0xE1, 0x05);
    emu.write_port(0xE1, 0x68); // TX enabled, 8 bits
    emu.write_port(0xE0, 0xA5);
    for (int tick = 0; tick < 5000; ++tick)
        emu.tick();
    const z80sio_channel_t &channel =
        emu.get_sio2().chn[Z80SIO_CHANNEL_A];
    if (!channel.tx_shift_empty || channel.line_tx_event_pending) {
        std::puts("test_partner_gdp_memacc: FAIL disconnected SIO TX was not drained");
        return false;
    }
    return true;
}

static bool avdc_wait_access_like_hardware(partner_gdp_test_shim &emu)
{
    size_t guard = 200000u;
    while ((emu.read_port(0x36) & 0x10u) == 0u && guard-- != 0u)
        emu.tick();
    while ((emu.read_port(0x36) & 0x10u) != 0u && guard-- != 0u)
        emu.tick();
    return guard != 0u;
}

static bool avdc_wait_ready_like_hardware(partner_gdp_test_shim &emu)
{
    size_t guard = 200000u;
    while ((emu.read_port(0x39) & 0x20u) == 0u && guard-- != 0u)
        emu.tick();
    return guard != 0u;
}

static void configure_ultimate_avdc(partner_gdp_test_shim &emu, bool columns132)
{
    static const uint8_t init80[] = {
        0xD0, 0x2F, 0x8D, 0x05, 0x99, 0x4F, 0x0A, 0xEA, 0x00, 0x30
    };
    static const uint8_t init132[] = {
        0xD0, 0x3E, 0xBF, 0x05, 0x99, 0x83, 0x0B, 0xEA, 0x00, 0x30
    };
    const uint8_t *init = columns132 ? init132 : init80;

    emu.reset();
    emu.write_port(0x33, 0x07);
    emu.write_port(0x33, 0x0F); /* PIO B mode 0, all outputs */
    emu.write_port(0x32, columns132 ? 0xC4 : 0x65);
    emu.write_port(0x39, 0x00);
    emu.write_port(0x39, 0x00); /* physical power-up sequence uses two resets */
    emu.write_port(0x3E, 0x00);
    emu.write_port(0x3F, 0x00);
    emu.write_port(0x39, 0x10);
    for (uint8_t i = 0; i < 10u; ++i)
        emu.write_port(0x38, init[i]);
    emu.write_port(0x3E, 0x00);
    emu.write_port(0x3F, 0x00);
    emu.write_port(0x39, 0x3D); /* display and cursor on at next field */
}

static bool avdc_write_at_pointer_like_hardware(partner_gdp_test_shim &emu,
                                                 uint16_t addr,
                                                 uint8_t chr,
                                                 uint8_t attr)
{
    if (!avdc_wait_access_like_hardware(emu) ||
        !avdc_wait_ready_like_hardware(emu)) {
        return false;
    }
    emu.write_port(0x39, 0x1A); /* select display-pointer registers */
    emu.write_port(0x38, (uint8_t)addr);
    emu.write_port(0x38, (uint8_t)((addr >> 8) & 0x3Fu));
    emu.write_port(0x34, chr);
    emu.write_port(0x35, attr);
    emu.write_port(0x39, 0xA2); /* write at display pointer */
    return avdc_wait_ready_like_hardware(emu);
}

static bool test_user_defined_character_port_protocol()
{
    static const uint8_t glyph[16] = {
        0x3C, 0x42, 0xA5, 0x81, 0xA5, 0x99, 0x42, 0x3C,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
    };
    constexpr uint8_t udg_code = 0x21u;
    constexpr uint16_t udg_addr = 0x2000u + udg_code * 16u;
    constexpr uint16_t screen_addr = 0x0100u;

    partner_gdp_test_shim emu;
    configure_ultimate_avdc(emu, false);
    emu.tick();

    for (uint16_t line = 0; line < 16u; ++line) {
        if (!avdc_write_at_pointer_like_hardware(
                emu, (uint16_t)(udg_addr + line), glyph[line], 0u)) {
            std::puts("test_partner_gdp_memacc: FAIL UDG pointer write timed out");
            return false;
        }
    }

    if (!avdc_wait_access_like_hardware(emu) ||
        !avdc_wait_ready_like_hardware(emu)) {
        std::puts("test_partner_gdp_memacc: FAIL UDG cursor write timed out");
        return false;
    }
    emu.write_port(0x3C, (uint8_t)screen_addr);
    emu.write_port(0x3D, (uint8_t)(screen_addr >> 8));
    emu.write_port(0x34, udg_code);
    emu.write_port(0x35, 0x04); /* ATTD2 selects writable character RAM */
    emu.write_port(0x39, 0xAA); /* write at cursor without increment */
    if (!avdc_wait_ready_like_hardware(emu)) {
        std::puts("test_partner_gdp_memacc: FAIL UDG cursor command timed out");
        return false;
    }

    const scn2674_t &avdc = emu.get_avdc();
    for (uint16_t line = 0; line < 16u; ++line) {
        if (avdc.vram[udg_addr + line] != glyph[line] ||
            avdc.attr_vram[udg_addr + line] != 0u) {
            std::puts("test_partner_gdp_memacc: FAIL UDG data address/protocol");
            return false;
        }
    }
    if (avdc.vram[screen_addr] != udg_code ||
        avdc.attr_vram[screen_addr] != 0x04u ||
        avdc.cursor_addr != screen_addr) {
        std::puts("test_partner_gdp_memacc: FAIL UDG screen-cell protocol");
        return false;
    }
    return true;
}

static bool test_ultimate_avdc_access_and_ready(bool columns132)
{
    partner_gdp_test_shim emu;
    configure_ultimate_avdc(emu, columns132);
    emu.tick(); /* propagate the programmed PIO clock/divider to the AVDC */
    const scn2674_t &avdc = emu.get_avdc();
    const uint16_t expected_line = columns132 ? 190u : 112u;
    const uint8_t expected_width = columns132 ? 8u : 9u;
    const uint32_t expected_dot_clock = columns132 ? 24000000u : 16000000u;
    if (avdc.scanlines_per_field_row != 11u || avdc.rows_per_screen != 26u ||
        avdc.chars_per_row != (columns132 ? 132u : 80u) ||
        avdc.dots_per_character != expected_width ||
        avdc.dot_clock_hz != expected_dot_clock ||
        (uint16_t)(2u * (avdc.equalizing_constant + 2u * avdc.hsync_width)) != expected_line) {
        std::printf("test_partner_gdp_memacc: FAIL ultimate %u-column decode\n",
                    columns132 ? 132u : 80u);
        return false;
    }

    // FMAT=00. Each short programmed text line waits at AHSYNC
    // for the next EF line. ACLL stretches 311 lines to 312.
    {
        const auto start = avdc.field_count;
        uint64_t field_start = 0;
        for (int i = 0; i < 300000 && avdc.field_count < start + 2; ++i) {
            emu.tick();
            if (!field_start && avdc.field_count == start + 1)
                field_start = emu.get_tick_count();
        }
        if (!field_start || emu.get_tick_count() - field_start != 312 * 256) {
            std::puts("FAIL AVDC field did not follow the EF raster");
            return false;
        }
    }

    /* avdc_wait_access() waits for RESTRICT high then low, returning at line
       zero.  The low interval must cover the ten safe lines before LL is
       latched high for the eleventh (last) line. */
    if (!avdc_wait_access_like_hardware(emu)) {
        std::printf("test_partner_gdp_memacc: FAIL ultimate %u-column access wait\n",
                    columns132 ? 132u : 80u);
        return false;
    }
    size_t safe_master_ticks = 0u;
    while ((emu.read_port(0x36) & 0x10u) == 0u && safe_master_ticks < 5000u) {
        emu.tick();
        safe_master_ticks++;
    }
    if (safe_master_ticks != 10 * 256) {
        std::printf("test_partner_gdp_memacc: FAIL ultimate %u-column safe ticks=%zu\n",
                    columns132 ? 132u : 80u, safe_master_ticks);
        return false;
    }

    size_t restricted_master_ticks = 0u;
    while ((emu.read_port(0x36) & 0x10u) != 0u && restricted_master_ticks < 1000u) {
        emu.tick();
        restricted_master_ticks++;
    }
    if (restricted_master_ticks != 256) {
        std::printf("test_partner_gdp_memacc: FAIL ultimate %u-column restricted ticks=%zu\n",
                    columns132 ? 132u : 80u, restricted_master_ticks);
        return false;
    }

    /* Reproduce avdc_write_addr_at_cursor(): one access wait legitimately
       covers two short READY handshakes because both finish in the safe span. */
    if (!avdc_wait_access_like_hardware(emu) ||
        !avdc_wait_ready_like_hardware(emu)) return false;
    emu.write_port(0x3C, 0x00);
    emu.write_port(0x3D, 0x00);
    emu.write_port(0x34, 0x34);
    emu.write_port(0x35, 0x00);
    emu.write_port(0x39, 0xAB);
    if (!avdc_wait_ready_like_hardware(emu)) return false;
    emu.write_port(0x34, 0x12);
    emu.write_port(0x35, 0x00);
    emu.write_port(0x39, 0xAB);
    if (!avdc_wait_ready_like_hardware(emu) ||
        emu.get_avdc().vram[0] != 0x34u ||
        emu.get_avdc().vram[1] != 0x12u ||
        emu.get_avdc().cursor_addr != 2u ||
        (emu.read_port(0x36) & 0x10u) != 0u) {
        std::printf("test_partner_gdp_memacc: FAIL ultimate %u-column two-byte row pointer\n",
                    columns132 ? 132u : 80u);
        return false;
    }
    return true;
}

// Run real CCLKs, without relying on render_to() to advance the beam.
static bool advance_fields(partner_gdp_test_shim &emu, unsigned count)
{
    const auto &a = emu.get_avdc();
    const auto target = a.field_count + count;
    for (unsigned i = 0; i < 200000 * count; ++i) {
        emu.tick();
        if (a.field_count == target) return true;
    }
    std::puts("test_partner_gdp_memacc: FAIL raster did not finish field");
    return false;
}

static void write_ir(partner_gdp_test_shim &emu, uint8_t index, uint8_t value)
{
    emu.write_port(0x39, 0x10 | index);
    emu.write_port(0x38, value);
}

static void configure_beam(partner_gdp_test_shim &emu, bool wide)
{
    configure_ultimate_avdc(emu, wide);
    emu.write_port(0x39, 0x30); // cursor off
    emu.write_port(0x31, 0x07);
    emu.write_port(0x31, 0x0F);
    emu.write_port(0x30, 0x18); // 512 lines, page 0
    auto &a = emu.mutable_avdc();
    // Row table at 0, character data at 0x100. A vertical stroke in
    // column 10, far enough from either edge to allow both porch shifts.
    for (int row = 0; row < 26; ++row) {
        int addr = 0x100 + row * a.chars_per_row;
        a.vram[2 * row] = addr & 255;
        a.vram[2 * row + 1] = addr >> 8;
        a.vram[addr + 10] = 0x21;
    }
    std::memset(a.glyph_rom[0x21], 0x80, 11);
    auto &ef = emu.mutable_ef9367();
    ef.cr1 = 0;
    for (int y = 0; y < 512; ++y) ef.fb[0][128 * y] = 1;
}

static bool test_live_udg_stretch(uint8_t pio_b, int dots, int origin)
{
    const bool wide = (pio_b & 0x80) != 0;
    partner_gdp_test_shim emu;
    configure_beam(emu, wide);
    if (!advance_fields(emu, 3)) return false;

    // Column 10 already contains ROM 21h, a one-dot vertical stroke.
    // Write the same code and its high-bit alias as RAM glyphs in columns
    // 12 and 14. Exercise the display pointer and the live CMAC together.
    constexpr uint16_t slot = 0x2210;
    constexpr uint8_t glyph[16] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x09, 0x11,
                                   0x55, 0x49, 0x90, 0x01};
    for (int i = 0; i < 16; ++i)
        if (!avdc_write_at_pointer_like_hardware(emu, slot + i, glyph[i], 0))
            return false;
    if (!avdc_write_at_pointer_like_hardware(emu, 0x100 + 12, 0x21, 0x04) ||
        !avdc_write_at_pointer_like_hardware(emu, 0x100 + 14, 0xA1, 0x14))
        return false;

    // Only the nine-dot divider emits the last bit. The arrow's 49h row
    // should be symmetric with eight dots at either clock frequency.
    const char *rows[] = {
        "110000001", "011000000", "111000001", "001100000", "111100001",
        "110110001", "110011001", "111111111", "110110111", "000011011", "110000001"
    };
    const int pair_width = dots * (wide ? 2 : 3);
    const int rom = origin + 5 * pair_width;
    display frame;
    for (int pass = 0; pass < 3; ++pass) {
        const bool stretch = pass == 1;
        emu.write_port(0x32, pio_b | stretch);
        if (pass == 2) {
            // Redefine one scan without rewriting either screen cell.
            if (!avdc_write_at_pointer_like_hardware(emu, slot, 0x11, 0)) return false;
            rows[0] = "110011001";
        }
        if (!advance_fields(emu, 3)) return false;
        const auto &a = emu.get_avdc();
        if (a.chars_per_row != (wide ? 132 : 80) || a.dots_per_character != dots ||
            a.dot_clock_hz != (wide ? 24000000u : 16000000u)) {
            std::printf("FAIL UDG clock or character width at PIO B %02X\n", pio_b | stretch);
            return false;
        }
        emu.render_to(frame);
        for (int y = 0; y < 22; ++y) {
            const auto *line = frame.data() + (26 + y) * display::FB_W + rom;
            // Sample fully covered pixels even at 1.5 output pixels per dot.
            // Also check the first dot of the following blank cell.
            for (int dot = 0; dot <= dots; ++dot) {
                const int x = wide ? dot : (3 * dot + 1) / 2;
                const bool lit = dot < dots && rows[y / 2][dot] == '1';
                if (line[x] != (dot <= int(stretch) ? 168 : 0) ||
                    line[pair_width + x] != (lit ? 168 : 0) ||
                    line[2 * pair_width + x] != (lit ? 232 : 0)) {
                    std::printf("FAIL live UDG PIO B %02X, pass %d, line %d, dot %d "
                                "ROM=%u RAM=%u alias=%u\n", pio_b | stretch, pass, y, dot,
                                line[x], line[pair_width + x], line[2 * pair_width + x]);
                    return false;
                }
            }
        }
    }
    return true;
}

static bool test_udg_arrow_alignment()
{
    partner_gdp_test_shim emu;
    configure_beam(emu, false);
    auto &a = emu.mutable_avdc();
    // The up and down arrows in the eight-dot UDG card. Each 16 MHz
    // dot spans 1.5 output pixels, including the edges of the dark shaft.
    constexpr uint8_t down[] = {0x08, 0x08, 0x08, 0x49, 0x2A, 0x1C, 0x08};
    for (int i = 0; i < 7; ++i) {
        a.vram[0x2331 + i] = down[i];
        a.vram[0x2311 + i] = down[6 - i];
    }
    for (int col = 0; col < 4; ++col) {
        a.vram[0x100 + 10 + col] = col % 2 ? 0x33 : 0x31;
        a.attr_vram[0x100 + 10 + col] = col < 2 ? 0x04 : 0x24;
    }
    display frame;
    for (int pio : {0x44, 0x45}) {
        emu.write_port(0x32, pio);
        if (!advance_fields(emu, 3)) return false;
        emu.render_to(frame);
        constexpr int x = -39 + 10 * 12;
        for (int y = 0; y < 14; ++y) {
            const auto *line = frame.data() + (28 + y) * display::FB_W + x;
            const auto *flipped = frame.data() + (28 + 13 - y) * display::FB_W + x;
            for (int i = 0; i < 12; ++i) {
                const int light = line[12 + i], inverse = line[36 + i];
                if (light != line[12 + 11 - i] || inverse != line[36 + 11 - i] ||
                    light != flipped[i] || inverse != flipped[24 + i] ||
                    light * 88 + inverse * 168 != 168 * 88) {
                    std::printf("FAIL UDG arrow PIO B %02X at (%d,%d): normal=%d reverse=%d\n",
                                pio, i, y, light, inverse);
                    return false;
                }
            }
        }
    }
    return true;
}

static bool test_monitor_geometry()
{
    partner_gdp_test_shim emu;
    configure_beam(emu, true);
    auto &a = emu.mutable_avdc();
    // Reverse video over the leftmost EF pixel. Also set one reserved
    // attribute bit, which must keep the CRT background warning active.
    for (int row = 0; row < 26; ++row)
        a.attr_vram[0x100 + row * 132] = 0x60;
    if (!advance_fields(emu, 3)) return false;
    display frame;
    emu.render_to(frame);
    const auto dot = [&](int x, int y) { return frame.data()[y * display::FB_W + x]; };
    const std::vector<uint8_t> original(frame.data(), frame.data() + display::FB_W * display::FB_H);
    const auto ticks = emu.get_tick_count();
    if (!frame.background_warning() || dot(17, 56) != 232 || dot(18, 56) != 88) {
        std::puts("FAIL geometry test needs mixed EF and reverse video");
        return false;
    }
    frame.set_monitor_geometry({16, -8, 100, 100});
    emu.render_to(frame);
    for (int y = 0; y < display::FB_H; ++y) {
        for (int x = 0; x < display::FB_W; ++x) {
            const int expected = (x >= 16 && y + 8 < display::FB_H)
                ? original[(y + 8) * display::FB_W + x - 16] : 0;
            if (dot(x, y) != expected) {
                std::printf("FAIL shifted DAC value at %d,%d\n", x, y);
                return false;
            }
        }
    }
    if (!frame.background_warning() || emu.get_tick_count() != ticks ||
        emu.get_graphics_window().x != 17 || emu.get_graphics_window().y != 56) return false;

    frame.reset_monitor_tuning();
    emu.render_to(frame);
    if (!std::equal(original.begin(), original.end(), frame.data())) return false;

    // 140 columns, x=-15..1104. Leave only the two outer cells lit.
    // A zoom applied after clipping would lose both.
    std::memset(emu.mutable_ef9367().fb, 0, sizeof(emu.mutable_ef9367().fb));
    std::memset(a.attr_vram, 0, sizeof(a.attr_vram));
    std::memset(a.glyph_rom[0x21], 0xFF, 11);
    emu.write_port(0x39, 0x1B); // guest has selected IR11
    emu.debug_write_avdc_ir(2, 0xBE);
    emu.debug_write_avdc_ir(5, 139);
    if (a.ir_ptr != 11 || a.hback_porch != 23 || a.chars_per_row != 140) return false;
    for (int row = 0; row < 26; ++row) {
        const int addr = 0x100 + row * 140;
        a.vram[2 * row] = addr & 255;
        a.vram[2 * row + 1] = addr >> 8;
        std::memset(a.vram + addr, ' ', 140);
        a.vram[addr] = a.vram[addr + 139] = 0x21;
    }
    if (!advance_fields(emu, 3)) return false;
    emu.render_to(frame);
    if (frame_pixels(frame) || frame.background_warning()) return false;
    frame.set_monitor_geometry({0, 0, 90, 90});
    emu.render_to(frame);
    if (!dot(44, 60) || !dot(1045, 560) || dot(44, 30) || dot(1045, 580)) {
        std::puts("FAIL geometry did not recover both overscan columns");
        return false;
    }
    return true;
}

static bool test_interlaced_text(bool wide, bool graphics512, int scans)
{
    partner_gdp_test_shim emu;
    configure_beam(emu, wide);
    if (!graphics512) emu.write_port(0x30, 0);
    if (scans == 12) {
        write_ir(emu, 0, 0xD8); // 12 scans per character
        write_ir(emu, 4, 0x97); // 24 rows
        write_ir(emu, 3, 0x04); // keep the same field period
    }
    auto &a = emu.mutable_avdc();
    const int top = scans == 12 ? 22 : 26;
    const int x = wide ? 97 : 135;
    // A full-height UDG on rows 1 and 16. The latter must leave the
    // aperture in interlace. A separate single stroke checks glyph pitch.
    for (int row = 0; row < a.rows_per_screen; ++row) {
        const int addr = 0x100 + row * a.chars_per_row + 10;
        a.vram[addr] = row == 1 || row == 16 ? 1 : 0;
        a.attr_vram[addr] = 0x04;
    }
    std::memset(a.vram + 0x2000, 0, 32);
    std::memset(a.vram + 0x2010, 1, scans);
    a.vram[0x2013] |= 0x10;
    a.vram[0x100 + 12] = 1;
    a.attr_vram[0x100 + 12] = 0x04;
    const int marker = x + (wide ? 16 : 27);
    const int stroke = x + (wide ? 4 : 6);
    display frame;
    const auto ir1 = a.ir[1];
    if (!advance_fields(emu, 3)) return false;
    write_ir(emu, 1, ir1 | 0x80);
    int last = -1;
    for (int field = 0; field < 3; ++field) {
        if (!advance_fields(emu, field ? 1 : 3)) return false;
        emu.render_to(frame);
        // Measure row zero independently. The relative field phases of
        // the two chips can move it by one field line plus the parity bit.
        int origin = top;
        while (origin <= top + 3 && !frame.data()[origin * display::FB_W + marker])
            ++origin;
        if (origin > top + 3) {
            std::puts("FAIL interlace moved the first text row outside the porch");
            return false;
        }
        const int start = origin + 4 * scans;
        const int parity = origin & 1;
        if (parity == last) {
            std::puts("FAIL interlaced text did not switch parity");
            return false;
        }
        last = parity;
        for (int y = 0; y < display::FB_H; ++y) {
            const auto *line = frame.data() + display::FB_W * y;
            const int offset = y - start;
            const bool lit = (y & 1) == parity && offset >= 0 && offset < 4 * scans;
            if (bool(line[x]) != lit || bool(line[stroke]) != (lit && offset / 4 == 3)) {
                std::printf("FAIL interlace %d columns, %d scans, %d graphics lines at y=%d "
                            "parity=%d cell=%d stroke=%d\n", wide ? 132 : 80, scans,
                            graphics512 ? 512 : 256, y, parity, line[x], line[stroke]);
                return false;
            }
            if (bool(line[17]) != (y >= 56 && y < 568)) {
                std::puts("FAIL text interlace changed a graphics scan line");
                return false;
            }
        }
    }
    write_ir(emu, 1, ir1);
    if (!advance_fields(emu, 3)) return false;
    emu.render_to(frame);
    for (int y = 0; y < display::FB_H; ++y) {
        const int row = (y - top) / (2 * scans);
        if (bool(frame.data()[display::FB_W * y + x]) != (row == 1 || row == 16)) {
            std::puts("FAIL clearing IR1 bit 7 did not restore text row spacing");
            return false;
        }
    }
    return true;
}

static bool test_live_split_screen()
{
    partner_gdp_test_shim emu;
    configure_beam(emu, false);
    write_ir(emu, 0, 0x50); // double modes controlled by splits
    write_ir(emu, 2, 0x0D); // sequential
    write_ir(emu, 12, 1);
    write_ir(emu, 13, 3);
    write_ir(emu, 14, 0x80); // double top, bottom, normal
    emu.write_port(0x3A, 0);
    emu.write_port(0x3B, 1);
    emu.write_port(0x3E, 0);
    emu.write_port(0x3F, 0xC2); // SSR2=0200, both automatic splits
    auto &a = emu.mutable_avdc();
    std::memset(a.vram, ' ', sizeof(a.vram));
    std::memset(a.glyph_rom['!'], 0, 11);
    a.glyph_rom['!'][0] = 0x80;
    a.glyph_rom['"'][10] = 0x80;
    a.vram[0x100 + 10] = '!';
    a.vram[0x200 + 20] = '!';
    a.vram[0x200 + 21] = '!'; // ignored by CMAC in double width
    a.vram[0x200 + 80 + 20] = '"';
    a.vram[0x200 + 160 + 30] = '!';
    if (!advance_fields(emu, 3)) return false;
    display frame;
    emu.render_to(frame);
    const auto dot = [&](int x, int row, int scan) {
        return frame.data()[display::FB_W * (26 + 22 * row + 2 * scan) + x];
    };
    if (!dot(135, 0, 0) || !dot(270, 1, 0) || !dot(270, 1, 1) ||
        dot(270, 1, 2) || dot(284, 1, 0) || dot(270, 2, 8) ||
        !dot(270, 2, 9) || !dot(270, 2, 10) || !dot(405, 3, 0) ||
        !dot(270, 4, 0) || !dot(284, 4, 0) || dot(270, 4, 1)) {
        std::puts("FAIL split screen address or double-height glyph");
        return false;
    }
    return true;
}

static bool test_scrolled_table_rows()
{
    partner_gdp_test_shim emu;
    configure_beam(emu, false);
    write_ir(emu, 12, 0x81);
    write_ir(emu, 13, 0x82);
    write_ir(emu, 14, 3);
    auto &a = emu.mutable_avdc();
    // Mark the first visible scan of each source row with a distinct dot.
    // The fixed footer consumes the entry after the incoming partial row.
    for (int row = 1; row <= 4; ++row) {
        const int code = 0x30 + row;
        a.vram[0x100 + row * 80 + 10] = code;
        std::memset(a.glyph_rom[code], 0, 11);
        a.glyph_rom[code][row == 1 ? 3 : 0] = 0x80 >> (row - 1);
    }
    display frame;
    const auto dot = [&](int x, int y) { return frame.data()[y * display::FB_W + x]; };
    if (!advance_fields(emu, 3)) return false;
    emu.render_to(frame);
    if (!dot(135, 48) || dot(135, 50) || !dot(137, 64) || !dot(138, 86) ||
        dot(138, 88) || !dot(140, 92) || dot(138, 92)) {
        std::puts("FAIL scrolled table row selection");
        return false;
    }
    write_ir(emu, 11, 0xC0); // force LA=0 on both partial rows
    if (!advance_fields(emu, 3)) return false;
    emu.render_to(frame);
    if (dot(135, 48) || !dot(138, 90) || !dot(140, 92)) {
        std::puts("FAIL line-address reset on partial rows");
        return false;
    }
    return true;
}

static bool test_row_buffer_scanout()
{
    for (int mode = 0; mode < 4; ++mode) {
        partner_gdp_test_shim emu;
        configure_beam(emu, false);
        write_ir(emu, 0, 0xD0 | mode);
        if (!advance_fields(emu, 3)) return false;
        auto &a = emu.mutable_avdc();
        // Change a cell after its first scan has entered the CMAC.
        for (int i = 0; i < 256 && a.raster_char != 20; ++i) emu.tick();
        if (a.raster_char != 20 || a.raster_line) return false;
        a.vram[0x100 + 10] = ' ';
        if (!advance_fields(emu, 1)) return false;
        display frame;
        emu.render_to(frame);
        int lit = 0;
        for (int y = 26; y < 48; ++y)
            lit += frame.data()[y * display::FB_W + 135] != 0;
        // Eleven lines remain from the other field. Only a DMA row
        // retains all eleven original codes in the newly completed field.
        if (lit != (mode == SCN2674_ROW_BUFFER ? 22 : 12)) {
            std::printf("FAIL buffer mode %d lit %d lines\n", mode, lit);
            return false;
        }
    }
    return true;
}

static bool test_monitor_porches(bool wide)
{
    partner_gdp_test_shim emu;
    configure_beam(emu, wide);
    display frame;
    const auto pixel = [&](int x, int y) { return frame.data()[y * display::FB_W + x]; };
    const int start = wide ? 17 + 10 * 8 : 135;
    const int shift = wide ? -32 : 54;
    if (!advance_fields(emu, 3)) return false;
    emu.render_to(frame);
    if (!pixel(start, 26) || pixel(start, 25) || pixel(start - 1, 26) ||
        !pixel(17, 56) || pixel(17, 55) || !pixel(17, 567) || pixel(17, 568)) {
        std::printf("FAIL nominal scanout (%d columns)\n", wide ? 132 : 80);
        return false;
    }

    // Move HSYNC by four CCLK. Exchange four lines of VBP for VFP,
    // keeping both periods constant. Wait through the new vertical porch.
    write_ir(emu, 2, wide ? 0xBE : 0x8E);
    write_ir(emu, 3, 0x23);
    if (!advance_fields(emu, 3)) return false;
    emu.render_to(frame);
    if (!pixel(start + shift, 18) || pixel(start + shift, 17) ||
        pixel(start, 26) || !pixel(17, 56) || pixel(17, 55)) {
        std::printf("FAIL shifted scanout (%d columns)\n", wide ? 132 : 80);
        return false;
    }

    // Four more VFP lines miss the ACLL pulse. The AVDC has to
    // wait a whole field while both graphics fields keep scanning.
    write_ir(emu, 3, 0x43);
    const auto before = emu.get_tick_count();
    if (!advance_fields(emu, 1)) return false;
    emu.render_to(frame);
    if (emu.get_tick_count() - before != 625 * 256 ||
        pixel(start + shift, 18) == pixel(start + shift, 19) ||
        !pixel(17, 56) || !pixel(17, 57)) {
        std::puts("FAIL vertical front porch did not wait for the next ACLL pulse");
        return false;
    }
    return true;
}

static bool test_common_monitor_timebase()
{
    // Two custom 90-column modes. Unlike the BIOS pair, column 10
    // reaches the connector at exactly the same instant in both:
    // (8+19+3+10)*8/16 MHz = (16+19+3+10)*10/24 MHz = 20 us.
    for (bool fast : {false, true}) {
        partner_gdp_test_shim emu;
        configure_beam(emu, false);
        emu.write_port(0x32, fast ? 0x84 : 0x44);
        write_ir(emu, 1, fast ? 43 : 46);
        write_ir(emu, 2, fast ? 0xBD : 0x9D);
        write_ir(emu, 4, 19); // 20 rows, same vertical back porch
        write_ir(emu, 5, 89);
        if (!advance_fields(emu, 3)) return false;
        display frame;
        emu.render_to(frame);
        const auto *line = frame.data() + display::FB_W * 26;
        const auto crop = emu.get_graphics_window();
        if (!line[129] || line[128] || line[-display::FB_W + 129] ||
            crop.x != 17 || crop.y != 56 || crop.height != 512 || crop.row_step != 1) {
            std::puts("FAIL monitor position changed with divider or clock source");
            return false;
        }
    }
    return true;
}

static bool test_graphics_without_text_clock()
{
    partner_gdp_test_shim emu;
    emu.reset();
    auto &ef = emu.mutable_ef9367();
    ef.fb[0][0] = 1;
    ef.fb[0][256 * 128 - 1] = 0x80;
    for (int i = 0; i < 165000; ++i) emu.tick();
    display frame;
    emu.render_to(frame);
    const auto crop = emu.get_graphics_window();
    if (crop.height != 256 || crop.row_step != 2 || frame_pixels(frame) != 4 ||
        !frame.data()[56 * display::FB_W + 17] ||
        !frame.data()[567 * display::FB_W + 1040]) {
        std::puts("FAIL independent non-interlaced EF video");
        return false;
    }
    return true;
}

static bool test_midfield_scanout()
{
    partner_gdp_test_shim emu;
    configure_beam(emu, false);
    if (!advance_fields(emu, 3)) return false;
    const auto &a = emu.get_avdc();
    for (int i = 0; i < 40000 && (a.raster_line != 100 || a.raster_char != 20); ++i)
        emu.tick();
    if (a.raster_line != 100 || a.raster_char != 20) return false;
    // The first stroke and the first EF word have already gone out. Change
    // HBP before the next HSYNC and switch to the empty graphics bank.
    write_ir(emu, 2, 0x8E);
    emu.write_port(0x30, 0x19);
    if (!advance_fields(emu, 1)) return false;
    display frame;
    emu.render_to(frame);
    const auto pixel = [&](int x, int y) { return frame.data()[y * display::FB_W + x]; };
    if (!pixel(135, 227) || pixel(189, 227) || pixel(135, 229) || !pixel(189, 229) ||
        !pixel(17, 227) || pixel(17, 229)) {
        std::puts("FAIL mid-field porch or graphics bank change");
        return false;
    }
    // Mutating the source cannot repaint a completed field.
    std::memset(emu.mutable_avdc().glyph_rom[0x21], 0, 11);
    emu.render_to(frame);
    if (!pixel(135, 227) || !pixel(189, 229)) return false;
    if (!advance_fields(emu, 3)) return false;
    emu.render_to(frame);
    if (frame_pixels(frame)) {
        std::puts("FAIL previous video survived the next field");
        return false;
    }
    return true;
}

static bool test_scanout_sync_and_clipping()
{
    partner_gdp_test_shim emu;
    configure_beam(emu, false);
    // Use linear addressing and composite sync. Moving HBP left by four
    // characters hides column zero and puts column four at the left edge.
    write_ir(emu, 0, 0xD4);
    write_ir(emu, 2, 0x0C);
    emu.write_port(0x3A, 0);
    emu.write_port(0x3B, 1);
    auto &a = emu.mutable_avdc();
    a.vram[0x100] = a.vram[0x104] = 0x21;
    display frame;
    if (!advance_fields(emu, 3)) return false;
    emu.render_to(frame);
    const auto *line = frame.data() + 26 * display::FB_W;
    if (!line[0] || !line[81] || line[display::FB_W - 54]) {
        std::puts("FAIL composite sync or clipping at the monitor edge");
        return false;
    }
    emu.write_port(0x39, 0x28); // BLANK text, keep sync running
    if (!advance_fields(emu, 3)) return false;
    emu.render_to(frame);
    if (frame_pixels(frame) != 512) {
        std::puts("FAIL AVDC blanking affected the EF plane");
        return false;
    }
    write_ir(emu, 5, 0xFF); // active count exceeds Htotal, no HSYNC
    if (!advance_fields(emu, 3)) return false;
    emu.render_to(frame);
    if (frame_pixels(frame) != 512) {
        std::puts("FAIL AVDC sync loss interrupted independent EF video");
        return false;
    }
    write_ir(emu, 5, 0x4F);
    emu.write_port(0x39, 0x2D);
    if (!advance_fields(emu, 3)) return false;
    emu.render_to(frame);
    if (!frame.data()[26 * display::FB_W]) {
        std::puts("FAIL monitor did not lock again");
        return false;
    }
    return true;
}

int main()
{
    if (!test_udg_arrow_alignment()) return 1;
    // Keep the original AVDC porches while changing only the CMAC divider.
    if (!test_live_udg_stretch(0x64, 9, 0) || !test_live_udg_stretch(0x44, 8, -39) ||
        !test_live_udg_stretch(0xC4, 8, 17)) return 1;
    for (bool wide : {false, true})
        for (bool graphics512 : {false, true})
            for (int scans : {11, 12})
                if (!test_interlaced_text(wide, graphics512, scans)) return 1;
    if (!test_monitor_geometry()) return 1;
    if (!test_live_split_screen() || !test_scrolled_table_rows() ||
        !test_row_buffer_scanout()) return 1;
    if (!test_common_monitor_timebase() || !test_graphics_without_text_clock() ||
        !test_monitor_porches(false) || !test_monitor_porches(true) ||
        !test_midfield_scanout() || !test_scanout_sync_and_clipping())
        return 1;
    if (!test_sparse_ef_render_signature())
        return 1;
    if (!test_text_and_graphics_centered())
        return 1;
    if (!test_text_attribute_colors())
        return 1;
    if (!test_invalid_text_attributes_warn())
        return 1;
    if (!test_gdp_pio_idle_stability())
        return 1;
    if (!test_disconnected_sio_is_drained_by_motherboard())
        return 1;
    if (!test_gdp_pixel_read_latch())
        return 1;
    if (!test_user_defined_characters_and_dot_stretch())
        return 1;
    if (!test_port_32h_dot_stretch())
        return 1;
    if (!test_text_columns_fit_the_raster())
        return 1;
    if (!test_80_column_dot_rasterization())
        return 1;
    if (!test_udg_rows_match_slack_spec())
        return 1;
    if (!test_udg_frogger_art_is_continuous())
        return 1;
    if (!test_user_defined_character_port_protocol())
        return 1;
    if (!test_ultimate_avdc_access_and_ready(false) ||
        !test_ultimate_avdc_access_and_ready(true))
        return 1;

    partner_gdp_test_shim emu;
    if (emu.get_sio_device_config(partner::sio_port_id::sio1_b).kind !=
        partner::sio_device_kind::internal_squid) {
        std::puts("test_partner_gdp_memacc: FAIL internal Squid is not on default port 2");
        return 1;
    }
    partner::sio_device_config moved_squid;
    moved_squid.kind = partner::sio_device_kind::internal_squid;
    if (!emu.set_sio_device_config(partner::sio_port_id::sio2_a, moved_squid) ||
        emu.get_sio_device_config(partner::sio_port_id::sio1_b).kind !=
            partner::sio_device_kind::none ||
        emu.get_sio_device_config(partner::sio_port_id::sio2_a).kind !=
            partner::sio_device_kind::internal_squid) {
        std::puts("test_partner_gdp_memacc: FAIL internal Squid did not move to port 3");
        return 1;
    }
    emu.reset();

    emu.key_input('Q');
    for (size_t i = 0; i < 400; ++i)
        emu.tick();
    if (emu.pending_key_count() != 1u) {
        std::puts("test_partner_gdp_memacc: FAIL key lost while SIO RX disabled");
        return 1;
    }
    emu.reset();

    configure_ultimate_avdc(emu, true);
    bool saw_restrict_high = false;
    bool saw_restrict_low = false;
    for (size_t i = 0; i < 100000; i++) {
        emu.tick();
        if (emu.read_port(0x36) & 0x10u)
            saw_restrict_high = true;
        else
            saw_restrict_low = true;
    }
    if (!saw_restrict_high || !saw_restrict_low) {
        std::printf("test_partner_gdp_memacc: FAIL restriction high=%d low=%d\n",
                    saw_restrict_high ? 1 : 0, saw_restrict_low ? 1 : 0);
        return 1;
    }

    // PIO-B CA5:CA6 program the SCB2675 character divider and CA7 selects
    // the GDP board's 16/24 MHz DCLK path.  Verify these are actual AVDC
    // character clocks, not render-only mode flags.
    emu.reset();
    emu.write_port(0x33, 0x07);
    emu.write_port(0x33, 0x0F); // PIO B mode 0, all outputs
    emu.write_port(0x39, 0x10); // IR pointer = 0
    const uint8_t timing_ir[] = {
        0x00, 0x03, 0x01, 0x00, 0x00, 0x03, 0x00, 0x00
    }; // 16 CCLK per line
    for (uint8_t value : timing_ir)
        emu.write_port(0x38, value);
    emu.write_port(0x32, 0x40); // CA6: C1:C0=10 -> 8 dots, 16 MHz
    emu.write_port(0x39, 0x00); // restart AVDC raster phase
    for (int i = 0; i < 4; ++i)
        emu.tick();
    if (emu.get_avdc().raster_char != 2u) { // 16/8 MHz for 1 us = 2 CCLK
        std::printf("test_partner_gdp_memacc: FAIL 16MHz AVDC phase=%u\n",
                    (unsigned)emu.get_avdc().raster_char);
        return 1;
    }
    emu.write_port(0x32, 0xC0); // same width, 24 MHz path
    emu.write_port(0x39, 0x00);
    for (int i = 0; i < 4; ++i)
        emu.tick();
    if (emu.get_avdc().raster_char != 3u) { // 24/8 MHz for 1 us = 3 CCLK
        std::printf("test_partner_gdp_memacc: FAIL 24MHz AVDC phase=%u\n",
                    (unsigned)emu.get_avdc().raster_char);
        return 1;
    }

    // ST8 carries the PAL-conditioned AVDINT- signal, not raw vertical blank.
    // It drives the GDP PIO's active-low BSTB and the optional CTC3 jumper.
    emu.reset();
    emu.write_port(0xCB, Z80CTC_CTRL_EI | Z80CTC_CTRL_MODE_COUNTER |
                         Z80CTC_CTRL_EDGE_RISING |
                         Z80CTC_CTRL_CONST_FOLLOWS |
                         Z80CTC_CTRL_CONTROL);
    emu.write_port(0xCB, 1);
    emu.mutable_avdc().irq_status = 0;
    emu.tick();
    emu.mutable_avdc().irq_status = 0x10;
    emu.tick();
    if ((emu.get_gdp_pio().pins & Z80PIO_BSTB) != 0u ||
        (emu.get_gdp_pio_port_a() & 0x60u) != 0u) {
        std::puts("test_partner_gdp_memacc: FAIL AVDINT did not drive BSTB-only wiring");
        return 1;
    }
    emu.tick();
    if (emu.get_ctc().chn[3].int_state == 0) {
        std::puts("test_partner_gdp_memacc: FAIL conditioned AVDINT did not clock CTC3");
        return 1;
    }

    // EF9367 IRQ is separately wired to ASTB and is likewise absent from the
    // PIO A data bus on the original board.
    emu.write_port(0x21, 0x40); // ready interrupt enabled
    emu.write_port(0x20, 0x00);
    for (int i = 0; i < 16; ++i)
        emu.tick();
    if ((emu.get_gdp_pio().pins & Z80PIO_ASTB) != 0u ||
        (emu.get_gdp_pio_port_a() & 0x60u) != 0u) {
        std::puts("test_partner_gdp_memacc: FAIL EF IRQ did not drive ASTB-only wiring");
        return 1;
    }

    size_t accepted = 0;
    for (size_t i = 0; i < 1024; i++) {
        if (emu.key_input('K'))
            accepted++;
    }
    const size_t pending = emu.pending_key_count();
    if (accepted > partner_gdp::KEY_FIFO_CAPACITY + 1u ||
        pending > partner_gdp::KEY_FIFO_CAPACITY + 1u ||
        accepted == 1024u)
    {
        std::printf("test_partner_gdp_memacc: FAIL keyboard accepted=%zu pending=%zu\n",
                    accepted, pending);
        return 1;
    }

    emu.reset();
    if (emu.pending_key_count() != 0u) {
        std::puts("test_partner_gdp_memacc: FAIL keyboard reset did not clear backlog");
        return 1;
    }

    // Program the GDP-local PIO exactly as the Partner ROM does, then verify
    // that EF clear-screen affects the selected write page only.
    emu.write_port(0x31, 0x07);
    emu.write_port(0x31, 0x0F);
    emu.write_port(0x30, 0x18); // 1024x512, display 0, write 0
    draw_test_pixel(emu, 100, 100);
    emu.write_port(0x30, 0x1A); // display 0, write 1
    draw_test_pixel(emu, 200, 200);

    if (page_bits(emu.get_ef9367(), 0) == 0u ||
        page_bits(emu.get_ef9367(), 1) == 0u) {
        std::puts("test_partner_gdp_memacc: FAIL did not draw on both GDP pages");
        return 1;
    }

    emu.write_port(0x20, 0x04);
    if (page_bits(emu.get_ef9367(), 0) == 0u ||
        page_bits(emu.get_ef9367(), 1) != 0u) {
        std::puts("test_partner_gdp_memacc: FAIL clear did not target write page 1 only");
        return 1;
    }

    emu.write_port(0x30, 0x18); // display 0, write 0
    emu.write_port(0x20, 0x04);
    if (page_bits(emu.get_ef9367(), 0) != 0u ||
        page_bits(emu.get_ef9367(), 1) != 0u) {
        std::puts("test_partner_gdp_memacc: FAIL both GDP pages were not cleared");
        return 1;
    }

    std::puts("test_partner_gdp_memacc: PASS");
    return 0;
}
