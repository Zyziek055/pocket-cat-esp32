#include "game.h"
#include "CatchGame.h"
#include "EchoGame.h"
#include "MouseHuntGame.h"
#include <cassert>
#include <cmath>
#include <iostream>
uint32_t fakeMillis=0;
std::map<std::string,int> Preferences::data;
int Preferences::writes=0;
void tick(uint32_t elapsed=0) { fakeMillis+=elapsed;loop();input={}; }
void ok() { input.ok=true;tick(); }
void care(int selection) { currentState=STATE_MENU;menuSelection=selection;ok(); }
// Care menu -> Play -> game list -> start the game at index.
void play(int game=0) {
 care(1);assert(currentState==STATE_GAME_MENU);
 menuSelection=game;ok();
}
void fresh(int food=80,int mood=80,int energy=100) {
 // High scores ("hs_*", namespace "games") survive; the pet record starts over.
 std::map<std::string,int> scores;
 for (const auto& entry : Preferences::data) if (entry.first.rfind("hs_",0)==0) scores.insert(entry);
 Preferences::data={{"version",2},{"foodUnits",food*60},{"moodUnits",mood*60},{"energyUnits",energy*60}};
 Preferences::data.insert(scores.begin(),scores.end());
 pet.begin();currentState=STATE_MAIN;careFeedback[0]=0;input={};activeGame=nullptr;gameSelection=0;
}
int main() {
 setup();
 // Every screen advances the same actual PetState implementation.
 for (GameState state : {STATE_MAIN,STATE_MENU,STATE_SETTINGS,STATE_MINIGAME,STATE_RESULT,STATE_MODE_SELECT,
                         STATE_PHOTOS,STATE_LOTTERY,STATE_GAME_MENU}) {
  fresh();currentState=state;tick(3600000);assert(pet.getHunger()==70);
 }
 // Death must precede a pending feed or completed game, but never steal photo mode.
 for (GameState state : {STATE_MENU,STATE_MINIGAME,STATE_RESULT,STATE_SETTINGS,STATE_GAME_MENU}) {
  fresh(0);currentState=state;menuSelection=0;input.ok=true;tick(86400000);
  assert(currentState==STATE_DEAD && pet.isDead() && pet.getHunger()==0);
 }
 fresh(0);play();assert(currentState==STATE_MINIGAME);tick(86400000);
 assert(currentState==STATE_DEAD); // Mid-round death shows the grave.
 fresh(0);currentState=STATE_PHOTOS;tick(86400000);assert(currentState==STATE_PHOTOS);
 input.menu=true;tick();assert(currentState==STATE_MODE_SELECT);ok();assert(currentState==STATE_DEAD);
 fresh(70);care(0);assert(display.feedback=="Food +30");care(0);assert(display.feedback=="Already full");
 tick(3001);assert(display.feedback.empty());
 fresh();care(2);assert(pet.isSleeping());assert(pet.getEnergy()==100);
 care(3);assert(pet.isSleeping() && display.feedback=="Nothing to clean");
 currentState=STATE_MAIN;ok();assert(menuSelection==3 && display.menuSleeping);
 care(2);assert(!pet.isSleeping() && display.feedback=="Awake!");
 care(4);assert(currentState==STATE_SETTINGS);menuSelection=1;ok();assert(menuSelection==4);

 // Play opens the game list (every game, then Back) on the last started game.
 Preferences::data.clear();
 fresh(80,40);care(1);
 assert(currentState==STATE_GAME_MENU && display.gameMenuSelected==0);
 assert((display.gameMenu==std::vector<std::string>{"Catch treats","Mouse hunt","Cat echo","Visit a friend","Back"}));
 assert(!pet.isSleeping());
 input.up=true;tick();assert(menuSelection==MINIGAME_COUNT+1); // Wraps to Back.
 ok();assert(currentState==STATE_MENU && menuSelection==1); // Back returns to the care menu on Play.
 // Back from the list does not wake a sleeping pet; starting a game does.
 fresh(80,40);care(2);assert(pet.isSleeping());care(1);menuSelection=MINIGAME_COUNT+1;ok();assert(pet.isSleeping());
 care(1);menuSelection=0;ok();assert(currentState==STATE_MINIGAME && !pet.isSleeping());
 input.menu=true;tick();

 // A finished Catch round: reward, record and result screen.
 fresh(80,40);play();assert(currentState==STATE_MINIGAME && activeGame==&catchGame);
 tick();assert(input.mode==InputMode::GameDirections);
 catchGame.caught=5;const int cancels=input.cancels;tick(15000);
 assert(currentState==STATE_RESULT && display.moodGain==35 && display.energyCost==3);
 assert(display.scoreLabel=="Caught" && display.score==5 && display.replayTitle.empty());
 assert(display.status=="New record!" && Preferences::data["hs_catch"]==5);
 assert(input.cancels==cancels+1); // ACTION held into the end cannot skip the result.
 ok();assert(currentState==STATE_MAIN);
 fresh(80,40);play();catchGame.caught=3;tick(15000);
 assert(display.status=="Best: 5" && Preferences::data["hs_catch"]==5);
 Preferences::failBegin()=true; // Unreadable NVS: no status line and nothing written.
 fresh(80,40);play();catchGame.caught=9;tick(15000);
 assert(display.status.empty() && Preferences::data["hs_catch"]==5);
 Preferences::failBegin()=false;
 fresh(80,40);play();catchGame.caught=0;tick(15000);assert(display.moodGain==0 && pet.getEnergy()==97);
 // Long press leaves the round without any reward.
 fresh(80,40);play();input.menu=true;tick();
 assert(currentState==STATE_MODE_SELECT && activeGame==nullptr);
 assert(pet.getHappiness()==40 && pet.getEnergy()==100);
 fresh(80,40,2);care(1);assert(currentState==STATE_MAIN && display.feedback=="Too tired - sleep first");
 // Energy drained while the list was open: starting is refused too.
 fresh(80,40,3);care(1);assert(currentState==STATE_GAME_MENU);
 tick(3600000);ok();assert(currentState==STATE_MAIN && display.feedback=="Too tired - sleep first");
 fresh(80,40,3);play();tick(60000);
 assert(currentState==STATE_RESULT && display.energyCost==0 && display.moodGain==0);
 assert(display.status=="Too tired - no reward");
 fresh(80,40);play();catchGame.caught=1;tick(15000);
 assert(display.moodGain==31 && pet.getHappiness()==71);
 int resultEnergy=pet.getEnergy();tick(1000);tick(1000);
 assert(pet.getHappiness()==71 && pet.getEnergy()==resultEnergy);
 assert(display.countdownUpdates>0);
 fresh(80,98);play();catchGame.caught=1;tick(15000);
 assert(display.moodGain==2 && pet.getHappiness()==100);
 fresh(0);currentState=STATE_MODE_SELECT;input.ok=true;tick(86400000);
 assert(currentState==STATE_DEAD);

 // Navigate naturally, return to the same item, then wrap back to Feed.
 fresh(60);ok();assert(currentState==STATE_MENU);
 menuSelection=careSelection=0;
 input.down=true;tick();assert(menuSelection==1);
 input.down=true;tick();assert(menuSelection==2);ok();assert(pet.isSleeping());
 ok();assert(currentState==STATE_MENU && menuSelection==2);
 input.up=true;tick();input.up=true;tick();assert(menuSelection==0);
 ok();assert(pet.getHunger()==90 && !pet.isSleeping());
 ok();assert(currentState==STATE_MENU && menuSelection==0);
 input.down=true;tick();assert(menuSelection==1);
 input.menu=true;tick();assert(currentState==STATE_MODE_SELECT);
 input.menu=true;tick();assert(currentState==STATE_MAIN);
 ok();assert(currentState==STATE_MENU && menuSelection==1);
 // The game list remembers the last started game.
 fresh();play(1);assert(activeGame==&mouseHuntGame && input.mode==InputMode::Menu);
 tick();assert(input.mode==InputMode::GameActionDown);
 input.menu=true;tick();currentState=STATE_MAIN;care(1);assert(menuSelection==1 && display.gameMenuSelected==1);
 menuSelection=MINIGAME_COUNT+1;ok();

 // Catch treats: a stationary cat is transferred only once until an erased treat overlaps it.
 fresh();cat.x=60;play();catchGame.treatX=100;tick();
 int draws=cat.drawCount;tick(20);assert(cat.drawCount==draws);
 catchGame.treatY=150;catchGame.treatPosition=150;tick(20);assert(cat.drawCount==draws+1);
 // Motion is measured in seconds under different simulated display delays.
 for (uint32_t frame : {20u, 70u, 150u}) {
  fresh();cat.x=60;play();catchGame.treatX=220;catchGame.treatPosition=32;
  const uint32_t start=millis();
  while (millis()-start < 600) tick(frame-10);
  const uint32_t elapsed=millis()-start-10;
  const float expected=32+CatchGame::fallSpeedAt(elapsed/2)*elapsed/1000.0f;
  assert(std::abs(catchGame.treatPosition-expected)<2);
 }
 assert(CatchGame::fallSpeedAt(0)==150.0f && CatchGame::fallSpeedAt(15000)==220.0f && CatchGame::fallSpeedAt(99999)==220.0f);
 fresh();cat.x=60;play();
 input.down=true;input.downHeld=true;tick(20);assert(cat.x==90); // A tap is one step.
 input.downHeld=true;tick(90);assert(cat.x==114); // no initial repeat delay
 tick(90);assert(cat.x==114); // released: no drift
 input.up=true;input.upHeld=true;tick(20);assert(cat.x==84 && !cat.facingRight);
 for(int n=0;n<10;++n) { input.upHeld=true;tick(90); }
 assert(cat.x==0 && catchGame.catPosition==0);
 for(int n=0;n<10;++n) { input.downHeld=true;tick(90); }
 assert(cat.x==150 && catchGame.catPosition==150 && cat.facingRight);
 // A delayed frame crosses the entire catch line; it is still caught once.
 fresh();cat.x=60;play();catchGame.treatX=97;catchGame.treatPosition=140;catchGame.treatY=140;
 tick(200);assert(catchGame.caught==1 && catchGame.treatY==CatchGame::SPAWN_Y);
 // A treat already below the catch line cannot be caught by moving underneath.
 catchGame.treatX=97;catchGame.treatPosition=205;catchGame.treatY=205;tick(20);assert(catchGame.caught==1);
 // The bar shows the catch on the following frame.
 tick(20);assert(display.topLabel=="Catch" && display.topScore==1 && display.topValueLabel=="Time");
 // Entering after a long absence resets all movement clocks.
 input.menu=true;tick();currentState=STATE_MAIN;tick(500000);play();tick();assert(catchGame.treatY<40);
 // A golden treat (top of the roll) scores 3 and plays the happy tone.
 fresh();cat.x=60;fakeRandomOffset=99;play();fakeRandomOffset=0;
 assert(catchGame.golden);
 catchGame.treatX=97;catchGame.treatPosition=140;catchGame.treatY=140;
 const int happy=sound.happyTones;tick(100);assert(catchGame.caught==3 && sound.happyTones==happy+1);

 // Result display owns its own timer; animation starts after the main redraw.
 for (bool early : {false,true}) {
  fresh(80,40);play();catchGame.caught=1;tick(15000);
  const int starts=cat.playingStarts;
  assert(currentState==STATE_RESULT && cat.getCurrentAction()!=PLAYING);
  tick(MG_RESULT_DURATION_MS-1);
  assert(currentState==STATE_RESULT && cat.playingStarts==starts);
  const uint32_t dismissedAt=millis();
  if (early) ok(); else tick();
  assert(currentState==STATE_MAIN && cat.getCurrentAction()==PLAYING);
  assert(cat.playingStarts==starts+1 && cat.actionStartTime==dismissedAt);
  assert(cat.actionSequence>mainRedrawSequence);
  tick(2900);assert(cat.getCurrentAction()==PLAYING);
  tick(200);assert(cat.getCurrentAction()!=PLAYING);
 }
 // Early ACTION works without waiting for the automatic timeout.
 fresh(80,40);play();catchGame.caught=1;tick(15000);ok();
 assert(currentState==STATE_MAIN && cat.getCurrentAction()==PLAYING);
 // MENU cancels the pending celebration permanently, including after reentry.
 fresh(80,40);play();catchGame.caught=1;tick(15000);
 int starts=cat.playingStarts;input.menu=true;tick();
 tick(MG_RESULT_DURATION_MS);input.menu=true;tick();tick();
 assert(currentState==STATE_MAIN && cat.playingStarts==starts && cat.getCurrentAction()!=PLAYING);
 // Failed rewards never trigger a celebration on automatic dismissal.
 fresh(80,40,3);play();tick(60000);starts=cat.playingStarts;
 tick(MG_RESULT_DURATION_MS);
 assert(currentState==STATE_MAIN && cat.getCurrentAction()!=PLAYING && cat.playingStarts==starts);
 // Unsigned elapsed time handles the result timer crossing millis rollover.
 fakeMillis=UINT32_MAX-17000;
 fresh(80,40);play();catchGame.caught=1;tick(15000);
 tick(2499);assert(currentState==STATE_RESULT);
 tick(1);assert(currentState==STATE_MAIN && cat.getCurrentAction()==PLAYING);

 // Cat echo ends with a replay menu instead of the countdown.
 fresh(80,40);play(2);assert(activeGame==&echoGame);
 tick();assert(input.mode==InputMode::Menu); // Turn based: buttons read as menu presses.
 echoGame.score=4;echoGame.phase=EchoGame::PHASE_OVER;tick();
 assert(currentState==STATE_RESULT && display.replayTitle=="You lost!" && display.scoreLabel=="Steps");
 assert(display.score==4 && display.moodGain==33 && display.retry);
 const int countdowns=display.countdownUpdates;
 tick(MG_RESULT_DURATION_MS*3);assert(currentState==STATE_RESULT && display.countdownUpdates==countdowns);
 input.down=true;tick();assert(!display.retry && !retrySelected);
 input.up=true;tick();assert(display.retry && retrySelected);
 const int energy=pet.getEnergy();
 ok();assert(currentState==STATE_MINIGAME && activeGame==&echoGame && echoGame.phase==EchoGame::PHASE_SHOW);
 echoGame.score=0;echoGame.phase=EchoGame::PHASE_OVER;tick();
 assert(currentState==STATE_RESULT && pet.getEnergy()==energy-3); // Each retry is a round.
 input.down=true;tick();starts=cat.playingStarts;ok();
 assert(currentState==STATE_MAIN && cat.playingStarts==starts+1);

 // Six visits across sixteen waking hours plus overnight sleep stay sustainable.
 fresh();
 for(int visit=0;visit<6;++visit) {
  tick(160*60000);care(0);care(3);play();catchGame.caught=1;tick(15000);ok();
  assert(!pet.isDead() && pet.getHunger()>=70 && pet.getHappiness()>=70);
 }
 care(2);tick(8*3600000);assert(pet.isSleeping() && !pet.isDead() && pet.getEnergy()==100);
 std::cout<<"integration: all checks passed\n";
}
