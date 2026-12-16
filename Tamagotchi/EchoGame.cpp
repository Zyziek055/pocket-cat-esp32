#include "EchoGame.h"

EchoGame echoGame;

namespace {
bool reached(uint32_t now, uint32_t at) { return int32_t(now - at) >= 0; }
const char* const CUES[] = {"Watch", "Your turn", "Well done!", "You win!"};  // By Phase.
static_assert(sizeof(CUES) / sizeof(CUES[0]) == EchoGame::PHASE_OVER, "one cue per phase before OVER");
}

// Replay the same xorshift32 stream for the show and input phases of each level.
int EchoGame::nextPad() {
  sequenceState ^= sequenceState << 13;
  sequenceState ^= sequenceState >> 17;
  sequenceState ^= sequenceState << 5;
  return sequenceState % PADS;
}

void EchoGame::start(GameContext& ctx, uint32_t now) {
  ctx.cat.setAction(MINIGAME);
  sequenceState = sequenceSeed = random(1, 0x7fffffff);
  clearPads();
  phase = PHASE_SHOW;
  length = 1;
  score = showIndex = inputIndex = 0;
  showLit = celebrated = false;
  relightPad = -1;
  startedAt = lastPressAt = feedbackUntil = relightAt = now;
  nextAt = now + START_DELAY_MS;
  for (auto& shown : shownPads) shown = 0xFF;
  shownScore = shownLength = -1;
  shownCue = shownCatHappy = -1;
  ctx.display.clearScreen();
}

void EchoGame::fail(GameContext& ctx) {
  // The round ends at once: the host shows the result in this same frame.
  ctx.sound.playSadTone();
  phase = PHASE_OVER;
}

void EchoGame::press(GameContext& ctx, int pad, uint32_t now) {
  if (phase != PHASE_INPUT) return;  // Presses while watching are ignored.
  lastPressAt = now;
  if (pad != nextPad()) { fail(ctx); return; }
  // Feedback flash. A pad still lit from the previous press goes dark briefly
  // first, so a repeated press is visible even when muted.
  const bool stillLit = pads[pad] == ECHO_LIT;
  clearPads();
  relightPad = -1;
  if (stillLit) {
    relightPad = int8_t(pad);
    relightAt = now + REFLASH_GAP_MS;
  } else {
    pads[pad] = ECHO_LIT;
    relightAt = now;
  }
  feedbackUntil = relightAt + FEEDBACK_MS;
  ctx.sound.playTone(TONES[pad], FEEDBACK_MS);
  if (++inputIndex < length) return;
  score = length;
  if (length == MAX_STEPS) {
    phase = PHASE_WIN;  // The happy tone follows the pad's own tone and flash.
    nextAt = feedbackUntil;
  } else {
    phase = PHASE_PAUSE;
    nextAt = now + PAUSE_MS;
  }
}

bool EchoGame::step(GameContext& ctx, uint32_t now) {
  if (relightPad >= 0 && reached(now, relightAt)) {
    pads[relightPad] = ECHO_LIT;
    relightPad = -1;
  }
  if (phase == PHASE_WIN && reached(now, nextAt)) {
    if (celebrated) return true;
    clearPads();
    ctx.sound.playHappyTone();
    celebrated = true;
    nextAt = now + WIN_MS;
  }

  if (phase == PHASE_INPUT && reached(now, lastPressAt + INPUT_TIMEOUT_MS)) {
    fail(ctx);
    return true;
  }
  if (ctx.input.isUpPressed()) press(ctx, 0, now);
  if (ctx.input.isDownPressed()) press(ctx, 1, now);
  if (ctx.input.isActionPressed()) press(ctx, 2, now);
  if (phase == PHASE_OVER) return true;

  if (phase == PHASE_INPUT || phase == PHASE_PAUSE) {
    if (relightPad < 0 && reached(now, feedbackUntil)) clearPads();
  }
  if (phase == PHASE_PAUSE && reached(now, nextAt)) {
    clearPads();
    ++length;  // The bar shows the new level only once it is played.
    phase = PHASE_SHOW;
    sequenceState = sequenceSeed;
    showIndex = 0;
    showLit = false;
    nextAt = now + gapMs(length);  // A dark gap first, so playback is not mistaken for the last press.
  }
  if (phase == PHASE_SHOW && reached(now, nextAt)) {
    if (showLit) {
      clearPads();
      showLit = false;
      if (++showIndex == length) {
        phase = PHASE_INPUT;
        sequenceState = sequenceSeed;
        inputIndex = 0;
        lastPressAt = now;
      } else {
        nextAt = now + gapMs(length);
      }
    } else {
      const int pad = nextPad();
      pads[pad] = ECHO_LIT;
      showLit = true;
      nextAt = now + litMs(length);
      ctx.sound.playTone(TONES[pad], int(litMs(length)));
    }
  }
  return false;
}

void EchoGame::draw(GameContext& ctx) {
  DisplayManager& display = ctx.display;
  if (score != shownScore || length != shownLength) {
    shownScore = score;
    shownLength = length;
    display.drawMinigameTopBar("Steps", score, length, "Level");
  }
  // The cue tells whose turn it is, so the game also works muted.
  const int8_t cue = int8_t(phase);
  if (cue < PHASE_OVER && cue != shownCue) {
    shownCue = cue;
    display.drawEchoCue(CUES[cue]);
  }
  const int8_t happy = phase == PHASE_PAUSE || phase == PHASE_WIN;
  if (happy != shownCatHappy) {
    shownCatHappy = happy;
    display.drawHuntCat(CAT_X, CAT_Y, true, happy);
  }
  for (int i = 0; i < PADS; ++i) {
    if (pads[i] == shownPads[i]) continue;
    shownPads[i] = pads[i];
    display.drawEchoPad(i, pads[i]);
  }
}
