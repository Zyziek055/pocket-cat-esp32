#include "HardwareConfig.h"
#include "Photos.h"
#include "PhotoShuffle.h"
#include "Lottery.h"
#include "PetState.h"
#include "DisplayManager.h"
#include "InputManager.h"
#include "SoundManager.h"
#include "CharacterManager.h"
#include "Minigame.h"
#include "HighScores.h"
#include "VideoPlayer.h"
#ifdef ARDUINO_ARCH_ESP32
#include "PowerManager.h"
#endif
// Values are retained across deep sleep (RetainedUI): only append.
enum GameState { STATE_MODE_SELECT,
                 STATE_PHOTOS,
                 STATE_MAIN,
                 STATE_MENU,
                 STATE_SETTINGS,
                 STATE_DEAD,
                 STATE_MINIGAME,
                 STATE_RESULT,
                 STATE_LOTTERY,
                 STATE_GAME_MENU,
                 STATE_VIDEO };  // "Visit a friend" playback.

enum ModeSelection { MODE_GAME, MODE_PHOTOS, MODE_LOTTERY, MODE_COUNT };

GameState currentState = STATE_MODE_SELECT;
PetState pet;
DisplayManager display;
InputManager input;
SoundManager sound;
CharacterManager cat;
int modeSelection = 0;
int photoIndex = 0;                // Position in this lap's random order, not a PHOTOS index.
bool slideshow = false;
// Random gallery order, kept across deep sleep with photoIndex (see RetainedUI).
#ifdef ARDUINO_ARCH_ESP32
RTC_DATA_ATTR
#endif
PhotoShuffle<GALLERY_PHOTO_COUNT> galleryOrder;
uint32_t photoChangedAt = 0;
#ifdef ARDUINO_ARCH_ESP32
RTC_DATA_ATTR
#endif
LotteryDeck<LOTTERY_PHOTO_COUNT> lotteryDeck;
int lotteryPendingSlot = -1;
int lotteryVisiblePhoto = -1;
uint32_t lotteryStartedAt = 0;
uint32_t lotteryFrameAt = 0;
bool lotteryFrameShown = false;
LotteryPose lotteryShownPose{};
int lastCatX = 100;
int lastPoopCount = -1;
int menuSelection = 0;
int careSelection = 0;
int gameSelection = 0;             // Last started minigame; the game list opens on it.
Minigame* activeGame = nullptr;    // Round in progress (STATE_MINIGAME).
GameContext gameContext{display, input, sound, cat};
VideoPlayer videoPlayer;           // Visit a friend (STATE_VIDEO).
// Play submenu rows: the minigames, then Visit a friend and Back.
constexpr int VISIT_ITEM = MINIGAME_COUNT, BACK_ITEM = MINIGAME_COUNT + 1, GAME_MENU_ITEMS = MINIGAME_COUNT + 2;
int lastAge = -1;
char careFeedback[39] = "";
uint32_t feedbackAt = 0;
// Control hints are display-only timers: they never touch lastButtonAt, so
// they cannot keep the device awake. Not retained across deep sleep.
constexpr uint32_t HINT_DURATION_MS = 2500;
uint32_t hintShownAt = 0;
bool photosHintSeen = false, gameHintSeen = false;

void showFeedback(const char* message) {
  snprintf(careFeedback, sizeof(careFeedback), "%s", message);
  feedbackAt = millis();
}

void showHint(const char* line1, const char* line2) {
  display.drawHint(line1, line2);
  hintShownAt = millis();
}

void expireHint() {
  if (display.hintVisible() && uint32_t(millis() - hintShownAt) >= HINT_DURATION_MS) display.clearHint();
}

// Critical stats blink at 1 Hz (two repaints per second, only while critical).
bool statBlink() { return (millis() / 500) % 2; }

// The pet screen in the frame buffer, not yet presented.
void drawPetScreen() {
  display.forceFullRedraw(pet.getHunger(), pet.getHappiness(), pet.getEnergy());
  display.drawMainScreen(pet.getHunger(), pet.getHappiness(), pet.getEnergy(), statBlink());
  lastPoopCount = -1;
  lastAge = pet.getAge();
  lastCatX = cat.getX();
  display.drawCareFeedback(careFeedback);
  display.drawPetDetails(pet.getAge());
  if (pet.isSleeping()) cat.setAction(SLEEPING);
  else if (cat.getCurrentAction() == SLEEPING || cat.getCurrentAction() == WALKING || cat.getCurrentAction() == SAD)
    cat.setAction(pet.getHunger() <= 20 || pet.getHappiness() <= 20 ? SAD : WALKING);
  cat.draw(display);
  display.drawPoops(pet.getPoopCount());
}

