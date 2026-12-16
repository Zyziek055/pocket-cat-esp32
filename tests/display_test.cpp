#include "DisplayManager.h"
#include "CharacterManager.h"
#include "Lottery.h"
#include "Photos.h"
#include "PhotoRenderer.h"
#include <cassert>
#include <iostream>
#include <set>
const uint16_t poop_frame[400]={};
const uint16_t treat_frame[256]={ST77XX_WHITE,ST77XX_BLACK};
const uint16_t testWalk[8100]={0x1111},testSleep[8100]={0x2222},testEat[8100]={0x3333},testPlay[8100]={0x4444},testSad[8100]={0x5555};
const uint16_t dead_frame[8100]={0x6666};
const uint16_t* const walk_frames[4]={testWalk,testWalk,testWalk,testWalk};
const uint16_t* const sleep_frames[4]={testSleep,testSleep,testSleep,testSleep};
const uint16_t* const eat_frames[4]={testEat,testEat,testEat,testEat};
const uint16_t* const play_frames[4]={testPlay,testPlay,testPlay,testPlay};
const uint16_t* const sad_frames[4]={testSad,testSad,testSad,testSad};
static const TextDraw& find(const std::string& prefix) {
  for (auto i=textDraws.rbegin();i!=textDraws.rend();++i)
    if(i->text.find(prefix)==0) return *i;
  assert(false); return textDraws[0];
}

static int countText(const std::string& prefix) {
  int n=0; for (const auto& t:textDraws) n += t.text.find(prefix)==0; return n;
}

static void testGalleryAndLottery(DisplayManager& display) {
  display.drawModeMenu(2);
  assert(find("Lottery").color==BACKGROUND);
  display.updateModeSelection(0);
  assert(find("Lottery").color==ST77XX_WHITE && find("Pet").color==BACKGROUND);
  display.drawLotteryReady(false);
  assert(find("No pet photos").text=="No pet photos");
  assert(find("Hold ACTION").text=="Hold ACTION: menu");
  std::vector<uint16_t> expected(SCREEN_WIDTH*SCREEN_HEIGHT, ST77XX_BLACK);
  if (!GALLERY_PHOTO_COUNT) {
    display.drawPhoto(0,false);
    assert(find("No photos yet").text=="No photos yet");
  } else {
    const int shown=GALLERY_PHOTO_COUNT-1;
    const Photo& galleryPhoto=PHOTOS[shown];
    display.drawPhoto(shown,true);
    display.present();
    const std::string counter=std::to_string(GALLERY_PHOTO_COUNT)+"/"+std::to_string(GALLERY_PHOTO_COUNT);
    assert(find(counter).text==counter+"  AUTO");
    display.drawPhoto(shown,false);
    assert(find(counter).text==counter+"  MANUAL");
    display.present();
    const int left=(SCREEN_WIDTH-galleryPhoto.width)/2, top=(224-galleryPhoto.height)/2;
    assert(drawPhotoPixels(expected.data(), SCREEN_WIDTH, galleryPhoto, left, top, galleryPhoto.width, galleryPhoto.height));
    assert(std::equal(expected.begin(),expected.begin()+224*SCREEN_WIDTH,screen.begin()));
  }
  if (!LOTTERY_PHOTO_COUNT) return;
  const int index=LOTTERY_PHOTO_INDICES[LOTTERY_PHOTO_COUNT-1];
  const Photo& photo=PHOTOS[index];
  display.drawLotteryReady(true);
  display.present();
  const auto ready=screen;
  // No header/footer bars: the card nearly fills the panel.
  assert(ready[2*SCREEN_WIDTH+120]==BACKGROUND && ready[238*SCREEN_WIDTH+120]==BACKGROUND);
  const int insideW=LOTTERY_CARD_WIDTH-2*LOTTERY_PHOTO_INSET, insideH=LOTTERY_CARD_HEIGHT-2*LOTTERY_PHOTO_INSET;
  const int w=std::min(insideW,std::max(1,photo.width*insideH/photo.height));
  const int h=std::min(insideH,std::max(1,photo.height*insideW/photo.width));
  assert(std::max(w,h)>=200); // Photos must be large on the card.
  const int x0=(SCREEN_WIDTH-w)/2, y0=LOTTERY_CARD_TOP+(LOTTERY_CARD_HEIGHT-h)/2;
  assert(drawPhotoPixels(expected.data(), SCREEN_WIDTH, photo, x0, y0, w, h));
  // Play the flip at the main loop's frame cap, as updateLottery() does.
  bool sawEdge=false, sawSqueezedPhoto=false;
  for (uint32_t elapsed=0; elapsed<LOTTERY_DURATION_MS; elapsed+=LOTTERY_MIN_FRAME_MS) {
    const LotteryPose pose=lotteryPose(elapsed);
    const auto previous=screen;
    display.drawLotteryFrame(pose,index);
    display.present();
    if (elapsed) assert(windowX>=0 && windowY>=0 && windowX+windowW<=SCREEN_WIDTH && windowY+windowH<=SCREEN_HEIGHT);
    if (pose.width<=LOTTERY_EDGE_WIDTH && screen!=ready) sawEdge=true; // A visible edge-on pose.
    if (pose.front && !pose.sparkle) {
      // The squeezed photo side is streamed inside the window only; elsewhere the panel is untouched.
      for (int y=0;y<SCREEN_HEIGHT;++y) for (int x=0;x<SCREEN_WIDTH;++x) {
        const bool inside=x>=windowX && x<windowX+windowW && y>=windowY && y<windowY+windowH;
        if (!inside) assert(screen[y*SCREEN_WIDTH+x]==previous[y*SCREEN_WIDTH+x]);
      }
      if (pose.width>2*LOTTERY_PHOTO_INSET+20) sawSqueezedPhoto=true;
    }
  }
  assert(sawEdge && sawSqueezedPhoto);
  display.drawLotteryResult(index);
  display.present();
  const auto result=screen;
  for (int y=y0;y<y0+h;++y) {
    const int start=y*SCREEN_WIDTH+x0;
    assert(std::equal(expected.begin()+start,expected.begin()+start+w,result.begin()+start));
  }
  const int sparklePixel=2*SCREEN_WIDTH+LOTTERY_CARD_LEFT; // Sparkle arm above the card corner.
  assert(result[sparklePixel]==ST77XX_BLACK);
  display.drawLotteryFrame(lotteryPose(0),index);
  display.present();
  assert(screen[sparklePixel]==BACKGROUND); // Second draw clears previous sparkles.
  // The main loop can miss the edge-on window: the first front frame decodes late but correctly.
  display.drawLotteryFrame(LotteryPose{LOTTERY_CARD_WIDTH,0,true,0},index);
  display.present();
  // The unsqueezed front pose shows the decoded photograph exactly.
  for (int y=y0;y<y0+h;++y) {
    const int start=y*SCREEN_WIDTH+x0;
    assert(std::equal(expected.begin()+start,expected.begin()+start+w,screen.begin()+start));
  }
  display.drawModeMenu(1); // Cancel before reveal, then wake directly to a saved result.
  display.present();
  display.drawLotteryResult(index); // Direct restore from another screen.
  display.present();
  assert(screen==result);
}

