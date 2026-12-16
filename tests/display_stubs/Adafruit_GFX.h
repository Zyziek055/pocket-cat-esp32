#pragma once
#include <Arduino.h>
#include <string>
#include <vector>
#include <cstdio>
#define ST77XX_WHITE 65535
#define ST77XX_BLACK 0
#define ST77XX_RED 63488
#define ST77XX_YELLOW 65504
#define ST77XX_BLUE 31
struct TextDraw { std::string text; uint16_t color; int x,y,size; };
inline std::vector<TextDraw> textDraws;
struct RectDraw { int x,y,w,h; uint16_t color; };
inline std::vector<RectDraw> filledRects;
inline int borderDraws=0;
inline int drawCalls=0, bitmapCalls=0, pixelCalls=0;
inline bool failCanvasAllocation=false;
class GFXcanvas16 {
  int x=0,y=0,size=1,w,h; uint16_t color=ST77XX_WHITE;
  std::vector<uint16_t> pixels;
public:
  GFXcanvas16(int width,int height):w(width),h(height),pixels(width*height) {}
  uint16_t* getBuffer() { return failCanvasAllocation ? nullptr : pixels.data(); }
  void setTextWrap(bool) {}
  void setTextSize(int s) {size=s;}
  void setTextColor(uint16_t c,uint16_t=0) {color=c;}
  void setCursor(int a,int b) {x=a;y=b;}
  void print(const char* s) {textDraws.push_back({s,color,x,y,size}); ++drawCalls;}
  void print(int value) {print(std::to_string(value).c_str());}
  template<class... A> void printf(const char* fmt,A... a) {char b[256];std::snprintf(b,sizeof b,fmt,a...);print(b);}
  void drawPixel(int x,int y,uint16_t c) { if(x>=0&&y>=0&&x<w&&y<h) pixels[y*w+x]=c; ++pixelCalls; }
  void fillScreen(uint16_t c) {std::fill(pixels.begin(),pixels.end(),c); ++drawCalls;}
  void fillRect(int x,int y,int width,int height,uint16_t c) {
    filledRects.push_back({x,y,width,height,c});++drawCalls;
    for(int row=y;row<y+height;++row) for(int col=x;col<x+width;++col) drawPixel(col,row,c);
  }
  template<class... A> void drawRect(A...) {++drawCalls;++borderDraws;}
  void fillRoundRect(int x,int y,int width,int height,int radius,uint16_t c) {
    ++drawCalls;
    for (int row=0;row<height;++row) for (int col=0;col<width;++col) {
      const int dx=std::max({0,radius-col,col-(width-1-radius)});
      const int dy=std::max({0,radius-row,row-(height-1-radius)});
      if (dx*dx+dy*dy<=radius*radius) drawPixel(x+col,y+row,c);
    }
  }
  template<class... A> void drawRoundRect(A...) {++drawCalls;}
  // Same rasterisation as Adafruit_GFX (midpoint circle, scanline triangle).
  void fillCircle(int x0,int y0,int r,uint16_t c) {
    ++drawCalls; vline(x0,y0-r,2*r+1,c);
    int f=1-r, ddx=1, ddy=-2*r, px=0, py=r, cx=0, cy=r;
    while (cx<cy) {
      if (f>=0) { --cy; ddy+=2; f+=ddy; }
      ++cx; ddx+=2; f+=ddx;
      if (cx<cy+1) { vline(x0+cx,y0-cy,2*cy+1,c); vline(x0-cx,y0-cy,2*cy+1,c); }
      if (cy!=py) { vline(x0+py,y0-px,2*px+1,c); vline(x0-py,y0-px,2*px+1,c); py=cy; }
      px=cx;
    }
  }
  void fillTriangle(int x0,int y0,int x1,int y1,int x2,int y2,uint16_t c) {
    ++drawCalls;
    if (y0>y1) { std::swap(y0,y1); std::swap(x0,x1); }
    if (y1>y2) { std::swap(y2,y1); std::swap(x2,x1); }
    if (y0>y1) { std::swap(y0,y1); std::swap(x0,x1); }
    if (y0==y2) {
      int a=std::min({x0,x1,x2}), b=std::max({x0,x1,x2});
      hline(a,y0,b-a+1,c); return;
    }
    const int dx01=x1-x0, dy01=y1-y0, dx02=x2-x0, dy02=y2-y0, dx12=x2-x1, dy12=y2-y1;
    int sa=0, sb=0, y=y0;
    const int last = y1==y2 ? y1 : y1-1;
    for (; y<=last; ++y) {
      int a=x0+sa/dy01, b=x0+sb/dy02; sa+=dx01; sb+=dx02;
      if (a>b) std::swap(a,b);
      hline(a,y,b-a+1,c);
    }
    sa=dx12*(y-y1); sb=dx02*(y-y0);
    for (; y<=y2; ++y) {
      int a=x1+sa/dy12, b=x0+sb/dy02; sa+=dx12; sb+=dx02;
      if (a>b) std::swap(a,b);
      hline(a,y,b-a+1,c);
    }
  }
private:
  void vline(int x,int y,int len,uint16_t c) { for (int i=0;i<len;++i) drawPixel(x,y+i,c); }
  void hline(int x,int y,int len,uint16_t c) { for (int i=0;i<len;++i) drawPixel(x+i,y,c); }
};
