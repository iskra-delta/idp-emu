#pragma once

#include <cstdint>
#include <vector>

// The Partner keyboard's own auto repeat (user manual, section 10.3.4): a key
// held for more than 0.5 s sends its code again and again until it is
// released. Measured on a real Partner: 20 repeats per second (80 characters
// in 4 s). RETURN, ESC and SET UP do not repeat.
//
// The host's key repeat is not used. The GUI reports presses and releases and
// polls once per frame; this class decides when a held key repeats. Only the
// most recently pressed key repeats, as on a real keyboard.
class keyboard_autorepeat
{
public:
    static constexpr uint32_t delay_ms = 500;
    static constexpr uint32_t interval_ms = 50;

    // A new key press. It becomes the held key and its repeat delay starts.
    // Its bytes are collected with add_bytes(); a non-repeatable key never
    // repeats.
    void press(int32_t key, uint32_t now_ms, bool repeatable);

    // Bytes the held key sends (key-down bytes and the text-input bytes that
    // follow the press). Ignored when no key is held.
    void add_bytes(const std::vector<uint8_t> &bytes);

    // Release of a key. Stops the repeat when it is the held key.
    void release(int32_t key);

    // Forget the held key (focus loss, machine reset).
    void clear();

    // The bytes to send again at now_ms, or nothing. At most one repeat is
    // returned per call; after a late call the next repeat is scheduled one
    // interval later, so repeats never come in bursts. Nothing repeats while
    // `enabled` (the keyboard's autorepeat setting) is false.
    std::vector<uint8_t> poll(uint32_t now_ms, bool enabled);

    bool holding() const { return held_; }
    int32_t held_key() const { return key_; }

private:
    bool held_ = false;
    bool repeatable_ = false;
    int32_t key_ = 0;
    uint32_t next_ms_ = 0;
    std::vector<uint8_t> bytes_{};
};
