#include "InputManager.h"
#include <algorithm>
#include <cassert>
#include <iostream>
uint32_t now=0;
int pins[49];
static_assert(BTN_UP == D4 && BTN_DOWN == D5 && BTN_ACTION == D6);
static_assert(BUZZER_PIN == D3 && BTN_WAKE == BTN_UP);
int main() {
 std::fill(std::begin(pins), std::end(pins), HIGH);
 InputManager input; input.begin();
 auto step=[&](uint32_t dt, bool game=false) { now+=dt; input.update(game); };
 auto quiet=[&]() { assert(!input.isActionPressed() && !input.isMenuPressed()); };
 auto press=[&]() { pins[BTN_ACTION]=LOW; step(0); step(45); quiet(); };
 auto release=[&]() { pins[BTN_ACTION]=HIGH; step(0); step(70); };
 assert(!input.anyButtonDown());
 pins[BTN_UP]=LOW; step(0,true); step(14,true); assert(!input.isUpPressed());
 step(1,true); assert(input.isUpPressed() && input.isUpHeld());
 step(100,true); assert(!input.isUpPressed() && input.isUpHeld());
 pins[BTN_UP]=HIGH; step(0,true); assert(!input.isUpHeld()); step(15,true);
 pins[BTN_UP]=LOW; step(0,true); step(15,true); assert(input.isUpPressed());
 // Holding a direction across a screen change must not repeat menu navigation.
 step(1000); assert(!input.isUpPressed());
 pins[BTN_UP]=HIGH; step(0); step(70);
 pins[BTN_UP]=LOW; step(0); step(20); assert(!input.isUpPressed());
 step(25); assert(input.isUpPressed());
 step(1000); assert(!input.isUpPressed());
 pins[BTN_UP]=HIGH; step(0); step(70);
 pins[BTN_DOWN]=LOW; step(0); step(45); assert(input.isDownPressed() && input.isDownHeld());
 step(1000); assert(!input.isDownPressed());
 pins[BTN_DOWN]=HIGH; step(0); step(70);
 // A short press fires once, only after a debounced release.
 press(); step(100); quiet(); assert(input.anyButtonDown());
 pins[BTN_ACTION]=HIGH; step(0); step(69); quiet();
 step(1); assert(input.isActionPressed() && !input.isMenuPressed() && input.anyButtonDown());
 step(1); quiet(); assert(!input.anyButtonDown());
 // A long press opens the menu while held, once, with no action on release.
 press(); step(BUTTON_LONG_PRESS_MS-46); quiet();
 step(1); assert(input.isMenuPressed() && !input.isActionPressed());
 step(3000); quiet(); assert(input.anyButtonDown());
 release(); quiet(); assert(!input.anyButtonDown());
 press(); release(); assert(input.isActionPressed()); step(0); quiet();
 // Release debounce does not turn a 799 ms tap into an 800 ms hold.
 press(); step(BUTTON_LONG_PRESS_MS-46); release();
 assert(input.isActionPressed() && !input.isMenuPressed()); step(0);
 // If rendering stalls past the threshold, classify on release too.
 press(); now+=BUTTON_LONG_PRESS_MS-45; release();
 assert(input.isMenuPressed() && !input.isActionPressed()); step(0); quiet();
 // Press/release bounce produces exactly one action, not a menu event.
 pins[BTN_ACTION]=LOW; step(0); step(20); quiet();
 pins[BTN_ACTION]=HIGH; step(0); step(10); quiet();
 press(); step(100);
 pins[BTN_ACTION]=HIGH; step(0); step(30); quiet();
 pins[BTN_ACTION]=LOW; step(0); step(10); quiet();
 release(); assert(input.isActionPressed() && !input.isMenuPressed()); step(0); quiet();
 // A glitch shorter than the press debounce is ignored entirely.
 pins[BTN_ACTION]=LOW; step(0); step(44);
 release(); quiet();
 // Release bounce after a long press cannot leak a short action.
 press(); step(BUTTON_LONG_PRESS_MS); assert(input.isMenuPressed());
 pins[BTN_ACTION]=HIGH; step(0); step(30); quiet();
 pins[BTN_ACTION]=LOW; step(0); step(20); quiet();
 release(); quiet();
 // Keys held during boot/wake are consumed until release and a new press.
 pins[BTN_UP]=pins[BTN_ACTION]=LOW; input.begin();
 step(2000); assert(input.anyButtonDown() && !input.isUpPressed()); quiet();
 pins[BTN_UP]=HIGH; release(); quiet(); assert(!input.anyButtonDown());
 pins[BTN_UP]=LOW; step(0); step(45); assert(input.isUpPressed());
 pins[BTN_UP]=HIGH; step(0); step(70);
 press(); release(); assert(input.isActionPressed()); step(0);
 // Both kinds of action remain correct across millis() rollover.
 now=UINT32_MAX-100; input.begin(); press(); step(150); release();
 assert(input.isActionPressed() && !input.isMenuPressed());
 now=UINT32_MAX-100; input.begin(); press(); step(BUTTON_LONG_PRESS_MS-45);
 assert(input.isMenuPressed() && !input.isActionPressed()); release(); quiet();
 // A normal unused D9 input no longer affects activity or menu events.
 pins[D9]=LOW; step(1000); quiet(); assert(!input.anyButtonDown());
 std::cout << "input: all checks passed\n";
}
