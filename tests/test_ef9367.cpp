#include <cstdint>
#include <cstring>
#include <cstdio>
#include <vector>

#define CHIPS_IMPL
#include "ef9367.h"
#include "ef9367_font.hpp"

namespace {

static bool pixel_on(const ef9367_t& gdp, int x, int y)
{
    if ((x < 0) || (x >= 1024) || (y < 0) || (y >= 512)) {
        return false;
    }
    const int fb_y = 511 - y;
    const uint32_t p = (uint32_t)fb_y * 1024u + (uint32_t)x;
    const uint32_t byte_ix = p >> 3;
    const uint8_t bit = (uint8_t)(1u << (p & 7u));
    return (gdp.fb[0][byte_ix] & bit) != 0;
}

static void pen_down(ef9367_t* gdp)
{
    ef9367_command(gdp, 0x00); // pen
    ef9367_command(gdp, 0x02); // down
}

static int count_lit(const ef9367_t& gdp, int x0, int y0, int x1, int y1)
{
    const int lo_x = (x0 < x1) ? x0 : x1;
    const int hi_x = (x0 > x1) ? x0 : x1;
    const int lo_y = (y0 < y1) ? y0 : y1;
    const int hi_y = (y0 > y1) ? y0 : y1;
    int n = 0;
    for (int y = lo_y; y <= hi_y; y++) {
        for (int x = lo_x; x <= hi_x; x++) {
            if (pixel_on(gdp, x, y)) {
                n++;
            }
        }
    }
    return n;
}

static uint64_t idle_pins()
{
    return EF9367_CS | EF9367_RD | EF9367_WR | EF9367_RESET |
           EF9367_FM0 | EF9367_FM1 | EF9367_SCRLM |
           EF9367_IRQ | EF9367_MW;
}

static int test_standard_vector_commands_draw_and_update_xy()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    ef9367_t gdp{};
    ef9367_init(&gdp);
    pen_down(&gdp);

    gdp.x = 100;
    gdp.y = 100;
    gdp.dx = 6;
    gdp.dy = 4;
    ef9367_command(&gdp, 0x11); // +X,+Y
    CHECK(gdp.x == 106);
    CHECK(gdp.y == 104);
    CHECK(pixel_on(gdp, 100, 100));
    CHECK(pixel_on(gdp, 106, 104));

    gdp.x = 200;
    gdp.y = 200;
    gdp.dx = 3;
    gdp.dy = 5;
    ef9367_command(&gdp, 0x13); // -X,+Y
    CHECK(gdp.x == 197);
    CHECK(gdp.y == 205);
    CHECK(pixel_on(gdp, 200, 200));
    CHECK(pixel_on(gdp, 197, 205));

    gdp.x = 100;
    gdp.y = 100;
    gdp.dx = 9;
    gdp.dy = 7;
    ef9367_command(&gdp, 0x10); // axis +X
    CHECK(gdp.x == 109);
    CHECK(gdp.y == 100);

    gdp.x = 100;
    gdp.y = 100;
    gdp.dx = 9;
    gdp.dy = 7;
    ef9367_command(&gdp, 0x12); // axis +Y
    CHECK(gdp.x == 100);
    CHECK(gdp.y == 107);

    gdp.x = 100;
    gdp.y = 100;
    gdp.dx = 9;
    gdp.dy = 7;
    ef9367_command(&gdp, 0x14); // axis -Y
    CHECK(gdp.x == 100);
    CHECK(gdp.y == 93);

    gdp.x = 100;
    gdp.y = 100;
    gdp.dx = 9;
    gdp.dy = 7;
    ef9367_command(&gdp, 0x16); // axis -X
    CHECK(gdp.x == 91);
    CHECK(gdp.y == 100);

#undef CHECK
    return fails;
}

static int test_small_vector_command_path_from_cmd_port()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    ef9367_t gdp{};
    ef9367_init(&gdp);
    pen_down(&gdp);

    gdp.x = 30;
    gdp.y = 30;
    ef9367_write(&gdp, 0x20, 0xDD); // b7=1, dx=2, dy=3, dir=0x4 (+X,-Y), non-axis

    CHECK(gdp.x == 32);
    CHECK(gdp.y == 27);
    CHECK(pixel_on(gdp, 30, 30));
    CHECK(pixel_on(gdp, 32, 27));

#undef CHECK
    return fails;
}

static int test_pen_up_moves_without_drawing()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    ef9367_t gdp{};
    ef9367_init(&gdp);
    // Default is pen-up.
    gdp.x = 50;
    gdp.y = 60;
    gdp.dx = 4;
    gdp.dy = 0;
    ef9367_command(&gdp, 0x11);
    CHECK(gdp.x == 54);
    CHECK(gdp.y == 60);
    CHECK(!pixel_on(gdp, 50, 60));
    CHECK(!pixel_on(gdp, 54, 60));

#undef CHECK
    return fails;
}

static int test_reverse_erase_clears_vector()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    ef9367_t gdp{};
    ef9367_init(&gdp);
    pen_down(&gdp);

    // Draw an oblique vector A->B.
    gdp.x = 120;
    gdp.y = 120;
    gdp.dx = 13;
    gdp.dy = 29;
    ef9367_command(&gdp, 0x11); // +X,+Y
    CHECK(count_lit(gdp, 100, 100, 200, 200) > 0);

    // Erase the same vector in reverse direction B->A.
    ef9367_command(&gdp, 0x01); // eraser selected, keep "down"
    gdp.x = 133;
    gdp.y = 149;
    gdp.dx = 13;
    gdp.dy = 29;
    ef9367_command(&gdp, 0x17); // -X,-Y

    CHECK(count_lit(gdp, 100, 100, 200, 200) == 0);

#undef CHECK
    return fails;
}

static int test_ctrl2_vector_line_styles()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    /* Patterns are anchored to the end point (X = 35, pattern position 0),
       so the 15-step line reads each pattern backwards from X = 35. */
    static constexpr bool expected[4][16] = {
        { true, true, true, true, true, true, true, true,
          true, true, true, true, true, true, true, true },
        { false, false, true, true, false, false, true, true,
          false, false, true, true, false, false, true, true },
        { false, false, false, false, true, true, true, true,
          false, false, false, false, true, true, true, true },
        { false, false, true, true, false, false, true, true,
          true, true, true, true, true, true, true, true },
    };

    for (uint8_t style = 0; style < 4; ++style) {
        ef9367_t gdp{};
        ef9367_init(&gdp);
        pen_down(&gdp);
        gdp.cr2 = style;
        gdp.x = 20;
        gdp.y = 30;
        gdp.dx = 15;
        gdp.dy = 0;
        ef9367_command(&gdp, 0x10);

        for (int i = 0; i < 16; ++i) {
            CHECK(pixel_on(gdp, 20 + i, 30) == expected[style][i]);
        }
        CHECK(gdp.x == 35);
        CHECK(gdp.y == 30);
    }

#undef CHECK
    return fails;
}

