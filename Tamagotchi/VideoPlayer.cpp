#include "VideoPlayer.h"
#include "DisplayManager.h"
#include "SoundManager.h"
#include <esp_partition.h>
#include <type_traits>

namespace {
constexpr esp_partition_subtype_t MEDIA_SUBTYPE = esp_partition_subtype_t(0x40);
// A frame reaches the glass roughly one decode + transfer after it is chosen;
// aim that far ahead, but never more than this.
constexpr uint32_t MAX_LEAD_MS = 120;
static_assert(std::is_same<esp_partition_mmap_handle_t, uint32_t>::value, "VideoPlayer stores the handle as uint32_t");
}

bool VideoPlayer::start(DisplayManager& display, SoundManager& sound) {
  stop(sound);
  const esp_partition_t* part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, MEDIA_SUBTYPE, "media");
  if (!part) return false;
  const void* mapped = nullptr;
  esp_partition_mmap_handle_t handle = 0;
  // The whole partition (75 MMU pages of 64 KB) is mapped once; frames and
  // samples are then read in place through the flash cache, never copied.
  if (esp_partition_mmap(part, 0, part->size, ESP_PARTITION_MMAP_DATA, &mapped, &handle) != ESP_OK) return false;
  blob = static_cast<const uint8_t*>(mapped);
  mapHandle = handle;
  if (!parseVideo(blob, part->size, SCREEN_WIDTH, SCREEN_HEIGHT, info)) { unmap(); return false; }
  durationMs = videoDurationMs(info);
  display.beginVideo();
  uint32_t length = 0;
  const uint8_t* jpeg = videoFrame(blob, info, 0, length);
  display.drawVideoFrame(jpeg, length);  // Before the clock starts: frame 0 is never late.
  shownFrame = 0;
  leadMs = 0;
  decodedLastStep = false;
  pcm = info.audioBytes && sound.startPcm(blob + info.audioOffset, info.audioBytes, info.audioRate);
  startedAt = lastStepAt = millis();
  return true;
}

uint32_t VideoPlayer::elapsedMs(const SoundManager& sound) const {
  if (pcm) return uint32_t(uint64_t(sound.pcmSamplesPlayed()) * 1000 / info.audioRate);
  return millis() - startedAt;
}

bool VideoPlayer::step(DisplayManager& display, SoundManager& sound) {
  if (!blob) return true;
  const uint32_t now = millis();
  const uint32_t elapsed = elapsedMs(sound);
  if (elapsed >= durationMs && (!pcm || sound.pcmDone())) return true;  // ~30 ms fade-out first.
  // The previous step decoded and presented a frame: that is how far ahead to aim.
  if (decodedLastStep) leadMs = min(uint32_t(now - lastStepAt), MAX_LEAD_MS);
  lastStepAt = now;
  decodedLastStep = false;
  const uint32_t frame = videoFrameAt(info, elapsed + leadMs);
  if (frame != shownFrame) {
    // Jumping straight to the due frame skips any the decoder fell behind on.
    uint32_t length = 0;
    const uint8_t* jpeg = videoFrame(blob, info, frame, length);
    display.drawVideoFrame(jpeg, length);
    shownFrame = frame;
    decodedLastStep = true;
  }
  return false;
}

void VideoPlayer::unmap() {
  if (blob) esp_partition_munmap(esp_partition_mmap_handle_t(mapHandle));
  blob = nullptr;
  mapHandle = 0;
}

void VideoPlayer::stop(SoundManager& sound) {
  // Sound first: the PCM timer reads the mapping that unmap() releases.
  if (pcm) sound.stopPcm();
  pcm = false;
  unmap();
}
