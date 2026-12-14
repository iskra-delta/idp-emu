#include "display.hpp"
#include "ef9367_font.hpp"
#include <SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <iostream>

static inline float clampf(float v, float lo, float hi)
{
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static const char *crt_vert_src = R"(
#version 330 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aTexCoord;
out vec2 TexCoord;
void main() {
    gl_Position = vec4(aPos, 0.0, 1.0);
    TexCoord = aTexCoord;
}
)";

static const char *crt_frag_src = R"(
#version 330 core
in vec2 TexCoord;
out vec4 FragColor;

uniform sampler2D screen_texture;
uniform vec2 resolution;
uniform vec3 phosphor_core;
uniform vec3 phosphor_glow;
uniform vec3 glass_ambient;
uniform float time_sec;
uniform float monitor_brightness;
uniform float monitor_contrast;
uniform float monitor_bloom;
uniform float monitor_scanline;
uniform float monitor_mask;
uniform float monitor_vignette;
uniform float background_warning;   // 1 = black parts of the picture dark red

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 345.45));
    p += dot(p, p + 34.345);
    return fract(p.x * p.y);
}

// Dark red where the picture is black; text, green backgrounds and graphics
// keep their colors.
vec3 warn_background(vec3 color, float signal, float mask) {
    float black = background_warning * (1.0 - smoothstep(0.02, 0.20, signal));
    return mix(color, max(color, vec3(0.34, 0.0, 0.02)), black * mask);
}

// Smooth interpolation keeps thin strokes visible after the barrel warp.
float crt_sample(vec2 uv) {
    vec2 texel = 1.0 / resolution;
    vec2 st = uv * resolution - vec2(0.5);
    vec2 cell = floor(st);
    vec2 w = fract(st);
    // Smooth interpolation weights reduce staircase artifacts.
    w = w * w * (3.0 - 2.0 * w);
    vec2 uv00 = (cell + vec2(0.5, 0.5)) * texel;
    vec2 uv10 = uv00 + vec2(texel.x, 0.0);
    vec2 uv01 = uv00 + vec2(0.0, texel.y);
    vec2 uv11 = uv00 + texel;
    float s00 = texture(screen_texture, uv00).r;
    float s10 = texture(screen_texture, uv10).r;
    float s01 = texture(screen_texture, uv01).r;
    float s11 = texture(screen_texture, uv11).r;
    return mix(mix(s00, s10, w.x), mix(s01, s11, w.x), w.y);
}

