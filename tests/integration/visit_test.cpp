// Visit a friend in the Play list: playback state, reward, daily lock, abort,
// refusals and deep sleep. Built with ARDUINO_ARCH_ESP32 for sleepIfIdle and
// restoreScreen; VideoPlayer is the fake from fakes.h.
#include "game.h"
#include <cassert>
#include <iostream>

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

// A new pet (power-on boot, no retained RTC state) on the pet screen.
void fresh(int mood = 40, int energy = 100, int food = 80) {
  Preferences::data = {{"version", 2}, {"foodUnits", food * 60}, {"moodUnits", mood * 60}, {"energyUnits", energy * 60}};
  Preferences::blob.clear();
  resetReason = 0;
  pet.begin();
  display = {};
  videoPlayer = {};
  VideoPlayer::available = true;
  VideoPlayer::lengthMs = 10000;
  currentState = STATE_MAIN;
  careFeedback[0] = 0;
  input = {};
}

// Pet screen -> care menu -> Play -> the Visit a friend row.
void openVisitRow() {
  currentState = STATE_MAIN;
  careSelection = 1;
  tap(); assert(currentState == STATE_MENU && menuSelection == 1);
  tap(); assert(currentState == STATE_GAME_MENU);
  menuSelection = VISIT_ITEM;
}

std::string visitRow() { return display.gameMenu.at(VISIT_ITEM); }

