#pragma once
#include "Adafruit_GFX.h"
#include "SPI.h"
inline int transfers=0,physicalPrimitives=0,windowX=0,windowY=0,windowW=0,windowH=0,writeOffset=0;
inline uint32_t configuredSpeed=0;
inline std::vector<uint16_t> screen(240*240);
class Adafruit_ST7789 {
public:
 Adafruit_ST7789(SPIClass*,int,int,int) {}
 void init(int,int) {} void setRotation(int) {} void setSPISpeed(uint32_t hz) {configuredSpeed=hz;}
 void startWrite() {++transfers;}
 void endWrite() {}
 void setAddrWindow(int x,int y,int w,int h) {windowX=x;windowY=y;windowW=w;windowH=h;writeOffset=0;}
 void writePixels(uint16_t* pixels,int n) {
   for(int i=0;i<n;++i,++writeOffset) screen[(windowY+writeOffset/windowW)*240+windowX+writeOffset%windowW]=pixels[i];
 }
 template<class... A> void fillScreen(A...) {++physicalPrimitives;}
 template<class... A> void drawRGBBitmap(A...) {++physicalPrimitives;}
 template<class... A> void fillRect(A...) {++physicalPrimitives;}
 template<class... A> void setTextColor(A...) {} template<class... A> void setTextSize(A...) {}
 template<class... A> void setCursor(A...) {} template<class... A> void print(A...) {}
 template<class... A> void printf(A...) {}
};
