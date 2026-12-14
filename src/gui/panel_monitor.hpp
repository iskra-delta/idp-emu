#pragma once
#include "../monitor_type.hpp"

class display;
struct monitor_geometry;

namespace panels {
    void select_monitor_type(monitor_type &type);
    void render_geometry(monitor_geometry &geometry);
    void render_monitor(display &disp, bool gdp, bool *p_open);
}
