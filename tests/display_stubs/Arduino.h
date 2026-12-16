#pragma once
#include <cstdint>
#include <algorithm>
#define PROGMEM
#define OUTPUT 1
#define HIGH 1
#define D0 0
#define D1 1
#define D2 2
#define D3 3
#define D4 4
#define D5 5
#define D6 6
#define D7 7
#define D8 8
#define D9 9
#define D10 10
inline void pinMode(int,int) {}
inline void digitalWrite(int,int) {}
template<class T> T constrain(T v,T lo,T hi) { return std::max(lo,std::min(hi,v)); }
inline uint16_t pgm_read_word(const uint16_t* p) { return *p; }

using std::min; using std::max;
inline void delay(int) {}
struct SerialFake { void println(const char*) {} }; inline SerialFake Serial;

inline uint32_t displayTestMillis=0;
inline uint32_t millis() { return displayTestMillis; }

inline uint8_t pgm_read_byte(const uint8_t* p) { return *p; }
