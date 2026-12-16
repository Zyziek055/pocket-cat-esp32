#pragma once
#include <cstdint>
constexpr int HIGH=1, LOW=0, INPUT_PULLUP=2;
// XIAO ESP32-S3 board labels, matching the installed Arduino variant.
constexpr int D0=1,D1=2,D2=3,D3=4,D4=5,D5=6,D6=43,D7=44,D8=7,D9=8,D10=9;
extern uint32_t now;
extern int pins[49];
inline uint32_t millis() { return now; }
inline int digitalRead(int pin) { return pins[pin]; }
inline void pinMode(int,int) {}