// Cool Retro Term-inspired CRT. Only the phosphor and glass colours vary.
void main() {
    vec2 texel = 1.0 / resolution;
    vec2 cc = (TexCoord - 0.5) * 1.02;
    float r2 = dot(cc, cc);
    vec2 uv = cc * (1.0 + 0.035 * r2 + 0.055 * r2 * r2) + 0.5;
    float edge = min(min(uv.x, uv.y), min(1.0 - uv.x, 1.0 - uv.y));
    float edge_mask = smoothstep(-0.006, 0.004, edge);
    uv = clamp(uv, 0.0, 1.0);

    // Preserve dark text strokes against bright inverse blocks.
    float pixel_raw = crt_sample(uv);
    float aa = 0.52 * pixel_raw;
    aa += 0.14 * crt_sample(uv + vec2(texel.x, 0.0));
    aa += 0.14 * crt_sample(uv - vec2(texel.x, 0.0));
    aa += 0.09 * crt_sample(uv + vec2(0.0, texel.y));
    aa += 0.09 * crt_sample(uv - vec2(0.0, texel.y));
    aa += 0.01 * crt_sample(uv + texel);
    aa += 0.01 * crt_sample(uv - texel);
    float pixel = mix(pixel_raw, clamp(aa, 0.0, 1.0), smoothstep(0.0, 0.12, pixel_raw));
    pixel = pow(clamp(pixel, 0.0, 1.0), 1.15);

    float frame = floor(time_sec * 60.0);
    float line = floor(uv.y * resolution.y);
    float jitter = (hash21(vec2(line * 0.071, frame * 0.013)) - 0.5) * texel.x * 1.8;
    float sway = sin(uv.y * 17.0 + time_sec * 1.4) * texel.x * 0.8;
    float bend = sin(uv.y * 3.2 + time_sec * 0.7) * texel.x * 0.6;
    vec2 retro_uv = clamp(uv + vec2(jitter + sway + bend, 0.0), 0.0, 1.0);

    float stable = pixel;
    float jittered = crt_sample(retro_uv);
    float beam_src = mix(stable, jittered, 0.20);

    float bloom = 0.0;
    bloom += stable * 0.24;
    bloom += jittered * 0.20;
    bloom += crt_sample(retro_uv + vec2(texel.x * 1.0, 0.0)) * 0.15;
    bloom += crt_sample(retro_uv - vec2(texel.x * 1.0, 0.0)) * 0.15;
    bloom += crt_sample(retro_uv + vec2(texel.x * 2.5, 0.0)) * 0.10;
    bloom += crt_sample(retro_uv - vec2(texel.x * 2.5, 0.0)) * 0.10;
    bloom += crt_sample(retro_uv + vec2(0.0, texel.y * 1.0)) * 0.06;
    bloom += crt_sample(retro_uv - vec2(0.0, texel.y * 1.0)) * 0.06;

    float beam = pow(clamp(beam_src, 0.0, 1.0), 0.70) * 0.84;
    float glow_gate = smoothstep(0.18, 0.92, beam_src);
    float trail = crt_sample(retro_uv - vec2(texel.x * 2.0, 0.0)) * 0.24;
    vec3 color = phosphor_core * beam;
    color += phosphor_glow * (bloom * 1.34 * monitor_bloom + trail * 0.34) * glow_gate;

    float scanline = 0.80 + 0.20 * sin((retro_uv.y * resolution.y + 0.35) * 3.14159265);
    float row_pulse = 0.95 + 0.05 * sin(retro_uv.y * resolution.y * 0.5 + time_sec * 16.0);
    color *= mix(1.0, scanline * row_pulse, clamp(monitor_scanline, 0.0, 1.6));

    vec2 maskpix = fract(retro_uv * resolution);
    float mask_x = 0.86 + 0.14 * sin(maskpix.x * 3.14159265);
    float mask_y = 0.92 + 0.08 * sin(maskpix.y * 6.28318530);
    color *= mix(1.0, mask_x * mask_y, clamp(monitor_mask, 0.0, 1.6));

    float static_noise = hash21(retro_uv * resolution * 0.75 + vec2(frame, frame * 0.37));
    float fine_noise = hash21(retro_uv * resolution * 1.90 + vec2(time_sec * 21.0, time_sec * 13.0));
    color += vec3((static_noise - 0.5) * 0.026 + (fine_noise - 0.5) * 0.008);

    float sync_band = sin(retro_uv.y * 220.0 - time_sec * 11.0);
    float sync_glow = smoothstep(0.90, 0.995, sync_band) * 0.05;
    color += phosphor_glow * sync_glow * glow_gate;

    vec2 vig = retro_uv * (1.0 - retro_uv);
    float vig_mul = clamp(pow(vig.x * vig.y * 21.0, 0.12), 0.54, 1.0);
    color *= mix(1.0, vig_mul, clamp(monitor_vignette, 0.0, 1.6));

    color += glass_ambient;
    color = min(color * 1.10, vec3(1.0));
    color = (color - vec3(0.5)) * monitor_contrast + vec3(0.5);
    color *= monitor_brightness;
    color *= edge_mask;
    color = warn_background(clamp(color, vec3(0.0), vec3(1.0)), pixel_raw, edge_mask);
    FragColor = vec4(color, 1.0);
}
)";

