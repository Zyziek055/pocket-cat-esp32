#pragma once
constexpr int ESP_RST_DEEPSLEEP = 5;
extern int resetReason;
inline int esp_reset_reason() { return resetReason; }
