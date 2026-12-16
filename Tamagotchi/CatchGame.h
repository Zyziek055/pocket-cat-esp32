#pragma once
#include "Minigame.h"

// 15 s treat-catching round. Speeds are pixels per second of elapsed time,
// independent of the frame rate. Treats are +1, a rare golden treat +3; the
// fall speeds up over the round.
class CatchGame final : public Minigame {
public:
  static constexpr int ROUND_SECONDS = 15;
  static constexpr uint32_t MAX_STEP_MS = 250;  // A long stall must not teleport the treat.
  static constexpr float FALL_SPEED = 150.0f, FALL_SPEED_END = 220.0f, MOVE_SPEED = 240.0f;
  static constexpr int TAP_STEP = 30;
  static constexpr int SPAWN_Y = 32, CATCH_LINE = 145, CATCH_RANGE = 40;
  static constexpr int TREAT_SIZE = 16, CAT_SIZE = 90, RESPAWN_BELOW = 240;
  static constexpr int GOLD_PERCENT = 7;              // Spawn roll 93..99 of 0..99.
  static constexpr uint32_t GOLD_COOLDOWN_MS = 5000;  // At most one golden treat per 5 s.
  static constexpr int GOLD_POINTS = 3;

  // Fall speed elapsed ms into the round: 150 px/s rising linearly to 220 px/s at 15 s.
  static float fallSpeedAt(uint32_t elapsed) {
    const uint32_t total = ROUND_SECONDS * 1000UL;
    if (elapsed > total) elapsed = total;
    return FALL_SPEED + (FALL_SPEED_END - FALL_SPEED) * float(elapsed) / float(total);
  }

  const char* name() const override { return "Catch treats"; }
  const char* id() const override { return "catch"; }
  void start(GameContext& ctx, uint32_t now) override;
  bool step(GameContext& ctx, uint32_t now) override;
  void draw(GameContext& ctx) override;
  MinigameResult finish() override { return {"Caught", caught, min(caught, 5)}; }

  // Round state (public for the host tests).
  int caught = 0, timeLeft = ROUND_SECONDS;  // caught is the score: sum of points.
  int barCaught = 0;                       // Top bar values, sampled before the step's physics.
  int shownCaught = -1, shownTime = -1;    // Top bar on screen.
  int treatX = 140, treatY = 0, oldTreatX = 140, oldTreatY = 0;
  bool golden = false;  // The falling treat is golden.
  int oldCatX = 0;
  float catPosition = 100, treatPosition = SPAWN_Y;
  bool catDrawn = false, facingRight = true, facingChanged = false;
  uint32_t startedAt = 0, updatedAt = 0, goldAllowedAt = 0;

private:
  void spawnTreat(uint32_t now);
  void scoreCatch(GameContext& ctx);
  float fallSpeed(uint32_t now) const { return fallSpeedAt(now - startedAt); }
};

extern CatchGame catchGame;