void showMain() {
  currentState = STATE_MAIN;
  drawPetScreen();
  display.present();
}

void showDeath() {
  videoPlayer.stop(sound);  // Death mid-visit: no reward, buzzer restored first.
  cat.setAction(DEAD);
  currentState = STATE_DEAD;
  menuSelection = 0;
  careFeedback[0] = '\0';
  sound.playSadTone();
  display.forceFullRedraw(pet.getHunger(), pet.getHappiness(), pet.getEnergy());
  display.drawGameOver(menuSelection);
}

void enterGame() {
  if (pet.isDead()) showDeath();
  else showMain();
}

// Entering from the mode menu explains the two game controls once per session.
void enterGameFromModeMenu() {
  if (!gameHintSeen && !pet.isDead() && !careFeedback[0]) {
    showFeedback("ACTION: care menu\nHold ACTION: modes");
    gameHintSeen = true;
  }
  enterGame();
}

void showPhoto() { display.drawPhoto(GALLERY_PHOTO_COUNT ? galleryOrder.at(photoIndex) : 0, slideshow); }

// Past the last photo a new lap starts with a fresh shuffle; going back before the
// first one wraps within the current lap.
void stepPhoto(int direction) {
  photoIndex += direction;
  if (photoIndex >= GALLERY_PHOTO_COUNT) {
    galleryOrder.shuffle(random, galleryOrder.at(GALLERY_PHOTO_COUNT - 1));
    photoIndex = 0;
  } else if (photoIndex < 0) {
    photoIndex = GALLERY_PHOTO_COUNT - 1;
  }
}

void enterPhotos() {
  currentState = STATE_PHOTOS;
  photoChangedAt = millis();
  if (photoIndex < 0 || photoIndex >= GALLERY_PHOTO_COUNT || !galleryOrder.valid()) {
    galleryOrder.shuffle(random);
    photoIndex = 0;
  }
  showPhoto();
}

bool inPetGame() {
  return currentState != STATE_MODE_SELECT && currentState != STATE_PHOTOS && currentState != STATE_LOTTERY;
}

bool isLotteryPhoto(int photo) {
  for (int i = 0; i < LOTTERY_PHOTO_COUNT; ++i) if (LOTTERY_PHOTO_INDICES[i] == photo) return true;
  return false;
}

bool lotteryLocked() { return LOTTERY_DAILY_LIMIT && !pet.lotteryAvailable(); }

// "Next draw: 5h 12m" (rounded up, so it never says 0m while still locked).
void formatWait(char* line, size_t size, const char* label, uint32_t msLeft) {
  const unsigned long minutes = (msLeft + 59999UL) / 60000UL;
  if (minutes >= 60) snprintf(line, size, "%s: %luh %02lum", label, minutes / 60, minutes % 60);
  else snprintf(line, size, "%s: %lum", label, minutes);
}

void showLotteryLockedHint() {
  char line[24];
  formatWait(line, sizeof(line), "Next draw", pet.lotteryMsLeft());
  showHint(line, "Hold ACTION: menu");
}

void showLottery(int visiblePhoto) {
  currentState = STATE_LOTTERY;
  lotteryPendingSlot = -1;
  // While locked, today's photo stays on the card, even after a power loss.
  if (visiblePhoto < 0 && lotteryLocked() && isLotteryPhoto(pet.lastLotteryPhoto()))
    visiblePhoto = pet.lastLotteryPhoto();
  lotteryVisiblePhoto = visiblePhoto;
  if (visiblePhoto >= 0) display.drawLotteryResult(visiblePhoto);
  else display.drawLotteryReady(LOTTERY_PHOTO_COUNT > 0);
  if (LOTTERY_PHOTO_COUNT == 0) return;
  if (lotteryLocked()) showLotteryLockedHint();
  else showHint("ACTION: draw", "Hold ACTION: menu");
}

