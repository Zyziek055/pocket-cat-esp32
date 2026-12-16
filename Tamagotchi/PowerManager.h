#pragma once
#include "HardwareConfig.h"
#include <WiFi.h>
#include <esp_bt.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>

#if !CONFIG_IDF_TARGET_ESP32S3
#error "Select Seeed Studio XIAO ESP32-S3 (Arduino ESP32 core 3.x)."
#endif
static_assert(TFT_BL == 44 && BTN_WAKE == 5, "XIAO ESP32-S3 pin mapping required");

namespace PowerManager {
inline bool wokeFromSleep() { return esp_reset_reason() == ESP_RST_DEEPSLEEP; }
inline void begin() {
  // Configure LOW before releasing the latch to avoid a backlight flash.
  pinMode(TFT_BL, OUTPUT); digitalWrite(TFT_BL, LOW);
  gpio_hold_dis(gpio_num_t(TFT_BL));
  gpio_deep_sleep_hold_dis();
  rtc_gpio_deinit(gpio_num_t(BTN_WAKE));
  WiFi.mode(WIFI_OFF);
  if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_ENABLED)
    esp_bt_controller_disable();
  if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_INITED)
    esp_bt_controller_deinit();
}
inline bool armWake() {
  // EXT0 keeps RTC peripherals and their internal pull-up powered. No resistor needed.
  if (esp_sleep_enable_ext0_wakeup(gpio_num_t(BTN_WAKE), 0) != ESP_OK) return false;
  rtc_gpio_pullup_en(gpio_num_t(BTN_WAKE));
  rtc_gpio_pulldown_dis(gpio_num_t(BTN_WAKE));
  return true;
}
inline void sleep() {
  // GPIO44 is a DIGITAL pad, not RTC IO: rtc_gpio_hold_en cannot hold BL.
  digitalWrite(TFT_BL, LOW);
  ESP_ERROR_CHECK(gpio_hold_en(gpio_num_t(TFT_BL)));
  gpio_deep_sleep_hold_en();
  Serial.flush();
  esp_deep_sleep_start();
}
}
