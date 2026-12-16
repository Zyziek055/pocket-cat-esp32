#pragma once
#include <Arduino.h>
#define TFT_CS D0
#define TFT_DC D1
#define TFT_RST D2
#define TFT_BL D7
#define TFT_CLK D8
#define TFT_MOSI D10
#define BTN_UP D4
#define BTN_DOWN D5
#define BTN_ACTION D6
// D6/GPIO43 cannot wake the ESP32-S3 from deep sleep; use Up (RTC GPIO5).
#define BTN_WAKE BTN_UP
#define BUZZER_PIN D3
constexpr uint32_t BUTTON_LONG_PRESS_MS = 800;
constexpr int SCREEN_WIDTH = 240;
constexpr int SCREEN_HEIGHT = 240;
constexpr int DISPLAY_ROTATION = 2; // The display is mounted upside down.
// 10-bit PWM duty: lower = softer; 0 disables sound, 512 is full square wave.
constexpr int BUZZER_DUTY = 16;
// Video uses 8-bit PWM on the fitted piezo with a 220 ohm series resistor.
// Silence sits at half the selected duty range. A magnetic buzzer may need
// a transistor driver to handle the DC current.
constexpr uint32_t BUZZER_PCM_CARRIER_HZ = 78125;  // 40 MHz / 256 steps / 2
constexpr int BUZZER_PCM_LEVEL = 255;

// Hardware SPI clock; lower for displays/wiring that cannot sustain 40 MHz.
#ifndef TFT_SPI_HZ
#define TFT_SPI_HZ 40000000UL
#endif