void updateLottery() {
  const uint32_t now = millis();
  if (lotteryPendingSlot < 0) {
    if (!input.isActionPressed()) { expireHint(); return; }
    if (lotteryLocked()) {
      // Today's draw is used up: say when the next one is instead.
      if (LOTTERY_PHOTO_COUNT > 0) { sound.playClick(); showLotteryLockedHint(); }
      return;
    }
    lotteryPendingSlot = lotteryDeck.choose(random);
    if (lotteryPendingSlot < 0) return;
    display.clearHint();
    lotteryStartedAt = now;
    lotteryFrameShown = false;
    sound.playClick();
  }

  const int photo = LOTTERY_PHOTO_INDICES[lotteryPendingSlot];
  const uint32_t elapsed = now - lotteryStartedAt;
  if (elapsed >= LOTTERY_DURATION_MS) {
    lotteryDeck.reveal(lotteryPendingSlot);
    lotteryPendingSlot = -1;
    lotteryVisiblePhoto = photo;
    display.drawLotteryResult(photo);
    if (LOTTERY_DAILY_LIMIT) {
      pet.lockLotteryUntilNextDay(photo);
      showLotteryLockedHint();
    } else showHint("ACTION: draw again", "Hold ACTION: menu");
    sound.playHappyTone();
  } else if (!lotteryFrameShown || uint32_t(now - lotteryFrameAt) >= LOTTERY_MIN_FRAME_MS) {
    // At most ~30 fps, and only when the card actually moved (not while it
    // holds a pose). Only runs during the ~1.3 s flip; idle draws nothing.
    const LotteryPose pose = lotteryPose(elapsed);
    if (!lotteryFrameShown || pose != lotteryShownPose) {
      display.drawLotteryFrame(pose, photo);
      lotteryShownPose = pose;
      lotteryFrameShown = true;
      lotteryFrameAt = now;
    }
  }
}

const int NUM_MENU_ITEMS = 6;

constexpr uint32_t MG_RESULT_DURATION_MS = 2500;
uint32_t mgResultEnteredAt = 0;
bool mgResultPlayed = false;
bool resultHasReplay = false, retrySelected = true;
constexpr int MIN_PLAY_ENERGY = 3;

// Game list: every minigame, Visit a friend, then Back. full repaints the panel,
// otherwise only the highlight text changes. The row always reads "Visit a friend"; after
// today's visit, choosing it shows "Visited today" and the wait in the hint strip instead.
void showGameMenu(bool full) {
  const char* items[GAME_MENU_ITEMS];
  for (int i = 0; i < MINIGAME_COUNT; ++i) items[i] = MINIGAMES[i]->name();
  items[VISIT_ITEM] = "Visit a friend";
  items[BACK_ITEM] = "Back";
  if (full) display.drawGameMenu(items, GAME_MENU_ITEMS, menuSelection);
  else display.updateGameMenu(items, GAME_MENU_ITEMS, menuSelection);
}

// Visit a friend: plays media.bin, then +30 Mood once per pet day. Unlike a
// minigame it costs no energy and has no result screen.
void startVisit() {
  if (pet.isDead()) { showDeath(); return; }
  if (pet.isSleeping()) { showHint("Cat is asleep", "Wake it first"); return; }
  if (!pet.visitAvailable()) {
    char line[24];
    formatWait(line, sizeof(line), "Next visit", pet.visitMsLeft());
    showHint("Visited today", line);
    return;
  }
  if (!videoPlayer.start(display, sound)) { showHint("No video", "Flash media.bin"); return; }
  currentState = STATE_VIDEO;
}

// completed: the clip played to the end (reward and lock). Otherwise it was
// left early: nothing is given or used up. Either way, back to the Play list.
void endVisit(bool completed) {
  videoPlayer.stop(sound);
  const int beforeMood = pet.getHappiness();
  const bool rewarded = completed && pet.visitFriend();
  if (pet.isDead()) { showDeath(); return; }
  // An ACTION held into the end must not pick a list row on release.
  if (completed) input.cancelAction();
  currentState = STATE_GAME_MENU;
  menuSelection = VISIT_ITEM;
  drawPetScreen();  // The video covered the whole screen.
  showGameMenu(true);
  if (rewarded) {
    char line[24];
    snprintf(line, sizeof(line), "Mood +%d", pet.getHappiness() - beforeMood);
    showHint("Nice visit!", line);
    sound.playHappyTone();
  }
}

