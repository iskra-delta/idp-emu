#include "gui/display.hpp"
#include <SDL.h>
#include <cstdio>

namespace {
using pixels = std::vector<uint8_t>;

bool capture(display &screen, pixels &frame)
{
    screen.update();
    int width, height;
    std::string error;
    if (!screen.capture_rgba(frame, width, height, error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return false;
    }
    return width == display::FB_W && height == display::FB_H;
}

bool check_modes(display &screen, bool disabled)
{
    using type = monitor_type;
    pixels reference, frame;
    for (auto flat : {type::flat, type::orange_flat, type::bw_flat, type::lcd}) {
        screen.set_monitor_type(flat);
        screen.clear();
        screen.set_level_pixel(1, 0, 168);
        screen.set_level_pixel(2, 0, 232);
        if (screen.crt_active() || !capture(screen, reference)) return false;
        const auto *p = reference.data();
        if (flat == type::lcd) {
            if (!(p[1] > p[5] && p[5] > p[9])) return false;
        } else {
            if (p[0] || p[1] || p[2] || p[3] != 255) return false;
            if (flat == type::flat && !(p[5] > p[4] && p[5] > p[6])) return false;
            if (flat == type::orange_flat && !(p[4] > p[5] && p[5] > p[6])) return false;
            if (flat == type::bw_flat && !(p[4] == p[5] && p[5] == p[6])) return false;
            if (p[4] >= p[8] || p[5] >= p[9]) return false;
        }
        screen.set_background_warning(true);
        if (!capture(screen, frame) || frame[0] <= frame[1] || frame[5] != p[5]) return false;
        screen.clear();
        if (!capture(screen, frame) || frame[5] != p[1] || frame[9] != p[1]) return false;
        if (flat == type::lcd) continue;

        const auto crt = flat == type::flat ? type::green_crt :
                         flat == type::orange_flat ? type::orange_crt : type::bw_crt;
        screen.set_monitor_type(crt);
        screen.set_level_pixel(1, 0, 168);
        screen.set_level_pixel(2, 0, 232);
        if (screen.crt_active() == disabled || !capture(screen, frame)) return false;
        if ((frame == reference) != disabled) return false;

        // A bright CRT frame must leave no residual light on a flat screen.
        screen.fill_char_cell(0, 0, 232);
        screen.update();
        screen.set_monitor_type(flat);
        screen.clear();
        if (!capture(screen, frame) || frame[5] || frame[9]) return false;
    }
    return true;
}
}

int main()
{
    // Skip on hosts whose SDL build cannot provide an offscreen GL context.
    if (SDL_Init(SDL_INIT_VIDEO) != 0) return 77;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    auto *window = SDL_CreateWindow("Monitor test", 0, 0, 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    auto context = window ? SDL_GL_CreateContext(window) : nullptr;
    int result = 77;
    if (context) {
#ifdef _WIN32
        if (glewInit() != GLEW_OK) return 77;
#endif
        display screen;
        screen.init();
        const auto *force = SDL_getenv("IDP_EMU_NO_SHADER");
        result = check_modes(screen, force && force[0] && force[0] != '0') ? 0 : 1;
        screen.shutdown();
        SDL_GL_DeleteContext(context);
    }
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}
