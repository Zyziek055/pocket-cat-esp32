// media.bin ("Visit a friend"): header/index/audio validation (VideoFormat.h),
// the playback clock helpers, the 1:1 JPEG path used for video frames, and the
// real build/media.bin when it exists.
#include "VideoFormat.h"
#include "PhotoRenderer.h"
#include "HardwareConfig.h"
#include <turbojpeg.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <vector>

namespace {
using Blob = std::vector<uint8_t>;

void put16(Blob& b, size_t at, uint32_t v) { b[at] = uint8_t(v); b[at + 1] = uint8_t(v >> 8); }
void put32(Blob& b, size_t at, uint32_t v) { for (int i = 0; i < 4; ++i) b[at + i] = uint8_t(v >> (8 * i)); }

std::vector<uint8_t> makeJpeg(int w, int h, std::vector<uint8_t>* rgbOut = nullptr) {
  std::vector<uint8_t> rgb(size_t(w) * h * 3);
  for (int i = 0; i < w * h; ++i) { rgb[i * 3] = uint8_t(i * 7); rgb[i * 3 + 1] = uint8_t(i / 5); rgb[i * 3 + 2] = uint8_t(i * 13); }
  tjhandle compressor = tjInitCompress();
  unsigned char* jpeg = nullptr;
  unsigned long size = 0;
  assert(tjCompress2(compressor, rgb.data(), w, 0, h, TJPF_RGB, &jpeg, &size, TJSAMP_420, 85, 0) == 0);
  tjDestroy(compressor);
  std::vector<uint8_t> out(jpeg, jpeg + size);
  tjFree(jpeg);
  if (rgbOut) {
    tjhandle decoder = tjInitDecompress();
    rgbOut->assign(rgb.size(), 0);
    assert(tjDecompress2(decoder, out.data(), out.size(), rgbOut->data(), w, 0, h, TJPF_RGB, 0) == 0);
    tjDestroy(decoder);
  }
  return out;
}

// A valid clip as tools/convert_video.py lays it out: header, index, 4-byte
// aligned frames, then the soundtrack.
Blob makeClip(uint32_t frames, uint32_t audioBytes, uint16_t fps = 20, uint32_t rate = 8000) {
  const std::vector<uint8_t> jpeg = makeJpeg(16, 16);
  Blob b(VIDEO_HEADER_SIZE + frames * 8, 0);
  std::vector<std::pair<uint32_t, uint32_t>> index;
  for (uint32_t i = 0; i < frames; ++i) {
    while (b.size() % 4) b.push_back(0);
    index.push_back({uint32_t(b.size()), uint32_t(jpeg.size())});
    b.insert(b.end(), jpeg.begin(), jpeg.end());
  }
  while (b.size() % 4) b.push_back(0);
  const uint32_t audioOffset = audioBytes ? uint32_t(b.size()) : 0;
  b.insert(b.end(), audioBytes, VIDEO_SILENCE);
  std::memcpy(b.data(), "TMV1", 4);
  put16(b, 4, VIDEO_VERSION); put16(b, 6, 240); put16(b, 8, 240); put16(b, 10, fps);
  put32(b, 12, frames); put32(b, 16, VIDEO_HEADER_SIZE);
  put32(b, 20, audioOffset); put32(b, 24, audioBytes); put32(b, 28, audioBytes ? rate : 0);
  for (uint32_t i = 0; i < frames; ++i) {
    put32(b, VIDEO_HEADER_SIZE + i * 8, index[i].first);
    put32(b, VIDEO_HEADER_SIZE + i * 8 + 4, index[i].second);
  }
  return b;
}

bool parse(const Blob& b, VideoInfo& info, size_t size = SIZE_MAX) {
  return parseVideo(b.data(), size == SIZE_MAX ? b.size() : size, 240, 240, info);
}
bool parse(const Blob& b) { VideoInfo info; return parse(b, info); }

void testValidation() {
  VideoInfo info;
  const Blob good = makeClip(3, 800);
  assert(parse(good, info));
  assert(info.width == 240 && info.height == 240 && info.fps == 20 && info.frameCount == 3);
  assert(info.indexOffset == 32 && info.audioBytes == 800 && info.audioRate == 8000);
  uint32_t length = 0;
  const uint8_t* frame = videoFrame(good.data(), info, 2, length);
  assert(frame[0] == 0xFF && frame[1] == 0xD8 && frame + length <= good.data() + good.size());
  // The partition is larger than the clip: the trailing erased flash is fine.
  Blob padded = good; padded.resize(good.size() + 4096, 0xFF);
  assert(parse(padded));

  // Missing (erased flash), empty, too short or not a clip at all.
  assert(!parseVideo(nullptr, 1000, 240, 240, info));
  assert(!parse(Blob(4096, 0xFF), info) && info.frameCount == 0);  // out is cleared on failure.
  assert(!parse(Blob()));
  assert(!parse(good, info, VIDEO_HEADER_SIZE - 1));
  Blob b = good; b[3] = '2'; assert(!parse(b));                  // Bad magic.
  b = good; put16(b, 4, 2); assert(!parse(b));                     // Unknown version.
  b = good; put16(b, 4, 0); assert(!parse(b));
  b = good; put16(b, 6, 320); assert(!parse(b));                   // Not the panel size.
  b = good; put16(b, 8, 135); assert(!parse(b));
  b = good; put16(b, 10, 0); assert(!parse(b));                    // fps 0 would divide by zero.
  b = good; put16(b, 10, 61); assert(!parse(b));
  b = good; put32(b, 12, 0); assert(!parse(b));                    // No frames.
  b = good; put32(b, 12, 0x20000000); assert(!parse(b));           // Index past the end (and 32-bit wrap).
  b = good; put32(b, 12, 0xFFFFFFFF); assert(!parse(b));
  b = good; put32(b, 16, 8); assert(!parse(b));                    // Index inside the header.
  b = good; put32(b, 16, 0xFFFFFFF0); assert(!parse(b));           // Index offset out of range / wraps.
  // Index entries: past the end, wrapping, too small, inside the header, not a JPEG.
  b = good; put32(b, 32 + 8, uint32_t(good.size())); assert(!parse(b));
  b = good; put32(b, 32 + 12, uint32_t(good.size())); assert(!parse(b));
  b = good; put32(b, 32 + 8, 0xFFFFFFF0); put32(b, 32 + 12, 0x20); assert(!parse(b));
  b = good; put32(b, 32 + 12, 3); assert(!parse(b));
  b = good; put32(b, 32 + 8, 4); assert(!parse(b));
  b = good; put32(b, 32 + 8, videoLe32(&good[32]) + 4); assert(!parse(b));  // Shifted: no SOI.
  // A valid JPEG signature does not make overlapping ranges safe.
  b = good; put32(b, 40, videoLe32(&good[32])); assert(!parse(b));
  b = good; put32(b, 20, videoLe32(&good[20]) - 4); assert(!parse(b));
  // Soundtrack: out of range, wrapping, inside the header, bad rates.
  b = good; put32(b, 24, 801); assert(!parse(b));
  b = good; put32(b, 20, 0xFFFFFF00); assert(!parse(b));
  b = good; put32(b, 24, 0xFFFFFFFF); assert(!parse(b));
  b = good; put32(b, 20, 16); assert(!parse(b));
  b = good; put32(b, 28, 0); assert(!parse(b));
  b = good; put32(b, 28, 999); assert(!parse(b));
  b = good; put32(b, 28, 48001); assert(!parse(b));
  b = good; put32(b, 28, 48000); assert(parse(b));
  // Truncated anywhere (e.g. a partial write_flash): never accepted.
  for (size_t cut = 0; cut < good.size(); cut += 7) assert(!parse(good, info, cut));
  assert(!parse(good, info, good.size() - 1));
  // A silent clip (no soundtrack) is valid; audio_offset 0 means none.
  assert(parse(makeClip(2, 0), info) && info.audioBytes == 0 && info.audioOffset == 0);
  b = good; put32(b, 20, 0); assert(parse(b, info) && info.audioBytes == 0);
}

void testClock() {
  VideoInfo info;
  assert(parse(makeClip(5, 2000), info));  // 5 frames at 20 fps = 250 ms; 2000 samples at 8 kHz = 250 ms.
  assert(videoAudioMs(info) == 250 && videoDurationMs(info) == 250);
  assert(videoFrameAt(info, 0) == 0 && videoFrameAt(info, 49) == 0 && videoFrameAt(info, 50) == 1);
  assert(videoFrameAt(info, 249) == 4 && videoFrameAt(info, 100000) == 4);  // The last frame stays up.
  assert(parse(makeClip(5, 4000), info) && videoDurationMs(info) == 500);   // Longer sound wins.
  assert(parse(makeClip(5, 0), info) && videoDurationMs(info) == 250);      // Silent: frames only.
  assert(parse(makeClip(3, 0, 7), info) && videoDurationMs(info) == 429);   // Rounded up.
}

// Video frames are decoded 1:1 into the frame buffer (no scaling path).
void testUnscaledDecode() {
  constexpr int w = 37, h = 29, stride = 240;
  std::vector<uint8_t> rgb;
  const std::vector<uint8_t> jpeg = makeJpeg(w, h, &rgb);
  std::vector<uint16_t> screen(stride * 240, 0xf81f);
  assert(drawJpegPixels(screen.data(), stride, jpeg.data(), uint32_t(jpeg.size()), w, h, 5, 9, w, h));
  for (int row = 0; row < 240; ++row) for (int col = 0; col < stride; ++col) {
    uint16_t expected = 0xf81f;
    if (row >= 9 && row < 9 + h && col >= 5 && col < 5 + w) {
      const uint8_t* p = &rgb[((row - 9) * w + col - 5) * 3];
      expected = ((p[0] >> 3) << 11) | ((p[1] >> 2) << 5) | (p[2] >> 3);
    }
    assert(screen[row * stride + col] == expected);
  }
  assert(!drawJpegPixels(screen.data(), stride, jpeg.data(), uint32_t(jpeg.size()), w + 1, h, 0, 0, w + 1, h));
  assert(!drawJpegPixels(screen.data(), stride, jpeg.data(), 10, w, h, 0, 0, w, h));
}

bool baselineJpeg(const uint8_t* jpeg, uint32_t size) {
  for (uint32_t i = 2; i + 4 <= size;) {
    if (jpeg[i] != 0xFF) return false;
    const uint8_t marker = jpeg[i + 1];
    if (marker == 0xC0) return true;                               // Baseline DCT.
    if ((marker >= 0xC1 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC) ||
        marker == 0xDA) return false;                              // Progressive etc., or no SOF before SOS.
    i += 2 + (uint32_t(jpeg[i + 2]) << 8 | jpeg[i + 3]);
  }
  return false;
}

void testRealClip(const char* path) {
  FILE* file = std::fopen(path, "rb");
  if (!file) { std::cout << "Skipping " << path << " (not built; see README)\n"; return; }
  Blob blob;
  uint8_t chunk[65536];
  while (const size_t n = std::fread(chunk, 1, sizeof(chunk), file)) blob.insert(blob.end(), chunk, chunk + n);
  std::fclose(file);
  constexpr size_t PARTITION_SIZE = 0x4B0000;  // partitions.csv "media".
  assert(blob.size() <= PARTITION_SIZE);
  // Flashed into the partition: the rest of it stays erased (0xFF).
  Blob partition = blob; partition.resize(PARTITION_SIZE, 0xFF);
  VideoInfo info;
  assert(parse(partition, info));
  assert(info.fps == 20 && info.frameCount > 0);
  assert(!info.audioBytes || info.audioRate == 8000);
  std::vector<uint16_t> screen(SCREEN_WIDTH * SCREEN_HEIGHT);
  for (uint32_t i = 0; i < info.frameCount; ++i) {
    uint32_t length = 0;
    const uint8_t* jpeg = videoFrame(partition.data(), info, i, length);
    assert((jpeg - partition.data()) % 4 == 0);
    assert(baselineJpeg(jpeg, length));  // The ROM decoder has no progressive support.
    assert(drawJpegPixels(screen.data(), SCREEN_WIDTH, jpeg, length, 240, 240, 0, 0, 240, 240));
  }
  std::cout << path << ": " << info.frameCount << " frames, " << videoDurationMs(info) << " ms, "
            << info.audioBytes << " audio bytes: valid and decodable\n";
}
}

int main(int argc, char** argv) {
  testValidation();
  testClock();
  testUnscaledDecode();
  testRealClip(argc > 1 ? argv[1] : "build/media.bin");
  std::cout << "Video format validation, clock and frame decode tests passed\n";
}
