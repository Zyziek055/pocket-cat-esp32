#include "CatchGame.h"

CatchGame catchGame;

void CatchGame::spawnTreat(uint32_t now) {
  treatPosition = SPAWN_Y;
  treatX = random(8, SCREEN_WIDTH - 24);
  // Golden treats stay rare: the top GOLD_PERCENT of the roll, and another one
  // only after the cooldown.
  golden = random(0, 100) >= 100 - GOLD_PERCENT && int32_t(now - goldAllowedAt) >= 0;
  if (golden) goldAllowedAt = now + GOLD_COOLDOWN_MS;
}

void CatchGame::scoreCatch(GameContext& ctx) {
  if (golden) {
    caught += GOLD_POINTS;
    ctx.sound.playHappyTone();
  } else {
    ++caught;
    ctx.sound.playClick();
  }
}

void CatchGame::start(GameContext& ctx, uint32_t now) {
  ctx.cat.setAction(MINIGAME);
  caught = barCaught = 0;
  timeLeft = ROUND_SECONDS;
  shownCaught = shownTime = -1;
  startedAt = updatedAt = now;
  catPosition = ctx.cat.getX();
  oldCatX = ctx.cat.getX();
  catDrawn = false;
  facingRight = true;
  facingChanged = false;
  ctx.cat.setFacingRight(true);
  goldAllowedAt = now;
  spawnTreat(now);
  treatY = oldTreatY = SPAWN_Y;
  oldTreatX = treatX;
  ctx.display.clearScreen();
}

bool CatchGame::step(GameContext& ctx, uint32_t now) {
  timeLeft = max(0, ROUND_SECONDS - int((now - startedAt) / 1000));
  // The bar shows the values from before this step, as the original loop did:
  // a catch reaches the bar on the next frame.
  barCaught = caught;
  if (timeLeft <= 0) return true;

  CharacterManager& cat = ctx.cat;
  InputManager& input = ctx.input;
  const float seconds = min(uint32_t(now - updatedAt), MAX_STEP_MS) / 1000.0f;
  updatedAt = now;
  oldCatX = cat.getX();
  const int direction = int(input.isDownHeld()) - int(input.isUpHeld());
  const int tap = int(input.isDownPressed()) - int(input.isUpPressed());
  // A tap wins over a hold in the same frame: exactly one step, no extra glide.
  if (tap) catPosition += tap * TAP_STEP;
  else catPosition += direction * MOVE_SPEED * seconds;
  catPosition = max(0.0f, min(float(SCREEN_WIDTH - CAT_SIZE), catPosition));
  cat.setX(int(catPosition + 0.5f));
  const bool nextFacing = (direction || tap) ? (tap ? tap : direction) > 0 : facingRight;
  facingChanged = nextFacing != facingRight;
  facingRight = nextFacing;
  cat.setFacingRight(facingRight);

  oldTreatX = treatX;
  oldTreatY = treatY;
  const float oldTreatPosition = treatPosition;
  treatPosition += fallSpeed(now) * seconds;
  // Test the swept crossing so a slow frame cannot skip the catch line.
  const bool caughtNow = oldTreatPosition < CATCH_LINE && treatPosition >= CATCH_LINE &&
                         abs((treatX + TREAT_SIZE / 2) - (cat.getX() + CAT_SIZE / 2)) < CATCH_RANGE;
  if (caughtNow || treatPosition > RESPAWN_BELOW) {
    if (caughtNow) scoreCatch(ctx);
    spawnTreat(now);
  }
  treatY = int(treatPosition);
  return false;
}

void CatchGame::draw(GameContext& ctx) {
  DisplayManager& display = ctx.display;
  CharacterManager& cat = ctx.cat;
  if (barCaught != shownCaught || timeLeft != shownTime) {
    shownCaught = barCaught;
    shownTime = timeLeft;
    display.drawMinigameTopBar("Catch", barCaught, timeLeft);
  }
  // Compose the old-treat erase, cat restoration and transparent treat in RAM.
  // The completed dirty region reaches the display only when the host presents.
  display.updateMinigameTreat(0, 0, oldTreatX, oldTreatY);
  const bool erasedCat = oldTreatY + TREAT_SIZE > cat.getY() &&
    oldTreatX + TREAT_SIZE > cat.getX() && oldTreatX < cat.getX() + CAT_SIZE;
  if (!catDrawn || oldCatX != cat.getX() || facingChanged || erasedCat) {
    display.clearTrail(oldCatX, cat.getX(), cat.getY(), CAT_SIZE, CAT_SIZE);
    cat.draw(display);
    catDrawn = true;
  }
  display.drawCatchTreat(treatX, treatY, golden);
}
