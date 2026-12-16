#include "DisplayManager.h"
#include "Lottery.h"
#include "Photos.h"
#include "PhotoRenderer.h"
#include "SpriteMasks.h"
#include "PetPalette.h"
#include <cstring>
namespace {
constexpr int CHAR_W = 12, CHAR_H = 16;  // Text size 2: the smallest size used for player-facing text.
constexpr int LINE_CHARS = SCREEN_WIDTH / CHAR_W;  // 20

void centeredText(GFXcanvas16& canvas, const char* label, int y, int size, uint16_t color) {
  canvas.setTextSize(size);
  canvas.setTextColor(color);
  canvas.setCursor((SCREEN_WIDTH - int(std::strlen(label))*6*size)/2, y);
  canvas.print(label);
}

// Splits text into at most two lines of maxChars. An explicit '\n' wins;
// otherwise a too-long message breaks at the space giving the most even lines.
int wrapTwoLines(const char* text, char lines[2][LINE_CHARS + 1], int maxChars) {
  lines[0][0] = lines[1][0] = '\0';
  if (!text || !*text) return 0;
  const auto copy = [&](char* out, const char* from, int length) {
    length = max(0, min(length, maxChars));
    std::memcpy(out, from, length); out[length] = '\0';
  };
  const int length = int(std::strlen(text));
  if (const char* newline = std::strchr(text, '\n')) {
    copy(lines[0], text, int(newline - text));
    copy(lines[1], newline + 1, length - int(newline + 1 - text));
    return 2;
  }
  if (length <= maxChars) { copy(lines[0], text, length); return 1; }
  int best = -1, bestLongest = 1 << 30;
  for (int i = 1; i < length; ++i) {
    if (text[i] != ' ' || text[i-1] == ' ') continue;
    int next = i; while (text[next] == ' ') ++next;
    const int longest = max(i, length - next);
    if (i <= maxChars && length - next <= maxChars && longest <= bestLongest) { best = i; bestLongest = longest; }
  }
  if (best < 0) {  // No clean break: hard split and clip.
    copy(lines[0], text, maxChars); copy(lines[1], text + maxChars, length - maxChars);
    return 2;
  }
  copy(lines[0], text, best);
  while (text[best] == ' ') ++best;
  copy(lines[1], text + best, length - best);
  return 2;
}

void panel(GFXcanvas16& canvas, int x, int y, int w, int h) {
  canvas.fillRoundRect(x, y, w, h, 10, ST77XX_BLACK);
  canvas.drawRoundRect(x, y, w, h, 10, ST77XX_WHITE);
}

bool critical(int value) { return value <= 20; }
uint16_t needColor(int value) {
  return critical(value) ? ST77XX_RED : value <= 35 ? ST77XX_YELLOW : ST77XX_WHITE;
}

// Minigame result layout.
constexpr int RESULT_BAR_X = 32, RESULT_BAR_Y = 182, RESULT_BAR_W = 176, RESULT_BAR_H = 8;
constexpr int RESULT_FILL_W = RESULT_BAR_W - 4;
}
bool DisplayManager::begin() {
  pinMode(TFT_BL, OUTPUT);
#ifdef ARDUINO_ARCH_ESP32
  digitalWrite(TFT_BL, LOW); // Enable only after the restored frame is presented.
#else
  digitalWrite(TFT_BL, HIGH);
#endif
  SPI.begin(TFT_CLK, -1, TFT_MOSI, TFT_CS);
  tft.init(SCREEN_WIDTH, SCREEN_HEIGHT); tft.setRotation(DISPLAY_ROTATION);
  if (!canvas.getBuffer()) {
    Serial.println("Display framebuffer allocation failed");
    tft.fillScreen(ST77XX_BLACK);
    tft.setTextSize(2); tft.setTextColor(ST77XX_WHITE);
    tft.setCursor(12,90); tft.print("Display memory");
    tft.setCursor(12,112); tft.print("unavailable.");
    tft.setCursor(12,134); tft.print("Please restart.");
    return false;
  }
  tft.setSPISpeed(TFT_SPI_HZ);
  canvas.setTextWrap(false); clearScreen();
  return true;
}
void DisplayManager::dirty(int x, int y, int w, int h) {
  dirtyLeft = min(dirtyLeft, max(0,x)); dirtyTop = min(dirtyTop, max(0,y));
  dirtyRight = max(dirtyRight, min(SCREEN_WIDTH,x+w));
  dirtyBottom = max(dirtyBottom, min(SCREEN_HEIGHT,y+h));
}
void DisplayManager::present() {
  if (dirtyLeft >= dirtyRight || dirtyTop >= dirtyBottom) return;
  tft.startWrite();
  tft.setAddrWindow(dirtyLeft,dirtyTop,dirtyRight-dirtyLeft,dirtyBottom-dirtyTop);
  for (int y=dirtyTop; y<dirtyBottom; ++y)
    tft.writePixels(canvas.getBuffer()+y*SCREEN_WIDTH+dirtyLeft,dirtyRight-dirtyLeft);
  tft.endWrite();
  dirtyLeft=SCREEN_WIDTH; dirtyTop=SCREEN_HEIGHT; dirtyRight=dirtyBottom=0;
}
void DisplayManager::resetScreenState() {
  shownHunger = shownHappiness = shownEnergy = -1;
  mainShown = shownBlink = false;
  shownAge = UINT32_MAX;
  shownResultBar = -1;
  preparedLotteryPhoto = -1;
  flipActive = flipCanvasShown = false;
  flipSparkle = 0;
  hintShown = false;  // Painted over; nothing to restore.
}
void DisplayManager::clearScreen() {
  canvas.fillScreen(BACKGROUND); dirty(0,0,SCREEN_WIDTH,SCREEN_HEIGHT);
  resetScreenState();
}
void DisplayManager::forceFullRedraw(int h, int happy, int e) { clearScreen(); drawMainScreen(h,happy,e); }

