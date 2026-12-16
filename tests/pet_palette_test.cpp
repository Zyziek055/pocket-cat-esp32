#include "DisplayManager.h"
#include "SpriteMasks.h"
#include "PetPalette.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <vector>

int main(int argc,char** argv) {
  DisplayManager display; assert(display.begin());
  const uint16_t* frames[]={walk_0,walk_1,walk_2,walk_3,sleep_0,sleep_1,sleep_2,sleep_3,
    eat_0,eat_1,eat_2,eat_3,play_0,play_1,play_2,play_3,sad_0,sad_1,sad_2,sad_3,dead_frame};
  // Dominant coat pixel stays visibly brown (R > G > B), not neutral gray.
  const auto coat=petPaletteColor(0xe4ea);
  const int coatR=(coat>>11)*255/31,coatG=((coat>>5)&63)*255/63,coatB=(coat&31)*255/31;
  assert(coat==0x836a);
  assert(coatR-coatG>=18 && coatG-coatB>=20);
  const auto stripe=petPaletteColor(0x6203);
  const int stripeR=(stripe>>11)*255/31,stripeG=((stripe>>5)&63)*255/63,stripeB=(stripe&31)*255/31;
  assert(stripeR<50 && stripeR>=stripeG && stripeG>stripeB);
  for(uint16_t color:{uint16_t(0xffff),uint16_t(0xf9b5),uint16_t(0x0020),uint16_t(0x9d91)})
    assert(petPaletteColor(color)==color);
  assert(!usesPetPalette(treat_frame) && !usesPetPalette(poop_frame));
  const uint16_t unknown[8100]={}; assert(!usesPetPalette(unknown));
  std::vector<uint16_t> sheet(360*540,BACKGROUND);
  for(int f=0;f<21;++f) {
    unsigned changed=0; const auto frame=frames[f]; const auto mask=spriteMatteMask(frame);
    for(bool flip:{false,true}) {
      if(flip)display.drawSpriteFlipped(60,130,90,90,frame);
      else display.drawSprite(60,130,90,90,frame);
      display.present();
      for(int y=0;y<90;++y)for(int x=0;x<90;++x){
        int n=y*90+(flip?89-x:x);uint16_t c=frame[n];
        bool background=!c||(mask&&(mask[n/8]&(1<<(n%8))));
        const auto actual=screen[(y+130)*240+x+60];
        assert(actual==(background?BACKGROUND:petFrameColor(frame,n,c)));
        if(!background && actual!=c)++changed;
        if(!flip)sheet[((f/4)*90+y)*360+(f%4)*90+x]=actual;
      }
    }
    assert(changed>100);
  }
  // The yarn's red/brown palette must stay intact (including antialiased edges).
  const int ballX[]={22,16,76,49},ballY[]={74,75,78,64};
  for(int f=0;f<4;++f)for(int y=ballY[f]-7;y<=ballY[f]+7;++y)
    for(int x=ballX[f]-7;x<=ballX[f]+7;++x){
      auto c=play_frames[f][y*90+x];
      if(c && !spriteMatteColor(c))assert(petFrameColor(play_frames[f],y*90+x,c)==c);
    }
  // Fish artwork uses blue/gray pixels; none may enter the fur palette.
  unsigned fishPixels=0;
  for(int f=0;f<2;++f)for(int n=0;n<8100;++n){
    const auto c=eat_frames[f][n];
    const int r=(c>>11)*255/31,g=((c>>5)&63)*255/63,b=(c&31)*255/31;
    if(n/90>=50 && b>r && g>=r){
      assert(petFrameColor(eat_frames[f],n,c)==c); ++fishPixels;
    }
  }
  assert(fishPixels>50);
  for(auto item:{treat_frame,poop_frame}) {
    const int size=item==treat_frame?16:20;
    display.drawSprite(60,130,size,size,item);display.present();
    for(int n=0;n<size*size;++n)
      assert(screen[(130+n/size)*240+60+n%size]==(item[n]?item[n]:BACKGROUND));
  }
  if(argc==2){std::ofstream out(argv[1]);out<<"P3\n360 540\n255\n";
    for(auto c:sheet)out<<(c>>11)*255/31<<' '<<((c>>5)&63)*255/63<<' '<<(c&31)*255/31<<'\n';}
  std::cout<<"All 21 pet frames recolor and mirror correctly; original item palettes preserved\n";
}