static int test_command_busy_timing()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    ef9367_t gdp{};
    ef9367_init(&gdp);
    pen_down(&gdp);

    gdp.dx = 0;
    gdp.dy = 0;
    ef9367_command(&gdp, 0x11);
    CHECK(gdp.busy_ticks == 14u); // ceil((2 sync + 2 init + 1 dot) CK * 8/3)
    const uint32_t dot_busy_ticks = gdp.busy_ticks;
    CHECK((ef9367_read(&gdp, 0x2F) & 0x04u) == 0u);

    uint64_t pins = idle_pins();
    for (uint32_t i = 0; i < 13u; ++i) {
        pins = ef9367_tick(&gdp, pins);
        CHECK((ef9367_read(&gdp, 0x2F) & 0x04u) == 0u);
    }
    pins = ef9367_tick(&gdp, pins);
    CHECK((ef9367_read(&gdp, 0x2F) & 0x04u) != 0u);

    ef9367_reset(&gdp);
    gdp.dx = 7;
    gdp.dy = 2;
    ef9367_command(&gdp, 0x11);
    CHECK(gdp.busy_ticks == 32u); // (4 overhead + 8 dots) CK * 8/3
    const uint32_t short_vector_busy_ticks = gdp.busy_ticks;

    ef9367_reset(&gdp);
    gdp.dx = 100;
    gdp.dy = 10;
    ef9367_command(&gdp, 0x11);
    CHECK(gdp.busy_ticks == 280u); // (4 overhead + 101 dots) CK * 8/3
    const uint32_t long_vector_busy_ticks = gdp.busy_ticks;

    ef9367_reset(&gdp);
    gdp.ch_size = 0x11;
    ef9367_write(&gdp, 0x20, 0x41);
    CHECK(gdp.busy_ticks == 128u); // 6P * 8Q = 48 CK
    const uint32_t character_busy_ticks = gdp.busy_ticks;

    ef9367_reset(&gdp);
    pins = ef9367_tick(&gdp, idle_pins());
    CHECK(gdp.ck_phase == 3u);
    gdp.ch_size = 0x11;
    ef9367_write(&gdp, 0x20, 0x41);
    CHECK(gdp.busy_ticks == 127u); // same 48 CK, starting 3/8 CK into a cycle

    ef9367_reset(&gdp);
    ef9367_command(&gdp, 0x04);
    CHECK(gdp.busy_ticks == 169472u); // to line 37, then a complete 625-line frame

    ef9367_reset(&gdp);
    gdp.mode_512_lines = false;
    ef9367_command(&gdp, 0x04);
    CHECK(gdp.busy_ticks == 89344u); // one field in non-interlaced format

    ef9367_reset(&gdp);
    gdp.scan_ctr = 37u * 96u - 1u;
    ef9367_command(&gdp, 0x04);
    CHECK(gdp.busy_ticks == 160003u); // one CK to VB falling, then two fields

    ef9367_reset(&gdp);
    gdp.cr1 = 0x02; // pen-selected screen scan fills the selected page
    ef9367_command(&gdp, 0x0C);
    CHECK(gdp.fb[0][0] == 0xFFu);
    CHECK(gdp.fb[0][sizeof(gdp.fb[0]) - 1u] == 0xFFu);
    CHECK(gdp.busy_ticks == 169472u);
    const uint32_t clear_busy_ticks = gdp.busy_ticks;
    CHECK(dot_busy_ticks < short_vector_busy_ticks);
    CHECK(short_vector_busy_ticks < character_busy_ticks);
    CHECK(character_busy_ticks < long_vector_busy_ticks);
    CHECK(long_vector_busy_ticks < clear_busy_ticks);

#undef CHECK
    return fails;
}

static int test_xor_mode_toggles_pen_and_eraser_plots()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    ef9367_t gdp{};
    ef9367_init(&gdp);
    pen_down(&gdp);
    gdp.xor_mode = true;

    gdp.x = 40;
    gdp.y = 40;
    gdp.dx = 6;
    gdp.dy = 4;
    ef9367_command(&gdp, 0x11);
    CHECK(count_lit(gdp, 30, 30, 60, 60) > 0);

    // Same draw in XOR mode with pen toggles pixels back off.
    gdp.x = 40;
    gdp.y = 40;
    gdp.dx = 6;
    gdp.dy = 4;
    ef9367_command(&gdp, 0x11);
    CHECK(count_lit(gdp, 30, 30, 60, 60) == 0);

    // The board-level XOR operation also applies when the GDP's eraser is
    // selected. Seed a non-uniform background so this checks exact inversion,
    // not merely drawing onto a blank raster.
    for (size_t i = 0; i < sizeof(gdp.fb[0]); ++i)
        gdp.fb[0][i] = (uint8_t)(i * 37u + (i >> 3));
    const std::vector<uint8_t> original(gdp.fb[0],
                                        gdp.fb[0] + sizeof(gdp.fb[0]));
    ef9367_command(&gdp, 0x01); // eraser
    gdp.x = 40;
    gdp.y = 40;
    gdp.dx = 6;
    gdp.dy = 4;
    ef9367_command(&gdp, 0x11);
    CHECK(std::memcmp(gdp.fb[0], original.data(), original.size()) != 0);

    // A second identical eraser plot restores every background byte.
    gdp.x = 40;
    gdp.y = 40;
    gdp.dx = 6;
    gdp.dy = 4;
    ef9367_command(&gdp, 0x11);
    CHECK(std::memcmp(gdp.fb[0], original.data(), original.size()) == 0);

#undef CHECK
    return fails;
}

static int test_xy_persists_across_control_changes_and_vectors()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    ef9367_t gdp{};
    ef9367_init(&gdp);
    pen_down(&gdp);
    gdp.x = 100;
    gdp.y = 100;
    gdp.dx = 4;
    gdp.dy = 3;
    ef9367_command(&gdp, 0x11);
    CHECK(gdp.x == 104u && gdp.y == 103u);

    // Board XOR drawing mode and CTRL1 pen-selection commands do not address X/Y.
    ef9367_set_board_inputs(&gdp, idle_pins() | EF9367_XORM);
    CHECK(gdp.xor_mode);
    CHECK(gdp.x == 104u && gdp.y == 103u);
    ef9367_command(&gdp, 0x01); // eraser
    CHECK(gdp.x == 104u && gdp.y == 103u);
    ef9367_command(&gdp, 0x00); // pen
    CHECK(gdp.x == 104u && gdp.y == 103u);

    // Do not rewrite X/Y: the next vector starts at the previous endpoint.
    gdp.dx = 2;
    gdp.dy = 1;
    ef9367_command(&gdp, 0x15); // +X,-Y
    CHECK(gdp.x == 106u && gdp.y == 102u);
    CHECK(!pixel_on(gdp, 104, 103)); // XOR toggled the preserved start point
    CHECK(pixel_on(gdp, 106, 102));

#undef CHECK
    return fails;
}

