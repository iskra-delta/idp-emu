#include "gui/keyboard_autorepeat.hpp"

#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

constexpr int32_t KEY_A = 'a';
constexpr int32_t KEY_B = 'b';
constexpr int32_t KEY_RETURN = '\r';

int failures = 0;

void expect(bool condition, const char *message)
{
    if (!condition) {
        std::printf("test_keyboard_autorepeat: FAIL %s\n", message);
        failures++;
    }
}

// Poll every millisecond from `from` to `to` (inclusive) and count repeats.
int repeats_between(keyboard_autorepeat &model, uint32_t from, uint32_t to,
                    bool enabled = true)
{
    int count = 0;
    for (uint32_t t = from; t <= to; ++t) {
        if (!model.poll(t, enabled).empty())
            count++;
    }
    return count;
}

void test_delay_and_rate()
{
    keyboard_autorepeat model;
    model.press(KEY_A, 1000, true);
    model.add_bytes({'a'});
    expect(repeats_between(model, 1000, 1499) == 0, "repeat before 500 ms");
    const std::vector<uint8_t> first = model.poll(1500, true);
    expect(first == std::vector<uint8_t>{'a'}, "no repeat at 500 ms");
    // Then one every 50 ms (20 per second, 80 characters in 4 s): 78 more
    // repeats in the next 3.9 s.
    expect(repeats_between(model, 1501, 1500 + 78 * 50) == 78,
           "not 20 repeats per second");
    expect(repeats_between(model, 1500 + 78 * 50 + 1, 1500 + 79 * 50 - 1) == 0,
           "repeat between intervals");
}

void test_non_repeatable_key()
{
    keyboard_autorepeat model;
    model.press(KEY_RETURN, 0, false);
    model.add_bytes({0x0D});
    expect(repeats_between(model, 0, 3000) == 0, "RETURN repeated");
}

void test_new_key_cancels_previous()
{
    keyboard_autorepeat model;
    model.press(KEY_A, 0, true);
    model.add_bytes({'a'});
    expect(repeats_between(model, 0, 600) == 3, "A did not repeat");
    model.press(KEY_B, 600, true);
    model.add_bytes({'b'});
    expect(repeats_between(model, 601, 1099) == 0,
           "new key did not restart the delay");
    const std::vector<uint8_t> repeat = model.poll(1100, true);
    expect(repeat == std::vector<uint8_t>{'b'}, "new key does not repeat its own bytes");
    // Releasing the earlier key does not stop the new one.
    model.release(KEY_A);
    expect(model.holding() && model.held_key() == KEY_B,
           "releasing the old key stopped the new one");
    model.release(KEY_B);
    expect(!model.holding(), "release did not stop the repeat");
    expect(repeats_between(model, 1101, 3000) == 0, "repeat after release");
}

void test_disabled()
{
    keyboard_autorepeat model;
    model.press(KEY_A, 0, true);
    model.add_bytes({'a'});
    expect(repeats_between(model, 0, 3000, false) == 0, "repeat while disabled");
    // Turning auto repeat back on while holding does not release a burst.
    expect(repeats_between(model, 3001, 3001) <= 1, "burst after enabling");
}

void test_late_poll()
{
    keyboard_autorepeat model;
    model.press(KEY_A, 0, true);
    model.add_bytes({'a'});
    // A 1 s stall: one repeat, then the next one interval later.
    expect(!model.poll(1500, true).empty(), "late poll sent nothing");
    expect(model.poll(1500, true).empty(), "late poll sent a burst");
    expect(model.poll(1549, true).empty(), "repeat too soon after late poll");
    expect(!model.poll(1550, true).empty(), "no repeat one interval after late poll");
}

void test_multi_byte_key()
{
    // A cursor key is a three-byte sequence; it repeats as a whole.
    keyboard_autorepeat model;
    model.press(KEY_A, 0, true);
    model.add_bytes({0x1B, '[', 'A'});
    const std::vector<uint8_t> expected{0x1B, '[', 'A'};
    expect(model.poll(500, true) == expected, "cursor key repeat");
}

} // namespace

int main()
{
    test_delay_and_rate();
    test_non_repeatable_key();
    test_new_key_cancels_previous();
    test_disabled();
    test_late_poll();
    test_multi_byte_key();
    if (failures)
        return 1;
    std::puts("test_keyboard_autorepeat: OK");
    return 0;
}
