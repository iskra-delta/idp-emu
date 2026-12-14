#pragma once
#include "display.hpp"
#include "file_dialog.hpp"
#include "panel_display.hpp"
#include "panel_scn2674.hpp"
#include "screen_recorder.hpp"
#include "keyboard_autorepeat.hpp"
#include "terminal_keymap.hpp"
#include "../debugger.hpp"
#include "../machine_configuration.hpp"
#include "../terminal/terminal_factory.hpp"
#include <SDL.h>
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
#include <unordered_map>
#include <optional>

class partner;
class dap_debugger;
enum class partner_gdp_keyboard_sound : uint8_t;

class gui
{
public:
    struct remote_debugger_request {
        enum class kind {
            start,
            stop
        };

        kind action = kind::start;
        std::string host;
        uint16_t port = 0;
    };

    bool init(const std::string &title, int width, int height);
    void shutdown();

    bool process_events(partner &emu, bool &paused, dbg_action &action);

    void begin_frame();
    void render_panels(partner &emu, bool &paused, dbg_action &action);
    void end_frame();

    display &get_display() { return display_; }
    void set_terminal_profile(terminal_profile profile) { terminal_profile_ = profile; }
    terminal_profile get_terminal_profile() const { return terminal_profile_; }
    void set_machine_configuration(const machine_configuration &configuration,
                                   const std::filesystem::path &path);
    std::optional<machine_configuration> take_machine_restart_request();
    void machine_configuration_restarted(const machine_configuration &configuration);
    void set_machine_configuration_error(
        const std::string &error,
        const machine_configuration *edited_configuration = nullptr);
    void set_remote_debugger(dap_debugger *debugger) { remote_debugger_ = debugger; }
    std::optional<remote_debugger_request> take_remote_debugger_request();
    void set_remote_debugger_error(const std::string &error) { remote_debug_error_ = error; }

    std::vector<uint8_t> drain_keys();

private:
    enum class file_dialog_action {
        none,
        mount_disk,
        save_screenshot,
        start_recording,
        select_machine_rom,
        select_machine_floppy,
        select_machine_hdd,
        select_machine_cmos
    };

    void blink_host_key(const char *host_key);
    bool is_host_key_blinking(const char *host_key);
    void close_all_views();
    void queue_keyboard_tone(float freq_hz, float duration_ms, float amplitude, bool square_wave);
    void queue_keyboard_sound(partner_gdp_keyboard_sound sound);
    void service_keyboard_sound(partner &emu);
    void service_covox_audio(partner &emu);
    void reset_covox_audio_timeline(partner &emu, uint64_t tick);
    void open_disk_mount_dialog(partner &emu, int drive);
    void open_machine_configuration_file_dialog(
        file_dialog_action action,
        const std::string &title,
        const std::filesystem::path &initial_path,
        const std::string &filter_label,
        std::vector<std::string> extensions);
    void open_screenshot_dialog();
    void open_recording_dialog();
    void render_file_dialog(partner &emu);
    void render_file_operation_error();
    void start_screen_recording(const std::filesystem::path &path, partner &emu);
    void stop_screen_recording();
    void service_screen_recording(partner &emu);
    void open_remote_debugger_dialog();
    void render_remote_debugger_dialog();
    void open_machine_configuration_dialog(partner &emu);
    void render_machine_configuration_dialog(partner &emu);
    machine_configuration snapshot_machine_configuration(partner &emu) const;

    SDL_Window *window_ = nullptr;
    SDL_GLContext gl_context_ = nullptr;
    display display_;
    file_dialog file_dialog_;
    screen_recorder screen_recorder_;

    bool show_registers_ = false;
    bool show_disasm_ = false;
    bool show_fdc_ = false;
    bool show_sio_ = false;
    bool show_pio_ = false;
    bool show_dma_ = false;
    bool show_xebec_ = false;
    bool show_rtc_ = false;
    bool show_scn2674_ = false;
    panels::avdc_editor avdc_editor_;
    bool show_ef9367_ = false;
    bool show_keyboard_ = false;
    bool show_devices_ = false;
    bool show_monitor_ = false;
    int open_menu_ = -1;
    int active_menu_ = -1;
    bool startup_layout_applied_ = false;
    bool mouse_cursor_hidden_ = false;
    bool mouse_guest_position_initialized_ = false;
    uint64_t mouse_guest_session_generation_ = 0;
    int mouse_guest_x_ = 0;
    int mouse_guest_y_ = 0;
    bool mouse_left_down_ = false;
    bool mouse_middle_down_ = false;
    bool mouse_right_down_ = false;
    int disk_mount_drive_ = 1;
    int machine_configuration_floppy_index_ = 0;
    panels::display_viewport_info display_viewport_{};
    terminal_profile terminal_profile_ = terminal_profile::vt52;
    SDL_AudioDeviceID audio_device_ = 0;
    SDL_AudioSpec audio_spec_{};
    bool covox_audio_timeline_active_ = false;
    uint64_t covox_audio_tick_ = 0;
    uint64_t covox_audio_phase_ = 0;
    std::array<uint8_t, 2> covox_audio_levels_{{0x80, 0x80}};
    std::array<bool, 2> covox_audio_attached_{{false, false}};

    std::vector<uint8_t> key_buf_;
    std::string imgui_ini_path_;
    terminal_key_repeat_limiter key_repeat_limiter_{};
    // GDP keyboard: the Partner keyboard's own auto repeat replaces the
    // host's. A text-input event produced by an ignored host repeat is
    // dropped as well.
    keyboard_autorepeat keyboard_autorepeat_{};
    bool drop_repeat_text_input_ = false;
    std::unordered_map<std::string, uint32_t> key_blink_until_ms_{};
    dap_debugger *remote_debugger_ = nullptr;
    std::string screenshot_saved_path_;
    // The picture a screenshot request captured, kept until the save dialog
    // closes: it is written on Save and dropped on Cancel.
    std::vector<uint8_t> screenshot_pixels_;
    int screenshot_width_ = 0;
    int screenshot_height_ = 0;
    // Print Screen was pressed and handled; its release is then ignored.
    bool print_screen_pressed_ = false;
    std::string recording_error_;
    std::string recording_saved_path_;
    std::string file_operation_error_;
    std::string remote_debug_host_ = "127.0.0.1";
    std::string remote_debug_port_text_ = "4711";
    std::string remote_debug_error_;
    std::optional<remote_debugger_request> pending_remote_debugger_request_;
    file_dialog_action pending_file_dialog_action_ = file_dialog_action::none;
    bool open_file_operation_error_popup_ = false;
    bool open_remote_debugger_popup_ = false;
    bool machine_configuration_ready_ = false;
    bool open_machine_configuration_popup_ = false;
    machine_configuration current_machine_configuration_{};
    machine_configuration edited_machine_configuration_{};
    std::filesystem::path machine_configuration_path_;
    std::string machine_configuration_error_;
    std::optional<machine_configuration> pending_machine_restart_request_;
    static constexpr uint32_t key_blink_ms_ = 130;
};
