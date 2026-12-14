#pragma once
#if defined(_WIN32)
#include <GL/glew.h>
#else
#ifndef GL_GLEXT_PROTOTYPES
#define GL_GLEXT_PROTOTYPES
#endif
#include <SDL_opengl.h>
#endif
#include "../monitor_geometry.hpp"
#include "../monitor_type.hpp"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

class display
{
public:
    // Partner GDP visible raster, in 24 MHz dot periods: the widest text
    // mode is 80 columns x 9 dots at 16 MHz (1.5 periods per dot) => 1080;
    // 132 x 8 dots at 24 MHz is 1056.  26 rows x 12 doubled lines => 624.
    static constexpr int FB_W = monitor_geometry::width;
    static constexpr int FB_H = monitor_geometry::height;
    static constexpr int COLS = 80;
    static constexpr int ROWS = 25;
    static constexpr int CHAR_W = 11; // 5 * 2 plus a 1px inter-character gap
    static constexpr int CHAR_H = 16; // 7 * 2 plus a little line spacing

    void init();
    void shutdown();
    void update();
    bool capture_rgba(std::vector<uint8_t> &pixels, int &width, int &height,
                      std::string &error) const;

    bool load_font(const std::string &path);
    void set_pixel(int x, int y, bool on);
    void add_pixel(int x, int y, uint8_t value);
    void set_level_pixel(int x, int y, uint8_t value);
    void set_index_pixel(int x, int y, uint8_t index4);
    void clear();
    void clear_all();

    void draw_char(int col, int row, char c, uint8_t fg_level = 255, uint8_t bg_level = 0);
    void draw_text(int col, int row, const char *text);
    void fill_char_cell(int col, int row, uint8_t level = 255);

    GLuint get_texture() const { return output_tex_; }
    float aspect_ratio() const { return (float)content_w_ / (float)content_h_; }
    const uint8_t* data() const { return fb_.data(); }
    void set_content_area(int width, int height);
    void set_content_origin(int x, int y);
    int content_width() const { return content_w_; }
    int content_height() const { return content_h_; }
    float uv_max_x() const { return (float)content_w_ / (float)FB_W; }
    float uv_max_y() const { return (float)content_h_ / (float)FB_H; }
    void set_preserve_aspect(bool preserve) { preserve_aspect_ = preserve; }
    bool preserve_aspect() const { return preserve_aspect_; }
    void set_monitor_type(monitor_type type);
    monitor_type get_monitor_type() const { return monitor_; }
    bool crt_active() const { return is_crt(monitor_) && (!output_tex_ || shader_); }
    void set_monitor_brightness(float v);
    float get_monitor_brightness() const { return monitor_brightness_; }
    void set_monitor_contrast(float v);
    float get_monitor_contrast() const { return monitor_contrast_; }
    void set_monitor_bloom(float v);
    float get_monitor_bloom() const { return monitor_bloom_; }
    void set_monitor_scanline_strength(float v);
    float get_monitor_scanline_strength() const { return monitor_scanline_strength_; }
    void set_monitor_mask_strength(float v);
    float get_monitor_mask_strength() const { return monitor_mask_strength_; }
    void set_monitor_vignette(float v);
    float get_monitor_vignette() const { return monitor_vignette_; }
    void set_monitor_persistence(float v);
    float get_monitor_persistence() const { return monitor_persistence_; }
    void reset_monitor_tuning();
    void set_monitor_geometry(monitor_geometry value) {
        if (value.valid()) geometry_ = value;
    }
    monitor_geometry get_monitor_geometry() const { return geometry_; }
    void present_gdp_raster(const uint8_t *raster, int width, int height, int left, int top);
    // Draw the black parts of the picture dark red: the guest displays text
    // attributes that glitch on the real machine. clear() turns it off.
    void set_background_warning(bool on) { background_warning_ = on; }
    bool background_warning() const { return background_warning_; }

private:
    // Keep the full-resolution buffers off the stack. Together they occupy
    // more than Windows' default 1 MiB thread stack.
    std::vector<uint8_t> fb_ = std::vector<uint8_t>(FB_W * FB_H);
    std::vector<uint8_t> ghost_fb_ = std::vector<uint8_t>(FB_W * FB_H);
    uint8_t font_5x7_[96][7]{}; // 96 chars, 7 rows, 5 bits per row
    bool font_loaded_ = false;

    GLuint source_tex_ = 0;
    using rgba = std::array<uint8_t, 4>;
    std::vector<rgba> flat_pixels_;
    GLuint output_tex_ = 0;
    GLuint fbo_ = 0;
    GLuint shader_ = 0;
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    monitor_type monitor_ = monitor_type::flat;
    monitor_geometry geometry_;
    float monitor_brightness_ = 1.00f;
    float monitor_contrast_ = 1.00f;
    float monitor_bloom_ = 1.00f;
    float monitor_scanline_strength_ = 1.00f;
    float monitor_mask_strength_ = 1.00f;
    float monitor_vignette_ = 1.00f;
    float monitor_persistence_ = 0.78f;
    bool background_warning_ = false;
    int content_w_ = FB_W;
    int content_h_ = FB_H;
    int content_x_ = 0;
    int content_y_ = 0;
    bool preserve_aspect_ = true;

    void upload_flat();
    void apply_crt();
    GLuint compile_shader(const char *vert_src, const char *frag_src);
};
