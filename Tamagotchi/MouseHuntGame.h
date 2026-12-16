#pragma once
#include "Minigame.h"

// Whack-a-mole: mice pop out of three holes; press the hole's button before
// the mouse hides. UP = left hole, DOWN = middle, ACTION = right (UP is left,
// as in Catch treats). A bell in a hole is a trap.
class MouseHuntGame final : public Minigame {
public:
  static constexpr int ROUND_SECONDS = 20;
  static constexpr uint32_t FIRST_SPAWN_MS = 220;
  static constexpr uint32_t VISIBLE_START_MS = 850, VISIBLE_END_MS = 320;  // Shrinks over the round.
  static constexpr uint32_t GAP_START_MS = 220, GAP_END_MS = 65;
  static constexpr uint32_t GAP_JITTER_MS = 90;
  static constexpr uint32_t DOUBLE_FROM_MS = 10000;                       // Two mice possible from here.
  static constexpr int DOUBLE_PERCENT = 30, TRAP_PERCENT = 17;
  static constexpr uint32_t LUNGE_MS = 250;
  static constexpr int CAT_Y = 92, CENTER_HOLE = 1;
  static constexpr int catX(int hole) { return hole == 0 ? 0 : hole == 1 ? 75 : 150; }
  static uint32_t pacedMs(uint32_t start, uint32_t end, uint32_t elapsed) {
    const uint32_t total = ROUND_SECONDS * 1000UL;
    if (elapsed > total) elapsed = total;
    return start - (start - end) * elapsed / total;
  }

  const char* name() const override { return "Mouse hunt"; }
  const char* id() const override { return "mouse"; }
  InputMode inputMode() const override { return InputMode::GameActionDown; }
  void start(GameContext& ctx, uint32_t now) override;
  bool step(GameContext& ctx, uint32_t now) override;
  void draw(GameContext& ctx) override;
  MinigameResult finish() override { return {"Hits", hits, min(5, hits / 3)}; }

  // Round state (public for the host tests).
  struct Hole { uint8_t occupant; uint32_t hideAt; };
  Hole holes[HUNT_HOLES] = {};
  int hits = 0, timeLeft = ROUND_SECONDS;
  uint32_t startedAt = 0, nextSpawnAt = 0, lungeUntil = 0;
  bool waveActive = false, lunging = false, facingRight = true;
  int8_t catHole = CENTER_HOLE;
  // What is on screen; each part is repainted only when it changes.
  uint8_t shownOccupant[HUNT_HOLES] = {};
  int shownHits = -1, shownTime = -1, shownCatX = -1;
  bool shownLunging = false, shownFacing = true;

private:
  void spawnWave(uint32_t now, uint32_t elapsed);
  void press(GameContext& ctx, int hole, uint32_t now);
};

extern MouseHuntGame mouseHuntGame;