void startMinigame(int index) {
  // Energy may have drained while the list was open.
  if (pet.getEnergy() < MIN_PLAY_ENERGY) {
    showFeedback("Too tired - sleep first");
    showMain();
    return;
  }
  pet.wakeUp();
  careFeedback[0] = '\0';
  gameSelection = index;
  activeGame = MINIGAMES[index];
  currentState = STATE_MINIGAME;
  activeGame->start(gameContext, millis());
}

void finishMinigame() {
  const MinigameResult result = activeGame->finish();
  // An ACTION held into the end of the round must not skip the result on release.
  input.cancelAction();
  int best = 0;
  // A record counts even when the pet is too tired to be rewarded for it.
  const bool record = HighScores::submit(activeGame->id(), result.score, best);
  activeGame = nullptr;
  const int beforeMood = pet.getHappiness();
  const int beforeEnergy = pet.getEnergy();
  const bool played = pet.play(max(0, min(result.bonus, 5)), result.score > 0);
  if (pet.isDead()) { showDeath(); return; }
  char status[24] = "";
  if (!played) snprintf(status, sizeof(status), "Too tired - no reward");
  else if (record) snprintf(status, sizeof(status), "New record!");
  else if (best >= 0) snprintf(status, sizeof(status), "Best: %d", best);  // Unreadable: no line.
  if (played && !result.replayTitle) sound.playHappyTone();
  // Keep the celebration idle until the result has been cleared.
  cat.setAction(WALKING);
  mgResultPlayed = played;
  currentState = STATE_RESULT;
  resultHasReplay = result.replayTitle != nullptr;
  retrySelected = true;
  display.drawMinigameResult(result.scoreLabel, result.score, pet.getHappiness() - beforeMood,
                             beforeEnergy - pet.getEnergy(), status, result.replayTitle);
  mgResultEnteredAt = millis();
}

#ifdef ARDUINO_ARCH_ESP32
struct RetainedUI {
  uint32_t magic;
  int state, mode, photo, menu, care, catX;
  bool slideshow, muted;
  int lotteryPhoto;
  int game;
};
constexpr uint32_t RETAINED_UI_MAGIC = 0x55490003;
RTC_DATA_ATTR RetainedUI retainedUI = {};
uint32_t lastButtonAt = 0;

void sleepIfIdle() {
  // A held key counts as activity and must never cause immediate wake loops.
  // Long Echo sequences can play for over a minute without user input.
  if (currentState == STATE_MINIGAME || currentState == STATE_VIDEO || input.anyButtonDown()) lastButtonAt = millis();
  if (uint32_t(millis() - lastButtonAt) < 60000) return;
  if (!PowerManager::armWake()) { lastButtonAt = millis(); return; }
  retainedUI = {RETAINED_UI_MAGIC, int(currentState), modeSelection, photoIndex,
                menuSelection, careSelection, cat.getX(), slideshow, sound.getMuted(), lotteryVisiblePhoto,
                gameSelection};
  sound.suspend();
  display.sleep();
  pet.prepareSleep();
  PowerManager::sleep();
}

void restoreScreen() {
  modeSelection = retainedUI.mode;
  photoIndex = retainedUI.photo;
  slideshow = retainedUI.slideshow;
  careSelection = retainedUI.care;
  menuSelection = retainedUI.menu;
  gameSelection = max(0, min(retainedUI.game, MINIGAME_COUNT - 1));
  currentState = GameState(retainedUI.state);
  cat.setX(retainedUI.catX);
  if (sound.getMuted() != retainedUI.muted) sound.toggleMute();
  if (pet.isDead() && inPetGame()) {
    showDeath();
  } else switch (currentState) {
    case STATE_MODE_SELECT: display.drawModeMenu(modeSelection); break;
    case STATE_PHOTOS: enterPhotos(); break;
    case STATE_LOTTERY: showLottery(retainedUI.lotteryPhoto); break;
    case STATE_MENU: display.drawMenu(menuSelection, pet.isSleeping()); break;
    case STATE_SETTINGS: display.drawSettings(menuSelection, sound.getMuted()); break;
    case STATE_GAME_MENU:
      menuSelection = max(0, min(menuSelection, BACK_ITEM));
      showGameMenu(true);
      break;
    case STATE_VIDEO:  // Not expected (playback keeps it awake); nothing was given.
      currentState = STATE_GAME_MENU;
      menuSelection = VISIT_ITEM;
      showGameMenu(true);
      break;
    case STATE_DEAD: showDeath(); break;
    // An interrupted round (STATE_MINIGAME) gives no reward; a shown result
    // was already applied. Both wake on the pet screen.
    default: enterGame(); break;
  }
}
#endif

