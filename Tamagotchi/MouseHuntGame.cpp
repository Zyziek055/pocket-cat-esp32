#include "MouseHuntGame.h"

MouseHuntGame mouseHuntGame;

namespace {
bool reached(uint32_t now, uint32_t at) { return int32_t(now - at) >= 0; }
}

void MouseHuntGame::start(GameContext& ctx, uint32_t now) {
  ctx.cat.setAction(MINIGAME);
  for (auto& hole : holes) hole = {HUNT_EMPTY, now};
  hits = 0;
  timeLeft = ROUND_SECONDS;
  startedAt = now;
  nextSpawnAt = now + FIRST_SPAWN_MS;
  waveActive = lunging = false;
  facingRight = true;
  catHole = CENTER_HOLE;
  for (auto& shown : shownOccupant) shown = 0xFF;
  shownHits = shownTime = shownCatX = -1;
  ctx.display.clearScreen();
}

void MouseHuntGame::spawnWave(uint32_t now, uint32_t elapsed) {
  const int count = elapsed >= DOUBLE_FROM_MS && random(0, 100) < DOUBLE_PERCENT ? 2 : 1;
  const uint32_t visible = pacedMs(VISIBLE_START_MS, VISIBLE_END_MS, elapsed);
  bool trapPlaced = false;
  for (int n = 0; n < count; ++n) {
    int free = 0;
    for (const auto& hole : holes) free += hole.occupant == HUNT_EMPTY;
    if (!free) break;
    int pick = random(0, free);
    for (auto& hole : holes) {
      if (hole.occupant != HUNT_EMPTY || pick--) continue;
      // At most one trap per wave, so a wave always has a mouse unless it is a lone bell.
      const bool trap = !trapPlaced && random(0, 100) < TRAP_PERCENT;
      trapPlaced |= trap;
      hole = {uint8_t(trap ? HUNT_TRAP : HUNT_MOUSE), now + visible};
      break;
    }
  }
  waveActive = true;
}

void MouseHuntGame::press(GameContext& ctx, int index, uint32_t now) {
  Hole& hole = holes[index];
  lunging = true;
  lungeUntil = now + LUNGE_MS;
  catHole = index;
  if (index != CENTER_HOLE) facingRight = index > CENTER_HOLE;
  if (hole.occupant == HUNT_MOUSE) {
    ++hits;
    hole.occupant = HUNT_EMPTY;
    ctx.sound.playClick();
  } else {
    // Empty hole or the bell: -1, never below zero.
    hits = max(0, hits - 1);
    hole.occupant = HUNT_EMPTY;
    ctx.sound.playSadTone();
  }
}

bool MouseHuntGame::step(GameContext& ctx, uint32_t now) {
  const uint32_t elapsed = now - startedAt;
  timeLeft = max(0, ROUND_SECONDS - int(elapsed / 1000));
  if (timeLeft <= 0) return true;

  // One edge per physical press; each button belongs to one hole. Presses are
  // judged before hiding, so a press in the frame a mouse leaves still hits.
  if (ctx.input.isUpPressed()) press(ctx, 0, now);
  if (ctx.input.isDownPressed()) press(ctx, 1, now);
  if (ctx.input.isActionDown()) press(ctx, 2, now);
  for (auto& hole : holes)  // An escaped mouse costs nothing.
    if (hole.occupant != HUNT_EMPTY && reached(now, hole.hideAt)) hole.occupant = HUNT_EMPTY;
  if (lunging && reached(now, lungeUntil)) {
    lunging = false;
    catHole = CENTER_HOLE;
  }

  bool empty = true;
  for (const auto& hole : holes) empty &= hole.occupant == HUNT_EMPTY;
  if (waveActive && empty) {
    waveActive = false;
    nextSpawnAt = now + pacedMs(GAP_START_MS, GAP_END_MS, elapsed) + random(0, GAP_JITTER_MS + 1);
  }
  if (!waveActive && reached(now, nextSpawnAt)) spawnWave(now, elapsed);
  return false;
}

void MouseHuntGame::draw(GameContext& ctx) {
  DisplayManager& display = ctx.display;
  if (hits != shownHits || timeLeft != shownTime) {
    shownHits = hits;
    shownTime = timeLeft;
    display.drawMinigameTopBar("Hits", hits, timeLeft);
  }
  for (int i = 0; i < HUNT_HOLES; ++i) {
    if (holes[i].occupant == shownOccupant[i]) continue;
    shownOccupant[i] = holes[i].occupant;
    display.drawHuntHole(i, holes[i].occupant);
  }
  const int x = catX(catHole);
  if (x != shownCatX || lunging != shownLunging || facingRight != shownFacing) {
    if (shownCatX >= 0) display.clearTrail(shownCatX, x, CAT_Y, 90, 90);
    display.drawHuntCat(x, CAT_Y, facingRight, lunging);
    shownCatX = x;
    shownLunging = lunging;
    shownFacing = facingRight;
  }
}