int main() {
  setup();
  fresh();
  openVisitRow();
  // After the minigames, before Back; the label fits the 14-character rows.
  assert((display.gameMenu == std::vector<std::string>{"Catch treats", "Mouse hunt", "Cat echo", "Visit a friend", "Back"}));
  for (const auto& row : display.gameMenu) assert(row.size() <= 14);
  menuSelection = 0;
  for (int i = 0; i < VISIT_ITEM; ++i) { input.down = true; tick(); }
  assert(menuSelection == VISIT_ITEM && display.gameMenuSelected == VISIT_ITEM);

  // Choose -> playback. Playback is activity: no deep sleep however long it runs.
  VideoPlayer::lengthMs = 120000;
  const int energy = pet.getEnergy(), sleeps = PowerManager::sleepCount, cancels = input.cancels;
  tap();
  assert(currentState == STATE_VIDEO && videoPlayer.starts == 1 && videoPlayer.active());
  for (int i = 0; i < 119; ++i) tick(1000);
  assert(currentState == STATE_VIDEO && PowerManager::sleepCount == sleeps);
  assert(pet.visitAvailable());  // Nothing is applied before the end.
  const int before = pet.getHappiness(), happy = sound.happyTones;
  tick(1000);
  // Finished: +30 Mood, no energy cost, locked, back on the list with a hint.
  assert(currentState == STATE_GAME_MENU && menuSelection == VISIT_ITEM && !videoPlayer.active());
  assert(videoPlayer.stops == 1 && input.cancels == cancels + 1);
  assert(pet.getHappiness() >= before + 29 && pet.getHappiness() <= before + 30);
  assert(display.hintShown && display.hint == "Nice visit!|Mood +" + std::to_string(pet.getHappiness() - before));
  assert(pet.getEnergy() >= energy - 1 && sound.happyTones == happy + 1);
  assert(!pet.visitAvailable() && visitRow() == "Visit a friend");
  assert(Preferences::data.count("visitLockMs") && Preferences::data["visitLockMs"] > 0);  // Saved at once.
  tick(HINT_DURATION_MS); assert(!display.hintShown);

  // Chosen again while locked: only a hint with the wait.
  tap();
  assert(currentState == STATE_GAME_MENU && videoPlayer.starts == 1);
  assert(display.hintShown && display.hint.rfind("Visited today|Next visit: ", 0) == 0);
  // Back still leaves the list (and takes the hint with it).
  menuSelection = BACK_ITEM; tap();
  assert(currentState == STATE_MENU && !display.hintShown);

  // The lock survives deep sleep and wakes on the list, the row still "Visit a friend".
  openVisitRow();
  const uint32_t left = pet.visitMsLeft();
  fakeMillis += 60000; sleepIfIdle();
  assert(PowerManager::sleepCount == sleeps + 1);
  fakeRtcUs += 30 * 60000000LL;  // Half an hour asleep counts towards the wait.
  fakeMillis = 0; resetReason = ESP_RST_DEEPSLEEP;
  currentState = STATE_MODE_SELECT; display = {};
  setup();
  assert(currentState == STATE_GAME_MENU && visitRow() == "Visit a friend" && !pet.visitAvailable());
  assert(!pet.visitAvailable() && pet.visitMsLeft() <= left - 60000 - 30 * 60000);
  // Available again at the pet's day rollover; the row says so after a redraw.
  tick(pet.visitMsLeft() - 1); assert(!pet.visitAvailable());
  tick(1); assert(pet.visitAvailable());
  input.down = true; tick(); assert(visitRow() == "Visit a friend");

  // Long press mid-video: back to the list, nothing given, nothing used up.
  fresh();
  openVisitRow();
  tap(); assert(currentState == STATE_VIDEO);
  tick(3000);
  const int mood = pet.getHappiness(), clicks = sound.clicks;
  hold();
  assert(currentState == STATE_GAME_MENU && menuSelection == VISIT_ITEM && !videoPlayer.active());
  assert(pet.visitAvailable() && pet.getHappiness() == mood && !display.hintShown && sound.clicks == clicks + 1);
  assert(!Preferences::data.count("visitLockMs") || Preferences::data["visitLockMs"] == 0);
  assert(visitRow() == "Visit a friend");
  // And it can be played in full right after.
  tap(); assert(currentState == STATE_VIDEO);
  tick(VideoPlayer::lengthMs); assert(currentState == STATE_GAME_MENU && !pet.visitAvailable());

  // Mood is clamped at 100: the hint shows the real gain.
  fresh(90);
  openVisitRow(); tap(); tick(VideoPlayer::lengthMs);
  assert(pet.getHappiness() == 100 && display.hint == "Nice visit!|Mood +10");

  // Asleep: refused with a hint, the pet keeps sleeping, nothing used up.
  fresh();
  pet.forceSleep();
  openVisitRow(); tap();
  assert(currentState == STATE_GAME_MENU && videoPlayer.starts == 0);
  assert(display.hint == "Cat is asleep|Wake it first" && pet.isSleeping() && pet.visitAvailable());

  // No (valid) media partition: a hint, nothing used up.
  fresh();
  VideoPlayer::available = false;
  openVisitRow(); tap();
  assert(currentState == STATE_GAME_MENU && display.hint == "No video|Flash media.bin" && pet.visitAvailable());

  // Death mid-video shows the grave; the player is stopped and nothing is given.
  fresh(40, 100, 0);
  VideoPlayer::lengthMs = 200000000;
  openVisitRow(); tap(); assert(currentState == STATE_VIDEO);
  tick(86400000);
  assert(currentState == STATE_DEAD && !videoPlayer.active() && pet.visitAvailable());

  // A retained video state (not expected: playback keeps the device awake)
  // wakes on the list with nothing given.
  fresh();
  retainedUI = {RETAINED_UI_MAGIC, int(STATE_VIDEO), MODE_GAME, 0, 1, 1, 100, false, false, -1, 0};
  pet.prepareSleep();
  fakeMillis = 0; resetReason = ESP_RST_DEEPSLEEP; display = {};
  setup();
  assert(currentState == STATE_GAME_MENU && menuSelection == VISIT_ITEM && pet.visitAvailable());
  assert(!videoPlayer.active());
  std::cout << "Visit a friend: menu, playback, reward, daily lock, abort and refusals passed\n";
}
