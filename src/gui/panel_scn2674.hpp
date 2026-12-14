#pragma once
#include <array>
#include <cstdint>

class partner;

namespace panels {
    struct avdc_editor {
        std::array<uint8_t, 15> saved{};
        uint8_t clock_bits = 0;
        bool captured = false;
    };
    void render_scn2674(partner &emu, avdc_editor &editor, bool paused, bool *p_open);
}
