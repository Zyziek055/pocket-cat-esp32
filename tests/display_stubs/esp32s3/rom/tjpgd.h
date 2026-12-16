#pragma once
// Host stand-in for the S3 ROM. Use libjpeg-turbo to supply real cropped RGB
// tiles to the same framebuffer callback that the board uses.
#include <turbojpeg.h>
#include <algorithm>
#include <cstring>
#include <vector>

using BYTE = unsigned char;
using UINT = unsigned int;
struct JRECT { unsigned short left, right, top, bottom; };
enum JRESULT { JDR_OK, JDR_ERROR };
struct JDEC {
  unsigned width = 0, height = 0;
  void* device = nullptr;
  std::vector<BYTE> jpeg;
  tjhandle handle = tjInitDecompress();
  ~JDEC() { if (handle) tjDestroy(handle); }
};

inline JRESULT jd_prepare(JDEC* decoder, UINT (*read)(JDEC*, BYTE*, UINT),
                          void*, UINT, void* device) {
  decoder->device = device;
  BYTE bytes[512];
  while (const UINT n = read(decoder, bytes, sizeof(bytes))) {
    decoder->jpeg.insert(decoder->jpeg.end(), bytes, bytes+n);
  }
  int width, height, sampling, color;
  if (!decoder->handle || tjDecompressHeader3(decoder->handle, decoder->jpeg.data(),
      decoder->jpeg.size(), &width, &height, &sampling, &color) != 0) return JDR_ERROR;
  decoder->width = width;
  decoder->height = height;
  return JDR_OK;
}

inline JRESULT jd_decomp(JDEC* decoder, UINT (*write)(JDEC*, void*, JRECT*), BYTE) {
  const unsigned width = decoder->width, height = decoder->height;
  std::vector<BYTE> pixels(3 * width * height);
  if (tjDecompress2(decoder->handle, decoder->jpeg.data(), decoder->jpeg.size(), pixels.data(),
                    width, 0, height, TJPF_RGB, 0) != 0) return JDR_ERROR;
  BYTE tile[16*16*3];
  for (unsigned y = 0; y < height; y += 16) {
    for (unsigned x = 0; x < width; x += 16) {
      const unsigned w = std::min(16u, width-x), h = std::min(16u, height-y);
      for (unsigned row = 0; row < h; ++row)
        std::memcpy(tile+row*w*3, pixels.data()+((y+row)*width+x)*3, w*3);
      JRECT rect{static_cast<unsigned short>(x), static_cast<unsigned short>(x+w-1),
                 static_cast<unsigned short>(y), static_cast<unsigned short>(y+h-1)};
      if (!write(decoder, tile, &rect)) return JDR_ERROR;
    }
  }
  return JDR_OK;
}
