#pragma once
inline int configuredClk=-2,configuredMiso=-2,configuredMosi=-2,configuredCs=-2;
struct SPIClass { void begin(int clk,int miso,int mosi,int cs) {configuredClk=clk;configuredMiso=miso;configuredMosi=mosi;configuredCs=cs;} };
inline SPIClass SPI;
