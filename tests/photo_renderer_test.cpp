#include "PhotoRenderer.h"
#include "Photos.h"
#include <turbojpeg.h>
#include <algorithm>
#include <cassert>
#include <vector>

int main() {
  // The last tile is partial on both axes. Use varied colors to catch RGB/BGR,
  // row-stride and scaling mistakes at the seams.
  constexpr int w = 19, h = 27, stride = 240;
  std::vector<uint8_t> rgb(w*h*3);
  for (int i = 0; i < w*h; ++i) {
    rgb[i*3] = i*17;
    rgb[i*3+1] = i*3;
    rgb[i*3+2] = i/3;
  }
  tjhandle compressor = tjInitCompress();
  unsigned char* jpeg = nullptr;
  unsigned long size = 0;
  assert(tjCompress2(compressor, rgb.data(), w, 0, h, TJPF_RGB,
                     &jpeg, &size, TJSAMP_420, 85, 0) == 0);
  tjDestroy(compressor);
  tjhandle decoder = tjInitDecompress();
  assert(tjDecompress2(decoder, jpeg, size, rgb.data(), w, 0, h, TJPF_RGB, 0) == 0);
  tjDestroy(decoder);
  const Photo photo{jpeg, static_cast<uint32_t>(size), w, h};
  constexpr uint16_t background = 0xf81f;
  std::vector<uint16_t> screen(stride*240);
  for (const int dstWidth : {1, 13, 19, 35}) {
    constexpr int x = 7, y = 13, dstHeight = 17;
    std::fill(screen.begin(), screen.end(), background);
    assert(drawPhotoPixels(screen.data(), stride, photo, x, y, dstWidth, dstHeight));
    for (int row = 0; row < 240; ++row) {
      for (int col = 0; col < stride; ++col) {
        uint16_t expected = background;
        if (row >= y && row < y+dstHeight && col >= x && col < x+dstWidth) {
          const int source = (row-y)*h/dstHeight*w + (col-x)*w/dstWidth;
          const uint8_t* pixel = &rgb[source*3];
          expected = ((pixel[0] >> 3) << 11) | ((pixel[1] >> 2) << 5) | (pixel[2] >> 3);
        }
        assert(screen[row*stride+col] == expected);
      }
    }
  }
  Photo invalid = photo;
  invalid.width++;
  assert(!drawPhotoPixels(screen.data(), stride, invalid, 0, 0, w, h));
  invalid = photo;
  invalid.size = 1;
  assert(!drawPhotoPixels(screen.data(), stride, invalid, 0, 0, w, h));
  assert(!drawPhotoPixels(screen.data(), stride, photo, 239, 239, w, h));
  tjFree(jpeg);
}