// Returns the colours present in a canvas rect after presenting it.
static std::set<uint16_t> colours(DisplayManager& d, int x, int y, int w, int h) {
  d.present();
  std::set<uint16_t> found;
  for (int row=y;row<y+h;++row) for (int col=x;col<x+w;++col) found.insert(screen[row*SCREEN_WIDTH+col]);
  return found;
}

// Cat echo pads are deliberately monochrome: BACKGROUND, black and white only
// (the button digit is black text). Checked by colour set, not by shape.
static void testEchoPads(DisplayManager& d) {
  d.clearScreen(); d.present();
  const auto before=screen;
  std::vector<uint16_t> firstPad[2]; // Pad 0's pixels per state, to compare the others with.
  for (int index=0; index<HUNT_HOLES; ++index) {
    const int left=huntHoleCenter(index)-HUNT_HOLE_W/2;
    int white[2]={0,0};
    for (uint8_t state : {ECHO_IDLE, ECHO_LIT}) {
      const size_t texts=textDraws.size();
      d.drawEchoPad(index,state);
      const auto found=colours(d,left,HUNT_HOLE_TOP,HUNT_HOLE_W,HUNT_HOLE_H);
      for (uint16_t c : found) {
        if (c!=BACKGROUND && c!=ST77XX_BLACK && c!=ST77XX_WHITE)
          std::cerr << "echo pad " << index << " state " << int(state) << " uses colour 0x" << std::hex << c << std::dec << "\n";
        assert(c==BACKGROUND || c==ST77XX_BLACK || c==ST77XX_WHITE);
      }
      assert(found.count(ST77XX_BLACK)); // A visible outline in both states.
      // No button number: no text, and the corner where the digit used to be is empty
      // (its upper part; the outer toe bean now reaches into the bottom rows from y 197).
      assert(textDraws.size()==texts);
      for (int y=HUNT_HOLE_TOP+2;y<=HUNT_HOLE_TOP+12;++y) for (int x=left;x<left+10;++x)
        assert(screen[y*SCREEN_WIDTH+x]==BACKGROUND);
      std::vector<uint16_t> pad;
      for (int y=HUNT_HOLE_TOP;y<SCREEN_HEIGHT;++y) for (int x=left;x<left+HUNT_HOLE_W;++x) {
        pad.push_back(screen[y*SCREEN_WIDTH+x]);
        white[state]+=screen[y*SCREEN_WIDTH+x]==ST77XX_WHITE;
      }
      // All three pads are the same paw, only shifted by 80 px.
      if (index==0) firstPad[state]=pad; else assert(pad==firstPad[state]);
    }
    assert(white[ECHO_LIT]>white[ECHO_IDLE]+100); // Lit is clearly brighter than idle.
  }
  // Pads only touch their own rects (no spill into the cat area or the gaps' rows above).
  for (int y=0;y<HUNT_HOLE_TOP;++y) for (int x=0;x<SCREEN_WIDTH;++x)
    assert(screen[y*SCREEN_WIDTH+x]==before[y*SCREEN_WIDTH+x]);
  d.drawEchoPad(-1,ECHO_LIT); d.drawEchoPad(HUNT_HOLES,ECHO_LIT); // Out of range: ignored.
  d.drawEchoCue("Your turn");
  assert(find("Your turn").color==INK && find("Your turn").y>=32 && find("Your turn").y+16<=56);
}

