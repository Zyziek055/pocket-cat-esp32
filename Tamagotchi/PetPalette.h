#pragma once
#include "Sprites.h"

// Only native pet frames use this palette. Generic images and care/game items
// retain their original RGB565 colors, even when they share orange/brown tones.
inline bool usesPetPalette(const uint16_t* frame) {
  for (int i=0;i<4;++i)
    if(frame==walk_frames[i] || frame==sleep_frames[i] || frame==eat_frames[i] ||
       frame==play_frames[i] || frame==sad_frames[i]) return true;
  return frame==dead_frame;
}

inline uint16_t petPaletteColor(uint16_t color) {
  const int r=(color>>11)*255/31, g=((color>>5)&63)*255/63, b=(color&31)*255/31;
  // Orange fur and its brown stripes; excludes pink ears/nose, cream/white,
  // near-black outlines/eyes, blue fish, and green matte/sleep symbols. Yarn is protected separately.
  if(r<65 || g<35 || r-g<12 || g-b<18) return color;
  // Map source fur brightness onto a brown/taupe classic tabby coat. Dark
  // stripes stay brown-black; highlights retain the source shading contrast.
  const int light=(r+2*g+b)/4;
  const int tone=light*light/255;
  const int warmRed=24+tone*118/100, warmGreen=18+tone;
  const int nr=warmRed>255?255:warmRed, ng=warmGreen>255?255:warmGreen;
  const int nb=10+tone*80/100;
  return uint16_t(((nr*31/255)<<11)|((ng*63/255)<<5)|(nb*31/255));
}

inline bool petPropPixel(const uint16_t* frame,int source) {
  const int x=source%90,y=source/90;
  // Source-coordinate yarn bounds. Its brown antialiasing overlaps the fur
  // palette, so exclude it explicitly before remapping (also when mirrored).
  if(frame==play_frames[0])return x>=12 && x<=34 && y>=61 && y<=85;
  if(frame==play_frames[1])return x>=6 && x<=27 && y>=63 && y<=86;
  if(frame==play_frames[2])return x>=65 && x<=87 && y>=66 && y<=89;
  if(frame==play_frames[3])return x>=36 && x<=59 && y>=57 && y<=77;
  return false;
}
inline uint16_t petFrameColor(const uint16_t* frame,int source,uint16_t color) {
  const int g=((color>>5)&63)*255/63,b=(color&31)*255/31;
  // Yarn shadows are reddish brown; fur has a much larger yellow component.
  // This protects the prop edge without retaining fur where paws overlap it.
  return petPropPixel(frame,source) && g-b<40 ? color : petPaletteColor(color);
}
