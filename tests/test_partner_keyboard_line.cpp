// Line rate of the keyboard/terminal serial channel (SIO 1 channel A).
//
// On the GDP model the keyboard cable runs at 300 baud (4.8 kHz serial clock
// at x16; user manual, Appendix A); the other SIO channels and the CRT
// model's terminal channel run at 9600 baud (153.6 kHz at x16). One 8N1
// character is 10 bit times:
//   300 baud:  10 * 16 * 4,000,000 / 4,800   = 133,333.3 -> 133,334 CPU ticks
//   9600 baud: 10 * 16 * 4,000,000 / 153,600 =  4,166.7 ->  4,167 CPU ticks

#include "partner_crt.hpp"
#include "partner_gdp.hpp"

#include <cstdint>
#include <cstdio>
#include <string>

namespace {

constexpr uint64_t TICKS_300 = 133334;
constexpr uint64_t TICKS_9600 = 4167;

// Run the CPU on a NOP sled in RAM instead of the boot ROM, so firmware does
// not reprogram the SIO while a character is timed.
template <class Machine>
class line_test : public Machine
{
public:
    using Machine::Machine;
    using Machine::io_read;
    using Machine::io_write;

    void run_from_ram()
    {
        this->reset();
        this->rom_enabled = false;
        this->ram_bank = 1;
    }

    // Program channel A or B of SIO 1 for x16 clock, 8N1, TX and RX enabled.
    void configure_8n1(bool channel_a)
    {
        const uint16_t control = channel_a ? 0xD9 : 0xDB;
        io_write(control, 0x18); // channel reset
        for (int i = 0; i < 4; ++i)
            this->tick();
        io_write(control, 0x04);
        io_write(control, 0x44); // x16 clock, one stop bit, no parity
        io_write(control, 0x05);
        io_write(control, 0x68); // TX enable, 8 bits
        io_write(control, 0x03);
        io_write(control, 0xC1); // RX enable, 8 bits
    }

    // Write one byte and return the CPU ticks until the SIO reports the
    // character completely sent (RR1 all-sent).
    uint64_t time_transmit(bool channel_a, uint8_t value)
    {
        const int channel = channel_a ? Z80SIO_CHANNEL_A : Z80SIO_CHANNEL_B;
        io_write(channel_a ? 0xD8 : 0xDA, value);
        const uint64_t start = this->get_tick_count();
        for (uint64_t i = 0; i < 400000; ++i) {
            this->tick();
            if (this->get_sio().chn[channel].tx_shift_empty &&
                this->get_sio().chn[channel].tx_ready)
                return this->get_tick_count() - start;
        }
        return 0;
    }

    // Ticks from injecting a key until channel A has a received character.
    template <class Inject>
    uint64_t time_receive(Inject inject)
    {
        inject();
        const uint64_t start = this->get_tick_count();
        for (uint64_t i = 0; i < 400000; ++i) {
            this->tick();
            if (this->get_sio().chn[Z80SIO_CHANNEL_A].rx_ready)
                return this->get_tick_count() - start;
        }
        return 0;
    }
};

const std::string nvram =
    std::string(IDP_SOURCE_ROOT) + "/tests/dump/partner-keyboard-line.nvram";

// One character plus at most the few ticks the line model needs to start.
bool about(uint64_t ticks, uint64_t expected)
{
    return ticks >= expected && ticks <= expected + 4;
}

bool test_gdp_keyboard_channel_is_300_baud()
{
    line_test<partner_gdp> emu(nvram);
    emu.run_from_ram();
    emu.configure_8n1(true);

    // Host to keyboard: a line feed reaches the keyboard after one 300-baud
    // character, and the keyboard decodes it as a short beep.
    const uint64_t commands_before = emu.get_keyboard().host_command_count();
    const uint64_t tx = emu.time_transmit(true, 0x0A);
    if (!about(tx, TICKS_300)) {
        std::printf("test_partner_keyboard_line: FAIL GDP keyboard TX took %llu "
                    "ticks, expected %llu (300 baud)\n",
                    (unsigned long long)tx, (unsigned long long)TICKS_300);
        return false;
    }
    for (int i = 0; i < 8; ++i)
        emu.tick();
    if (emu.get_keyboard().host_command_count() != commands_before + 1 ||
        emu.get_keyboard().last_host_command() != 0x0A ||
        emu.get_keyboard().last_sound() != partner_gdp_keyboard_sound::short_beep) {
        std::puts("test_partner_keyboard_line: FAIL GDP keyboard did not "
                  "receive the line feed as a short beep");
        return false;
    }

    // Keyboard to host: a key code also takes one 300-baud character.
    const uint64_t rx = emu.time_receive([&] { emu.key_input('a'); });
    if (!about(rx, TICKS_300)) {
        std::printf("test_partner_keyboard_line: FAIL GDP keyboard RX took %llu "
                    "ticks, expected %llu (300 baud)\n",
                    (unsigned long long)rx, (unsigned long long)TICKS_300);
        return false;
    }
    if (emu.io_read(0xD8) != 'a') {
        std::puts("test_partner_keyboard_line: FAIL GDP keyboard RX byte");
        return false;
    }
    return true;
}

bool test_gdp_channel_b_stays_9600_baud()
{
    line_test<partner_gdp> emu(nvram);
    emu.run_from_ram();
    emu.configure_8n1(false);
    const uint64_t tx = emu.time_transmit(false, 0x55);
    if (!about(tx, TICKS_9600)) {
        std::printf("test_partner_keyboard_line: FAIL GDP SIO 1 channel B TX "
                    "took %llu ticks, expected %llu (9600 baud)\n",
                    (unsigned long long)tx, (unsigned long long)TICKS_9600);
        return false;
    }
    return true;
}

bool test_crt_terminal_channel_stays_9600_baud()
{
    line_test<partner_crt> emu(terminal_profile::vt52, nvram);
    emu.run_from_ram();
    emu.configure_8n1(true);
    const uint64_t tx = emu.time_transmit(true, 'A');
    if (!about(tx, TICKS_9600)) {
        std::printf("test_partner_keyboard_line: FAIL CRT terminal TX took %llu "
                    "ticks, expected %llu (9600 baud)\n",
                    (unsigned long long)tx, (unsigned long long)TICKS_9600);
        return false;
    }
    const uint64_t rx = emu.time_receive([&] { emu.key_input('a'); });
    if (!about(rx, TICKS_9600)) {
        std::printf("test_partner_keyboard_line: FAIL CRT terminal RX took %llu "
                    "ticks, expected %llu (9600 baud)\n",
                    (unsigned long long)rx, (unsigned long long)TICKS_9600);
        return false;
    }
    return true;
}

} // namespace

int main()
{
    if (!test_gdp_keyboard_channel_is_300_baud())
        return 1;
    if (!test_gdp_channel_b_stays_9600_baud())
        return 1;
    if (!test_crt_terminal_channel_stays_9600_baud())
        return 1;
    std::puts("test_partner_keyboard_line: OK");
    return 0;
}