void display::init()
{
    // Source texture (monochrome framebuffer, single channel)
    glGenTextures(1, &source_tex_);
    glBindTexture(GL_TEXTURE_2D, source_tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, FB_W, FB_H, 0,
                 GL_RED, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // Shared RGBA output for the CRT pass and direct flat uploads.
    glGenTextures(1, &output_tex_);
    glBindTexture(GL_TEXTURE_2D, output_tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, FB_W, FB_H, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // Framebuffer object for CRT render pass
    glGenFramebuffers(1, &fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_2D, output_tex_, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::cerr << "[error] CRT framebuffer incomplete\n";
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    bool disable_shader = false;
    if (const char *force = std::getenv("IDP_EMU_NO_SHADER"))
        disable_shader = force[0] != '\0' && force[0] != '0';

    if (disable_shader)
    {
        shader_ = 0;
        std::cerr << "[warning] IDP_EMU_NO_SHADER=1 -> using flat output\n";
    }
    else
    {
        // CRT shader
        shader_ = compile_shader(crt_vert_src, crt_frag_src);
        if (!shader_)
            std::cerr << "[warning] CRT shader unavailable, using flat output\n";
    }

    if (shader_)
    {
        // Fullscreen quad (position + texcoord)
        float quad[] = {
            -1.0f, -1.0f, 0.0f, 0.0f,
             1.0f, -1.0f, 1.0f, 0.0f,
            -1.0f,  1.0f, 0.0f, 1.0f,
             1.0f,  1.0f, 1.0f, 1.0f,
        };
        glGenVertexArrays(1, &vao_);
        glGenBuffers(1, &vbo_);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                              (void *)(2 * sizeof(float)));
        glBindVertexArray(0);
    }
}

void display::shutdown()
{
    if (shader_) glDeleteProgram(shader_);
    if (fbo_) glDeleteFramebuffers(1, &fbo_);
    if (source_tex_) glDeleteTextures(1, &source_tex_);
    if (output_tex_) glDeleteTextures(1, &output_tex_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
}

bool display::load_font(const std::string &path)
{
    uint8_t rom[480]{};
    bool loaded = false;

    std::ifstream file(path, std::ios::binary);
    if (file)
    {
        file.read(reinterpret_cast<char *>(rom), 480);
        loaded = (bool)file;
    }
    if (!loaded)
    {
        const uint32_t n = ef9367_builtin_font::rom_size < 480u
            ? ef9367_builtin_font::rom_size : 480u;
        memcpy(rom, ef9367_builtin_font::rom, n);
        loaded = true;
        std::cerr << "[info] Font loaded from embedded EF9365 ROM image\n";
    }

    // Decode 96 characters, each 5 bytes (40 bits), first 35 bits = 7 rows x 5 cols
    for (int ch = 0; ch < 96; ch++)
    {
        const uint8_t *src = rom + ch * 5;
        // Combine 5 bytes into 40-bit value (big-endian)
        uint64_t bits = 0;
        for (int b = 0; b < 5; b++)
            bits = (bits << 8) | src[b];

        // Extract 7 rows of 5 bits each
        for (int r = 0; r < 7; r++)
        {
            int shift = 35 - r * 5;
            font_5x7_[ch][r] = (bits >> shift) & 0x1F;
        }
    }

    font_loaded_ = true;
    if (file)
        std::cerr << "[info] Font loaded: " << path << "\n";
    return true;
}

// Resample the mixed DAC output before phosphor persistence and CRT effects.
// Interpolate mono intensity to keep thin strokes visible during reduction.
// Indexed colours are codes, so always select an intact sample for them.
void display::present_gdp_raster(const uint8_t *raster, int width, int height, int left, int top)
{
    if (geometry_ == monitor_geometry{}) {
        for (int y = 0; y < FB_H; ++y)
            std::memcpy(fb_.data() + y * FB_W, raster + (y + top) * width + left, FB_W);
        return;
    }
    struct sample {
        int index, fraction;
        explicit sample(float p) : index(int(std::floor(p))),
                                   fraction(int((p - index) * 256 + 0.5f)) {}
        sample() = default;
    };
    const auto mix = [](int a, int b, int fraction) {
        if (a >= 240 || b >= 240) return fraction < 128 ? a : b;
        return (a * (256 - fraction) + b * fraction + 128) >> 8;
    };
    std::array<sample, FB_W> xs;
    for (int x = 0; x < FB_W; ++x) xs[x] = sample(geometry_.source_x(x) + left);
    for (int y = 0; y < FB_H; ++y) {
        const sample sy(geometry_.source_y(y) + top);
        const auto row = [&](int i) { return unsigned(i) < unsigned(height) ? raster + width * i : nullptr; };
        const auto *a = row(sy.index);
        const auto *b = row(sy.index + 1);
        for (int x = 0; x < FB_W; ++x) {
            const auto [i, fraction] = xs[x];
            const auto read = [&](const uint8_t *p) {
                if (!p || i < -1 || i >= width) return 0;
                return mix(i < 0 ? 0 : p[i], i + 1 < width ? p[i + 1] : 0, fraction);
            };
            fb_[y * FB_W + x] = uint8_t(mix(read(a), read(b), sy.fraction));
        }
    }
}

void display::set_monitor_type(monitor_type type)
{
    if (monitor_ != type) {
        monitor_ = type;
        std::fill(ghost_fb_.begin(), ghost_fb_.end(), 0);
    }
}

void display::upload_flat()
{
    // Convert the DAC levels once per palette entry. Flat output goes directly
    // to the same texture used for display, screenshots and recordings.
    const bool lcd = monitor_ == monitor_type::lcd;
    const bool orange = monitor_ == monitor_type::orange_flat || monitor_ == monitor_type::orange_crt;
    const bool white = monitor_ == monitor_type::bw_flat || monitor_ == monitor_type::bw_crt;
    using rgb = std::array<float, 3>;
    const rgb ink = lcd ? rgb{0.15f, 0.24f, 0.11f} :
                    orange ? rgb{1.0f, 0.48f, 0.13f} :
                    white ? rgb{1.0f, 1.0f, 1.0f} : rgb{0.45f, 1.0f, 0.50f};
    const rgb paper = lcd ? rgb{0.88f, 0.94f, 0.74f} : rgb{};
    const rgb warning = lcd ? rgb{0.74f, 0.27f, 0.21f} : rgb{0.34f, 0.0f, 0.02f};
    std::array<rgba, 256> palette;
    for (unsigned code = 0; code < palette.size(); ++code) {
        const float level = code / 255.0f;
        // Highlighted text is lighter than the regular phosphor colour.
        const float t = clampf((level - 0.70f) / 0.18f, 0.0f, 1.0f);
        const float highlight = lcd ? 0.0f : 0.40f * t * t * (3.0f - 2.0f * t);
        const float w = clampf((level - 0.02f) / 0.18f, 0.0f, 1.0f);
        const float warn = background_warning_ ? 1.0f - w * w * (3.0f - 2.0f * w) : 0.0f;
        for (int c = 0; c < 3; ++c) {
            const float fg = ink[c] + (1.0f - ink[c]) * highlight;
            float value = paper[c] + (fg - paper[c]) * level;
            value = ((value - 0.5f) * monitor_contrast_ + 0.5f) * monitor_brightness_;
            value = clampf(value, 0.0f, 1.0f);
            const float target = lcd || warning[c] > value ? warning[c] : value;
            palette[code][c] = uint8_t(std::nearbyint(255.0f * (value + (target - value) * warn)));
        }
        palette[code][3] = 255;
    }

    flat_pixels_.resize(fb_.size());
    for (size_t i = 0; i < fb_.size(); ++i)
        flat_pixels_[i] = palette[fb_[i]];
    glBindTexture(GL_TEXTURE_2D, output_tex_);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, FB_W, FB_H,
                    GL_RGBA, GL_UNSIGNED_BYTE, flat_pixels_.data());
}

void display::update()
{
    if (!crt_active()) {
        upload_flat();
        return;
    }

    const auto decay = std::min(255, int(224.0f * monitor_persistence_));
    for (size_t i = 0; i < fb_.size(); ++i) {
        const auto faded = uint8_t((ghost_fb_[i] * decay) >> 8);
        ghost_fb_[i] = std::max(fb_[i], faded);
    }
    glBindTexture(GL_TEXTURE_2D, source_tex_);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, FB_W, FB_H,
                    GL_RED, GL_UNSIGNED_BYTE, ghost_fb_.data());
    apply_crt();
}

bool display::capture_rgba(std::vector<uint8_t> &pixels, int &width, int &height,
                           std::string &error) const
{
    const GLuint texture = get_texture();
    if (!texture)
    {
        error = "The Partner display is not initialized.";
        return false;
    }

    GLint previous_texture = 0;
    GLint previous_pack_alignment = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous_texture);
    glGetIntegerv(GL_PACK_ALIGNMENT, &previous_pack_alignment);

    // glGetTexImage reads the texture in the same row order used by the UVs in
    // panel_display.cpp, so row zero remains the top row in the saved image.
    pixels.resize((size_t)FB_W * (size_t)FB_H * 4u);
    while (glGetError() != GL_NO_ERROR) {}
    glBindTexture(GL_TEXTURE_2D, texture);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    const GLenum read_error = glGetError();

    glPixelStorei(GL_PACK_ALIGNMENT, previous_pack_alignment);
    glBindTexture(GL_TEXTURE_2D, (GLuint)previous_texture);

    if (read_error != GL_NO_ERROR)
    {
        error = "Could not read pixels from the Partner display (OpenGL error " +
                std::to_string((unsigned)read_error) + ").";
        return false;
    }

    width = content_w_;
    height = content_h_;
    if (width != FB_W)
    {
        // Compact in place. Destination rows always precede source rows, so
        // this avoids allocating a second full-resolution buffer per frame.
        for (int y = 1; y < height; ++y)
        {
            const size_t src_offset = (size_t)y * (size_t)FB_W * 4u;
            const size_t dst_offset = (size_t)y * (size_t)width * 4u;
            std::memmove(pixels.data() + dst_offset, pixels.data() + src_offset,
                         (size_t)width * 4u);
        }
    }
    pixels.resize((size_t)width * (size_t)height * 4u);

    error.clear();
    return true;
}