static int test_zero_delta_oblique_vectors_match_axis_commands()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    static constexpr uint8_t directions[] = {0x00, 0x02, 0x04, 0x06};
    for (uint8_t direction : directions) {
        for (uint8_t control1 = 0; control1 < 4; ++control1) {
            for (uint8_t line_style = 0; line_style < 4; ++line_style) {
                for (int xor_mode = 0; xor_mode < 2; ++xor_mode) {
                    for (int zero_delta = 0; zero_delta < 2; ++zero_delta) {
                        ef9367_t oblique{};
                        ef9367_t axis{};
                        ef9367_init(&oblique);
                        ef9367_init(&axis);
                        for (size_t i = 0; i < sizeof(oblique.fb[0]); ++i)
                            oblique.fb[0][i] = (uint8_t)(i * 29u + (i >> 2));
                        std::memcpy(axis.fb, oblique.fb, sizeof(oblique.fb));

                        oblique.cr1 = axis.cr1 = control1;
                        oblique.cr2 = axis.cr2 = line_style;
                        oblique.xor_mode = axis.xor_mode = xor_mode != 0;
                        oblique.x = axis.x = 512u;
                        oblique.y = axis.y = 256u;
                        oblique.dx = axis.dx = zero_delta == 0 ? 0u : 11u;
                        oblique.dy = axis.dy = zero_delta == 0 ? 11u : 0u;

                        const uint8_t oblique_command =
                            (uint8_t)(0x11u | direction);
                        uint8_t axis_command = 0;
                        if (zero_delta == 0) {
                            axis_command = (direction & 0x04u) ? 0x14u : 0x12u;
                        } else {
                            axis_command = (direction & 0x02u) ? 0x16u : 0x10u;
                        }
                        ef9367_command(&oblique, oblique_command);
                        ef9367_command(&axis, axis_command);

                        CHECK(oblique.x == axis.x);
                        CHECK(oblique.y == axis.y);
                        CHECK(oblique.busy_ticks == axis.busy_ticks);
                        CHECK(std::memcmp(oblique.fb, axis.fb,
                                          sizeof(oblique.fb)) == 0);
                    }
                }
            }
        }
    }

#undef CHECK
    return fails;
}

static int test_home_and_block_commands()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    ef9367_t gdp{};
    ef9367_init(&gdp);
    pen_down(&gdp);

    gdp.x = 123;
    gdp.y = 77;
    ef9367_command(&gdp, 0x05);
    CHECK(gdp.x == 0);
    CHECK(gdp.y == 0);

    gdp.x = 10;
    gdp.y = 20;
    gdp.ch_size = 0x11; // P=1, Q=1
    ef9367_command(&gdp, 0x0A); // 5P x 8Q solid character block
    CHECK(gdp.x == 16); // five drawn columns plus normal one-column spacing
    CHECK(gdp.y == 20);
    CHECK(count_lit(gdp, 10, 20, 14, 27) == 40);

    ef9367_command(&gdp, 0x05);
    ef9367_command(&gdp, 0x04); // clear current page
    gdp.y = 20;
    ef9367_command(&gdp, 0x0B); // 4x4 block
    CHECK(gdp.x == 4);
    CHECK(gdp.y == 20);
    CHECK(count_lit(gdp, 0, 20, 3, 23) == 16);

#undef CHECK
    return fails;
}

static int test_extended_vectors_and_bresenham()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    struct endpoint { uint16_t x; uint16_t y; };
    static constexpr endpoint expected[8] = {
        { 107, 100 }, { 107, 107 }, { 100, 107 }, { 93, 107 },
        { 100, 93 },  { 107, 93 },  { 93, 100 },  { 93, 93 }
    };
    for (uint8_t i = 0; i < 8; ++i) {
        ef9367_t gdp{};
        ef9367_init(&gdp);
        pen_down(&gdp);
        gdp.x = 100;
        gdp.y = 100;
        gdp.dx = 7;
        gdp.dy = 3;
        ef9367_command(&gdp, (uint8_t)(0x18u + i));
        CHECK(gdp.x == expected[i].x);
        CHECK(gdp.y == expected[i].y);
        CHECK(pixel_on(gdp, 100, 100));
        CHECK(pixel_on(gdp, expected[i].x, expected[i].y));
    }

    ef9367_t line{};
    ef9367_init(&line);
    pen_down(&line);
    line.x = 10;
    line.y = 10;
    line.dx = 6;
    line.dy = 4;
    ef9367_command(&line, 0x11);
    static constexpr endpoint bresenham[] = {
        {10,10}, {11,11}, {12,11}, {13,12}, {14,13}, {15,13}, {16,14}
    };
    CHECK(count_lit(line, 10, 10, 16, 14) == 7);
    for (const endpoint& p : bresenham)
        CHECK(pixel_on(line, p.x, p.y));

    /* Line patterns are anchored to the vector's end point. A right-to-left
       dotted line from X = 35 to X = 20 therefore starts with two dots off
       (15 and 14 steps from the end) and ends with X = 21 and 20 on. */
    ef9367_clear_framebuffers(&line);
    line.cr2 = 1;
    line.x = 35;
    line.y = 20;
    line.dx = 15;
    line.dy = 0;
    ef9367_command(&line, 0x16);
    CHECK(!pixel_on(line, 35, 20));
    CHECK(!pixel_on(line, 34, 20));
    CHECK(pixel_on(line, 33, 20));
    CHECK(pixel_on(line, 32, 20));
    CHECK(pixel_on(line, 21, 20));
    CHECK(pixel_on(line, 20, 20));

#undef CHECK
    return fails;
}

static int test_character_orientations()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    for (uint8_t orientation = 0; orientation < 4; ++orientation) {
        ef9367_t gdp{};
        ef9367_init(&gdp);
        pen_down(&gdp);
        gdp.ch_size = 0x11;
        gdp.cr2 = (uint8_t)(orientation << 2);
        gdp.x = 20;
        gdp.y = 20;
        ef9367_command(&gdp, 0x0A);
        if (orientation == 0) {
            CHECK(pixel_on(gdp, 20, 20));
            CHECK(pixel_on(gdp, 24, 27));
            CHECK(gdp.x == 26 && gdp.y == 20);
        } else if (orientation == 1) {
            CHECK(pixel_on(gdp, 20, 20));
            CHECK(pixel_on(gdp, 31, 27));
            CHECK(gdp.x == 26 && gdp.y == 20);
        } else if (orientation == 2) {
            CHECK(pixel_on(gdp, 20, 20));
            CHECK(pixel_on(gdp, 13, 24));
            CHECK(gdp.x == 20 && gdp.y == 26);
        } else {
            CHECK(pixel_on(gdp, 20, 20));
            CHECK(pixel_on(gdp, 13, 31));
            CHECK(gdp.x == 20 && gdp.y == 26);
        }
    }

#undef CHECK
    return fails;
}

