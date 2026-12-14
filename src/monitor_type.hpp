#pragma once
#include <cstdint>

enum class monitor_type : uint8_t {
    flat, // Original green-on-black default.
    orange_flat,
    bw_flat,
    lcd,
    green_crt,
    orange_crt,
    bw_crt,
};

constexpr bool is_crt(monitor_type type)
{
    return type == monitor_type::green_crt || type == monitor_type::orange_crt ||
           type == monitor_type::bw_crt;
}