void display::apply_crt()
{
    if (!shader_)
        return;

    // Save GL state
    GLint prev_fbo, prev_viewport[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
    glGetIntegerv(GL_VIEWPORT, prev_viewport);

    // Render to CRT FBO
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, FB_W, FB_H);

    glUseProgram(shader_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, source_tex_);
    glUniform1i(glGetUniformLocation(shader_, "screen_texture"), 0);
    glUniform2f(glGetUniformLocation(shader_, "resolution"),
                (float)FB_W, (float)FB_H);
    glUniform1f(glGetUniformLocation(shader_, "time_sec"),
                (float)SDL_GetTicks() * 0.001f);
    glUniform1f(glGetUniformLocation(shader_, "monitor_brightness"), monitor_brightness_);
    glUniform1f(glGetUniformLocation(shader_, "monitor_contrast"), monitor_contrast_);
    glUniform1f(glGetUniformLocation(shader_, "monitor_bloom"), monitor_bloom_);
    glUniform1f(glGetUniformLocation(shader_, "monitor_scanline"), monitor_scanline_strength_);
    glUniform1f(glGetUniformLocation(shader_, "monitor_mask"), monitor_mask_strength_);
    glUniform1f(glGetUniformLocation(shader_, "monitor_vignette"), monitor_vignette_);
    glUniform1f(glGetUniformLocation(shader_, "background_warning"), background_warning_ ? 1.0f : 0.0f);

    // Match the original cool white beam gain in all three colour presets.
    if (monitor_ == monitor_type::orange_crt) {
        glUniform3f(glGetUniformLocation(shader_, "phosphor_core"), 1.07f, 0.52f, 0.14f);
        glUniform3f(glGetUniformLocation(shader_, "phosphor_glow"), 0.68f, 0.31f, 0.08f);
        glUniform3f(glGetUniformLocation(shader_, "glass_ambient"), 0.012f, 0.006f, 0.002f);
    } else if (monitor_ == monitor_type::green_crt) {
        glUniform3f(glGetUniformLocation(shader_, "phosphor_core"), 0.19f, 1.07f, 0.24f);
        glUniform3f(glGetUniformLocation(shader_, "phosphor_glow"), 0.08f, 0.68f, 0.18f);
        glUniform3f(glGetUniformLocation(shader_, "glass_ambient"), 0.004f, 0.011f, 0.004f);
    } else {
        glUniform3f(glGetUniformLocation(shader_, "phosphor_core"), 1.04f, 1.05f, 1.07f);
        glUniform3f(glGetUniformLocation(shader_, "phosphor_glow"), 0.62f, 0.64f, 0.68f);
        glUniform3f(glGetUniformLocation(shader_, "glass_ambient"), 0.006f, 0.006f, 0.008f);
    }

    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);

    // Restore GL state
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prev_fbo);
    glViewport(prev_viewport[0], prev_viewport[1],
               prev_viewport[2], prev_viewport[3]);
}