// One stat on the black top bar. Critical values get a "!" prefix and, on the
// blink phase, invert to black-on-red, so the alarm does not rely on hue alone.
void DisplayManager::stat(int x, int y, const char* label, int value, int width, bool blink) {
  char text[16];
  snprintf(text, sizeof(text), "%s%s:%d", critical(value) ? "!" : "", label, value);
  const int left = x-3, top = y-2, w = width*CHAR_W+4, h = CHAR_H+4;
  dirty(left, top, w, h);
  canvas.fillRect(left, top, w, h, ST77XX_BLACK);
  canvas.setTextSize(2);
  if (critical(value) && blink) {
    canvas.fillRect(left, top, int(std::strlen(text))*CHAR_W+4, h, ST77XX_RED);
    canvas.setTextColor(ST77XX_BLACK, ST77XX_RED);
  } else {
    canvas.setTextColor(needColor(value), ST77XX_BLACK);
  }
  canvas.setCursor(x, y); canvas.print(text);
}
void DisplayManager::drawMainScreen(int h, int happy, int e, bool blink) {
  const bool first = !mainShown;
  if (first) {
    dirty(0, 0, SCREEN_WIDTH, TOP_BAR_HEIGHT);
    canvas.fillRect(0, 0, SCREEN_WIDTH, TOP_BAR_HEIGHT, ST77XX_BLACK);
  }
  const auto changed = [&](int value, int shown) {
    return first || value != shown || (critical(value) && blink != shownBlink);
  };
  if (changed(h, shownHunger)) stat(5, 5, "Food", h, 8, blink);
  if (changed(happy, shownHappiness)) stat(125, 5, "Mood", happy, 8, blink);
  if (changed(e, shownEnergy)) stat(5, 25, "Energy", e, 10, blink);
  shownHunger = h; shownHappiness = happy; shownEnergy = e;
  shownBlink = blink; mainShown = true;
}
void DisplayManager::drawPetDetails(uint32_t ageDays) {
  if (ageDays == shownAge) return;
  // Sleep is already shown by the sleeping cat, so one large line is enough.
  dirty(0,TOP_BAR_HEIGHT,SCREEN_WIDTH,36);
  canvas.fillRect(0,TOP_BAR_HEIGHT,SCREEN_WIDTH,36,BACKGROUND);
  char text[LINE_CHARS + 8];
  snprintf(text, sizeof(text), "Age %lu day%s  %s", static_cast<unsigned long>(ageDays),
           ageDays == 1 ? "" : "s", ageDays < 14 ? "Baby" : ageDays < 44 ? "Junior" : "Adult");
  text[LINE_CHARS] = '\0';
  centeredText(canvas, text, 54, 2, INK);
  shownAge = ageDays;
}
void DisplayManager::drawCareFeedback(const char* message) {
  // The free band between the details line and the pet (sprite top is y=145).
  dirty(0,84,SCREEN_WIDTH,58);
  canvas.fillRect(0,84,SCREEN_WIDTH,58,BACKGROUND);
  char lines[2][LINE_CHARS + 1];
  const int count = wrapTwoLines(message, lines, LINE_CHARS);
  if (count == 1) centeredText(canvas, lines[0], 105, 2, INK);
  if (count == 2) {
    centeredText(canvas, lines[0], 94, 2, INK);
    centeredText(canvas, lines[1], 116, 2, INK);
  }
}
void DisplayManager::drawMinigameResult(const char* scoreLabel, int score, int happinessGain, int energyCost,
                                        const char* status, const char* replayTitle) {
  clearScreen();
  panel(canvas, 12, 14, SCREEN_WIDTH-24, 212);
  centeredText(canvas, replayTitle ? replayTitle : "Play complete!", 28, 2, ST77XX_WHITE);
  canvas.setTextColor(ST77XX_WHITE);
  canvas.setCursor(40,60); canvas.printf("%s: %d",scoreLabel,score);
  canvas.setCursor(40,84); canvas.printf("Mood +%d",happinessGain);
  canvas.setCursor(40,108); canvas.printf("Energy -%d",energyCost);
  char lines[2][LINE_CHARS + 1];
  const int count = wrapTwoLines(status, lines, 16);  // 16 chars fit inside the panel.
  for (int i = 0; i < count; ++i) centeredText(canvas, lines[i], 136 + i*20, 2, ST77XX_YELLOW);
  if (replayTitle) {
    drawReplayOptions(true);
    return;
  }
  // Countdown until the game continues by itself; drained by updateResultCountdown.
  canvas.drawRect(RESULT_BAR_X, RESULT_BAR_Y, RESULT_BAR_W, RESULT_BAR_H, ST77XX_WHITE);
  canvas.fillRect(RESULT_BAR_X+2, RESULT_BAR_Y+2, RESULT_FILL_W, RESULT_BAR_H-4, ST77XX_WHITE);
  shownResultBar = RESULT_FILL_W;
  centeredText(canvas, "ACTION: skip", 198, 2, ST77XX_WHITE);
}
void DisplayManager::drawReplayOptions(bool retry) {
  dirty(14, 178, SCREEN_WIDTH-28, 21);
  canvas.fillRect(14, 178, SCREEN_WIDTH-28, 21, ST77XX_BLACK);
  centeredText(canvas, retry ? ">Try again   Exit" : " Try again  >Exit", 180, 2, ST77XX_YELLOW);
}
void DisplayManager::updateResultCountdown(uint32_t elapsed, uint32_t total) {
  if (shownResultBar < 0 || total == 0) return;
  const int width = int(uint64_t(RESULT_FILL_W) * (total - min(elapsed, total)) / total);
  if (width >= shownResultBar) return;
  dirty(RESULT_BAR_X+2+width, RESULT_BAR_Y+2, shownResultBar-width, RESULT_BAR_H-4);
  canvas.fillRect(RESULT_BAR_X+2+width, RESULT_BAR_Y+2, shownResultBar-width, RESULT_BAR_H-4, ST77XX_BLACK);
  shownResultBar = width;
}
void DisplayManager::drawHint(const char* line1, const char* line2) {
  if (!hintShown) {
    std::memcpy(hintSaved, canvas.getBuffer() + HINT_TOP*SCREEN_WIDTH, sizeof(hintSaved));
    hintShown = true;
  }
  dirty(0, HINT_TOP, SCREEN_WIDTH, HINT_HEIGHT);
  canvas.fillRect(0, HINT_TOP, SCREEN_WIDTH, HINT_HEIGHT, ST77XX_BLACK);
  canvas.fillRect(0, HINT_TOP, SCREEN_WIDTH, 1, ST77XX_WHITE);
  if (line2) {
    centeredText(canvas, line1, HINT_TOP+7, 2, ST77XX_WHITE);
    centeredText(canvas, line2, HINT_TOP+25, 2, ST77XX_WHITE);
  } else {
    centeredText(canvas, line1, HINT_TOP+15, 2, ST77XX_WHITE);
  }
}
void DisplayManager::clearHint() {
  if (!hintShown) return;
  std::memcpy(canvas.getBuffer() + HINT_TOP*SCREEN_WIDTH, hintSaved, sizeof(hintSaved));
  dirty(0, HINT_TOP, SCREEN_WIDTH, HINT_HEIGHT);
  hintShown = false;
}
void DisplayManager::clearTrail(int oldX, int x, int y, int w, int h) {
  dirty(min(x,oldX),y,w+abs(x-oldX),h);
  if (x > oldX) canvas.fillRect(oldX,y,x-oldX,h,BACKGROUND);
  if (x < oldX) canvas.fillRect(x+w,y,oldX-x,h,BACKGROUND);
}
void DisplayManager::sprite(int x,int y,int w,int h,const uint16_t* frame,bool flip) {
  dirty(x,y,w,h);
  const uint8_t* matte = w == 90 && h == 90 ? spriteMatteMask(frame) : nullptr;
  const bool petPalette = w == 90 && h == 90 && usesPetPalette(frame);
  for (int row=0; row<h; ++row) for (int col=0; col<w; ++col) {
    const int source = row*w+(flip ? w-1-col : col);
    const uint16_t c=pgm_read_word(frame+source);
    const bool background = c == ST77XX_BLACK ||
      (matte && spriteMatteColor(c) && (pgm_read_byte(matte+source/8) & (1 << (source%8))));
    // Paint background too, so changing animation silhouettes leaves no trail.
    canvas.drawPixel(x+col,y+row,background ? BACKGROUND : (petPalette ? petFrameColor(frame,source,c) : c));
  }
}
void DisplayManager::drawTransparentImage(int x,int y,int w,int h,const uint16_t* frame,uint16_t transparent) {
  dirty(x,y,w,h);
  for(int row=0;row<h;++row) for(int col=0;col<w;++col) {
    uint16_t c=pgm_read_word(frame+row*w+col);
    if(c!=transparent) canvas.drawPixel(x+col,y+row,c);
  }
}
void DisplayManager::drawPoops(int count) {
  const int xs[] = {20,SCREEN_WIDTH-40,SCREEN_WIDTH/2-10};
  for(int i=0;i<constrain(count,0,3);++i) drawTransparentImage(xs[i],195,20,20,poop_frame,ST77XX_BLACK);
}
// Every list shares one panel width, so a list drawn over another never leaves borders behind.
// Rows hold 14 characters ("Visit a friend") after the "> " marker: 16 x 12 px = 192 px,
// centred in the 224 px panel.
constexpr int LIST_X = 8, LIST_W = SCREEN_WIDTH - 2*LIST_X, LIST_TEXT_X = LIST_X + (LIST_W - 16*12) / 2;
void DisplayManager::list(const char* const* items,int count,int selected,int y,int rows) {
  rows = max(rows, count);
  dirty(LIST_X,y,LIST_W,rows*25+15);
  panel(canvas,LIST_X,y,LIST_W,rows*25+15);
  listText(items,count,selected,y);
}
void DisplayManager::listText(const char* const* items,int count,int selected,int y) {
  dirty(LIST_X,y,LIST_W,count*25+15);
  canvas.setTextSize(2);
  for(int i=0;i<count;++i) {
    canvas.setTextColor(i==selected ? BACKGROUND : ST77XX_WHITE, ST77XX_BLACK);
    canvas.setCursor(LIST_TEXT_X,y+8+i*25); canvas.print(i==selected ? "> " : "  "); canvas.printf("%-14s",items[i]);
  }
}
void DisplayManager::drawMenu(int s, bool sleeping) {
  const char* items[]={"Feed","Play",sleeping ? "Wake" : "Sleep","Clean","Settings","Exit"}; list(items,6,s);
}
void DisplayManager::updateMenu(int s, bool sleeping) {
  const char* items[]={"Feed","Play",sleeping ? "Wake" : "Sleep","Clean","Settings","Exit"}; listText(items,6,s,40);
}
void DisplayManager::drawGameMenu(const char* const* items,int count,int s) { list(items,count,s,40,6); }
void DisplayManager::updateGameMenu(const char* const* items,int count,int s) { listText(items,count,s,40); }
void DisplayManager::updateSettings(int s,bool muted) {
  const char* items[]={muted ? "Sound: OFF" : "Sound: ON","Back"}; listText(items,2,s,60);
}
void DisplayManager::updateGameOver(int s) {
  const char* items[]={"Restart","Leave"}; listText(items,2,s,95);
}
void DisplayManager::drawSettings(int s,bool muted) {
  const char* items[]={muted ? "Sound: OFF" : "Sound: ON","Back"}; list(items,2,s,60);
}
void DisplayManager::drawGameOver(int s) {
  const char* items[]={"Restart","Leave"}; list(items,2,s,95);
  dirty(0,TOP_BAR_HEIGHT,SCREEN_WIDTH,95-TOP_BAR_HEIGHT);
  canvas.fillRect(0,TOP_BAR_HEIGHT,SCREEN_WIDTH,95-TOP_BAR_HEIGHT,BACKGROUND);
  centeredText(canvas, "R.I.P.", 64, 2, INK);
}
void DisplayManager::drawMinigameTopBar(const char* label,int score,int value,const char* valueLabel) {
  dirty(0,0,SCREEN_WIDTH,30);
  canvas.fillRect(0,0,SCREEN_WIDTH,30,ST77XX_BLACK); canvas.setTextSize(2);
  if (value >= 100) {
    // Short labels leave room for both five-digit Echo counters.
    canvas.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
    canvas.setCursor(5,7); canvas.printf("Steps:%d",score);
    canvas.setCursor(SCREEN_WIDTH-5-8*CHAR_W,7); canvas.printf("Lv:%5d",value);
    return;
  }
  canvas.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  canvas.setCursor(5,7); canvas.printf("%s:%d",label,score);
  // Last seconds turn yellow; still >= 19:1 on black.
  const bool time = std::strcmp(valueLabel, "Time") == 0;
  canvas.setTextColor(time && value <= 3 ? ST77XX_YELLOW : ST77XX_WHITE, ST77XX_BLACK);
  canvas.setCursor(SCREEN_WIDTH-5-int(std::strlen(valueLabel)+3)*CHAR_W,7); canvas.printf("%s:%2d",valueLabel,value);
}
void DisplayManager::updateMinigameTreat(int x,int y,int ox,int oy) {
  if(oy>0) dirty(ox,oy,16,16);
  if(oy>0) canvas.fillRect(ox,oy,16,16,BACKGROUND);
  if(y>0) drawTransparentImage(x,y,16,16,treat_frame,ST77XX_BLACK);
}
namespace {
// Golden treat: the treat artwork mapped by brightness onto three gold shades.
uint16_t goldShade(uint16_t c) {
  const int light = 2*(c >> 11) + ((c >> 5) & 63) + 2*(c & 31);  // 0..187
  return light < 70 ? 0xA440 : light < 140 ? 0xFE60 : 0xFFB6;
}
}
void DisplayManager::drawCatchTreat(int x, int y, bool golden) {
  if (y <= 0) return;
  if (!golden) { drawTransparentImage(x, y, 16, 16, treat_frame, ST77XX_BLACK); return; }
  dirty(x, y, 16, 16);
  for (int row = 0; row < 16; ++row) for (int col = 0; col < 16; ++col) {
    const uint16_t c = pgm_read_word(treat_frame + row*16 + col);
    if (c != ST77XX_BLACK) canvas.drawPixel(x+col, y+row, goldShade(c));
  }
}
namespace {
void drawButtonNumber(GFXcanvas16& canvas, int index, int cx) {
  canvas.setTextSize(2);
  canvas.setTextColor(INK);
  canvas.setCursor(cx - 38, HUNT_HOLE_TOP + 2);
  canvas.print(index + 1);
}
constexpr uint16_t HOLE_DARK = 0x2104, MOUSE_PINK = 0xFB56, BELL_YELLOW = 0xFE60;
}
void DisplayManager::drawHuntHole(int index, uint8_t occupant) {
  if (index < 0 || index >= HUNT_HOLES) return;
  const int cx = huntHoleCenter(index);
  dirty(cx-HUNT_HOLE_W/2, HUNT_HOLE_TOP, HUNT_HOLE_W, HUNT_HOLE_H);
  canvas.fillRect(cx-HUNT_HOLE_W/2, HUNT_HOLE_TOP, HUNT_HOLE_W, HUNT_HOLE_H, BACKGROUND);
  drawButtonNumber(canvas, index, cx);
  canvas.fillRoundRect(cx-32, 216, 64, 20, 10, HOLE_DARK);
  if (occupant == HUNT_MOUSE) {
    // White head with black outline and pink ears/nose: readable on BACKGROUND and on the hole.
    for (int side = -1; side <= 1; side += 2) {
      canvas.fillCircle(cx+side*10, 194, 6, ST77XX_BLACK);
      canvas.fillCircle(cx+side*10, 194, 5, ST77XX_WHITE);
      canvas.fillCircle(cx+side*10, 194, 3, MOUSE_PINK);
    }
    canvas.fillCircle(cx, 207, 13, ST77XX_BLACK);
    canvas.fillCircle(cx, 207, 12, ST77XX_WHITE);
    canvas.fillCircle(cx-5, 204, 2, ST77XX_BLACK);
    canvas.fillCircle(cx+5, 204, 2, ST77XX_BLACK);
    canvas.fillCircle(cx, 211, 2, MOUSE_PINK);
    canvas.fillRect(cx-22, 211, 9, 1, ST77XX_BLACK);  // Whiskers.
    canvas.fillRect(cx+14, 211, 9, 1, ST77XX_BLACK);
  } else if (occupant == HUNT_TRAP) {
    // A yellow bell: pressing it is a penalty.
    canvas.fillCircle(cx, 191, 4, ST77XX_BLACK);
    canvas.fillRoundRect(cx-13, 194, 26, 22, 11, ST77XX_BLACK);
    canvas.fillRoundRect(cx-12, 195, 24, 20, 10, BELL_YELLOW);
    canvas.fillRect(cx-16, 210, 32, 6, ST77XX_BLACK);
    canvas.fillRect(cx-15, 211, 30, 4, BELL_YELLOW);
    canvas.fillCircle(cx, 218, 3, ST77XX_BLACK);
  }
}
void DisplayManager::drawHuntCat(int x, int y, bool facingRight, bool lunging) {
  sprite(x, y, 90, 90, lunging ? play_frames[0] : walk_frames[0], !facingRight);
}
namespace {
// Pads: the same cat paw on all three (told apart by position and tone), centred on cx,
// with no button number. Heel = a wide lower rounded rect plus a narrower one on top
// (39x22 px, y 209..236 with rim); four r=6 toe beans arc above it, the outer two lower.
// Each part is drawn grown by 3 px in black first, then all fills, so every part keeps a
// 3 px rim and the parts stay separate. Idle fill = BACKGROUND, lit fill = white.
void echoPaw(GFXcanvas16& canvas, int cx, int grow, uint16_t color) {
  canvas.fillRoundRect(cx-19-grow, 218-grow, 39+2*grow, 16+2*grow, 8+grow, color);
  canvas.fillRoundRect(cx-14-grow, 212-grow, 29+2*grow, 14+2*grow, 7+grow, color);
  for (int side = -1; side <= 1; side += 2) {
    canvas.fillCircle(cx+side*26, 206, 6+grow, color);
    canvas.fillCircle(cx+side*10, 195, 6+grow, color);
  }
}
}
void DisplayManager::drawEchoPad(int index, uint8_t state) {
  if (index < 0 || index >= HUNT_HOLES) return;
  const int cx = huntHoleCenter(index);
  dirty(cx-HUNT_HOLE_W/2, HUNT_HOLE_TOP, HUNT_HOLE_W, HUNT_HOLE_H);
  canvas.fillRect(cx-HUNT_HOLE_W/2, HUNT_HOLE_TOP, HUNT_HOLE_W, HUNT_HOLE_H, BACKGROUND);
  echoPaw(canvas, cx, 3, ST77XX_BLACK);
  echoPaw(canvas, cx, 0, state == ECHO_LIT ? ST77XX_WHITE : BACKGROUND);
}
void DisplayManager::drawEchoCue(const char* text) {
  dirty(0, 32, SCREEN_WIDTH, 24);
  canvas.fillRect(0, 32, SCREEN_WIDTH, 24, BACKGROUND);
  centeredText(canvas, text, 36, 2, INK);
}
void DisplayManager::drawModeMenu(int selected) {
  clearScreen();
  centeredText(canvas, "SELECT MODE", 30, 2, INK);
  panel(canvas,20,75,SCREEN_WIDTH-40,90);
  // The free area under the list permanently explains the two controls.
  centeredText(canvas, "UP/DOWN: choose", 184, 2, INK);
  centeredText(canvas, "ACTION: open", 206, 2, INK);
  updateModeSelection(selected);
}
void DisplayManager::updateModeSelection(int selected) {
  const char* items[]={"Pet","Photos","Lottery"};
  listText(items,3,selected,75);
}
void DisplayManager::drawPhoto(int index,bool slideshow) {
  resetScreenState();
  canvas.fillScreen(ST77XX_BLACK);
  dirty(0,0,SCREEN_WIDTH,SCREEN_HEIGHT);
  if(GALLERY_PHOTO_COUNT==0) {
    centeredText(canvas, "No photos yet", 56, 2, ST77XX_WHITE);
    centeredText(canvas, "Add images to", 96, 2, ST77XX_WHITE);
    centeredText(canvas, "photos/ and run", 118, 2, ST77XX_WHITE);
    centeredText(canvas, "convert_photos.py", 140, 2, ST77XX_WHITE);
    centeredText(canvas, "Hold ACTION: menu", 184, 2, ST77XX_WHITE);
    return;
  }
  if (index < 0 || index >= GALLERY_PHOTO_COUNT) index = 0;
  const Photo& photo = PHOTOS[index];
  const int x = (SCREEN_WIDTH - photo.width) / 2;
  const int y = (SCREEN_HEIGHT - 16 - photo.height) / 2;
  if (!drawPhotoPixels(canvas.getBuffer(), SCREEN_WIDTH, photo, x, y, photo.width, photo.height)) {
    canvas.fillScreen(ST77XX_BLACK);
    centeredText(canvas, "Photo unavailable", 98, 2, ST77XX_WHITE);
  }
  // Footer in the 16 px black band below the photo.
  char footer[LINE_CHARS + 1];
  snprintf(footer, sizeof(footer), "%d/%d  %s", index+1, GALLERY_PHOTO_COUNT, slideshow ? "AUTO" : "MANUAL");
  canvas.fillRect(0, SCREEN_HEIGHT-16, SCREEN_WIDTH, 16, ST77XX_BLACK);
  centeredText(canvas, footer, SCREEN_HEIGHT-15, 2, ST77XX_WHITE);
}

