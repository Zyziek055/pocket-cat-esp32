#pragma once
#include <stdint.h>

struct Photo;

// Draw into a rectangle of the existing display framebuffer.
bool drawPhotoPixels(uint16_t* buffer, int stride, const Photo& photo,
                     int x, int y, int width, int height);
// Any baseline JPEG of srcWidth x srcHeight (e.g. a video frame), nearest-
// neighbour scaled into the rectangle; 1:1 takes a faster copy path.
bool drawJpegPixels(uint16_t* buffer, int stride, const uint8_t* jpeg, uint32_t size,
                    int srcWidth, int srcHeight, int x, int y, int width, int height);