void display::set_monitor_brightness(float v)
{
    monitor_brightness_ = clampf(v, 0.35f, 2.20f);
}

void display::set_monitor_contrast(float v)
{
    monitor_contrast_ = clampf(v, 0.40f, 2.30f);
}

void display::set_monitor_bloom(float v)
{
    monitor_bloom_ = clampf(v, 0.00f, 2.40f);
}

void display::set_monitor_scanline_strength(float v)
{
    monitor_scanline_strength_ = clampf(v, 0.00f, 1.60f);
}

void display::set_monitor_mask_strength(float v)
{
    monitor_mask_strength_ = clampf(v, 0.00f, 1.60f);
}

void display::set_monitor_vignette(float v)
{
    monitor_vignette_ = clampf(v, 0.00f, 1.60f);
}

void display::set_monitor_persistence(float v)
{
    monitor_persistence_ = clampf(v, 0.20f, 1.15f);
}

void display::reset_monitor_tuning()
{
    geometry_ = {};
    monitor_brightness_ = 1.00f;
    monitor_contrast_ = 1.00f;
    monitor_bloom_ = 1.00f;
    monitor_scanline_strength_ = 1.00f;
    monitor_mask_strength_ = 1.00f;
    monitor_vignette_ = 1.00f;
    monitor_persistence_ = 0.78f;
}

