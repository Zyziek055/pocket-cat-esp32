#include "game.h"
#include <cassert>
#include <iostream>
#include <set>

uint32_t fakeMillis = 0;
int64_t fakeRtcUs = 1000000;
int resetReason = 0;
std::map<std::string, int> Preferences::data;
int Preferences::writes = 0;

void tick(uint32_t elapsed = 0) {
  fakeMillis += elapsed;
  loop();
  input = {};
}

void tap() { input.ok = true; tick(); }
void hold() { input.menu = true; tick(); }

void sleepAndWake() {
  const int sleeps = PowerManager::sleepCount;
  fakeMillis += 60000;
  sleepIfIdle();
  assert(PowerManager::sleepCount == sleeps + 1);
  fakeRtcUs += 120000000;
  fakeMillis = 0;
  resetReason = ESP_RST_DEEPSLEEP;
  modeSelection = MODE_GAME;
  currentState = STATE_MODE_SELECT;
  lotteryVisiblePhoto = lotteryPendingSlot = -1;
  display = {};
  setup();
  assert(currentState == STATE_LOTTERY && modeSelection == MODE_LOTTERY);
}

// Advances past the pet's next day rollover, which ends the daily lottery lock.
void unlock() {
  assert(!pet.lotteryAvailable());
  tick(PetState::LOTTERY_DAY_MS);
  assert(pet.lotteryAvailable());
}

int main() {
  // Lottery remains available when the pet has died.
  Preferences::data["dead"] = 1;
  setup();
  assert(pet.isDead());
  input.down = true; tick(); assert(modeSelection == MODE_PHOTOS);
  // Gallery: random order, each photo exactly once per lap, no repeat where laps meet.
  tap(); assert(currentState == STATE_PHOTOS);
  int last = display.photoShown;
  for (int lap = 0; lap < 3 && GALLERY_PHOTO_COUNT > 1; ++lap) {
    std::set<int> seen{display.photoShown};
    for (int i = 1; i < GALLERY_PHOTO_COUNT; ++i) {
      input.down = true; tick(); seen.insert(display.photoShown);
    }
    assert(int(seen.size()) == GALLERY_PHOTO_COUNT && *seen.rbegin() < GALLERY_PHOTO_COUNT);
    last = display.photoShown;
    input.down = true; tick(); assert(display.photoShown != last);
  }
  hold(); assert(currentState == STATE_MODE_SELECT && modeSelection == MODE_PHOTOS);
  input.down = true; tick(); assert(modeSelection == MODE_LOTTERY);
  input.down = true; tick(); assert(modeSelection == MODE_GAME);
  input.up = true; tick(); assert(modeSelection == MODE_LOTTERY);
  tap();
  assert(currentState == STATE_LOTTERY && display.lotteryHasPhotos == (LOTTERY_PHOTO_COUNT > 0));
  if (LOTTERY_PHOTO_COUNT > 0) assert(display.hintShown && display.hint == "ACTION: draw|Hold ACTION: menu");
  else assert(!display.hintShown);
  sleepAndWake();
  assert(display.lotteryPhoto == -1 && display.lotteryHasPhotos == (LOTTERY_PHOTO_COUNT > 0));
  if (LOTTERY_PHOTO_COUNT == 0) {
    tap(); tick(2000);
    assert(display.lotteryFramesDrawn == 0 && display.lotteryResultsDrawn == 0);
  } else {
    // Menu takes priority mid-flip and leaves the unshown draw in the deck.
    tap(); assert(!display.hintShown); tick(200); hold();
    assert(currentState == STATE_MODE_SELECT && display.lotteryResultsDrawn == 0);
    assert(pet.lotteryAvailable()); // A cancelled draw does not use up the day.
    tap(); assert(currentState == STATE_LOTTERY && display.lotteryPhoto == -1);

    // The fake clock crosses millis rollover during the first draw.
    fakeMillis = UINT32_MAX - 300;
    int previous = -1;
    int beforePrevious = -1;
    bool sawBoundaryRepeat = false;
    for (int round = 0; round < 4; ++round) {
      std::set<int> roundPhotos;
      for (int draw = 0; draw < LOTTERY_PHOTO_COUNT; ++draw) {
        fakeDrawRank = round + draw;
        sound.muted = round % 2;
        const int tones = sound.happyTones;
        tap();
        assert(display.lotteryFramesDrawn > 0 && display.lotteryPoseShown == lotteryPose(0));
        const int frames = display.lotteryFramesDrawn;
        tap(); assert(display.lotteryFramesDrawn == frames); // Early tap cannot skip or restart.
        tick(300);
        assert(display.lotteryFramesDrawn == frames + 1 && display.lotteryPoseShown != lotteryPose(0));
        const int results = display.lotteryResultsDrawn;
        tick(LOTTERY_DURATION_MS);
        const int photo = display.lotteryPhoto;
        assert(display.lotteryResultsDrawn == results + 1);
        assert(sound.happyTones == tones + int(!sound.muted));
        assert(std::find(LOTTERY_PHOTO_INDICES, LOTTERY_PHOTO_INDICES + LOTTERY_PHOTO_COUNT, photo)
               != LOTTERY_PHOTO_INDICES + LOTTERY_PHOTO_COUNT);
        assert(roundPhotos.insert(photo).second);
        if (draw == 0 && previous == photo) sawBoundaryRepeat = true;
        assert(LOTTERY_PHOTO_COUNT == 1 || previous != photo || beforePrevious != photo);
        // One draw per pet day: the result says when the next one is.
        assert(!pet.lotteryAvailable() && pet.lastLotteryPhoto() == photo);
        assert(display.hintShown && display.hint.rfind("Next draw: ", 0) == 0);
        tick(3000);
        assert(display.lotteryResultsDrawn == results + 1 && display.lotteryPhoto == photo);
        // A tap while locked only repeats the hint.
        const int lockedFrames = display.lotteryFramesDrawn;
        display.hintShown = false;
        tap(); tick(LOTTERY_DURATION_MS);
        assert(display.lotteryFramesDrawn == lockedFrames && display.lotteryResultsDrawn == results + 1);
        assert(display.hintShown && display.hint.rfind("Next draw: ", 0) == 0);
        if (round == 0 && draw == 0) {
          assert(photo == LOTTERY_PHOTO_INDICES[0]); // The canceled draw did not consume this slot.
          sleepAndWake();
          assert(display.lotteryPhoto == photo && !pet.lotteryAvailable());
          // Leaving and re-entering keeps today's photo on the card.
          hold(); assert(currentState == STATE_MODE_SELECT);
          display = {}; tap();
          assert(currentState == STATE_LOTTERY && display.lotteryPhoto == photo);
        }
        unlock();
        beforePrevious = previous;
        previous = photo;
      }
    }
    // Every new round draws from the whole pool again; two pets need not alternate forever.
    assert(LOTTERY_PHOTO_COUNT == 1 || sawBoundaryRepeat);
  }
  hold();
  assert(currentState == STATE_MODE_SELECT && modeSelection == MODE_LOTTERY);
  input.down = true; tick(); tap();
  assert(currentState == STATE_DEAD);
  std::cout << "Lottery controls, deck, daily lock and wake passed for " << LOTTERY_PHOTO_COUNT << " eligible photos\n";
}