static int test_status_interrupt_lightpen_and_memory_request()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    ef9367_t gdp{};
    ef9367_init(&gdp);
    gdp.cr1 = 0x40;
    ef9367_command(&gdp, 0x00);
    uint64_t pins = idle_pins();
    while (gdp.busy_ticks)
        pins = ef9367_tick(&gdp, pins);
    CHECK((ef9367_read(&gdp, 0x2F) & 0xC0u) == 0xC0u);
    CHECK((pins & EF9367_IRQ) == 0u);
    CHECK((ef9367_read(&gdp, 0x20) & 0xC0u) == 0xC0u);
    CHECK((ef9367_read(&gdp, 0x2F) & 0xF0u) == 0u);

    ef9367_reset(&gdp);
    gdp.cr1 = 0x20;
    gdp.vblank = false;
    gdp.previous_vblank = false;
    gdp.scan_ctr = 293u * 96u - 1u;
    gdp.ck_phase = 7;
    pins = ef9367_tick(&gdp, idle_pins());
    CHECK((ef9367_read(&gdp, 0x2F) & 0xA0u) == 0xA0u);
    CHECK((pins & EF9367_IRQ) == 0u);

    ef9367_reset(&gdp);
    gdp.cr1 = 0x10;
    gdp.vblank = false;
    gdp.previous_vblank = false;
    gdp.scan_ctr = 40u * 96u + 10u;
    ef9367_command(&gdp, 0x09);
    CHECK((ef9367_read(&gdp, 0x2F) & 0x01u) == 0u);
    pins = ef9367_tick(&gdp, idle_pins() | EF9367_LPCK);
    CHECK((ef9367_read(&gdp, 0x2F) & 0x91u) == 0x91u);
    CHECK((ef9367_read(&gdp, 0x2C) & 0x01u) != 0u);
    CHECK((ef9367_read(&gdp, 0x2C) & 0x01u) == 0u);

    ef9367_reset(&gdp);
    gdp.cr1 = 0x40u; /* enable READY interrupt */
    gdp.scan_ctr = 37u * 96u + 23u; /* first occupied display CK */
    gdp.vblank = false;
    gdp.previous_vblank = false;
    ef9367_command(&gdp, 0x0F);
    CHECK(!gdp.ready);
    CHECK((ef9367_read(&gdp, 0x2F) & 0x04u) == 0u);

    /* ALL remains low for 64 display-memory cycles. The request must wait
       until phase 87, then hold active-low MW for one complete EF CK. */
    pins = idle_pins();
    unsigned waited_ck = 0u;
    for (int i = 0; i < 400 && (pins & EF9367_MW) != 0u; ++i) {
        const uint16_t previous_scan = gdp.scan_ctr;
        pins = ef9367_tick(&gdp, pins);
        if (gdp.scan_ctr != previous_scan)
            waited_ck++;
        CHECK((ef9367_read(&gdp, 0x2F) & 0x04u) == 0u);
    }
    CHECK(waited_ck == 64u);
    CHECK((pins & EF9367_MW) == 0u);
    CHECK(!gdp.ready);

    unsigned active_ck = 0u;
    for (int i = 0; i < 16 && (pins & EF9367_MW) == 0u; ++i) {
        const uint16_t previous_scan = gdp.scan_ctr;
        pins = ef9367_tick(&gdp, pins);
        if (gdp.scan_ctr != previous_scan)
            active_ck++;
    }
    CHECK(active_ck == 1u);
    CHECK((pins & EF9367_MW) != 0u);
    CHECK(gdp.ready);
    CHECK((ef9367_read(&gdp, 0x2F) & 0xC4u) == 0xC4u);
    CHECK((pins & EF9367_IRQ) == 0u);

    gdp.cr1 = 0x04;
    pins = ef9367_tick(&gdp, idle_pins());
    CHECK((pins & EF9367_BLANK) != 0u);

    ef9367_reset(&gdp);
    pen_down(&gdp);
    gdp.x = 1024;
    gdp.y = 10;
    CHECK((ef9367_read(&gdp, 0x2F) & 0x08u) != 0u);
    gdp.cr1 |= 0x08;
    gdp.dx = 0;
    gdp.dy = 0;
    ef9367_command(&gdp, 0x11);
    CHECK(pixel_on(gdp, 0, 10));

#undef CHECK
    return fails;
}

static int test_raster_formats()
{
    // Count actual CK edges, sync pulses and unblanked video words.
    for (unsigned format = 0; format < 4; ++format) {
        ef9367_t gdp{};
        ef9367_init(&gdp);
        const auto pins = (idle_pins() & ~(EF9367_FM0 | EF9367_FM1)) |
            ((format & 1) ? EF9367_FM0 : 0) | ((format & 2) ? EF9367_FM1 : 0);
        ef9367_set_board_inputs(&gdp, pins);
        const bool short_field = format == 1 || format == 2;
        const unsigned lines = short_field ? 262 : 312;
        const unsigned active = short_field ? 208 : 256;
        for (unsigned field = 0; field < 2; ++field) {
            unsigned clocks = 0, visible = 0, hsync = 0, vsync = 0;
            do {
                const uint64_t out = ef9367_tick_idle(&gdp, pins);
                if (gdp.ck_phase >= 3) continue;
                ++clocks;
                visible += !(out & EF9367_BLANK);
                hsync += bool(out & EF9367_HSYNC);
                vsync += bool(out & EF9367_VSYNC);
                if (!(out & EF9367_VSYNC) && bool(out & EF9367_SYNC) != bool(out & EF9367_HSYNC))
                    return 1;
                if (gdp.scan_ctr == 0) break;
            } while (clocks < 31000);
            const unsigned total = lines + (field && (format & 1));
            const unsigned vertical = 240 - (format & 1 ? (field ? -1 : 1) : 0);
            if (clocks != total * 96 || visible != active * 64 || hsync != total * 8 ||
                vsync != vertical) {
                std::printf("FAIL format=%u field=%u CK=%u visible=%u H=%u V=%u\n",
                            format, field, clocks, visible, hsync, vsync);
                return 1;
            }
        }
    }
    return 0;
}

static int test_partner_control_and_vblank_pins()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
    ef9367_t gdp{};
    ef9367_init(&gdp);
    uint64_t pins = EF9367_CS | EF9367_RD | EF9367_WR | EF9367_RESET |
                    EF9367_RBNK | EF9367_WBNK | EF9367_XORM |
                    EF9367_FM0 | EF9367_FM1;
    pins = ef9367_tick(&gdp, pins);
    CHECK(gdp.read_bank == 1);
    CHECK(gdp.write_bank == 1);
    CHECK(gdp.xor_mode);
    CHECK(gdp.mode_512_lines);

    const uint16_t scan_before_inputs = gdp.scan_ctr;
    const uint8_t phase_before_inputs = gdp.ck_phase;
    ef9367_set_board_inputs(&gdp, EF9367_RESET | EF9367_RBNK);
    CHECK(gdp.read_bank == 1);
    CHECK(gdp.write_bank == 0);
    CHECK(gdp.scan_ctr == scan_before_inputs);
    CHECK(gdp.ck_phase == phase_before_inputs);

    pins |= EF9367_SCROLL_LOAD;
    pins &= ~EF9367_SCRLM;
    EF9367_SET_DATA(pins, 0xF8);
    pins = ef9367_tick(&gdp, pins);
    CHECK(gdp.scroll_latch == 0xF8);
    CHECK(gdp.scroll_offset == -8);
    pins = (pins & ~EF9367_SCROLL_LOAD) | EF9367_SCRLM;
    pins = ef9367_tick(&gdp, pins);
    CHECK(gdp.scroll_offset == 0);

    bool saw_vblank = false;
    bool saw_visible = false;
    pins &= ~EF9367_SCRLM;
    for (int i = 0; i < 10000; ++i) {
        pins = ef9367_tick(&gdp, pins);
        saw_vblank = saw_vblank || ((pins & EF9367_VBLANK) != 0);
        saw_visible = saw_visible || ((pins & EF9367_VBLANK) == 0);
    }
    CHECK(saw_vblank);
    CHECK(saw_visible);
