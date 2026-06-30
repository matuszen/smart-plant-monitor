#include "app/tasks/button_task.hpp"

#include <FreeRTOS.h>
#include <hardware/gpio.h>
#include <pico/stdlib.h>
#include <projdefs.h>
#include <task.h>

#include <cstdint>
#include <cstdio>

#include "app/context.hpp"
#include "config/config.hpp"
#include "utils/common.hpp"

namespace
{

void handle_button_release(AppContext& ctx, const uint32_t held_ms, bool& reboot_sent)
{
    if (reboot_sent)
    {
        reboot_sent = false;
        return;
    }

    printf("[Button] Released after %u ms\n", held_ms);

    if (held_ms >= config::kButtonApMinMs and held_ms < config::kButtonRebootMs)
    {
        const WifiCommand cmd = WifiCommand::StartProvisioning;
        if (ctx.wifi_command_queue != nullptr)
        {
            xQueueSend(ctx.wifi_command_queue, &cmd, 0);
            if (ctx.ap_active)
            {
                ctx.ap_cancel = true;
            }
            printf("[Button] ap toggle requested after %u ms hold\n", held_ms);
        }
    }
}

void handle_button_hold(AppContext& ctx, const uint32_t held_ms, bool& reboot_sent)
{
    if (held_ms >= config::kButtonRebootMs)
    {
        const WifiCommand cmd = WifiCommand::Reboot;
        if (ctx.wifi_command_queue != nullptr)
        {
            xQueueSend(ctx.wifi_command_queue, &cmd, 0);
            reboot_sent   = true;
            ctx.ap_cancel = true;
            printf("[Button] Reboot requested after %u ms hold\n", held_ms);
        }
    }
}

}  // namespace

void button_task(void* const params)
{
    auto* ctx = static_cast<AppContext*>(params);

    bool     pressed     = false;
    bool     reboot_sent = false;
    uint32_t pressed_at  = 0;

    while (true)
    {
        const bool is_pressed = gpio_get(config::kButtonPin);

        if (is_pressed and not pressed)
        {
            pressed    = true;
            pressed_at = utils::get_time_since_boot();
        }
        else if (not is_pressed and pressed)
        {
            handle_button_release(*ctx, utils::get_time_since_boot() - pressed_at, reboot_sent);
            pressed = false;
        }

        if (pressed and not reboot_sent)
        {
            handle_button_hold(*ctx, utils::get_time_since_boot() - pressed_at, reboot_sent);
        }

        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
