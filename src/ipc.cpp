#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <cstring>

// The system's "ipc" tasks claim interrupts for others, on a stack of 1 KB that is fixed in the prebuilt core.
// Starting Bluetooth fills it so far that one more interrupt at the wrong moment ran past its end: a restart, now
// and then. The linker sends every new task through here (--wrap in platformio.ini), and those two get more.
extern "C" BaseType_t __real_xTaskCreatePinnedToCore(TaskFunction_t f, const char* name, uint32_t stack, void* arg, UBaseType_t priority, TaskHandle_t* task, BaseType_t core);
extern "C" BaseType_t __wrap_xTaskCreatePinnedToCore(TaskFunction_t f, const char* name, uint32_t stack, void* arg, UBaseType_t priority, TaskHandle_t* task, BaseType_t core)
{
    if (name && !strncmp(name, "ipc", 3)) stack += 512;
    return __real_xTaskCreatePinnedToCore(f, name, stack, arg, priority, task, core);
}
