#pragma once
// Host fakes for Tamagotchi.ino and the minigame modules. The build copies this
// file as Arduino.h; DisplayManager.h, InputManager.h, SoundManager.h,
// CharacterManager.h, HardwareConfig.h and Photos.h are one-line stubs that
// include it. Minigame.h, the game modules, PetState, HighScores and Lottery.h
// are the real sources.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <string>
#include <vector>
#include "Lottery.h"
extern uint32_t fakeMillis;
inline unsigned displaySequence = 0;
inline unsigned mainRedrawSequence = 0;
inline uint32_t millis() { return fakeMillis; }
inline void delay(int value) { fakeMillis += value; }
using std::min;
using std::max;
using std::abs;
// random(low, high) returns low + fakeRandomOffset (clamped below high), so the
// default 0 gives the old "always low" behaviour; tests may change it.
inline long fakeRandomOffset = 0;
inline long random(long low, long high) { return min(high - 1, low + fakeRandomOffset); }
inline int fakeDrawRank = 0;
inline long random(long limit) { return fakeDrawRank % limit; }
constexpr int SCREEN_WIDTH = 240, SCREEN_HEIGHT = 240;
#ifdef LOTTERY_TEST_COUNT
constexpr int PHOTO_COUNT = 7, GALLERY_PHOTO_COUNT = 7 - LOTTERY_TEST_COUNT, LOTTERY_PHOTO_COUNT = LOTTERY_TEST_COUNT;
#else
constexpr int PHOTO_COUNT = 0, GALLERY_PHOTO_COUNT = 0, LOTTERY_PHOTO_COUNT = 0;
#endif
constexpr uint16_t LOTTERY_PHOTO_INDICES[] = {1, 3, 6};
struct SerialFake { void begin(int) {} }; inline SerialFake Serial;

// Same values as DisplayManager.h.
enum HuntOccupant : uint8_t { HUNT_EMPTY, HUNT_MOUSE, HUNT_TRAP };
enum EchoPadState : uint8_t { ECHO_IDLE, ECHO_LIT };
constexpr int HUNT_HOLES = 3, HUNT_HOLE_W = 76, HUNT_HOLE_TOP = 184, HUNT_HOLE_H = SCREEN_HEIGHT - HUNT_HOLE_TOP;
constexpr int huntHoleCenter(int index) { return 40 + 80*index; }