void setup() {
#ifdef ARDUINO_ARCH_ESP32
  PowerManager::begin();
#endif
  Serial.begin(115200);

  input.begin();
  sound.begin();
  pet.begin();
#ifdef ARDUINO_ARCH_ESP32
  if (!PowerManager::wokeFromSleep() && input.isUpHeld() && input.isDownHeld()) pet.reset();
#endif
  if (!display.begin()) { while (true) delay(1000); }
  cat.begin();
  display.forceFullRedraw(pet.getHunger(), pet.getHappiness(), pet.getEnergy());

#ifdef ARDUINO_ARCH_ESP32
  if (PowerManager::wokeFromSleep() && retainedUI.magic == RETAINED_UI_MAGIC) restoreScreen();
  else { sound.playHappyTone(); display.drawModeMenu(modeSelection); }
  lastButtonAt = millis();
#else
  sound.playHappyTone();
  display.drawModeMenu(modeSelection);
#endif
  display.present();
#ifdef ARDUINO_ARCH_ESP32
  display.backlightOn();
#endif
}

void loop() {
  // Flush once after every branch, including early returns. All intermediate
  // erases/text/sprites stay in RAM until the finished frame is ready.
  struct FramePresenter {
    DisplayManager& display;
    ~FramePresenter() { display.present(); }
  } framePresenter{display};
  input.update(currentState == STATE_MINIGAME && activeGame ? activeGame->inputMode() : InputMode::Menu);
  sound.update();
  pet.update();
#ifdef ARDUINO_ARCH_ESP32
  sleepIfIdle();
#endif
  if (pet.isDead() && currentState != STATE_DEAD && inPetGame()) {
    showDeath();
    return;
  }
  if (input.isMenuPressed() && currentState == STATE_VIDEO) {
    // Long press leaves the visit early: no reward, today's visit stays available.
    endVisit(false);
    sound.playClick();
    delay(10);
    return;
  }
  if (input.isMenuPressed()) {
    sound.playClick();
    if (currentState == STATE_MODE_SELECT) {
      enterGameFromModeMenu();
    } else {
      if (currentState == STATE_MINIGAME || currentState == STATE_RESULT) {
        // Leaving a round early never rewards it (no play()).
        if (currentState == STATE_MINIGAME && activeGame) activeGame->abort(gameContext);
        activeGame = nullptr;
        cat.setAction(WALKING);
        mgResultPlayed = false;
      }
      pet.saveState();
      currentState = STATE_MODE_SELECT;
      display.drawModeMenu(modeSelection);
    }
    delay(10);
    return;
  }
  if (currentState == STATE_MODE_SELECT) {
    if (input.isUpPressed() || input.isDownPressed()) {
      const int direction = input.isUpPressed() ? -1 : 1;
      modeSelection = (modeSelection + direction + MODE_COUNT) % MODE_COUNT;
      sound.playClick(); display.updateModeSelection(modeSelection);
    }
    if (input.isActionPressed()) {
      sound.playClick();
      if (modeSelection == MODE_GAME) {
        enterGameFromModeMenu();
      } else if (modeSelection == MODE_PHOTOS) {
        enterPhotos();
        if (!photosHintSeen && GALLERY_PHOTO_COUNT > 0) showHint("UP/DOWN: browse", "ACTION: auto/manual");
        photosHintSeen = true;
      } else {
        showLottery(-1);
      }
    }
    delay(10); return;
  }
  if (currentState == STATE_LOTTERY) {
    updateLottery();
    delay(10); return;
  }
  if (currentState == STATE_VIDEO) {
    if (!videoPlayer.active()) endVisit(false);
    else if (videoPlayer.step(display, sound)) endVisit(true);
    // 1 ms instead of 10: frame decoding needs the time; this still yields.
    delay(1); return;
  }
  if (currentState == STATE_PHOTOS) {
    bool redraw = false;
    if (GALLERY_PHOTO_COUNT > 0) {
      // Lottery photos are stored after the gallery and are only shown by a draw.
      if (input.isUpPressed()) { stepPhoto(-1); redraw = true; }
      if (input.isDownPressed()) { stepPhoto(1); redraw = true; }
      if (input.isActionPressed()) { slideshow = !slideshow; redraw = true; }
      if (slideshow && millis() - photoChangedAt >= 5000) {
        stepPhoto(1); redraw = true;
      }
      // Any redraw replaces a visible hint; otherwise it expires on its own.
      if (redraw) { photoChangedAt = millis(); showPhoto(); }
      else expireHint();
    }
    delay(10); return;
  }
  if (currentState == STATE_MAIN) {
    bool isCritical = (pet.getHunger() <= 20 || pet.getHappiness() <= 20);
    if (pet.isSleeping() && cat.getCurrentAction() != SLEEPING) {
      cat.setAction(SLEEPING);
    } else if (!pet.isSleeping()) {
      if (cat.getCurrentAction() == SLEEPING) {
        cat.setAction(isCritical ? SAD : WALKING);
      } else if (cat.getCurrentAction() == WALKING && isCritical) {
        cat.setAction(SAD);
      } else if (cat.getCurrentAction() == SAD && !isCritical) {
        cat.setAction(WALKING);
      }
    }

    cat.update(display);
    if (lastAge != pet.getAge()) {
      lastAge = pet.getAge();
      display.drawPetDetails(lastAge);
    }
    if (careFeedback[0] && millis() - feedbackAt >= 3000) {
      careFeedback[0] = '\0';
      display.drawCareFeedback("");
    }
    if (cat.getX() != lastCatX) {
      display.clearTrail(lastCatX, cat.getX(), cat.getY(), 90, 90);
      lastCatX = cat.getX();
      display.drawPoops(pet.getPoopCount());
    }

    if (pet.getPoopCount() != lastPoopCount) {
      lastPoopCount = pet.getPoopCount();
      display.drawPoops(pet.getPoopCount());
    }
    // Cached in DisplayManager: repaints only changed stats and critical blink toggles.
    display.drawMainScreen(pet.getHunger(), pet.getHappiness(), pet.getEnergy(), statBlink());
    if (input.isActionPressed()) {
      sound.playClick();
      currentState = STATE_MENU;
      menuSelection = careSelection;
      display.drawMenu(menuSelection, pet.isSleeping());
    }
  } else if (currentState == STATE_MENU) {
    if (input.isUpPressed()) {
      sound.playClick();
      menuSelection--;
      if (menuSelection < 0) menuSelection = NUM_MENU_ITEMS - 1;
      careSelection = menuSelection;
      display.updateMenu(menuSelection, pet.isSleeping());
    }
    if (input.isDownPressed()) {
      sound.playClick();
      menuSelection++;
      if (menuSelection >= NUM_MENU_ITEMS) menuSelection = 0;
      careSelection = menuSelection;
      display.updateMenu(menuSelection, pet.isSleeping());
    }
    if (input.isActionPressed()) {
      sound.playClick();
      careSelection = menuSelection;
      if (menuSelection == 0) {
        int before = pet.getHunger();
        pet.feed();
        char message[39];
        if (pet.getHunger() == before) snprintf(message, sizeof(message), "Already full");
        else snprintf(message, sizeof(message), "Food +%d", pet.getHunger() - before);
        showFeedback(message);
        cat.setAction(EATING);
        currentState = STATE_MAIN;
      } else if (menuSelection == 1) {
        if (pet.getEnergy() < MIN_PLAY_ENERGY) {
          showFeedback("Too tired - sleep first");
          showMain();
          return;
        }
        // Choosing a game wakes the pet; Back from the list does not.
        currentState = STATE_GAME_MENU;
        menuSelection = gameSelection;
        showGameMenu(true);
      } else if (menuSelection == 2) {
        if (pet.isSleeping()) {
          pet.wakeUp();
          showFeedback("Awake!");
          cat.setAction(WALKING);
        } else {
          pet.forceSleep();
          showFeedback("Sleeping - select Wake to get up");
          cat.setAction(SLEEPING);
        }
        currentState = STATE_MAIN;
      } else if (menuSelection == 3) {
        bool dirty = pet.getPoopCount() > 0;
        pet.clean();
        showFeedback(dirty ? "All clean!" : "Nothing to clean");
        sound.playHappyTone();
        currentState = STATE_MAIN;
      } else if (menuSelection == 4) {
        currentState = STATE_SETTINGS;
        menuSelection = 0;
        display.drawSettings(menuSelection, sound.getMuted());
      } else if (menuSelection == 5) {
        currentState = STATE_MAIN;
      }
      if (currentState == STATE_MAIN) {
        showMain();
      }
    }
  } else if (currentState == STATE_SETTINGS) {
    if (input.isUpPressed()) {
      sound.playClick();
      menuSelection--;
      if (menuSelection < 0) menuSelection = 1;
      display.updateSettings(menuSelection, sound.getMuted());
    }
    if (input.isDownPressed()) {
      sound.playClick();
      menuSelection++;
      if (menuSelection > 1) menuSelection = 0;
      display.updateSettings(menuSelection, sound.getMuted());
    }

    if (input.isActionPressed()) {
      sound.playClick();
      if (menuSelection == 0) {
        sound.toggleMute();
        display.updateSettings(menuSelection, sound.getMuted());
      } else if (menuSelection == 1) {
        currentState = STATE_MENU;
        menuSelection = careSelection;
        display.drawMenu(menuSelection, pet.isSleeping());
      }
    }
  }

  else if (currentState == STATE_GAME_MENU) {
    if (input.isUpPressed() || input.isDownPressed()) {
      const int direction = input.isUpPressed() ? -1 : 1;
      menuSelection = (menuSelection + direction + GAME_MENU_ITEMS) % GAME_MENU_ITEMS;
      sound.playClick();
      showGameMenu(false);
    }
    if (!input.isActionPressed()) {
      expireHint();
    } else {
      sound.playClick();
      if (menuSelection == VISIT_ITEM) {
        startVisit();
      } else if (menuSelection >= BACK_ITEM) {
        display.clearHint();  // The care menu panel does not cover the hint strip.
        currentState = STATE_MENU;
        menuSelection = careSelection;
        display.drawMenu(menuSelection, pet.isSleeping());
      } else {
        startMinigame(menuSelection);
      }
    }
  }

  else if (currentState == STATE_MINIGAME) {
    if (!activeGame) {
      enterGame();
    } else if (activeGame->step(gameContext, millis())) {
      finishMinigame();
      return;
    } else {
      activeGame->draw(gameContext);
    }
  }

  else if (currentState == STATE_RESULT) {
    const uint32_t shownFor = millis() - mgResultEnteredAt;
    if (resultHasReplay) {
      if (input.isUpPressed() || input.isDownPressed()) {
        retrySelected = !retrySelected;
        sound.playClick();
        display.drawReplayOptions(retrySelected);
      }
      if (!input.isActionPressed()) return;
      if (retrySelected) {
        sound.playClick();
        mgResultPlayed = false;
        startMinigame(gameSelection);
        return;
      }
    } else {
      display.updateResultCountdown(shownFor, MG_RESULT_DURATION_MS);
    }
    if (input.isActionPressed() || shownFor >= MG_RESULT_DURATION_MS) {
      if (input.isActionPressed()) sound.playClick();
      careFeedback[0] = '\0';
      showMain();
      // Start the full animation timer only after the score screen is gone.
      if (mgResultPlayed) cat.setAction(PLAYING);
      mgResultPlayed = false;
    }
  }
  else if (currentState == STATE_DEAD) {
    cat.update(display);
    if (input.isUpPressed() || input.isDownPressed()) {
      sound.playClick();
      menuSelection = (menuSelection == 0) ? 1 : 0;
      display.updateGameOver(menuSelection);
    }
    if (input.isActionPressed()) {
      sound.playClick();
      if (menuSelection == 0) {
        pet.reset();
        cat.setAction(WALKING);
        careSelection = 0;
        showMain();
      } else if (menuSelection == 1) {
        currentState = STATE_MODE_SELECT;
        display.drawModeMenu(modeSelection);
      }
    }
  }
  delay(10);
}