int main() {
  DisplayManager d; assert(d.begin()); d.drawMainScreen(20,80,35);
  // Critical stats get a "!" prefix and red text; warnings are yellow.
  assert(find("!Food:20").color==ST77XX_RED);
  assert(find("Mood:80").color==ST77XX_WHITE);
  assert(find("Energy:35").color==ST77XX_YELLOW);
  int before=drawCalls; d.drawMainScreen(20,80,35); assert(before==drawCalls);
  const auto textsBefore=textDraws.size();
  const int bordersBefore=borderDraws;
  d.drawMainScreen(20,80,30); // Only the changed stat is repainted.
  assert(textDraws.size()==textsBefore+1 && borderDraws==bordersBefore);
  assert(textDraws.back().text=="Energy:30" && textDraws.back().color==ST77XX_YELLOW);
  d.drawMainScreen(36,35,20);
  assert(find("Food:36").color==ST77XX_WHITE);
  assert(find("Mood:35").color==ST77XX_YELLOW);
  assert(find("!Energy:20").color==ST77XX_RED);
  // Blink phase inverts only the critical stat to black on red.
  const auto textsBlink=textDraws.size();
  d.drawMainScreen(36,35,20,true);
  assert(textDraws.size()==textsBlink+1 && find("!Energy:20").color==ST77XX_BLACK);
  assert(filledRects.back().color==ST77XX_RED);
  before=drawCalls; d.drawMainScreen(36,35,20,true); assert(before==drawCalls);
  d.drawPetDetails(0); assert(find("Age").text.find("Baby")!=std::string::npos);
  before=drawCalls;d.drawPetDetails(0);assert(before==drawCalls);
  d.drawPetDetails(13);assert(find("Age").text.find("Baby")!=std::string::npos);
  d.drawPetDetails(14);assert(find("Age").text.find("Junior")!=std::string::npos);
  assert(find("Age").y<145);
  d.drawPetDetails(43);assert(find("Age").text.find("Junior")!=std::string::npos);
  d.drawPetDetails(44);assert(find("Age").text.find("Adult")!=std::string::npos);
  d.drawCareFeedback("Food +30"); assert(find("Food +30").y<145);
  d.drawMinigameResult("Caught",12,35,3);
  assert(find("Caught: 12").text=="Caught: 12");
  assert(find("Mood +35").text=="Mood +35");assert(find("Energy -3").text=="Energy -3");
  assert(find("Play complete!").y==28);
  assert(find("ACTION: skip").y==198);
  // The countdown bar drains only when its width shrinks.
  const auto rectsCountdown=filledRects.size();
  d.updateResultCountdown(1250,2500);
  assert(filledRects.size()==rectsCountdown+1 && filledRects.back().color==ST77XX_BLACK);
  assert(filledRects.back().x==34+86 && filledRects.back().w==86);
  d.updateResultCountdown(1250,2500); assert(filledRects.size()==rectsCountdown+1);
  d.drawMenu(2,true);assert(find("Wake").text.find("Wake")==0);
  d.updateMenu(2,false);assert(find("Sleep").text.find("Sleep")==0);
  d.drawMinigameResult("Caught",0,0,0,"Too tired - no reward");
  assert(find("Caught:").y==60 && find("Mood +0").y==84);
  assert(find("Too tired").y==136);
  // A replay title replaces the countdown with Try again / Exit.
  const int skips=countText("ACTION: skip");
  d.drawMinigameResult("Steps",4,3,3,"Best: 5","You lost!");
  assert(find("You lost!").y==28 && find("Steps: 4").text=="Steps: 4" && find("Best: 5").color==ST77XX_YELLOW);
  assert(find(">Try again").text==">Try again   Exit" && countText("ACTION: skip")==skips);
  d.drawReplayOptions(false); assert(find(" Try again").text==" Try again  >Exit");
  d.drawMinigameResult("Caught",0,0,0,"A long message which should be clipped safely at the screen edge");
  assert(find("A long").text.size()<=16);
  d.drawMainScreen(36,35,20); assert(find("Food:").text=="Food:36");
  d.drawMinigameTopBar("Catch",9,15);
  assert(find("Catch:").text=="Catch:9" && find("Time:").text=="Time:15" && find("Time:").color==ST77XX_WHITE);
  d.drawMinigameTopBar("Catch",9,3); assert(find("Time:").color==ST77XX_YELLOW);
  d.drawMinigameTopBar("Steps",2,3,"Level");
  assert(find("Steps:").text=="Steps:2" && find("Level:").text=="Level: 3" && find("Level:").color==ST77XX_WHITE);
  d.drawMinigameTopBar("Steps",65535,65535,"Level"); // Five-digit counters still fit.
  assert(find("Steps:").text=="Steps:65535" && find("Lv:").text=="Lv:65535");
  d.drawCareFeedback("A long message which should be clipped safely at the screen edge");
  assert(textDraws[textDraws.size()-2].text.size()<=20 && textDraws.back().text.size()<=20);
  d.drawHuntHole(1,HUNT_MOUSE); d.drawHuntHole(0,HUNT_TRAP); d.drawHuntHole(2,HUNT_EMPTY);
  testEchoPads(d);
  for (const auto& t:textDraws) assert(t.x>=0 && t.x+int(t.text.size())*6*t.size<=240);
  assert(configuredClk==TFT_CLK && configuredMosi==TFT_MOSI && configuredMiso==-1 && configuredCs==TFT_CS);
  assert(configuredSpeed==TFT_SPI_HZ);
  d.present();
  int beforeTransfers=transfers;
  d.present(); assert(transfers==beforeTransfers);
  const int physicalBefore=physicalPrimitives;
  d.drawMenu(0); d.updateMenu(1);
  assert(transfers==beforeTransfers && physicalPrimitives==physicalBefore);
  d.present(); assert(transfers==beforeTransfers+1);
  assert(windowX==8 && windowY==40 && windowW==224 && windowH==165);
  d.clearScreen(); d.present();
  uint16_t catPixels[4]={ST77XX_RED,ST77XX_RED,ST77XX_RED,ST77XX_RED};
  uint16_t overlay[4]={ST77XX_BLACK,ST77XX_WHITE,ST77XX_BLACK,ST77XX_BLACK};
  d.drawSprite(10,150,2,2,catPixels);
  d.drawTransparentImage(10,150,2,2,overlay,ST77XX_BLACK);
  assert(screen[150*240+10]==BACKGROUND); // Composition is still private.
  d.present();
  assert(screen[150*240+10]==ST77XX_RED && screen[150*240+11]==ST77XX_WHITE);
  d.clearTrail(10,12,150,2,2); d.drawSprite(12,150,2,2,catPixels);
  assert(screen[150*240+10]==ST77XX_RED); // No visible erase before frame is complete.
  d.present();
  assert(screen[150*240+10]==BACKGROUND && screen[150*240+12]==ST77XX_RED);
  assert(physicalPrimitives==physicalBefore);
  d.clearScreen(); d.present();
  uint16_t largeCat[20*20]; std::fill(largeCat,largeCat+400,ST77XX_RED);
  d.drawSprite(10,150,20,20,largeCat);
  d.updateMinigameTreat(10,150,0,0); d.present();
  assert(screen[150*240+10]==ST77XX_WHITE && screen[150*240+11]==ST77XX_RED);
  beforeTransfers=transfers;
  d.updateMinigameTreat(0,0,10,150);
  d.drawSprite(10,150,20,20,largeCat);
  d.updateMinigameTreat(10,151,0,0);
  assert(transfers==beforeTransfers && screen[150*240+10]==ST77XX_WHITE);
  d.present();
  assert(transfers==beforeTransfers+1);
  assert(screen[150*240+10]==ST77XX_RED); // Old ball restored to underlying cat.
  assert(screen[151*240+10]==ST77XX_WHITE && screen[151*240+11]==ST77XX_RED);
  d.clearScreen(); d.present();
  d.drawSprite(239,239,2,2,catPixels); d.present();
  assert(windowX==239 && windowY==239 && windowW==1 && windowH==1);
  assert(screen[239*240+239]==ST77XX_RED);
  d.clearScreen(); d.present();
  d.drawSprite(-1,-1,2,2,catPixels); d.present();
  assert(windowX==0 && windowY==0 && windowW==1 && windowH==1);
  assert(screen[0]==ST77XX_RED);
  CharacterManager character;
  const PetAction actions[]={WALKING,SLEEPING,EATING,PLAYING,SAD,DEAD,MINIGAME};
  const uint16_t expected[]={0x1111,0x2222,0x3333,0x4444,0x5555,0x6666,0x1111};
  for (unsigned i=0;i<sizeof(actions)/sizeof(actions[0]);++i) {
    character.setAction(actions[i]);
    d.clearScreen(); character.draw(d); d.present();
    assert(screen[character.getY()*240+character.getX()]==expected[i]);
  }
  character.setAction(SLEEPING); character.setFacingRight(false);
  d.clearScreen(); character.draw(d); d.present();
  assert(screen[character.getY()*240+character.getX()+89]==0x2222);
  // The asymmetric walk sprite marks its leading source pixel. Check the
  // rendered direction as well as motion, using the real CharacterManager.
  auto expectWalkingPose = [&](CharacterManager& cat, bool right) {
    d.clearScreen(); cat.draw(d); d.present();
    const int start=cat.getY()*240+cat.getX();
    assert(screen[start+(right ? 0 : 89)]==0x1111);
    assert(screen[start+(right ? 89 : 0)]!=0x1111);
  };
  auto expectStep = [&](CharacterManager& cat, bool right) {
    const int previous=cat.getX();
    displayTestMillis+=151;
    cat.update(d);
    assert(cat.getX()==previous+(right ? 3 : -3));
    expectWalkingPose(cat,right);
  };
  const PetAction pausedActions[]={MINIGAME,EATING,PLAYING,SLEEPING,SAD};
  for (PetAction paused:pausedActions) {
    for (bool right:{false,true}) {
      CharacterManager cat;
      // Establish the opposite autonomous direction before the action.
      cat.setFacingRight(!right);
      cat.setAction(paused); cat.setFacingRight(right);
      cat.setAction(WALKING);
      expectWalkingPose(cat,right);
      expectStep(cat,right);
    }
  }
  for (PetAction timed:{EATING,PLAYING}) {
    for (bool right:{false,true}) {
      CharacterManager cat;
      cat.setFacingRight(!right); cat.setAction(timed);
      cat.setFacingRight(right);
      const int previous=cat.getX();
      displayTestMillis+=3001; cat.update(d);
      assert(cat.getCurrentAction()==WALKING);
      assert(cat.getX()==previous+(right ? 3 : -3));
      expectWalkingPose(cat,right); expectStep(cat,right);
    }
  }
  for (bool right:{false,true}) {
    CharacterManager cat;
    cat.setAction(MINIGAME); cat.setFacingRight(right);
    cat.setAction(WALKING); cat.setAction(PLAYING);
    displayTestMillis+=3001; cat.update(d);
    expectStep(cat,right); // Minigame reward animation preserves its direction.
    cat.setFacingRight(!right); expectStep(cat,!right);
  }
  for (bool leftEdge:{false,true}) {
    CharacterManager cat;
    cat.setAction(MINIGAME);
    cat.setX(leftEdge ? -100 : SCREEN_WIDTH+100);
    cat.setFacingRight(!leftEdge); // Deliberately point off screen.
    cat.setAction(WALKING);
    expectWalkingPose(cat,leftEdge); expectStep(cat,leftEdge);
    cat.setX(leftEdge ? 1 : SCREEN_WIDTH-90-1);
    cat.setFacingRight(!leftEdge);
    displayTestMillis+=151; cat.update(d);
    assert(cat.getX()==(leftEdge ? 0 : SCREEN_WIDTH-90));
    expectWalkingPose(cat,leftEdge); expectStep(cat,leftEdge);
  }
  testGalleryAndLottery(d);
  failCanvasAllocation=true;
  DisplayManager failed;
  assert(!failed.begin()); // Report initialization failure without dereferencing null.
  failCanvasAllocation=false;
  std::cout << "Display rendering tests passed\n";
}
