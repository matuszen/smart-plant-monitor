#include "utils/flash_manager.hpp"

#include <FreeRTOS.h>
#include <boards/pico2_w.h>
#include <cyw43_configport.h>
#include <hardware/flash.h>
#include <hardware/regs/addressmap.h>
#include <hardware/sync.h>
#include <pico/cyw43_arch.h>
#include <pico/error.h>
#include <pico/flash.h>
#include <pico/multicore.h>
#include <pico/platform.h>
#include <pico/platform/sections.h>
#include <pico/stdio.h>
#include <pico/time.h>
#include <task.h>

#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>

#include "utils/types.hpp"

namespace
{

inline constexpr uint32_t kConfigMagic     = 0x53'59'53'43U;
inline constexpr uint32_t kCrc32Polynomial = 0xED'B8'83'20U;
inline constexpr uint32_t kCrc32Initial    = 0xFF'FF'FF'FFU;
inline constexpr uint32_t kSavingTimeoutMs = 2'000U;

constexpr uint32_t crc32(const void* const data, const size_t len)
{
    auto        crc       = kCrc32Initial;
    const auto* bytes     = static_cast<const uint8_t*>(data);
    const auto  byte_span = std::span<const uint8_t>(bytes, len);
    for (const auto byte : byte_span)
    {
        crc ^= byte;
        for (int32_t j = 0; j < 8; ++j)
        {
            const auto mask = -(crc & 1U);
            crc             = (crc >> 1U) ^ (kCrc32Polynomial & mask);
        }
    }
    return ~crc;
}

constexpr uint32_t get_offset_size()
{
    return PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE;
}

void __no_inline_not_in_flash_func(flash_program_trampoline)(void* const param)
{
    const auto* ctx = static_cast<FlashOpContext*>(param);
    flash_range_program(ctx->offset, ctx->data, ctx->size);
}

void __no_inline_not_in_flash_func(flash_erase_trampoline)(void* const param)
{
    const auto* ctx = static_cast<FlashOpContext*>(param);
    flash_range_erase(ctx->offset, ctx->size);
}

}  // namespace

FlashManager& FlashManager::get_instance()
{
    static FlashManager instance;
    return instance;
}

uint32_t FlashManager::get_flash_address(const uint32_t offset)
{
    return XIP_BASE + offset;
}

bool FlashManager::read_bytes(const uint32_t offset, const std::span<uint8_t> buffer)
{
    if (offset + buffer.size() > PICO_FLASH_SIZE_BYTES) [[unlikely]]
    {
        return false;
    }

    const auto* const flash_ptr = std::bit_cast<const uint8_t*>(get_flash_address(offset));
    std::memcpy(buffer.data(), flash_ptr, buffer.size());
    return true;
}

bool FlashManager::write_bytes(const uint32_t offset, const std::span<const uint8_t> data)
{
    if (offset + data.size() > PICO_FLASH_SIZE_BYTES) [[unlikely]]
    {
        return false;
    }

    auto ctx = FlashOpContext{
        .offset = offset,
        .data   = data.data(),
        .size   = data.size(),
    };

    if (not flush_output_buffers()) [[unlikely]]
    {
        return false;
    }

    cyw43_arch_lwip_begin();
    vTaskSuspendAll();

    const auto interrupts = save_and_disable_interrupts();
    flash_program_trampoline(&ctx);
    restore_interrupts(interrupts);

    xTaskResumeAll();
    cyw43_arch_lwip_end();

    printf("[FlashManager] Write succeeded\n");

    return true;
}

bool FlashManager::erase(const uint32_t offset, const size_t size)
{
    if (offset + size > PICO_FLASH_SIZE_BYTES) [[unlikely]]
    {
        printf("[FlashManager] Erase range out of bounds\n");
        return false;
    }
    if ((offset % FLASH_SECTOR_SIZE != 0) or (size % FLASH_SECTOR_SIZE != 0)) [[unlikely]]
    {
        printf("[FlashManager] Erase alignment error\n");
        return false;
    }

    auto ctx = FlashOpContext{
        .offset = offset,
        .data   = nullptr,
        .size   = size,
    };

    if (not flush_output_buffers()) [[unlikely]]
    {
        return false;
    }

    cyw43_arch_lwip_begin();
    vTaskSuspendAll();

    const auto interrupts = save_and_disable_interrupts();
    flash_erase_trampoline(&ctx);
    restore_interrupts(interrupts);

    xTaskResumeAll();
    cyw43_arch_lwip_end();

    printf("[FlashManager] Erase succeeded\n");

    return true;
}

bool FlashManager::load_config(SystemConfig& config)
{
    const auto offset = get_offset_size();
    auto       record = FlashRecord{};
    auto       buffer = std::array<uint8_t, sizeof(record)>{};

    if (not read_bytes(offset, std::span<uint8_t>(buffer))) [[unlikely]]
    {
        return false;
    }
    std::memcpy(&record, buffer.data(), sizeof(record));

    if (record.magic != kConfigMagic) [[unlikely]]
    {
        return false;
    }
    const uint32_t calculated_crc = crc32(&record.config, sizeof(record.config));
    if (calculated_crc != record.crc) [[unlikely]]
    {
        return false;
    }

    config = record.config;
    return true;
}

bool FlashManager::save_config(const SystemConfig& config)
{
    const auto offset = get_offset_size();
    const auto record = FlashRecord{
        .magic  = kConfigMagic,
        .config = config,
        .crc    = crc32(&config, sizeof(config)),
    };

    std::array<uint8_t, 1024> buffer{};
    buffer.fill(0xFF);
    std::memcpy(buffer.data(), &record, sizeof(record));

    if (not erase(offset, FLASH_SECTOR_SIZE)) [[unlikely]]
    {
        return false;
    }

    return write_bytes(offset, buffer);
}

bool FlashManager::flush_output_buffers()
{
    if (fflush(stdout) != 0) [[unlikely]]
    {
        printf("[FlashManager] Failed to flush stdout\n");
        return false;
    }
    if (fflush(stderr) != 0) [[unlikely]]
    {
        printf("[FlashManager] Failed to flush stderr\n");
        return false;
    }
    return true;
}
