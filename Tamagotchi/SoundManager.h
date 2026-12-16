#pragma once
#include "HardwareConfig.h"
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
class SoundManager {
  bool muted = false;
  esp_timer_handle_t stopTimer = nullptr;
  SemaphoreHandle_t lock = nullptr;
  // PCM mode (video sound). While active, beeps are ignored and the buzzer
  // channel runs at BUZZER_PCM_CARRIER_HZ with 8-bit duty.
  esp_timer_handle_t pcmTimer = nullptr;
  bool pcmActive = false;
  const uint8_t* pcmSamples = nullptr;
  uint32_t pcmCount = 0;
  volatile uint32_t pcmPosition = 0;  // Samples output so far: the video's clock.
  static constexpr uint32_t PCM_RAMP = 256;  // ~30 ms fade in/out against clicks.
  static void stopTone(void* context) {
    auto* self = static_cast<SoundManager*>(context);
    xSemaphoreTake(self->lock, portMAX_DELAY);
    // A replacement beep may already have armed the timer again.
    if (!self->pcmActive && !esp_timer_is_active(self->stopTimer)) ledcWrite(BUZZER_PIN, 0);
    xSemaphoreGive(self->lock);
  }
  // One sample per period. esp_timer's default task dispatch (not an IRAM ISR)
  // is deliberate: the samples are read straight from memory-mapped flash, and
  // a task merely waits while NVS writes disable the flash cache, where an
  // ISR would crash. The timer task runs on core 0, the sketch's loop (JPEG
  // decode, SPI) on core 1, so decoding does not starve the audio. Taking the
  // lock makes stopPcm() wait out a callback in flight before it reconfigures.
  static void pcmTick(void* context) {
    auto* self = static_cast<SoundManager*>(context);
    xSemaphoreTake(self->lock, portMAX_DELAY);
    if (self->pcmActive) {
      const uint32_t i = self->pcmPosition;
      const uint32_t sample = i < self->pcmCount ? self->pcmSamples[i] : 128;
      // Fade in from 0 and back out to 0 after the last sample: no DC jump.
      const uint32_t fromEnd = i < self->pcmCount + PCM_RAMP ? self->pcmCount + PCM_RAMP - i : 0;
      const uint32_t ramp = i < PCM_RAMP ? i : fromEnd < PCM_RAMP ? fromEnd : PCM_RAMP;
      ledcWrite(BUZZER_PIN, (sample * BUZZER_PCM_LEVEL >> 8) * ramp / PCM_RAMP);
      self->pcmPosition = i + 1;  // Keeps counting past the end: the clock runs on.
    }
    xSemaphoreGive(self->lock);
  }
  void beep(int frequency, int duration) {
    if (muted || !stopTimer) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (pcmActive) { xSemaphoreGive(lock); return; }
    esp_timer_stop(stopTimer);
    ledcWriteTone(BUZZER_PIN, frequency);
    // ledcWriteTone uses 10-bit resolution: 16/1024 instead of 50% duty.
    ledcWrite(BUZZER_PIN, BUZZER_DUTY);
    if (esp_timer_start_once(stopTimer, duration * 1000ULL) != ESP_OK)
      ledcWrite(BUZZER_PIN, 0);
    xSemaphoreGive(lock);
  }
  // The normal beep configuration, as set up by begin().
  static void attachTone() { ledcAttach(BUZZER_PIN, 2000, 10); ledcWrite(BUZZER_PIN, 0); }
public:
  void begin() {
    attachTone();
    lock = xSemaphoreCreateMutex();
    if (!lock) return;
    esp_timer_create_args_t args = {};
    args.callback = stopTone; args.arg = this; args.name = "buzzer_stop";
    esp_timer_create(&args, &stopTimer);
  }
  void suspend() {
    stopPcm();
    if (lock) {
      xSemaphoreTake(lock, portMAX_DELAY);
      if (stopTimer) esp_timer_stop(stopTimer);
      ledcWrite(BUZZER_PIN, 0);
      xSemaphoreGive(lock);
    }
    ledcDetach(BUZZER_PIN);
    pinMode(BUZZER_PIN, OUTPUT); digitalWrite(BUZZER_PIN, LOW);
  }
  // Plays count unsigned 8-bit samples (128 = silence) at rate Hz as a PWM DAC.
  // False when muted or the timer is unavailable: the caller then keeps time
  // with millis() and nothing touches the buzzer.
  bool startPcm(const uint8_t* samples, uint32_t count, uint32_t rate) {
    if (muted || !lock || !samples || !count || !rate || BUZZER_PCM_LEVEL <= 0) return false;
    if (!pcmTimer) {
      esp_timer_create_args_t args = {};
      args.callback = pcmTick; args.arg = this; args.name = "buzzer_pcm";
      if (esp_timer_create(&args, &pcmTimer) != ESP_OK) { pcmTimer = nullptr; return false; }
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    if (stopTimer) esp_timer_stop(stopTimer);  // Cut any beep still ringing.
    ledcWrite(BUZZER_PIN, 0);
    ledcDetach(BUZZER_PIN);
    bool ok = ledcAttach(BUZZER_PIN, BUZZER_PCM_CARRIER_HZ, 8);
    if (ok) {
      ledcWrite(BUZZER_PIN, 0);
      pcmSamples = samples; pcmCount = count; pcmPosition = 0;
      pcmActive = true;
      ok = esp_timer_start_periodic(pcmTimer, 1000000ULL / rate) == ESP_OK;
      if (!ok) pcmActive = false;
    }
    if (!ok) { ledcDetach(BUZZER_PIN); attachTone(); }
    xSemaphoreGive(lock);
    return ok;
  }
  uint32_t pcmSamplesPlayed() const { return pcmPosition; }
  // The soundtrack and its fade-out are over: stopping now cannot click.
  bool pcmDone() const { return pcmPosition >= pcmCount + PCM_RAMP; }
  // Back to exactly the beep setup of begin(); safe to call when not playing.
  void stopPcm() {
    if (!lock || !pcmTimer) return;
    esp_timer_stop(pcmTimer);
    xSemaphoreTake(lock, portMAX_DELAY);
    if (pcmActive) {
      pcmActive = false;
      ledcWrite(BUZZER_PIN, 0);
      ledcDetach(BUZZER_PIN);
      attachTone();
    }
    xSemaphoreGive(lock);
  }
  void update() {} // The timer stops sound even during display transfers.
  void playClick() { beep(2000, 8); }
  // Any tone, e.g. the Cat echo pads; stopped by the same timer as the others.
  void playTone(int frequency, int durationMs) { beep(frequency, durationMs); }
  void playHappyTone() { beep(2600, 35); }
  void playSadTone() { beep(700, 50); }
  bool getMuted() const { return muted; }
  void toggleMute() {
    muted = !muted;
    if (muted && lock) {
      xSemaphoreTake(lock, portMAX_DELAY);
      if (stopTimer) esp_timer_stop(stopTimer);
      if (!pcmActive) ledcWrite(BUZZER_PIN, 0);
      xSemaphoreGive(lock);
    }
  }
};