namespace {
constexpr uint16_t CARD_PAPER = 0xFF38;
constexpr int CARD_WIDTH = LOTTERY_CARD_WIDTH, CARD_HEIGHT = LOTTERY_CARD_HEIGHT;
constexpr int CARD_LEFT = LOTTERY_CARD_LEFT, CARD_TOP = LOTTERY_CARD_TOP;
constexpr int DECK_LEFT = LOTTERY_CARD_LEFT + LOTTERY_DECK_OFFSET, DECK_TOP = CARD_TOP + LOTTERY_DECK_OFFSET;
constexpr int CARD_BORDER = 3, OUTER_RADIUS = 10, INNER_RADIUS = 8;

int cardLeft(int width) { return (SCREEN_WIDTH-width)/2; }

void cardPaper(GFXcanvas16& canvas, int x, int y, int width) {
  const int radius = min(OUTER_RADIUS, width / 2);
  canvas.fillRoundRect(x, y, width, CARD_HEIGHT, radius, ST77XX_BLACK);
  if (width > 2*CARD_BORDER) {
    canvas.fillRoundRect(x+CARD_BORDER, y+CARD_BORDER, width-2*CARD_BORDER, CARD_HEIGHT-2*CARD_BORDER,
                         min(INNER_RADIUS, (width-2*CARD_BORDER)/2), CARD_PAPER);
  }
}

void clearCardArea(GFXcanvas16& canvas) {
  canvas.fillRect(LOTTERY_ANIM_X, LOTTERY_ANIM_Y, LOTTERY_ANIM_W, LOTTERY_ANIM_H, BACKGROUND);
}

void deck(GFXcanvas16& canvas) { cardPaper(canvas, DECK_LEFT, DECK_TOP, CARD_WIDTH); }

void cardBack(GFXcanvas16& canvas, int y, int width) {
  const int x = cardLeft(width);
  cardPaper(canvas, x, y, width);
  if (width < 8) return; // Edge-on, the paw is hidden.
  // Paw drawn in 168x164 design units, scaled to the card and the turning width.
  const auto pad = [&](int left, int top, int w, int h) {
    const int scaledW = max(1, w*width/168), scaledH = h*CARD_HEIGHT/164;
    canvas.fillRoundRect(x+left*width/168, y+top*CARD_HEIGHT/164, scaledW, scaledH,
                         min(scaledW,scaledH)/2, ST77XX_BLACK);
  };
  pad(57, 86, 54, 36);
  pad(39, 66, 20, 24); pad(62, 48, 20, 29);
  pad(87, 48, 20, 29); pad(109, 66, 20, 24);
}

struct PhotoRect { int left, top, right, bottom; };

PhotoRect cardPhotoRect(const Photo& photo) {
  constexpr int insideW = CARD_WIDTH-2*LOTTERY_PHOTO_INSET, insideH = CARD_HEIGHT-2*LOTTERY_PHOTO_INSET;
  if (!photo.width || !photo.height) return {0, 0, 0, 0};
  const int fitW = min(insideW, max(1, photo.width*insideH/photo.height));
  const int fitH = min(insideH, max(1, photo.height*insideW/photo.width));
  const int left = (SCREEN_WIDTH-fitW)/2, top = CARD_TOP + (CARD_HEIGHT-fitH)/2;
  return {left, top, left+fitW, top+fitH};
}

void cardPhoto(GFXcanvas16& canvas, const Photo& photo) {
  cardPaper(canvas, CARD_LEFT, CARD_TOP, CARD_WIDTH);
  const PhotoRect r = cardPhotoRect(photo);
  if (r.right > r.left) {
    const int w = r.right-r.left, h = r.bottom-r.top;
    if (drawPhotoPixels(canvas.getBuffer(), SCREEN_WIDTH, photo, r.left, r.top, w, h)) return;
    canvas.fillRect(r.left, r.top, w, h, CARD_PAPER);
  }
  centeredText(canvas, "Photo unavailable", CARD_TOP+CARD_HEIGHT/2-8, 2, INK);
}

// Black cross with a paper centre on each card corner, clear of the photo.
// A longer arm covers a shorter one, so the twinkle grows without erasing.
constexpr int SPARKLE_X[2] = {CARD_LEFT, CARD_LEFT+CARD_WIDTH-1};
constexpr int SPARKLE_Y[2] = {CARD_TOP, CARD_TOP+CARD_HEIGHT-1};

void sparkle(GFXcanvas16& canvas, int corner, int arm) {
  const int x = SPARKLE_X[corner], y = SPARKLE_Y[corner];
  canvas.fillRect(x-1, y-arm, 3, 2*arm+1, ST77XX_BLACK);
  canvas.fillRect(x-arm, y-1, 2*arm+1, 3, ST77XX_BLACK);
  canvas.fillRect(x-2, y-2, 5, 5, CARD_PAPER);
}

// Rounded-corner insets measured from the canvas's own fillRoundRect, so the
// streamed rows match canvas-drawn cards pixel for pixel.
// [radius][corner: top-left, top-right, bottom-left, bottom-right][row from that edge]
uint8_t cornerInset[OUTER_RADIUS+1][4][OUTER_RADIUS];
bool cornerInsetReady = false;

void measureCorners() {
  if (cornerInsetReady) return;
  constexpr int size = 2*OUTER_RADIUS + 2;
  GFXcanvas16 scratch(size, size);  // ~1 KB, freed on return; measured once.
  const uint16_t* pixels = scratch.getBuffer();
  if (!pixels) return;  // Square corners until memory allows; retried next frame.
  for (int radius = 0; radius <= OUTER_RADIUS; ++radius) {
    scratch.fillScreen(0);
    scratch.fillRoundRect(0, 0, size, size, radius, 1);
    for (int row = 0; row < radius; ++row) {
      for (int corner = 0; corner < 4; ++corner) {
        const int y = corner < 2 ? row : size-1-row;
        int inset = 0;
        while (inset < size/2 && !pixels[y*size + (corner % 2 ? size-1-inset : inset)]) ++inset;
        cornerInset[radius][corner][row] = uint8_t(inset);
      }
    }
  }
  cornerInsetReady = true;
}

// One row of fillRoundRect(x, y, w, h, radius) into a row buffer that starts
// at panel column rowLeft and ends before rowRight.
void roundRectRow(uint16_t* row, int rowLeft, int rowRight, int panelY,
                  int x, int y, int w, int h, int radius, uint16_t color) {
  const int k = panelY - y;
  if (k < 0 || k >= h || w <= 0) return;
  radius = min(radius, min(w, h) / 2);
  int left = 0, right = 0;
  if (k < radius) { left = cornerInset[radius][0][k]; right = cornerInset[radius][1][k]; }
  else if (k >= h - radius) { left = cornerInset[radius][2][h-1-k]; right = cornerInset[radius][3][h-1-k]; }
  const int from = max(rowLeft, x + left), to = min(rowRight, x + w - right);
  for (int col = from; col < to; ++col) row[col - rowLeft] = color;
}

void cardPaperRow(uint16_t* row, int rowLeft, int rowRight, int panelY, int x, int y, int width) {
  roundRectRow(row, rowLeft, rowRight, panelY, x, y, width, CARD_HEIGHT,
               min(OUTER_RADIUS, width/2), ST77XX_BLACK);
  if (width > 2*CARD_BORDER) {
    roundRectRow(row, rowLeft, rowRight, panelY, x+CARD_BORDER, y+CARD_BORDER,
                 width-2*CARD_BORDER, CARD_HEIGHT-2*CARD_BORDER,
                 min(INNER_RADIUS, (width-2*CARD_BORDER)/2), CARD_PAPER);
  }
}
}

