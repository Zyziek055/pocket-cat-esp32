#pragma once
#include <stdint.h>
#include "VideoFormat.h"

class DisplayManager;
class SoundManager;

// Plays media.bin from the "media" flash partition (see VideoFormat.h). The
// host steps it once per loop, like a minigame, so input (long press) and the
// pet clock keep running. The soundtrack is the master clock: the frame shown
// is the one due at the audio position, and frames the decoder cannot keep up
// with are skipped instead of slowing the sound. Rewards, locks and states
// belong to the host.
class VideoPlayer {
  const uint8_t* blob = nullptr;    // Memory-mapped partition while playing.
  uint32_t mapHandle = 0;
  VideoInfo info;
  uint32_t durationMs = 0;
  uint32_t startedAt = 0;           // millis() clock when muted / no soundtrack.
  uint32_t lastStepAt = 0, leadMs = 0;
  uint32_t shownFrame = 0;
  bool pcm = false;                 // The buzzer plays the soundtrack and keeps time.
  bool decodedLastStep = false;
  uint32_t elapsedMs(const SoundManager& sound) const;
  void unmap();

public:
  // Maps and validates the clip, shows frame 0 and starts the sound. False when
  // there is no valid clip: nothing is shown and the buzzer is untouched.
  bool start(DisplayManager& display, SoundManager& sound);
  // Draws the frame due now (into the frame buffer; the host presents).
  // True once the whole clip has played; the host then calls stop().
  bool step(DisplayManager& display, SoundManager& sound);
  // Stops sound and video, restores the buzzer and unmaps. Safe to repeat.
  void stop(SoundManager& sound);
  bool active() const { return blob != nullptr; }
};
