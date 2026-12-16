#pragma once
#include "Minigame.h"

// Simon-style memory game: watch a growing sequence on three pads, then repeat
// it. UP = left pad, DOWN = middle, ACTION = right (the Mouse hunt layout).
// Turn based, so buttons are read in Menu mode (ACTION on release).
class EchoGame final : public Minigame {
public:
  static constexpr int MAX_STEPS = 65535, PADS = 3;
  static constexpr uint32_t START_DELAY_MS = 600;  // "Watch" before the first sequence.
  static constexpr uint32_t PAUSE_MS = 500;        // After a repeated sequence (then one gap).
  static constexpr uint32_t INPUT_TIMEOUT_MS = 5000;  // No press in the player's turn: an error.
  // No round clock: the game lasts as long as the player keeps repeating.
  static constexpr uint32_t FEEDBACK_MS = 250;     // A pressed pad stays lit this long.
  static constexpr uint32_t WIN_MS = 500;          // Happy tone and win cue after the last flash.
  static constexpr uint32_t REFLASH_GAP_MS = 60;   // A pad pressed again while lit goes dark this long.
  static constexpr int TONES[PADS] = {660, 1100, 880};
  static constexpr int CAT_X = 75, CAT_Y = 62;
  // Playback speeds up a little as the sequence grows: 400 -> 260 ms lit, 200 -> 130 ms gap.
  static constexpr uint32_t litMs(int length) { return length >= 8 ? 260 : 400 - 20 * (length - 1); }
  static constexpr uint32_t gapMs(int length) { return length >= 8 ? 130 : 200 - 10 * (length - 1); }

  // PHASE_OVER: a wrong press or a timeout; step() returns true in that frame.
  enum Phase : uint8_t { PHASE_SHOW, PHASE_INPUT, PHASE_PAUSE, PHASE_WIN, PHASE_OVER };

  const char* name() const override { return "Cat echo"; }
  const char* id() const override { return "echo"; }
  InputMode inputMode() const override { return InputMode::Menu; }
  void start(GameContext& ctx, uint32_t now) override;
  bool step(GameContext& ctx, uint32_t now) override;
  void draw(GameContext& ctx) override;
  // Score = longest sequence repeated; bonus 0..5 (1 -> 1, 4 -> 3, 8 -> 5).
  MinigameResult finish() override {
    return {"Steps", score, min(5, (score * 5 + 7) / 8), score == MAX_STEPS ? "You win!" : "You lost!"};
  }

  // Round state (public for the host tests).
  uint32_t sequenceSeed = 1, sequenceState = 1;
  uint8_t pads[PADS] = {};  // EchoPadState of each pad.
  Phase phase = PHASE_SHOW;
  int length = 1, score = 0, showIndex = 0, inputIndex = 0;
  bool showLit = false, celebrated = false;
  int8_t relightPad = -1;  // Pad that lights again at relightAt (repeated press).
  uint32_t startedAt = 0, nextAt = 0, lastPressAt = 0, feedbackUntil = 0, relightAt = 0;
  // On screen.
  uint8_t shownPads[PADS] = {};
  int shownScore = -1, shownLength = -1;
  int8_t shownCue = -1, shownCatHappy = -1;

private:
  int nextPad();
  void press(GameContext& ctx, int pad, uint32_t now);
  void fail(GameContext& ctx);
  void clearPads() { for (auto& pad : pads) pad = ECHO_IDLE; }
};

extern EchoGame echoGame;