#undef CHECK
    return fails;
}

static int test_idle_tick_matches_generic_tick()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
    ef9367_t generic{};
    ef9367_t idle{};
    ef9367_init(&generic);
    ef9367_init(&idle);
    const uint64_t inputs = idle_pins() | EF9367_RBNK | EF9367_WBNK;
    ef9367_set_board_inputs(&generic, inputs);
    ef9367_set_board_inputs(&idle, inputs);

    generic.cr1 = idle.cr1 = 0x60u; // VBLANK and READY interrupts
    generic.scan_ctr = idle.scan_ctr = 37u * 96u + 23u;
    generic.vblank = idle.vblank = false;
    generic.previous_vblank = idle.previous_vblank = false;
    ef9367_command(&generic, 0x0Fu); // exercise the deferred memory cycle
    ef9367_command(&idle, 0x0Fu);

    uint64_t generic_pins = inputs;
    uint64_t idle_tick_pins = inputs;
    for (int tick = 0; tick < 200000; ++tick) {
        if (tick == 1000 || tick == 90000) {
            ef9367_write(&generic, 0x21u, 0x60u);
            ef9367_write(&idle, 0x21u, 0x60u);
            ef9367_command(&generic, 0x00u);
            ef9367_command(&idle, 0x00u);
        }
        generic_pins = ef9367_tick(&generic, generic_pins);
        idle_tick_pins = ef9367_tick_idle(&idle, idle_tick_pins);
        if ((tick & 0xFF) == 0) {
            CHECK(generic_pins == idle_tick_pins);
            CHECK(std::memcmp(&generic, &idle, sizeof(generic)) == 0);
        }
    }
    CHECK(generic_pins == idle_tick_pins);
    CHECK(std::memcmp(&generic, &idle, sizeof(generic)) == 0);
#undef CHECK
    return fails;
}

/* Independent statement of the end-anchored pattern rule: `remaining` is the
   number of steps from a dot to the vector's end point. */
static bool expected_pattern_on(int style, int remaining)
{
    const int p = remaining & 15;
    switch (style) {
        case 1: return (p & 3) < 2;                       // 2 on, 2 off
        case 2: return (p & 7) < 4;                       // 4 on, 4 off
        case 3: return (p < 10) || (p == 12) || (p == 13); // 10/2/2/2
        default: return true;                             // continuous
    }
}

static int test_reference_program_dotted_line_alignment()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d (dX=%d): %s\n", __FILE__, __LINE__, dx, #c); ++fails; } } while (0)

    /* The routine that renders a dotted line from X to X+dX correctly on the
       real Partner: erase the span, draw the dotted line right to left from
       X+dX back to X, then move forward to X+dX with the pen up. It must
       light the dots the old emulator drew left to right from X. */
    for (const int dx : {5, 6, 7, 8, 15, 16, 30}) {
        ef9367_t gdp{};
        ef9367_init(&gdp);
        const int x0 = 100;
        const int y0 = 40;

        // Light the span first so the erase step is observable.
        pen_down(&gdp);
        gdp.x = x0;
        gdp.y = y0;
        gdp.dx = (uint8_t)dx;
        gdp.dy = 0;
        ef9367_command(&gdp, 0x10);
        gdp.x = x0;

        ef9367_command(&gdp, 0x01); // eraser, still down
        gdp.cr2 = 0;
        ef9367_command(&gdp, 0x10); // erase X -> X+dX
        ef9367_command(&gdp, 0x00); // pen
        gdp.cr2 = 1;
        ef9367_command(&gdp, 0x16); // dotted X+dX -> X
        ef9367_command(&gdp, 0x03); // pen up
        gdp.cr2 = 0;
        ef9367_command(&gdp, 0x10); // move X -> X+dX

        CHECK(gdp.x == x0 + dx);
        CHECK(gdp.y == y0);
        for (int i = 0; i <= dx; ++i)
            CHECK(pixel_on(gdp, x0 + i, y0) == ((i & 3) < 2));
        CHECK(!pixel_on(gdp, x0 - 1, y0));
        CHECK(!pixel_on(gdp, x0 + dx + 1, y0));
    }

#undef CHECK
    return fails;
}

static int test_dotted_line_left_to_right_is_end_anchored()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    ef9367_t gdp{};
    ef9367_init(&gdp);
    pen_down(&gdp);
    gdp.cr2 = 1;
    gdp.x = 200;
    gdp.y = 60;
    gdp.dx = 6;
    gdp.dy = 0;
    ef9367_command(&gdp, 0x10);

    CHECK(!pixel_on(gdp, 200, 60));
    CHECK(pixel_on(gdp, 201, 60));
    CHECK(pixel_on(gdp, 202, 60));
    CHECK(!pixel_on(gdp, 203, 60));
    CHECK(!pixel_on(gdp, 204, 60));
    CHECK(pixel_on(gdp, 205, 60));
    CHECK(pixel_on(gdp, 206, 60));
    CHECK(count_lit(gdp, 199, 60, 207, 60) == 4);
    CHECK(gdp.x == 206);
    CHECK(gdp.y == 60);

#undef CHECK
    return fails;
}

static int test_patterned_oblique_vectors_always_plot_end_point()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d (style=%d cmd=%02X dX=%d dY=%d): %s\n", __FILE__, __LINE__, style, (unsigned)cmd, dx, dy, #c); ++fails; } } while (0)

    static constexpr uint8_t cmds[4] = { 0x11, 0x13, 0x15, 0x17 };
    static constexpr int signs_x[4] = { +1, -1, +1, -1 };
    static constexpr int signs_y[4] = { +1, +1, -1, -1 };
    const int x0 = 500;
    const int y0 = 250;

    for (int style = 1; style <= 3; ++style) {
        for (int q = 0; q < 4; ++q) {
            const uint8_t cmd = cmds[q];
            for (int dx = 0; dx <= 20; ++dx) {
                for (const int dy : {0, 1, 3, 6, 7, 12, 20}) {
                    ef9367_t gdp{};
                    ef9367_init(&gdp);
                    pen_down(&gdp);
                    gdp.cr2 = (uint8_t)style;
                    gdp.x = x0;
                    gdp.y = y0;
                    gdp.dx = (uint8_t)dx;
                    gdp.dy = (uint8_t)dy;
                    ef9367_command(&gdp, cmd);

                    const int x1 = x0 + signs_x[q] * dx;
                    const int y1 = y0 + signs_y[q] * dy;
                    const int steps = (dx > dy) ? dx : dy;
                    CHECK(gdp.x == x1);
                    CHECK(gdp.y == y1);
                    CHECK(pixel_on(gdp, x1, y1));
                    if (steps > 0) {
                        CHECK(pixel_on(gdp, x0, y0) ==
                              expected_pattern_on(style, steps));
                    }
                }
            }
        }
    }

#undef CHECK
    return fails;
}