void display::set_content_area(int width, int height)
{
    content_w_ = (width < 1) ? 1 : ((width > FB_W) ? FB_W : width);
    content_h_ = (height < 1) ? 1 : ((height > FB_H) ? FB_H : height);
}

void display::set_content_origin(int x, int y)
{
    content_x_ = (x < 0) ? 0 : ((x >= FB_W) ? (FB_W - 1) : x);
    content_y_ = (y < 0) ? 0 : ((y >= FB_H) ? (FB_H - 1) : y);
}

void display::set_pixel(int x, int y, bool on)
{
    if (x >= 0 && x < FB_W && y >= 0 && y < FB_H)
        fb_[x + y * FB_W] = on ? 255 : 0;
}

void display::add_pixel(int x, int y, uint8_t value)
{
    if (x < 0 || x >= FB_W || y < 0 || y >= FB_H)
        return;
    uint8_t &dst = fb_[x + y * FB_W];
    const uint16_t sum = (uint16_t)dst + (uint16_t)value;
    dst = (sum > 255u) ? 255u : (uint8_t)sum;
}

void display::set_level_pixel(int x, int y, uint8_t value)
{
    if (x < 0 || x >= FB_W || y < 0 || y >= FB_H)
        return;
    fb_[x + y * FB_W] = value;
}

void display::set_index_pixel(int x, int y, uint8_t index4)
{
    if (x < 0 || x >= FB_W || y < 0 || y >= FB_H)
        return;
    fb_[x + y * FB_W] = (uint8_t)(0xF0u | (index4 & 0x0Fu));
}

void display::clear()
{
    memset(fb_.data(), 0, fb_.size());
    background_warning_ = false;
}