void DisplayManager::drawLotteryReady(bool hasPhotos) {
  clearScreen();
  if (hasPhotos) {
    deck(canvas);
    cardBack(canvas, CARD_TOP, CARD_WIDTH);
  } else {
    centeredText(canvas, "No pet photos", 64, 2, INK);
    centeredText(canvas, "Add images to", 104, 2, INK);
    centeredText(canvas, "photos/lottery/", 126, 2, INK);
    centeredText(canvas, "Hold ACTION: menu", 170, 2, INK);
  }
}

// The canvas becomes the finished result card minus sparkles (no deck), in
// one decode. Nothing is marked dirty: the panel keeps showing the flip.
void DisplayManager::prepareLotteryFace(int photoIndex) {
  canvas.fillScreen(BACKGROUND);
  cardPhoto(canvas, PHOTOS[photoIndex]);
  const PhotoRect r = cardPhotoRect(PHOTOS[photoIndex]);
  lotteryPhotoLeft = r.left; lotteryPhotoTop = r.top;
  lotteryPhotoRight = r.right; lotteryPhotoBottom = r.bottom;
  preparedLotteryPhoto = photoIndex;
}

// Streams the photo side, squeezed horizontally to width, straight to the
// panel one composed row at a time. The window also covers the previous pose,
// so rows repaint the background and deck the card has uncovered. The canvas
// is only read: it keeps the full-width card for the result.
void DisplayManager::presentSqueezedCard(int width, int top) {
  measureCorners();
  const int x0 = cardLeft(width);
  const int left = max(0, min(flipLeft, x0)), right = min(SCREEN_WIDTH, max(flipRight, x0+width));
  const int rowsFrom = max(0, min(flipTop, top)), rowsTo = min(SCREEN_HEIGHT, max(flipBottom, top+CARD_HEIGHT));
  flipLeft = x0; flipRight = x0+width; flipTop = top; flipBottom = top+CARD_HEIGHT;
  if (left >= right || rowsFrom >= rowsTo) return;
  const bool photo = width > 2*CARD_BORDER && preparedLotteryPhoto >= 0;
  const bool exact = width == CARD_WIDTH;  // Unsqueezed: identical to the canvas.
  // Photo columns stay inside the squeezed border so the outline keeps 3 px.
  const int photoFrom = max(left, exact ? x0 : x0+CARD_BORDER);
  const int photoTo = min(right, exact ? x0+width : x0+width-CARD_BORDER);
  const uint16_t* source = canvas.getBuffer();
  tft.startWrite();
  tft.setAddrWindow(left, rowsFrom, right-left, rowsTo-rowsFrom);
  for (int y = rowsFrom; y < rowsTo; ++y) {
    for (int x = left; x < right; ++x) flipRow[x-left] = BACKGROUND;
    cardPaperRow(flipRow, left, right, y, DECK_LEFT, DECK_TOP, CARD_WIDTH);
    cardPaperRow(flipRow, left, right, y, x0, top, width);
    const int sourceY = CARD_TOP + (y - top);
    if (photo && sourceY >= lotteryPhotoTop && sourceY < lotteryPhotoBottom) {
      const uint16_t* sourceRow = source + sourceY*SCREEN_WIDTH;
      for (int x = photoFrom; x < photoTo; ++x) {
        const int sourceX = CARD_LEFT + (x - x0) * CARD_WIDTH / width;
        if (sourceX >= lotteryPhotoLeft && sourceX < lotteryPhotoRight) flipRow[x-left] = sourceRow[sourceX];
      }
    }
    tft.writePixels(flipRow, right-left);
  }
  tft.endWrite();
}

