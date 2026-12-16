#pragma once
#include "HardwareConfig.h"
// How the buttons are read on the current screen. Menu: every press is one
// event (45/70 ms debounce). GameDirections: UP/DOWN use a 15 ms press/release
// debounce and report held state for smooth movement. ACTION is the same in
// all modes (short press on release, 800 ms hold = mode select).
// GameActionDown: like GameDirections, plus isActionDown() fires once at the
// debounced ACTION press edge, for games that react immediately. ACTION then
// uses 15 ms press and release debounce so rapid taps are separate presses.
// Hold and release classification are unchanged: a press that becomes a long
// press still opens mode select and gives no short action on release.
enum class InputMode : uint8_t { Menu, GameDirections, GameActionDown };
class InputManager {
  struct Button {
    uint8_t pin;
    bool raw = HIGH, stable = HIGH, pressed = false;
    uint32_t changed = 0;
  };
  Button buttons[3] = {{BTN_UP}, {BTN_DOWN}, {BTN_ACTION}};
  bool actionActive = false, menuPressed = false, actionDown = false, actionCancelled = false;
  uint32_t actionStartedAt = 0;
public:
  void begin() {
    actionActive = menuPressed = actionDown = actionCancelled = false;
    for (auto &b : buttons) {
      pinMode(b.pin, INPUT_PULLUP);
      b.raw = b.stable = digitalRead(b.pin);
      b.pressed = false; b.changed = millis();
    }
  }
  bool anyButtonDown() const {
    for (const auto &b : buttons) if (!b.raw || !b.stable || b.pressed) return true;
    return menuPressed;
  }
  void update(bool gameDirections = false) {
    update(gameDirections ? InputMode::GameDirections : InputMode::Menu);
  }
  void update(InputMode mode) {
    const bool actionEdge = mode == InputMode::GameActionDown;
    const bool gameDirections = actionEdge || mode == InputMode::GameDirections;
    uint32_t now = millis();
    menuPressed = actionDown = false;
    for (int i = 0; i < 3; ++i) {
      auto &b = buttons[i]; b.pressed = false;
      bool raw = digitalRead(b.pin);
      if (raw != b.raw) { b.raw = raw; b.changed = now; }
      const bool fast = i < 2 ? gameDirections : actionEdge;
      const uint32_t debounce = fast ? 15u : (raw ? 70u : 45u);
      if (now - b.changed >= debounce && b.stable != raw) {
        b.stable = raw;
        if (i < 2) {
          if (!raw) b.pressed = true;
        } else if (!raw) {
          actionActive = true;
          actionCancelled = false;
          actionStartedAt = b.changed;
          actionDown = actionEdge;
        } else if (actionActive) {
          // Classify by release time, excluding release debounce. A delayed
          // frame may observe a complete long press only after release.
          menuPressed = uint32_t(b.changed - actionStartedAt) >= BUTTON_LONG_PRESS_MS;
          b.pressed = !menuPressed && !actionCancelled;
          actionActive = false;
        }
      }
    }
    const auto &action = buttons[2];
    if (actionActive && !action.raw && !action.stable &&
        uint32_t(now - actionStartedAt) >= BUTTON_LONG_PRESS_MS) {
      menuPressed = true;
      actionActive = false; // No repeat and no short action on release.
    }
  }
  bool isUpHeld() const { return !buttons[0].raw && !buttons[0].stable; }
  bool isDownHeld() const { return !buttons[1].raw && !buttons[1].stable; }
  bool isUpPressed() const { return buttons[0].pressed; }
  bool isDownPressed() const { return buttons[1].pressed; }
  bool isActionPressed() const { return buttons[2].pressed; }
  bool isMenuPressed() const { return menuPressed; }
  // Suppress the short action of the ACTION press in progress (on its release).
  // Mode select is unaffected: held to 800 ms from its start, it still opens once.
  void cancelAction() { actionCancelled = true; }
  // GameActionDown only: the ACTION press edge, once per physical press.
  bool isActionDown() const { return actionDown; }
};