static int test_small_vectors_follow_end_anchored_patterns()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    /* Every small vector draws exactly what the matching standard vector
       (same dX, dY and direction bits) draws, for every line style. */
    for (uint8_t style = 0; style < 4; ++style) {
        for (uint8_t low = 0; low < 8; ++low) {
            for (uint8_t dx = 0; dx < 4; ++dx) {
                for (uint8_t dy = 0; dy < 4; ++dy) {
                    ef9367_t small{};
                    ef9367_t standard{};
                    ef9367_init(&small);
                    ef9367_init(&standard);
                    pen_down(&small);
                    pen_down(&standard);
                    small.cr2 = standard.cr2 = style;
                    small.x = standard.x = 300;
                    small.y = standard.y = 200;
                    standard.dx = dx;
                    standard.dy = dy;

                    ef9367_command(&small, (uint8_t)(0x80u | (dx << 5) |
                                                     (dy << 3) | low));
                    ef9367_command(&standard, (uint8_t)(0x10u | low));

                    CHECK(small.x == standard.x);
                    CHECK(small.y == standard.y);
                    CHECK(std::memcmp(small.fb[0], standard.fb[0],
                                      sizeof(small.fb[0])) == 0);
                }
            }
        }
    }

    /* Explicit case: a 3-dot dotted small vector to +X (E0h) from X = 40
       leaves X = 40 and 41 off and lights X = 42 and the end point 43. */
    ef9367_t gdp{};
    ef9367_init(&gdp);
    pen_down(&gdp);
    gdp.cr2 = 1;
    gdp.x = 40;
    gdp.y = 70;
    ef9367_command(&gdp, 0xE0);
    CHECK(!pixel_on(gdp, 40, 70));
    CHECK(!pixel_on(gdp, 41, 70));
    CHECK(pixel_on(gdp, 42, 70));
    CHECK(pixel_on(gdp, 43, 70));
    CHECK(gdp.x == 43);

#undef CHECK
    return fails;
}

static int test_line_style_does_not_change_geometry_or_timing()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d (cmd=%02X style=%d): %s\n", __FILE__, __LINE__, (unsigned)cmd, (int)style, #c); ++fails; } } while (0)

    struct vector_case { uint8_t cmd; uint8_t dx; uint8_t dy; int dots; };
    static constexpr vector_case cases[] = {
        { 0x10, 13, 0, 14 },  // axis +X
        { 0x14, 0, 9, 10 },   // axis -Y
        { 0x11, 13, 5, 14 },  // oblique +X/+Y
        { 0x17, 4, 11, 12 },  // oblique -X/-Y
        { 0xDD, 0, 0, 4 },    // small oblique dX=2 dY=3, +X/-Y
    };

    for (const vector_case &c : cases) {
        uint8_t cmd = c.cmd;
        uint8_t style = 0;
        ef9367_t reference{};
        ef9367_init(&reference);
        pen_down(&reference);
        reference.x = 400;
        reference.y = 300;
        reference.dx = c.dx;
        reference.dy = c.dy;
        ef9367_command(&reference, cmd);

        // Continuous lines light every dot, including both end points.
        CHECK(count_lit(reference, 380, 280, 420, 320) == c.dots);
        CHECK(pixel_on(reference, 400, 300));
        CHECK(pixel_on(reference, reference.x, reference.y));

        for (style = 1; style < 4; ++style) {
            ef9367_t gdp{};
            ef9367_init(&gdp);
            pen_down(&gdp);
            gdp.cr2 = style;
            gdp.x = 400;
            gdp.y = 300;
            gdp.dx = c.dx;
            gdp.dy = c.dy;
            ef9367_command(&gdp, cmd);
            CHECK(gdp.x == reference.x);
            CHECK(gdp.y == reference.y);
            CHECK(gdp.busy_ticks == reference.busy_ticks);
        }
    }

#undef CHECK
    return fails;
}

/* Select 1024x512 or 1024x256 and load the board scroll latch through the
   same board inputs the Partner drives (FM0/FM1, SCROLL_LOAD, SCRLM). */
static void set_format_and_scroll(ef9367_t* gdp, bool lines_512, int scroll,
                                  bool scroll_enabled = true)
{
    uint64_t pins = EF9367_RESET | EF9367_SCROLL_LOAD;
    if (lines_512)
        pins |= EF9367_FM0 | EF9367_FM1;
    if (!scroll_enabled)
        pins |= EF9367_SCRLM;
    EF9367_SET_DATA(pins, (uint8_t)scroll);
    ef9367_set_board_inputs(gdp, pins);
}

static void plot_dot(ef9367_t* gdp, int x, int y)
{
    gdp->x = (uint16_t)x;
    gdp->y = (uint16_t)y;
    gdp->dx = 0;
    gdp->dy = 0;
    ef9367_command(gdp, 0x10); // zero-length vector writes one dot
}

/* Display rows (0..511, top to bottom) on which column x is lit. */
static std::vector<int> displayed_rows_at(const ef9367_t& gdp, int x)
{
    std::vector<int> rows;
    for (int screen_row = 0; screen_row < 512; ++screen_row) {
        const int fb_row = ef9367_display_row(&gdp, screen_row);
        const uint8_t byte = gdp.fb[gdp.read_bank & 1u][fb_row * 128 + x / 8];
        if (byte & (1u << (x & 7)))
            rows.push_back(screen_row);
    }
    return rows;
}

/* The display rows that show display line `line` (two rows in 1024x256). */
static std::vector<int> rows_of_line(bool lines_512, int line)
{
    if (lines_512)
        return { line };
    return { 2 * line, 2 * line + 1 };
}

static constexpr int scroll_offsets[] = { 0, 1, 8, 37, 127, -1, -8, -128 };

static int test_scrolled_drawing_lands_on_its_logical_line()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d (%s s=%d y=%d): %s\n", __FILE__, __LINE__, lines_512 ? "512" : "256", s, y, #c); ++fails; } } while (0)

    /* Drawing and display apply the same scroll offset, so a dot drawn at
       logical line y always appears on display line top - y. */
    for (const bool lines_512 : { false, true }) {
        const int lines = lines_512 ? 512 : 256;
        for (const int s : scroll_offsets) {
            for (const int y : { 0, 1, 100, lines - 2, lines - 1 }) {
                ef9367_t gdp{};
                ef9367_init(&gdp);
                set_format_and_scroll(&gdp, lines_512, s);
                pen_down(&gdp);
                plot_dot(&gdp, 10, y);
                CHECK(gdp.scroll_offset == s);
                CHECK(displayed_rows_at(gdp, 10) ==
                      rows_of_line(lines_512, lines - 1 - y));
            }
        }
    }

#undef CHECK
    return fails;
}

static int test_scrolled_top_line_is_displayed_at_the_top()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    /* The reported game case: scroll down by 8 in 1024x256, then draw the
       newly exposed line at the top. It must appear on display rows 0-1,
       not near the bottom (rows 504-505 before the fix). */
    ef9367_t gdp{};
    ef9367_init(&gdp);
    set_format_and_scroll(&gdp, false, 8);
    pen_down(&gdp);
    gdp.x = 0;
    gdp.y = 255;
    gdp.dx = 99;
    gdp.dy = 0;
    ef9367_command(&gdp, 0x10);

    for (const int x : { 0, 50, 99 })
        CHECK(displayed_rows_at(gdp, x) == std::vector<int>({ 0, 1 }));
    CHECK(displayed_rows_at(gdp, 100).empty());

