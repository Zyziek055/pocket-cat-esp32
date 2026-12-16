#pragma once
#include <Adafruit_GFX.h>
#include <SPI.h>
#include <Adafruit_ST7789.h>
#include "HardwareConfig.h"
#include "Sprites.h"
#include "Lottery.h"
constexpr uint16_t BACKGROUND = 0x9DB1;
// Text never sits directly on BACKGROUND in white/yellow/red (all < 2.3:1).
// Text on the green uses INK; light/status colours sit on black panels.
constexpr uint16_t INK = 0x0000;
constexpr int TOP_BAR_HEIGHT = 44;           // Black status bar on the main screen.
constexpr int HINT_HEIGHT = 44, HINT_TOP = SCREEN_HEIGHT - HINT_HEIGHT;  // Timed control hint strip.
// Mouse hunt: three holes along the bottom edge, each repainted only inside its own rect.
enum HuntOccupant : uint8_t { HUNT_EMPTY, HUNT_MOUSE, HUNT_TRAP };
// Cat echo pads use the same three rects, each an identical cat paw (no number):
// black outline while idle, white fill with the black rim when lit.
enum EchoPadState : uint8_t { ECHO_IDLE, ECHO_LIT };
constexpr int HUNT_HOLES = 3, HUNT_HOLE_W = 76, HUNT_HOLE_TOP = 184, HUNT_HOLE_H = SCREEN_HEIGHT - HUNT_HOLE_TOP;
constexpr int huntHoleCenter(int index) { return 40 + 80*index; }
class DisplayManager {
  Adafruit_ST7789 tft;
  GFXcanvas16 canvas;
  int dirtyLeft = SCREEN_WIDTH, dirtyTop = SCREEN_HEIGHT, dirtyRight = 0, dirtyBottom = 0;
  void dirty(int x, int y, int w, int h);
  int shownHunger = -1, shownHappiness = -1, shownEnergy = -1;
  bool mainShown = false, shownBlink = false;
  uint32_t shownAge = UINT32_MAX;
  int shownResultBar = -1;
  // Lottery flip. Once the photo side is decoded, the canvas holds the finished
  // result card and opening frames are streamed to the panel squeezed from it.
  int preparedLotteryPhoto = -1;
  bool flipActive = false;     // Frames drawn since the last full lottery screen.
  bool flipCanvasShown = false;  // Panel shows the canvas (deck gone) except sparkles.
  int flipSparkle = 0;           // Sparkle arm already on the panel.
  int flipLeft = 0, flipTop = 0, flipRight = 0, flipBottom = 0;  // Panel area of the last card pose.
  int lotteryPhotoLeft = 0, lotteryPhotoTop = 0, lotteryPhotoRight = 0, lotteryPhotoBottom = 0;
  uint16_t flipRow[SCREEN_WIDTH];
  void resetScreenState();
  void prepareLotteryFace(int photoIndex);
  void presentSqueezedCard(int width, int top);
  void showSparkles(int arm);
  // Pixels under the hint strip, restored when it expires (no full redraw/decode).
  uint16_t hintSaved[SCREEN_WIDTH * HINT_HEIGHT];
  bool hintShown = false;
  void stat(int x, int y, const char* label, int value, int width, bool blink);
  void listText(const char* const* items, int count, int selected, int y);
  void sprite(int x, int y, int w, int h, const uint16_t* frame, bool flip);
  // rows > count pads the panel, so lists of different lengths cover each other.
  void list(const char* const* items, int count, int selected, int y = 40, int rows = 0);
public:
  DisplayManager() : tft(&SPI, TFT_CS, TFT_DC, TFT_RST), canvas(SCREEN_WIDTH, SCREEN_HEIGHT) {}
  void present();
  bool begin();
#ifdef ARDUINO_ARCH_ESP32
  void backlightOn() { digitalWrite(TFT_BL, HIGH); }
  void sleep() {
    digitalWrite(TFT_BL, LOW);
    tft.enableDisplay(false);
    tft.enableSleep(true);
    delay(120);
  }
#endif
  void forceFullRedraw(int hunger, int happiness, int energy);
  void clearScreen();
  // blink only matters for critical stats (<= 20): they alternate red text and a red badge.
  void drawMainScreen(int hunger, int happiness, int energy, bool blink = false);
  void drawPetDetails(uint32_t ageDays);
  void drawCareFeedback(const char* message);
  // scoreLabel names the game's score line ("Caught: 12"); the rest is shared by all games.
  void drawMinigameResult(const char* scoreLabel, int score, int happinessGain, int energyCost,
                          const char* status = nullptr, const char* replayTitle = nullptr);
  void drawReplayOptions(bool retry);
  // Drains the result screen's progress bar; redraws only when its width shrinks.
  void updateResultCountdown(uint32_t elapsedMs, uint32_t totalMs);
  // Two-line light-on-black strip at the bottom; clearHint restores what was under it.
  // Any full-screen redraw discards a visible hint.
  void drawHint(const char* line1, const char* line2 = nullptr);
  void clearHint();
  bool hintVisible() const { return hintShown; }
  void clearTrail(int oldX, int newX, int y, int width, int height);
  void drawTransparentImage(int x, int y, int width, int height, const uint16_t* frame, uint16_t transparentColor);
  void drawSprite(int x, int y, int w, int h, const uint16_t* frame) { sprite(x,y,w,h,frame,false); }
  void drawSpriteFlipped(int x, int y, int w, int h, const uint16_t* frame) { sprite(x,y,w,h,frame,true); }
  void drawPoops(int count);
  void drawMenu(int selectedIndex, bool sleeping = false);
  // Minigame list: same panel as the care menu (20,40,200,165); update repaints text only.
  void drawGameMenu(const char* const* items, int count, int selected);
  void updateGameMenu(const char* const* items, int count, int selected);
  void updateMenu(int selectedIndex, bool sleeping = false);
  void drawSettings(int selectedIndex, bool isMuted);
  void updateSettings(int selectedIndex, bool isMuted);
  void drawGameOver(int selectedIndex);
  void updateGameOver(int selectedIndex);
  // Left "label:score", right "valueLabel:value" (default the round's seconds left,
  // which turn yellow for the last 3).
  void drawMinigameTopBar(const char* label, int score, int value, const char* valueLabel = "Time");
  void updateMinigameTreat(int x, int y, int oldX, int oldY);
  // The 16x16 treat, or recoloured to gold at draw time; nothing for y <= 0.
  void drawCatchTreat(int x, int y, bool golden);
  // Hole index 0..2 with its occupant, drawn with primitives inside its rect only.
  void drawHuntHole(int index, uint8_t occupant);
  // The pet's 90x90 walk frame, or a play frame while lunging, at any y.
  void drawHuntCat(int x, int y, bool facingRight, bool lunging);
  // Pad 0..2: the same cat paw (heel + four toe beans) in each hole rect, no number.
  void drawEchoPad(int index, uint8_t state);
  // One centred line under the minigame top bar (y 32..56), e.g. "Your turn".
  void drawEchoCue(const char* text);
  void drawModeMenu(int selected);
  void updateModeSelection(int selected);
  void drawPhoto(int index, bool slideshow);
  void drawLotteryReady(bool hasPhotos);
  // One pose of the flip (see lotteryPose). The caller rate-limits; every call renders.
  void drawLotteryFrame(const LotteryPose& pose, int photoIndex);
  void drawLotteryResult(int photoIndex);
  // Visit a friend: a black screen, then full 240x240 JPEG frames decoded
  // straight into the existing frame buffer (no extra buffer). Leaving the
  // video needs a full-screen redraw, as after any photo.
  void beginVideo();
  bool drawVideoFrame(const uint8_t* jpeg, uint32_t size);
};
