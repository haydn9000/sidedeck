#include <Arduino.h>
#include <esp_sleep.h>

#include "dev.h"
#include "display.h"
#include "esp_bsp.h"
#include "gfx.h"
#include "model.h"
#include "power.h"
#include "services.h"
#include "storage.h"
#include "ui.h"

void setup()
{
#if SIDEDECK_DEV
    Serial.setTxBufferSize(8192);
    Serial.setRxBufferSize(4096);
#endif
    Serial.begin(115200);
#if SIDEDECK_DEV
    Serial.setTxTimeoutMs(1000);
#endif
    dev::begin();
    power::begin();
    storage::loadSettings();
    Model& m = model::get();
    m.timeValid = time(nullptr) > 1700000000;  // the clock keeps running in deep sleep

    bsp_display_cfg_t cfg = {};
    cfg.lvgl_port_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    cfg.lvgl_port_cfg.task_stack = 8192;  // the most ever used was 3.3 KB; fast memory is scarce
    cfg.lvgl_port_cfg.task_affinity = 1;
    cfg.buffer_size = EXAMPLE_LCD_QSPI_H_RES * EXAMPLE_LCD_QSPI_V_RES;
    cfg.rotate = LV_DISP_ROT_90;
    if (!bsp_display_start_with_config(&cfg)) {
        Serial.println("Display init failed");
        return;
    }
    storage::begin();
    bsp_display_lock(0);
    const bool ok = ui::create();
    ui::powerFade(true);
    bsp_display_unlock();
    if (!ok) { Serial.println("Not enough memory for the screen"); return; }
    delay(120);  // first frame before the light comes on
    power::setBrightness(m.brightness);
    audio::begin();
    audio::setVolume(m.volume);
    audio::setEffects(m.effects);
    if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_TIMER) audio::startUp();  // not when it wakes early for the alarm
    storage::scanStations();
    storage::scanMusic();
    storage::scanNotes();
    vTaskPrioritySet(nullptr, 2);  // above the network, or a slow connection holds up the buttons
    net::begin();
    Serial.println("Sidedeck ready");
}

void loop()
{
    power::poll();
    storage::poll();
    dev::poll();
    delay(10);
}