void display::clear_all()
{
    memset(fb_.data(), 0, fb_.size());
    memset(ghost_fb_.data(), 0, ghost_fb_.size());
    background_warning_ = false;
}

void display::draw_char(int col, int row, char c, uint8_t fg_level, uint8_t bg_level)
{
    if (col < 0 || col >= COLS || row < 0 || row >= ROWS)
        return;

    int x0 = content_x_ + col * CHAR_W;
    int y0 = content_y_ + row * CHAR_H;
    if (bg_level != 0) {
        for (int y = y0; y < y0 + CHAR_H; y++) {
            for (int x = x0; x < x0 + CHAR_W; x++) {
                set_level_pixel(x, y, bg_level);
            }
        }
    }

    const int idx = (unsigned char)c - 32;
    if (idx < 0 || idx >= 96 || !font_loaded_)
        return;

    for (int r = 0; r < 7; r++)
    {
        uint8_t bits = font_5x7_[idx][r];
        for (int b = 0; b < 5; b++)
        {
            if (bits & (0x10 >> b))
            {
                // Keep the full 2x-scaled 5-pixel glyph and leave the extra
                // pixel at the right edge of the 11-pixel cell empty.
                int px = x0 + b * 2;
                int py = y0 + r * 2;
                set_level_pixel(px, py, fg_level);
                set_level_pixel(px + 1, py, fg_level);
                set_level_pixel(px, py + 1, fg_level);
                set_level_pixel(px + 1, py + 1, fg_level);
            }
        }
    }
}

void display::draw_text(int col, int row, const char *text)
{
    while (*text && col < COLS)
    {
        draw_char(col, row, *text);
        col++;
        text++;
    }
}

void display::fill_char_cell(int col, int row, uint8_t level)
{
    if (col < 0 || col >= COLS || row < 0 || row >= ROWS)
        return;

    const int x0 = content_x_ + col * CHAR_W;
    const int y0 = content_y_ + row * CHAR_H;
    for (int y = y0; y < y0 + CHAR_H; y++)
    {
        for (int x = x0; x < x0 + CHAR_W; x++)
            set_level_pixel(x, y, level);
    }
}

GLuint display::compile_shader(const char *vert_src, const char *frag_src)
{
    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    if (!vs)
    {
        std::cerr << "[error] glCreateShader(GL_VERTEX_SHADER) failed\n";
        return 0;
    }
    glShaderSource(vs, 1, &vert_src, nullptr);
    glCompileShader(vs);
    GLint ok = 0;
    glGetShaderiv(vs, GL_COMPILE_STATUS, &ok);
    const bool vs_ok = ok == GL_TRUE;
    if (!ok)
    {
        char log[512];
        glGetShaderInfoLog(vs, sizeof(log), nullptr, log);
        std::cerr << "[error] Vertex shader: " << log << "\n";
    }

    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    if (!fs)
    {
        std::cerr << "[error] glCreateShader(GL_FRAGMENT_SHADER) failed\n";
        glDeleteShader(vs);
        return 0;
    }
    glShaderSource(fs, 1, &frag_src, nullptr);
    glCompileShader(fs);
    glGetShaderiv(fs, GL_COMPILE_STATUS, &ok);
    const bool fs_ok = ok == GL_TRUE;
    if (!ok)
    {
        char log[512];
        glGetShaderInfoLog(fs, sizeof(log), nullptr, log);
        std::cerr << "[error] Fragment shader: " << log << "\n";
    }

    if (!vs_ok || !fs_ok)
    {
        glDeleteShader(vs);
        glDeleteShader(fs);
        return 0;
    }

    GLuint prog = glCreateProgram();
    if (!prog)
    {
        std::cerr << "[error] glCreateProgram failed\n";
        glDeleteShader(vs);
        glDeleteShader(fs);
        return 0;
    }
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        char log[512];
        glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
        std::cerr << "[error] Shader link: " << log << "\n";
    }

    glDeleteShader(vs);
    glDeleteShader(fs);
    if (!ok)
    {
        glDeleteProgram(prog);
        return 0;
    }
    return prog;
}
