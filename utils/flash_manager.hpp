#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "utils/types.hpp"

struct FlashRecord
{
    uint32_t     magic  = 0;
    SystemConfig config = {};
    uint32_t     crc    = 0;
};

struct FlashOpContext
{
    uint32_t       offset = 0;
    const uint8_t* data   = nullptr;
    size_t         size   = 0;
};

class FlashManager final
{
public:
    FlashManager(const FlashManager&)            = delete;
    FlashManager& operator=(const FlashManager&) = delete;
    FlashManager(FlashManager&&)                 = delete;
    FlashManager& operator=(FlashManager&&)      = delete;

    static FlashManager& get_instance();

    static bool read_bytes(uint32_t offset, std::span<uint8_t> buffer);
    static bool write_bytes(uint32_t offset, std::span<const uint8_t> data);
    static bool erase(uint32_t offset, size_t size);

    static uint32_t get_flash_address(uint32_t offset);

    static bool load_config(SystemConfig& config);
    static bool save_config(const SystemConfig& config);

    static bool flush_output_buffers();

private:
    FlashManager()  = default;
    ~FlashManager() = default;
};
