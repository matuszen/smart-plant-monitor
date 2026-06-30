#include "utils/common.hpp"

#include <pico/time.h>

#include <cstdint>

uint32_t utils::get_time_since_boot()
{
    return to_ms_since_boot(get_absolute_time());
}
