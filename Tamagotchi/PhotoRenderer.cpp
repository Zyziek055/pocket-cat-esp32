#include "PhotoRenderer.h"
#include "HardwareConfig.h"
#include "Photos.h"
#include <esp32s3/rom/tjpgd.h>
#include <cstring>

namespace {
struct JpegDraw {
  const uint8_t* jpeg;
  size_t size, position;
  int srcWidth, srcHeight;
  uint16_t* topLeft;
  int stride, width, height;
};

UINT readJpeg(JDEC* decoder, BYTE* dest, UINT requested) {
  auto& draw = *static_cast<JpegDraw*>(decoder->device);
  const size_t remaining = draw.size - draw.position;
  const UINT count = remaining < requested ? static_cast<UINT>(remaining) : requested;
  if (dest) std::memcpy(dest, draw.jpeg + draw.position, count);
  draw.position += count;  // The ROM passes a null destination to skip bytes.
  return count;
}

inline uint16_t rgb565(const uint8_t* rgb) {
  return ((rgb[0] & 0xf8) << 8) | ((rgb[1] & 0xfc) << 3) | (rgb[2] >> 3);
}

// The ROM emits cropped RGB888 tiles. Map each tile to the destination pixels
// whose nearest source sample falls inside it, including partial edge tiles.
UINT drawTile(JDEC* decoder, void* bitmap, JRECT* rect) {
  const auto& draw = *static_cast<const JpegDraw*>(decoder->device);
  const int srcW = draw.srcWidth, srcH = draw.srcHeight;
  const int tileWidth = rect->right - rect->left + 1;
  const auto* pixels = static_cast<const uint8_t*>(bitmap);
  if (draw.width == srcW && draw.height == srcH) {
    // Unscaled (video frames): no per-pixel divisions on the hot path.
    for (int y = rect->top; y <= rect->bottom; ++y) {
      const uint8_t* rgb = pixels + 3 * (y - rect->top) * tileWidth;
      uint16_t* dest = draw.topLeft + y * draw.stride + rect->left;
      for (int x = 0; x < tileWidth; ++x, rgb += 3) dest[x] = rgb565(rgb);
    }
    return 1;
  }
  const int left = (rect->left * draw.width + srcW - 1) / srcW;
  const int right = ((rect->right + 1) * draw.width + srcW - 1) / srcW;
  const int top = (rect->top * draw.height + srcH - 1) / srcH;
  const int bottom = ((rect->bottom + 1) * draw.height + srcH - 1) / srcH;
  for (int y = top; y < bottom; ++y) {
    const int tileY = y * srcH / draw.height - rect->top;
    const uint8_t* row = pixels + 3 * tileY * tileWidth;
    uint16_t* dest = draw.topLeft + y * draw.stride;
    for (int x = left; x < right; ++x) {
      const int tileX = x * srcW / draw.width - rect->left;
      dest[x] = rgb565(row + 3 * tileX);
    }
  }
  return 1;
}
}

bool drawJpegPixels(uint16_t* buffer, int stride, const uint8_t* jpeg, uint32_t size,
                    int srcWidth, int srcHeight, int x, int y, int width, int height) {
  if (!buffer || !jpeg || !size || srcWidth <= 0 || srcHeight <= 0 ||
      width <= 0 || height <= 0 || x < 0 || y < 0 ||
      x > stride - width || y > SCREEN_HEIGHT - height) return false;
  JpegDraw draw{jpeg, size, 0, srcWidth, srcHeight, buffer + y * stride + x, stride, width, height};
  // Only the display loop decodes. Reuse the aligned ROM workspace for every image.
  static uint32_t workspace[1024];
  JDEC decoder{};
  if (jd_prepare(&decoder, readJpeg, workspace, sizeof(workspace), &draw) != JDR_OK ||
      int(decoder.width) != srcWidth || int(decoder.height) != srcHeight) return false;
  return jd_decomp(&decoder, drawTile, 0) == JDR_OK;
}

bool drawPhotoPixels(uint16_t* buffer, int stride, const Photo& photo,
                     int x, int y, int width, int height) {
  return drawJpegPixels(buffer, stride, photo.jpeg, photo.size, photo.width, photo.height,
                        x, y, width, height);
}
