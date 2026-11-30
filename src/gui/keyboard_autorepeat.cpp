#include "keyboard_autorepeat.hpp"

void keyboard_autorepeat::press(int32_t key, uint32_t now_ms, bool repeatable)
{
    held_ = true;
    repeatable_ = repeatable;
    key_ = key;
    next_ms_ = now_ms + delay_ms;
    bytes_.clear();
}

void keyboard_autorepeat::add_bytes(const std::vector<uint8_t> &bytes)
{
    if (held_)
        bytes_.insert(bytes_.end(), bytes.begin(), bytes.end());
}

void keyboard_autorepeat::release(int32_t key)
{
    if (held_ && key == key_)
        clear();
}

void keyboard_autorepeat::clear()
{
    held_ = false;
    repeatable_ = false;
    key_ = 0;
    next_ms_ = 0;
    bytes_.clear();
}

std::vector<uint8_t> keyboard_autorepeat::poll(uint32_t now_ms, bool enabled)
{
    if (!held_ || !repeatable_ || bytes_.empty())
        return {};
    // Wrap-safe "now has reached next_ms_".
    if ((int32_t)(now_ms - next_ms_) < 0)
        return {};
    if (!enabled) {
        // Keep the schedule moving so that switching auto repeat back on
        // while the key is held does not release a burst.
        next_ms_ = now_ms + interval_ms;
        return {};
    }
    // Stay on the 50 ms grid while polls are timely; after a late poll
    // restart the grid from now instead of catching up.
    next_ms_ += interval_ms;
    if ((int32_t)(now_ms - next_ms_) >= 0)
        next_ms_ = now_ms + interval_ms;
    return bytes_;
}