// Draws both corner sparkles and pushes them as two small windows (one shared
// bounding box would span the whole card).
void DisplayManager::showSparkles(int arm) {
  for (int corner = 0; corner < 2; ++corner) {
    sparkle(canvas, corner, arm);
    if (arm <= flipSparkle) continue;  // Already on the panel.
    if (corner) present();
    dirty(SPARKLE_X[corner]-arm, SPARKLE_Y[corner]-arm, 2*arm+1, 2*arm+1);
  }
  flipSparkle = max(flipSparkle, arm);
}

void DisplayManager::drawLotteryFrame(const LotteryPose& pose, int photoIndex) {
  if (photoIndex < 0 || photoIndex >= PHOTO_COUNT) return;
  clearHint();  // Hints never ride along with the flip.
  if (!flipActive) {
    // First frame of a draw: repaint the whole card area once, which also
    // clears the previous result's sparkles and brings the deck back.
    flipActive = true;
    flipLeft = LOTTERY_ANIM_X; flipTop = LOTTERY_ANIM_Y;
    flipRight = LOTTERY_ANIM_X+LOTTERY_ANIM_W; flipBottom = LOTTERY_ANIM_Y+LOTTERY_ANIM_H;
  }
  const int width = constrain(int(pose.width), 1, CARD_WIDTH);
  const int top = CARD_TOP - pose.lift, x0 = cardLeft(width);
  if (!pose.front) {
    preparedLotteryPhoto = -1;  // The canvas holds the back again.
    flipCanvasShown = false;
    flipSparkle = 0;
    clearCardArea(canvas);
    deck(canvas);
    cardBack(canvas, top, width);
    // Only the old and new card footprints change; the deck elsewhere is static.
    const int left = min(flipLeft, x0), rowsFrom = min(flipTop, top);
    dirty(left, rowsFrom, max(flipRight, x0+width) - left, max(flipBottom, top+CARD_HEIGHT) - rowsFrom);
    flipLeft = x0; flipRight = x0+width; flipTop = top; flipBottom = top+CARD_HEIGHT;
    return;
  }
  // Pending canvas changes describe the canvas before the decode: send them now.
  present();
  if (!pose.sparkle) {
    if (preparedLotteryPhoto == photoIndex) {
      presentSqueezedCard(width, top);
    } else if (width <= 2*CARD_BORDER) {
      // Edge-on: put the sliver on screen, then decode while it is showing.
      presentSqueezedCard(width, top);
      prepareLotteryFace(photoIndex);
    } else {
      // The loop missed the edge-on window: decode first, late but correct.
      prepareLotteryFace(photoIndex);
      presentSqueezedCard(width, top);
    }
    return;
  }
  // Landed: from here the panel is the canvas. The first such frame removes
  // the deck and any squeeze leftovers; later ones only grow the sparkles.
  if (preparedLotteryPhoto != photoIndex) prepareLotteryFace(photoIndex);
  if (!flipCanvasShown) {
    const int left = min(flipLeft, CARD_LEFT), rowsFrom = min(flipTop, CARD_TOP);
    dirty(left, rowsFrom, max(flipRight, DECK_LEFT+CARD_WIDTH) - left,
          max(flipBottom, DECK_TOP+CARD_HEIGHT) - rowsFrom);
    present();
    flipLeft = CARD_LEFT; flipRight = CARD_LEFT+CARD_WIDTH; flipTop = CARD_TOP; flipBottom = CARD_TOP+CARD_HEIGHT;
    flipCanvasShown = true;
  }
  showSparkles(pose.sparkle);
}

