#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>

// 1 = one lottery draw per pet day (locked until the pet's next day rollover).
// Set to 0 to allow unlimited draws.
#ifndef LOTTERY_DAILY_LIMIT
#define LOTTERY_DAILY_LIMIT 1
#endif

// Full-screen card layout (240x240 panel): no header or footer bars.
constexpr int LOTTERY_CARD_WIDTH = 222, LOTTERY_CARD_HEIGHT = 222;
constexpr int LOTTERY_CARD_LEFT = 9, LOTTERY_CARD_TOP = 9;
constexpr int LOTTERY_DECK_OFFSET = 4;   // Second card peeking out bottom-right.
constexpr int LOTTERY_PHOTO_INSET = 5;   // Black border + thin paper frame.
// Area repainted while the card turns; also covers lift and corner sparkles.
constexpr int LOTTERY_ANIM_X = 1, LOTTERY_ANIM_Y = 0, LOTTERY_ANIM_W = 238, LOTTERY_ANIM_H = 240;

// The flip is time-based: each rendered frame shows the pose for the time it is
// drawn at, so a slow frame (the JPEG decode) skips ahead instead of stretching it.
constexpr uint32_t LOTTERY_LIFT_MS = 160;    // Anticipation: the top card rises off the deck.
constexpr uint32_t LOTTERY_CLOSE_MS = 420;   // Back side turns away, accelerating into edge-on.
constexpr uint32_t LOTTERY_EDGE_MS = 90;     // Edge-on; the photo is decoded here, out of sight.
constexpr uint32_t LOTTERY_OPEN_MS = 470;    // Photo side turns in, decelerating, and lands.
constexpr uint32_t LOTTERY_SETTLE_MS = 120;  // Corner sparkles twinkle in.
constexpr uint32_t LOTTERY_DURATION_MS =
  LOTTERY_LIFT_MS + LOTTERY_CLOSE_MS + LOTTERY_EDGE_MS + LOTTERY_OPEN_MS + LOTTERY_SETTLE_MS;
constexpr uint32_t LOTTERY_MIN_FRAME_MS = 33;  // ~30 fps cap; a card-sized push takes ~20 ms.
constexpr int LOTTERY_LIFT_PX = 8;
constexpr int LOTTERY_EDGE_WIDTH = 4;          // Edge-on card: a thin black sliver.
constexpr int LOTTERY_SPARKLE_ARM = 8;         // Corner sparkles on the result card.

struct LotteryPose {
  int16_t width;    // Visible card width, centred on the panel.
  int8_t lift;      // Pixels above the resting position.
  bool front;       // Photo side towards the viewer.
  uint8_t sparkle;  // Corner sparkle arm length; 0 while turning.
  bool operator==(const LotteryPose& o) const {
    return width == o.width && lift == o.lift && front == o.front && sparkle == o.sparkle;
  }
  bool operator!=(const LotteryPose& o) const { return !(*this == o); }
};

// A real turn: projected width is cos(angle). The angle itself eases in while
// closing and out while opening, so the card is slow at rest and fast edge-on.
inline LotteryPose lotteryPose(uint32_t elapsed) {
  constexpr float QUARTER_TURN = 1.5707964f;
  const auto fraction = [](uint32_t t, uint32_t total) { return float(t) / float(total); };
  const auto px = [](float value) { return int(value + 0.5f); };
  const auto turned = [&](float projected) {
    return int16_t(px(LOTTERY_EDGE_WIDTH + (LOTTERY_CARD_WIDTH - LOTTERY_EDGE_WIDTH) * projected));
  };
  if (elapsed < LOTTERY_LIFT_MS) {
    const float u = 1.0f - fraction(elapsed, LOTTERY_LIFT_MS);
    return {LOTTERY_CARD_WIDTH, int8_t(px(LOTTERY_LIFT_PX * (1.0f - u*u))), false, 0};
  }
  elapsed -= LOTTERY_LIFT_MS;
  if (elapsed < LOTTERY_CLOSE_MS) {
    const float u = fraction(elapsed, LOTTERY_CLOSE_MS);
    const float angle = QUARTER_TURN * u * (0.4f + 0.6f*u);
    return {turned(cosf(angle)), LOTTERY_LIFT_PX, false, 0};
  }
  elapsed -= LOTTERY_CLOSE_MS;
  if (elapsed < LOTTERY_EDGE_MS) return {LOTTERY_EDGE_WIDTH, LOTTERY_LIFT_PX, true, 0};
  elapsed -= LOTTERY_EDGE_MS;
  if (elapsed < LOTTERY_OPEN_MS) {
    const float v = fraction(elapsed, LOTTERY_OPEN_MS);
    const float angle = QUARTER_TURN * v * (1.6f - 0.6f*v);
    const float land = v*v*(3.0f - 2.0f*v);
    return {turned(sinf(angle)), int8_t(px(LOTTERY_LIFT_PX * (1.0f - land))), true, 0};
  }
  elapsed -= LOTTERY_OPEN_MS;
  const uint8_t arm = elapsed < LOTTERY_SETTLE_MS/3 ? 3 : elapsed < 2*LOTTERY_SETTLE_MS/3 ? 6 : LOTTERY_SPARKLE_ARM;
  return {LOTTERY_CARD_WIDTH, 0, true, arm};
}

// One bit per pet keeps the whole round small enough to retain during deep sleep.
template<int Count>
class LotteryDeck {
  uint8_t seen[Count > 0 ? (Count + 7) / 8 : 1] = {};
  int remaining = 0;

public:
  int choose(long (*randomBelow)(long)) {
    if (Count == 0) return -1;
    if (remaining == 0) {
      memset(seen, 0, sizeof(seen));
      remaining = Count;
    }
    for (int attempt = 0; attempt < 2; ++attempt) {
      long rank = randomBelow(remaining);
      for (int slot = 0; slot < Count; ++slot) {
        if (seen[slot / 8] & (1u << (slot % 8))) continue;
        if (rank-- == 0) return slot;
      }
      // RTC contents disagree with the counter (e.g. brown-out): start a fresh round.
      memset(seen, 0, sizeof(seen));
      remaining = Count;
    }
    return -1;
  }

  // A draw only counts when the photo is revealed. Leaving mid-flip cancels it.
  void reveal(int slot) {
    if (slot < 0 || slot >= Count || (seen[slot / 8] & (1u << (slot % 8)))) return;
    seen[slot / 8] |= 1u << (slot % 8);
    --remaining;
  }
};
