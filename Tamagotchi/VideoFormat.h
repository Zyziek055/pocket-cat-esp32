#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// media.bin ("Visit a friend" clip), written by tools/convert_video.py into the
// "media" flash partition. All integers little-endian. Header (32 bytes):
//   0 "TMV1", 4 u16 version (1), 6 u16 width, 8 u16 height, 10 u16 fps,
//   12 u32 frame_count, 16 u32 index_offset, 20 u32 audio_offset (0 = none),
//   24 u32 audio_bytes, 28 u32 audio_rate.
// Index: frame_count x {u32 offset, u32 size} from the blob start; each frame is
// a baseline JPEG. Audio: unsigned 8-bit mono PCM, 128 = silence.
constexpr size_t VIDEO_HEADER_SIZE = 32;
constexpr uint16_t VIDEO_VERSION = 1;
constexpr uint8_t VIDEO_SILENCE = 128;

struct VideoInfo {
  uint16_t width = 0, height = 0, fps = 0;
  uint32_t frameCount = 0, indexOffset = 0;
  uint32_t audioOffset = 0, audioBytes = 0, audioRate = 0;  // audioBytes 0 = silent clip.
};

// memcpy reads: mmapped flash may be unaligned for a direct u32 load.
inline uint32_t videoLe16(const uint8_t* p) { uint8_t b[2]; memcpy(b, p, 2); return b[0] | uint32_t(b[1]) << 8; }
inline uint32_t videoLe32(const uint8_t* p) {
  uint8_t b[4]; memcpy(b, p, 4);
  return b[0] | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24;
}

// TMV1 stores the index, JPEG frames and optional PCM in order. Check
// their ranges before playback. The decoder checks each JPEG as it plays.
inline bool parseVideo(const uint8_t* blob, size_t size, uint16_t width, uint16_t height, VideoInfo& out) {
  out = VideoInfo{};
  if (!blob || size < VIDEO_HEADER_SIZE || memcmp(blob, "TMV1", 4) != 0) return false;
  VideoInfo info;
  if (videoLe16(blob + 4) != VIDEO_VERSION) return false;
  info.width = uint16_t(videoLe16(blob + 6));
  info.height = uint16_t(videoLe16(blob + 8));
  info.fps = uint16_t(videoLe16(blob + 10));
  info.frameCount = videoLe32(blob + 12);
  info.indexOffset = videoLe32(blob + 16);
  info.audioOffset = videoLe32(blob + 20);
  info.audioBytes = videoLe32(blob + 24);
  info.audioRate = videoLe32(blob + 28);
  if (info.width != width || info.height != height || info.fps < 1 || info.fps > 60) return false;
  // 64-bit sums: a hostile header cannot wrap around the range checks.
  const uint64_t indexEnd = uint64_t(info.indexOffset) + uint64_t(info.frameCount) * 8;
  if (info.frameCount == 0 || info.indexOffset < VIDEO_HEADER_SIZE || indexEnd > size) return false;
  uint64_t dataEnd = indexEnd;
  for (uint32_t i = 0; i < info.frameCount; ++i) {
    const uint8_t* entry = blob + info.indexOffset + size_t(i) * 8;
    const uint32_t offset = videoLe32(entry), length = videoLe32(entry + 4);
    if (length < 4 || offset < dataEnd) return false;
    dataEnd = uint64_t(offset) + length;
    if (dataEnd > size) return false;
    if (blob[offset] != 0xFF || blob[offset + 1] != 0xD8) return false;  // JPEG SOI: catches a shifted index.
  }
  if (info.audioOffset == 0 || info.audioBytes == 0) {
    info.audioOffset = info.audioBytes = 0;  // No soundtrack: the clip runs on millis().
  } else if (info.audioOffset < dataEnd || uint64_t(info.audioOffset) + info.audioBytes > size ||
             info.audioRate < 1000 || info.audioRate > 48000) {
    return false;
  }
  out = info;
  return true;
}

// Frame index (validated by parseVideo) -> its JPEG bytes.
inline const uint8_t* videoFrame(const uint8_t* blob, const VideoInfo& info, uint32_t index, uint32_t& length) {
  const uint8_t* entry = blob + info.indexOffset + size_t(index) * 8;
  length = videoLe32(entry + 4);
  return blob + videoLe32(entry);
}

inline uint32_t videoAudioMs(const VideoInfo& info) {
  return info.audioBytes ? uint32_t(uint64_t(info.audioBytes) * 1000 / info.audioRate) : 0;
}

// The clip ends when both the last frame's slot and the soundtrack are over.
inline uint32_t videoDurationMs(const VideoInfo& info) {
  const uint32_t frames = uint32_t((uint64_t(info.frameCount) * 1000 + info.fps - 1) / info.fps);
  const uint32_t audio = videoAudioMs(info);
  return frames > audio ? frames : audio;
}

// The frame due at elapsedMs; the last one stays up for the rest of the clip.
inline uint32_t videoFrameAt(const VideoInfo& info, uint32_t elapsedMs) {
  const uint64_t frame = uint64_t(elapsedMs) * info.fps / 1000;
  return frame >= info.frameCount ? info.frameCount - 1 : uint32_t(frame);
}
