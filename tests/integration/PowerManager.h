#pragma once
#include "esp_sleep.h"
#include "esp_system.h"
namespace PowerManager {
inline int sleepCount = 0;
inline void begin() {}
inline bool wokeFromSleep() { return resetReason == ESP_RST_DEEPSLEEP; }
inline bool armWake() { return true; }
inline void sleep() { ++sleepCount; }
}