#undef CHECK
    return fails;
}

static int test_scroll_change_moves_existing_content()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d (%s s=%d y=%d): %s\n", __FILE__, __LINE__, lines_512 ? "512" : "256", s, y, #c); ++fails; } } while (0)

    /* Content drawn unscrolled moves down by exactly s lines when the
       offset changes, wrapping from the bottom edge to the top. */
    for (const bool lines_512 : { false, true }) {
        const int lines = lines_512 ? 512 : 256;
        for (const int s : scroll_offsets) {
            for (const int y : { 0, 3, 120, lines - 1 }) {
                ef9367_t gdp{};
                ef9367_init(&gdp);
                set_format_and_scroll(&gdp, lines_512, 0);
                pen_down(&gdp);
                plot_dot(&gdp, 20, y);
                set_format_and_scroll(&gdp, lines_512, s);
                const int line = ((lines - 1 - y) + s) & (lines - 1);
                CHECK(displayed_rows_at(gdp, 20) == rows_of_line(lines_512, line));
            }
        }
    }

    /* Explicit wrap: the bottom line (y = 0) scrolled down by 3 reaches
       display line 2. */
    {
        const bool lines_512 = false;
        const int s = 3;
        const int y = 0;
        ef9367_t gdp{};
        ef9367_init(&gdp);
        set_format_and_scroll(&gdp, lines_512, 0);
        pen_down(&gdp);
        plot_dot(&gdp, 30, y);
        set_format_and_scroll(&gdp, lines_512, s);
        CHECK(displayed_rows_at(gdp, 30) == std::vector<int>({ 4, 5 }));
    }

#undef CHECK
    return fails;
}

static int test_display_mapping_covers_every_row()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d (%s s=%d): %s\n", __FILE__, __LINE__, lines_512 ? "512" : "256", s, #c); ++fails; } } while (0)

    /* Every display row shows a valid framebuffer row; in 1024x256 each
       framebuffer row fills two adjacent display rows, in 1024x512 one. */
    for (const bool lines_512 : { false, true }) {
        const int lines = lines_512 ? 512 : 256;
        for (const int s : scroll_offsets) {
            ef9367_t gdp{};
            ef9367_init(&gdp);
            set_format_and_scroll(&gdp, lines_512, s);
            std::vector<int> uses((size_t)lines, 0);
            bool in_range = true;
            for (int screen_row = 0; screen_row < 512; ++screen_row) {
                const int fb_row = ef9367_display_row(&gdp, screen_row);
                if (fb_row < 0 || fb_row >= lines) {
                    in_range = false;
                    continue;
                }
                ++uses[(size_t)fb_row];
                if (!lines_512 && (screen_row & 1))
                    CHECK(fb_row == ef9367_display_row(&gdp, screen_row - 1));
            }
            CHECK(in_range);
            bool even_coverage = true;
            for (const int n : uses)
                even_coverage = even_coverage && (n == 512 / lines);
            CHECK(even_coverage);
        }
    }

#undef CHECK
    return fails;
}

static int test_scrlm_high_disables_scroll_mapping()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d (%s): %s\n", __FILE__, __LINE__, lines_512 ? "512" : "256", #c); ++fails; } } while (0)

    for (const bool lines_512 : { false, true }) {
        ef9367_t gdp{};
        ef9367_init(&gdp);
        set_format_and_scroll(&gdp, lines_512, 8, false);
        CHECK(gdp.scroll_latch == 8);
        CHECK(gdp.scroll_offset == 0);
        bool unscrolled = true;
        for (int screen_row = 0; screen_row < 512; ++screen_row) {
            const int expected = lines_512 ? screen_row : screen_row / 2;
            unscrolled = unscrolled &&
                         (ef9367_display_row(&gdp, screen_row) == expected);
        }
        CHECK(unscrolled);
    }

#undef CHECK
    return fails;
}

/* A chip with the built-in character ROM loaded, pen down, CSIZE as given,
   positioned at (x, y). */
static void init_with_font(ef9367_t* gdp, uint8_t csize, int x, int y)
{
    ef9367_init(gdp);
    ef9367_load_charset_rom(gdp, ef9367_builtin_font::rom,
                            ef9367_builtin_font::rom_size);
    pen_down(gdp);
    gdp->ch_size = csize;
    gdp->x = (uint16_t)x;
    gdp->y = (uint16_t)y;
}

/* ROM row k (0 = top, 7 = bottom) of character ch, 5 dots, MSB = left. */
static uint8_t font_row(uint8_t ch, int k)
{
    const uint8_t* src = ef9367_builtin_font::rom + (ch - 0x20) * 5;
    uint64_t bits = 0;
    for (int b = 0; b < 5; ++b)
        bits = (bits << 8) | src[b];
    return (uint8_t)((bits >> (35 - 5 * k)) & 0x1Fu);
}

static int test_character_cell_matches_datasheet_figure()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    /* Datasheet page 6-68, code 41h: the glyph fills cell rows 7..1 and the
       origin row (cell row 0) is left unchanged. */
    static const char* const figure[8] = {
        ".###.", // cell row 7 (top)
        "#...#",
        "#...#",
        "#####",
        "#...#",
        "#...#",
        "#...#",
        ".....", // cell row 0 (origin row)
    };
    const int x0 = 100;
    const int y0 = 50;
    ef9367_t gdp{};
    init_with_font(&gdp, 0x11, x0, y0);
    ef9367_write(&gdp, 0x20, 0x41);

    for (int i = 0; i < 8; ++i) {
        const int y = y0 + 7 - i;
        for (int c = 0; c < 5; ++c)
            CHECK(pixel_on(gdp, x0 + c, y) == (figure[i][c] == '#'));
        CHECK(!pixel_on(gdp, x0 + 5, y)); // spacing column
    }
    CHECK(count_lit(gdp, x0 - 2, y0 - 2, x0 + 8, y0 + 10) ==
          count_lit(gdp, x0, y0 + 1, x0 + 4, y0 + 7));
    CHECK(gdp.x == x0 + 6);
    CHECK(gdp.y == y0);

#undef CHECK
    return fails;
}