void DisplayManager::drawLotteryResult(int photoIndex) {
  if (photoIndex < 0 || photoIndex >= PHOTO_COUNT) {
    drawLotteryReady(false);
    return;
  }
  // Same picture whether the flip just ended or the device woke into a result:
  // the deck is gone and a single card shows the photo.
  if (flipActive && preparedLotteryPhoto == photoIndex) {
    // The flip already decoded this card into the canvas: no second decode.
    const bool shown = flipCanvasShown;
    const int sparkleShown = flipSparkle;
    resetScreenState();
    preparedLotteryPhoto = photoIndex;
    flipSparkle = sparkleShown;
    if (!shown) dirty(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    showSparkles(LOTTERY_SPARKLE_ARM);
    flipSparkle = 0;
    return;
  }
  clearScreen();
  cardPhoto(canvas, PHOTOS[photoIndex]);
  for (int corner = 0; corner < 2; ++corner) sparkle(canvas, corner, LOTTERY_SPARKLE_ARM);
}

void DisplayManager::beginVideo() {
  resetScreenState();  // Any hint is painted over.
  canvas.fillScreen(ST77XX_BLACK);
  dirty(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
}

bool DisplayManager::drawVideoFrame(const uint8_t* jpeg, uint32_t size) {
  // The next present() sends one full-screen window; a frame that fails to
  // decode midway still shows its decoded part over the previous frame.
  const bool decoded = drawJpegPixels(canvas.getBuffer(), SCREEN_WIDTH, jpeg, size,
                                      SCREEN_WIDTH, SCREEN_HEIGHT, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
  dirty(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
  return decoded;
}