struct DisplayManager {
 std::string feedback; int moodGain=0,energyCost=0,score=0; bool menuSleeping=false;
 std::string scoreLabel, status, replayTitle, topLabel, topValueLabel, echoCue, hint;
 int topScore=-1, topValue=-1, resultsDrawn=0, countdownUpdates=0;
 bool retry=true, hintShown=false;
 std::vector<std::string> gameMenu; int gameMenuSelected=-1;
 uint8_t echoPads[HUNT_HOLES] = {0xFF,0xFF,0xFF}; int echoPadDraws=0;
 uint8_t huntHoles[HUNT_HOLES] = {0xFF,0xFF,0xFF};
 bool lotteryHasPhotos=false;
 int lotteryPhoto=-1, lotteryFramesDrawn=0, lotteryResultsDrawn=0;
 LotteryPose lotteryPoseShown{};
 void present() {}
 bool begin() {return true;} void forceFullRedraw(int,int,int) { mainRedrawSequence=++displaySequence; hintShown=false; }
 void drawModeMenu(int) { hintShown=false; } void updateModeSelection(int) {}
 int photoShown=-1; void drawPhoto(int photo,bool) { photoShown=photo; hintShown=false; } void drawGameOver(int) {} void updateGameOver(int) {}
 void drawLotteryReady(bool hasPhotos) { lotteryHasPhotos=hasPhotos; lotteryPhoto=-1; hintShown=false; }
 void drawLotteryFrame(const LotteryPose& pose,int) { lotteryPoseShown=pose; ++lotteryFramesDrawn; hintShown=false; }
 void drawLotteryResult(int photo) { lotteryPhoto=photo; ++lotteryResultsDrawn; hintShown=false; }
 void drawHint(const char* line1, const char* line2=nullptr) { hint=std::string(line1)+(line2 ? std::string("|")+line2 : ""); hintShown=true; }
 void clearHint() { hintShown=false; }
 bool hintVisible() const { return hintShown; }
 void sleep() {} void backlightOn() {}
 void drawPetDetails(uint32_t) {} void clearTrail(int,int,int,int,int) {} void drawPoops(int) {}
 void drawMainScreen(int,int,int,bool=false) {} void drawMenu(int,bool sleep=false) { menuSleeping=sleep; }
 void updateMenu(int,bool sleep=false) { menuSleeping=sleep; }
 void drawGameMenu(const char* const* items,int count,int selected) { gameMenu.assign(items,items+count); gameMenuSelected=selected; }
 void updateGameMenu(const char* const* items,int count,int selected) { drawGameMenu(items,count,selected); }
 void drawSettings(int,bool) {} void updateSettings(int,bool) {} void clearScreen() { hintShown=false; }
 void drawMinigameTopBar(const char* label,int s,int value,const char* valueLabel="Time") {
  topLabel=label; topScore=s; topValue=value; topValueLabel=valueLabel;
 }
 void updateMinigameTreat(int,int,int,int) {} void drawCatchTreat(int,int,bool) {}
 void drawHuntHole(int index,uint8_t occupant) { huntHoles[index]=occupant; }
 void drawHuntCat(int,int,bool,bool) {}
 void drawEchoPad(int index,uint8_t state) { echoPads[index]=state; ++echoPadDraws; }
 void drawEchoCue(const char* text) { echoCue=text; }
 void drawCareFeedback(const char* s) { feedback=s; }
 void drawMinigameResult(const char* label,int s,int mood,int energy,const char* st=nullptr,const char* replay=nullptr) {
  scoreLabel=label; score=s; moodGain=mood; energyCost=energy; status=st ? st : ""; replayTitle=replay ? replay : "";
  retry=true; ++resultsDrawn;
 }
 void drawReplayOptions(bool r) { retry=r; }
 void updateResultCountdown(uint32_t,uint32_t) { ++countdownUpdates; }
};
enum class InputMode : uint8_t { Menu, GameDirections, GameActionDown };
struct InputManager {
 bool up=false,down=false,ok=false,menu=false,upHeld=false,downHeld=false,actionDown=false;
 // Outlive the per-tick input reset in the tests.
 inline static InputMode mode=InputMode::Menu; inline static int cancels=0;
 void begin() {} void update(InputMode m) { mode=m; }
 bool anyButtonDown() const { return up || down || ok || menu || upHeld || downHeld; }
 bool isUpHeld() const { return upHeld; } bool isDownHeld() const { return downHeld; }
 bool isUpPressed() const { return up; } bool isDownPressed() const { return down; }
 bool isActionPressed() const { return ok; } bool isMenuPressed() const { return menu; }
 bool isActionDown() const { return actionDown; }
 void cancelAction() { ++cancels; }
};
struct SoundManager {
 bool muted=false; int happyTones=0, sadTones=0, clicks=0;
 std::vector<int> tones;  // Frequencies passed to playTone, in order.
 void begin() {} void update() {} void suspend() {} void playClick() { ++clicks; }
 void playTone(int frequency,int) { tones.push_back(frequency); }
 void playHappyTone() { if (!muted) ++happyTones; }
 void playSadTone() { ++sadTones; } bool getMuted() const { return muted; } void toggleMute() { muted=!muted; }
};
// Visit a friend playback: no clip unless available; finishes lengthMs after start.
// The real module needs the board; its format rules are in tests/video_format_test.cpp.
struct VideoPlayer {
 inline static bool available=true; inline static uint32_t lengthMs=10000;
 bool playing=false; uint32_t startedAt=0; int starts=0, stops=0, steps=0;
 bool start(DisplayManager&, SoundManager&) {
  if (!available) return false;
  playing=true; startedAt=millis(); ++starts; return true;
 }
 bool step(DisplayManager&, SoundManager&) { ++steps; return uint32_t(millis()-startedAt)>=lengthMs; }
 void stop(SoundManager&) { if (playing) ++stops; playing=false; }
 bool active() const { return playing; }
};
enum PetAction { IDLE,WALKING,EATING,SLEEPING,PLAYING,DEAD,SAD,MINIGAME };
struct CharacterManager {
 int x=100, drawCount=0, playingStarts=0; PetAction action=WALKING; bool facingRight=true;
 uint32_t actionStartTime=0; unsigned actionSequence=0;
 void begin() {} void setAction(PetAction a) {
  if (action != a) {
   action=a; actionStartTime=millis(); actionSequence=++displaySequence;
   if (a==PLAYING) ++playingStarts;
  }
 } PetAction getCurrentAction() const { return action; }
 void update(DisplayManager&) { if (action==PLAYING && uint32_t(millis()-actionStartTime)>3000) setAction(WALKING); }
 int getX() const { return x; } int getY() const { return 140; }
 void setX(int value) { x=max(0,min(SCREEN_WIDTH-90,value)); } void setFacingRight(bool right) { facingRight=right; }
 void draw(DisplayManager&) { ++drawCount; }
};
