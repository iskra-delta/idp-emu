#include "partner_crt.hpp"
#include "partner_gdp.hpp"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <string_view>

// A Partner floppy drive without an image behaves like a real drive with no
// diskette: the 8272 gets no index pulses, so a read never completes. The
// boot ROMs then time out the drive motor (CTC channel 1, about 10 s) and
// print FLOPPY DISK NOT READY. The CP/M BIOS has no such timeout and waits
// until a diskette is inserted.

namespace {

constexpr uint64_t TICKS_PER_SECOND = 4000000ULL;
constexpr uint64_t ROM_LIMIT = 30 * TICKS_PER_SECOND;
constexpr uint64_t CPM_BOOT_LIMIT = 60 * TICKS_PER_SECOND;
constexpr uint64_t CPM_WAIT = 15 * TICKS_PER_SECOND;
constexpr uint64_t CPM_DIR_LIMIT = 10 * TICKS_PER_SECOND;

bool check(bool condition, const std::string &message)
{
    if (!condition)
        std::printf("test_partner_empty_floppy: FAIL %s\n", message.c_str());
    return condition;
}

bool boot_prompt_wait(uint16_t pc)
{
    return pc == 0x009F || pc == 0x00A1 || pc == 0x00A3;
}

bool contains(const std::string &text, std::string_view what)
{
    return text.find(what) != std::string::npos;
}

bool display_contains(const partner_gdp &emu, std::string_view text)
{
    const auto &vram = emu.get_avdc().vram;
    for (size_t start = 0; start < sizeof(vram); ++start) {
        size_t offset = 0;
        while (offset < text.size() &&
               vram[(start + offset) & 0x3fffu] ==
                   static_cast<uint8_t>(text[offset]))
            ++offset;
        if (offset == text.size())
            return true;
    }
    return false;
}

bool cpm_shows(const partner_gdp &emu, std::string_view text)
{
    return contains(emu.dump_raw_serial_text(), text) ||
        display_contains(emu, text);
}

// Boot the ROM with no floppy and no hard-disk image, answer its prompt with
// F, and wait for its floppy message.
template <typename Machine, typename SendKey>
bool rom_reports_not_ready(Machine &emu, const char *rom_name,
                           SendKey send_key)
{
    emu.load_rom(std::string(IDP_SOURCE_ROOT) + "/assets/roms/" + rom_name);
    if (!check(emu.is_rom_enabled(),
               std::string("could not load ") + rom_name))
        return false;
    emu.reset();

    bool key_sent = false;
    std::string output;
    while (emu.get_tick_count() < ROM_LIMIT) {
        emu.tick();
        if (!key_sent && boot_prompt_wait(emu.get_current_pc()))
            key_sent = send_key('f');
        if ((emu.get_tick_count() % 100000u) == 0u) {
            output = emu.dump_raw_serial_text();
            if (contains(output, "FLOPPY DISK"))
                break;
        }
    }
    output = emu.dump_raw_serial_text();

    bool ok = true;
    ok &= check(contains(output, "FLOPPY DISK NOT READY"),
                std::string(rom_name) +
                    " did not report the empty floppy drive as not ready");
    ok &= check(!contains(output, "FLOPPY DISK MALFUNCTION"),
                std::string(rom_name) +
                    " reported the empty floppy drive as a malfunction");
    if (!ok)
        std::printf("test_partner_empty_floppy: %s output=%s\n", rom_name,
                    output.c_str());
    return ok;
}

bool gdp_rom(const char *rom_name)
{
    partner_gdp emu("");
    return rom_reports_not_ready(emu, rom_name,
        [&emu](uint8_t ch) { return emu.key_input(ch); });
}

bool crt_rom()
{
    partner_crt emu(terminal_profile::vt52, "");
    return rom_reports_not_ready(emu, "partner_crt.rom",
        [&emu](uint8_t ch) { emu.key_input(ch); return true; });
}

// CP/M on the GDP system hard disk: dir b: (B: is floppy drive 0) on an
// empty drive waits instead of answering "No File", and lists the diskette
// once an image is mounted.
bool cpm_waits_for_diskette()
{
    namespace fs = std::filesystem;
    const fs::path nvram = fs::path(IDP_SOURCE_ROOT) /
        "tests/dump/partner-empty-floppy.nvram";
    std::error_code error;
    fs::remove(nvram, error);
    if (!fs::copy_file(fs::path(IDP_SOURCE_ROOT) / "partner_cmos.bin", nvram,
                       fs::copy_options::overwrite_existing, error))
        return check(false, "could not copy CMOS: " + error.message());

    bool ok = true;
    {
        partner_gdp emu(nvram.string());
        emu.load_rom(std::string(IDP_SOURCE_ROOT) + "/assets/roms/partner_gdp.rom");
        emu.load_hdd(std::string(IDP_SOURCE_ROOT) +
                     "/assets/disks/hdd-partner-g-system.img");
        emu.reset();

        bool prompt_seen = false;
        while (!prompt_seen && emu.get_tick_count() < CPM_BOOT_LIMIT) {
            emu.tick();
            if ((emu.get_tick_count() % 200000u) == 0u)
                prompt_seen = cpm_shows(emu, "A>");
        }
        ok &= check(prompt_seen, "hard-disk CP/M did not present its prompt");

        const std::string command = "dir b:\r";
        size_t typed = 0;
        uint64_t typed_at = 0;
        while (prompt_seen && emu.get_tick_count() < CPM_BOOT_LIMIT) {
            emu.tick();
            if (typed < command.size() && emu.pending_key_count() == 0u &&
                emu.key_input(command[typed]))
                ++typed;
            if (typed == command.size()) {
                typed_at = emu.get_tick_count();
                break;
            }
        }
        ok &= check(typed == command.size(), "CP/M did not accept dir b:");

        // Wait past a motor timeout: the BIOS restarts the motor and keeps
        // waiting for the FDC.
        while (typed_at != 0 && emu.get_tick_count() < typed_at + CPM_WAIT)
            emu.tick();
        ok &= check(!cpm_shows(emu, "No File"),
                    "dir b: on an empty drive answered No File");
        ok &= check(!cpm_shows(emu, "CCP"),
                    "dir b: listed files on an empty drive");
        ok &= check(emu.get_fdc().waiting_for_diskette,
                    "dir b: is not waiting for a diskette");

        emu.load_disk(0, std::string(IDP_SOURCE_ROOT) +
                      "/assets/disks/fdd-partner-g.img");
        const uint64_t mounted_at = emu.get_tick_count();
        bool listed = false;
        while (!listed && emu.get_tick_count() < mounted_at + CPM_DIR_LIMIT) {
            emu.tick();
            if ((emu.get_tick_count() % 200000u) == 0u)
                listed = cpm_shows(emu, "CCP");
        }
        ok &= check(listed,
                    "dir b: did not list the diskette after it was mounted");
        if (!ok)
            std::printf("test_partner_empty_floppy: CP/M output=%s\n",
                        emu.dump_raw_serial_text().c_str());
    }
    fs::remove(nvram, error);
    return ok;
}

} // namespace

int main()
{
    bool ok = true;
    ok &= gdp_rom("partner_gdp.rom");
    ok &= crt_rom();
    ok &= cpm_waits_for_diskette();
    if (!ok)
        return 1;
    std::puts("test_partner_empty_floppy: PASS");
    return 0;
}