static int test_every_character_uses_all_eight_rom_rows()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
#define CHECK_CH(c) do { if (!(c)) { std::printf("FAIL %s:%d (ch=%02X): %s\n", __FILE__, __LINE__, (unsigned)ch, #c); ++fails; } } while (0)

    /* ROM row k is drawn on cell row 7 - k for every character, so the last
       ROM row (descenders of , ; g j p q y) lies on the origin row. */
    int descenders_seen = 0;
    for (int code = 0x20; code <= 0x7F; ++code) {
        const uint8_t ch = (uint8_t)code;
        const int x0 = 200;
        const int y0 = 80;
        ef9367_t gdp{};
        init_with_font(&gdp, 0x11, x0, y0);
        ef9367_write(&gdp, 0x20, ch);
        bool cell_matches = true;
        for (int k = 0; k < 8; ++k) {
            const uint8_t bits = font_row(ch, k);
            for (int c = 0; c < 5; ++c) {
                const bool expected = (bits & (0x10u >> c)) != 0;
                cell_matches = cell_matches &&
                               (pixel_on(gdp, x0 + c, y0 + 7 - k) == expected);
            }
        }
        CHECK_CH(cell_matches);
        CHECK_CH(count_lit(gdp, x0 - 2, y0 + 8, x0 + 8, y0 + 10) == 0);
        CHECK_CH(count_lit(gdp, x0 - 2, y0 - 3, x0 + 8, y0 - 1) == 0);
        if (font_row(ch, 7) != 0)
            ++descenders_seen;
    }
    CHECK(descenders_seen == 7); // , ; g j p q y

    /* Explicit: 'g' puts its descender .###. on the origin row. */
    {
        ef9367_t gdp{};
        init_with_font(&gdp, 0x11, 300, 60);
        ef9367_write(&gdp, 0x20, 'g');
        CHECK(!pixel_on(gdp, 300, 60));
        CHECK(pixel_on(gdp, 301, 60) && pixel_on(gdp, 302, 60) &&
              pixel_on(gdp, 303, 60));
        CHECK(!pixel_on(gdp, 304, 60));
    }

#undef CHECK_CH
#undef CHECK
    return fails;
}

static int test_scaled_character_cell_rows()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    /* CSIZE 22h: each ROM dot is 2 x 2. A's top row .###. covers columns
       x+2..x+7 on lines y+14 and y+15; the origin rows y, y+1 stay empty. */
    {
        ef9367_t gdp{};
        init_with_font(&gdp, 0x22, 100, 40);
        ef9367_write(&gdp, 0x20, 'A');
        for (const int y : { 54, 55 }) {
            CHECK(!pixel_on(gdp, 100, y) && !pixel_on(gdp, 101, y));
            for (int x = 102; x <= 107; ++x)
                CHECK(pixel_on(gdp, x, y));
            CHECK(!pixel_on(gdp, 108, y) && !pixel_on(gdp, 109, y));
        }
        CHECK(!pixel_on(gdp, 100, 56) && !pixel_on(gdp, 104, 56));
        CHECK(count_lit(gdp, 98, 38, 115, 41) == 0);
        CHECK(gdp.x == 112 && gdp.y == 40);
    }
    /* 'g' at CSIZE 22h: the descender .###. covers lines y and y+1. */
    {
        ef9367_t gdp{};
        init_with_font(&gdp, 0x22, 200, 40);
        ef9367_write(&gdp, 0x20, 'g');
        for (const int y : { 40, 41 }) {
            CHECK(!pixel_on(gdp, 200, y) && !pixel_on(gdp, 201, y));
            for (int x = 202; x <= 207; ++x)
                CHECK(pixel_on(gdp, x, y));
            CHECK(!pixel_on(gdp, 208, y));
        }
        CHECK(count_lit(gdp, 198, 36, 215, 39) == 0);
    }

#undef CHECK
    return fails;
}

static int test_vertical_character_puts_last_rom_row_at_origin_column()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

    /* Vertical writing rotates the cell: cell column c goes up (y + c) and
       cell row r goes left (x - r). 'g' row 8 (.###.) is on column x, row 7
       (....#) on column x - 1, and nothing is drawn right of the origin. */
    ef9367_t gdp{};
    init_with_font(&gdp, 0x11, 300, 100);
    gdp.cr2 = 0x08;
    ef9367_write(&gdp, 0x20, 'g');
    CHECK(!pixel_on(gdp, 300, 100));
    CHECK(pixel_on(gdp, 300, 101) && pixel_on(gdp, 300, 102) &&
          pixel_on(gdp, 300, 103));
    CHECK(!pixel_on(gdp, 300, 104));
    CHECK(pixel_on(gdp, 299, 104));
    CHECK(count_lit(gdp, 300, 100, 300, 104) == 3);
    CHECK(count_lit(gdp, 301, 95, 310, 110) == 0);
    CHECK(gdp.x == 300 && gdp.y == 106);

#undef CHECK
    return fails;
}

static int test_character_erase_and_timing()
{
    int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d (ch=%c): %s\n", __FILE__, __LINE__, ch, #c); ++fails; } } while (0)

    /* Drawing a character with the pen, then the same character at the same
       origin with the eraser, leaves the cell empty; timing stays 6P x 8Q. */
    for (const char ch : { 'A', 'g', 'y', ',' }) {
        ef9367_t gdp{};
        init_with_font(&gdp, 0x11, 400, 70);
        ef9367_write(&gdp, 0x20, (uint8_t)ch);
        CHECK(gdp.busy_ticks == 128u); // 48 CK * 8/3
        CHECK(count_lit(gdp, 398, 68, 408, 79) > 0);
        gdp.x = 400;
        gdp.y = 70;
        ef9367_command(&gdp, 0x01); // eraser
        ef9367_write(&gdp, 0x20, (uint8_t)ch);
        CHECK(count_lit(gdp, 398, 68, 408, 79) == 0);
    }

#undef CHECK
    return fails;
}

} // namespace

int main()
{
    int fails = 0;
    fails += test_standard_vector_commands_draw_and_update_xy();
    fails += test_small_vector_command_path_from_cmd_port();
    fails += test_pen_up_moves_without_drawing();
    fails += test_reverse_erase_clears_vector();
    fails += test_ctrl2_vector_line_styles();
    fails += test_command_busy_timing();
    fails += test_xor_mode_toggles_pen_and_eraser_plots();
    fails += test_xy_persists_across_control_changes_and_vectors();
    fails += test_zero_delta_oblique_vectors_match_axis_commands();
    fails += test_home_and_block_commands();
    fails += test_extended_vectors_and_bresenham();
    fails += test_character_orientations();
    fails += test_status_interrupt_lightpen_and_memory_request();
    fails += test_raster_formats();
    fails += test_partner_control_and_vblank_pins();
    fails += test_idle_tick_matches_generic_tick();
    fails += test_reference_program_dotted_line_alignment();
    fails += test_dotted_line_left_to_right_is_end_anchored();
    fails += test_patterned_oblique_vectors_always_plot_end_point();
    fails += test_small_vectors_follow_end_anchored_patterns();
    fails += test_line_style_does_not_change_geometry_or_timing();
    fails += test_scrolled_drawing_lands_on_its_logical_line();
    fails += test_scrolled_top_line_is_displayed_at_the_top();
    fails += test_scroll_change_moves_existing_content();
    fails += test_display_mapping_covers_every_row();
    fails += test_scrlm_high_disables_scroll_mapping();
    fails += test_character_cell_matches_datasheet_figure();
    fails += test_every_character_uses_all_eight_rom_rows();
    fails += test_scaled_character_cell_rows();
    fails += test_vertical_character_puts_last_rom_row_at_origin_column();
    fails += test_character_erase_and_timing();

    if (fails == 0) {
        std::printf("test_ef9367: all tests passed\n");
        return 0;
    }

    std::printf("test_ef9367: %d failure(s)\n", fails);
    return 1;
}
