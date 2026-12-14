#pragma once

// Position is in output pixels. Size is a percentage about the aperture centre.
// Both the raster sampler and the serial mouse use the same inverse transform.
struct monitor_geometry {
    static constexpr int width = 1080, height = 624;
    static constexpr float half_width = width / 2, half_height = height / 2;
    static constexpr float min_size = 50, max_size = 150;
    float horizontal_position = 0;
    float vertical_position = 0;
    float horizontal_size = 100;
    float vertical_size = 100;

    bool operator==(const monitor_geometry &) const = default;

    bool valid() const {
        return horizontal_position >= -half_width && horizontal_position <= half_width &&
               vertical_position >= -half_height && vertical_position <= half_height &&
               horizontal_size >= min_size && horizontal_size <= max_size &&
               vertical_size >= min_size && vertical_size <= max_size;
    }

    float source_x(int x) const {
        return (half_width - 0.5f) + (x - (half_width - 0.5f) - horizontal_position) * (100.f / horizontal_size);
    }
    float source_y(int y) const {
        return (half_height - 0.5f) + (y - (half_height - 0.5f) - vertical_position) * (100.f / vertical_size);
    }
};
