#include "DisplayManager.h"
#include "SpriteMasks.h"
#include "PetPalette.h"
#include <cassert>
#include <iostream>

int main() {
  DisplayManager display;
  assert(display.begin());
  const uint16_t* const* groups[] = {walk_frames,sleep_frames,eat_frames,play_frames,sad_frames};
  unsigned removed = 0, preserved = 0;
  for (const auto group : groups) for (int f=0;f<4;++f) {
    const auto frame = group[f];
    const auto mask = spriteMatteMask(frame);
    for (bool flip : {false,true}) {
      // First paint a contrasting old silhouette: every transparent pixel must erase it.
      uint16_t previous[8100]; std::fill(previous,previous+8100,ST77XX_RED);
      display.drawSprite(60,130,90,90,previous);
      if (flip) display.drawSpriteFlipped(60,130,90,90,frame);
      else display.drawSprite(60,130,90,90,frame);
      display.present();
      for(int y=0;y<90;++y) for(int x=0;x<90;++x) {
        const int source=y*90+(flip?89-x:x);
        const uint16_t c=frame[source];
        const bool masked=mask && (mask[source/8] & (1 << (source%8)));
        const auto expected=c==ST77XX_BLACK || masked ? BACKGROUND : petFrameColor(frame,source,c);
        assert(screen[(y+130)*240+x+60]==expected);
        if(masked) { assert(spriteMatteColor(c)); ++removed; }
        else if(c!=ST77XX_BLACK) ++preserved;
        // Every matte-colored edge pixel belongs to the exterior, even varied corners.
        if ((x==0 || x==89 || y==0 || y==89) && spriteMatteColor(c)) assert(masked);
      }
    }
  }
  display.drawSprite(60,130,90,90,dead_frame); display.present();
  for(int n=0;n<8100;++n)
    assert(screen[(130+n/90)*240+60+n%90]==(dead_frame[n]?petFrameColor(dead_frame,n,dead_frame[n]):BACKGROUND));
  assert(removed>100000 && preserved>20000);
  std::cout << "Real sprite matte, artwork, flip and frame-erasure tests passed ("
            << removed << " matte pixels, " << preserved << " art pixels)\n";
}
