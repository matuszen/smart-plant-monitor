#include <FreeRTOS.h>
#include <pico/platform/panic.h>
#include <task.h>

#include <cstdio>

extern "C"
{
    void vApplicationMallocFailedHook(void)
    {
        panic("FreeRTOS: Malloc Failed! No memory available.");
    }

    void vApplicationStackOverflowHook(TaskHandle_t task, char* pc_task_name)
    {
        (void)task;
        panic("FreeRTOS: Stack Overflow in task: %s", pc_task_name);
    }

    void vApplicationIdleHook(void) {}

    void vApplicationTickHook(void) {}
}
