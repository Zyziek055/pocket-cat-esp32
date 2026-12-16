#include "PetState.h"
#ifdef ARDUINO_ARCH_ESP32
#include <esp_sleep.h>
#include <esp_system.h>
#include <sys/time.h>
#include <cstring>
namespace {
constexpr uint32_t PET_MAGIC = 0x50455403;
struct SavedPet {
  uint32_t magic;
  int food, mood, energy, poops, starvation, age, day, poopMinutes;
  uint32_t remainder;
  uint8_t sleeping, dead;  // Validate raw flag bytes before converting to bool.
  uint8_t reserved[2]; // Explicit padding for deterministic blob comparisons.

  bool valid() const { return magic == PET_MAGIC && sleeping <= 1 && dead <= 1; }
};
static_assert(sizeof(SavedPet) == 44, "Keep the v3 snapshot layout");
RTC_DATA_ATTR SavedPet rtcPet = {};
RTC_DATA_ATTR int64_t sleepStartedUs = 0;
int64_t rtcNowUs() {
  timeval now; gettimeofday(&now, nullptr);
  return int64_t(now.tv_sec) * 1000000 + now.tv_usec;
}
// Lottery lock lives beside (not inside) the pet snapshot so old saves still load.
constexpr uint32_t LOTTERY_MAGIC = 0x4C4F5401;
RTC_DATA_ATTR uint32_t rtcLotteryMagic = 0;
RTC_DATA_ATTR uint32_t rtcLotteryLockMs = 0;
RTC_DATA_ATTR int rtcLotteryPhoto = -1;
// Separate magic: RTC memory from a firmware without the visit lock stays unread.
constexpr uint32_t VISIT_MAGIC = 0x56495301;
RTC_DATA_ATTR uint32_t rtcVisitMagic = 0;
RTC_DATA_ATTR uint32_t rtcVisitLockMs = 0;
}
#endif

namespace {
int bounded(int value, int low, int high) {
  return value < low ? low : (value > high ? high : value);
}
}

void PetState::begin() {
  preferences.begin("pet_data", false);
  const bool current = preferences.getInt("version", 0) == 2;
  foodUnits = bounded(preferences.getInt(current ? "foodUnits" : "hunger", current ? 4800 : 80), 0, current ? 6000 : 100);
  moodUnits = bounded(preferences.getInt(current ? "moodUnits" : "happiness", current ? 4800 : 80), 0, current ? 6000 : 100);
  energyUnits = bounded(preferences.getInt(current ? "energyUnits" : "energy", current ? 6000 : 100), 0, current ? 6000 : 100);
  if (!current) { foodUnits *= 60; moodUnits *= 60; energyUnits *= 60; }
  dead = preferences.getBool("dead", false);
  sleeping = current && preferences.getBool("sleeping", false);
  poopCount = bounded(preferences.getInt("poops", 0), 0, 3);
  // Legacy ages counted hours as days; convert to actual elapsed days.
  const int legacyHours = bounded(preferences.getInt("age", 0), 0, 1000000);
  age = current ? legacyHours : legacyHours / 24;
  dayMinutes = current ? bounded(preferences.getInt("dayMinutes", 0), 0, 1439)
                       : (legacyHours % 24) * 60 + bounded(preferences.getInt("uptime", 0), 0, 59);
  starvationMinutes = current && foodUnits == 0 ? bounded(preferences.getInt("starveMinutes", 0), 0, 1440) : 0;
  awakePoopMinutes = current ? bounded(preferences.getInt("poopMinutes", 0), 0, 179) : 0;
  remainderMs = current ? bounded(preferences.getInt("remainderMs", 0), 0, 59999) : 0;
  // After a power loss the last saved lock returns: the outage is not counted,
  // so the wait can only get longer, never be skipped.
  lotteryLockMs = savedLotteryLockMs =
    uint32_t(bounded(preferences.getInt("lottoLockMs", 0), 0, int(LOTTERY_DAY_MS)));
  lotteryPhoto = savedLotteryPhoto = preferences.getInt("lottoPhoto", -1);
  // Saves from before the visit lock have no key: available.
  visitLockMs = savedVisitLockMs =
    uint32_t(bounded(preferences.getInt("visitLockMs", 0), 0, int(LOTTERY_DAY_MS)));
#ifdef LOTTERY_RESET_LOCK_ON_BOOT
  // Maintenance build only: clears the daily lottery lock, keeps the pet save.
  lotteryLockMs = 0;
#endif
#ifdef VISIT_RESET_LOCK_ON_BOOT
  // Maintenance build only: clears today's visit lock (saved at boot), keeps the pet save.
  visitLockMs = 0;
#endif
#ifdef ARDUINO_ARCH_ESP32
  SavedPet loaded = {};
  const bool resume = esp_reset_reason() == ESP_RST_DEEPSLEEP && rtcPet.valid();
  if (resume) {
    loaded = rtcPet;
  } else if (preferences.getBytesLength("snapshot") == sizeof(loaded) &&
             preferences.getBytes("snapshot", &loaded, sizeof(loaded)) != sizeof(loaded)) {
    loaded = {};
  }
  if (resume && rtcVisitMagic == VISIT_MAGIC)
    visitLockMs = rtcVisitLockMs > LOTTERY_DAY_MS ? LOTTERY_DAY_MS : rtcVisitLockMs;
  if (resume && rtcLotteryMagic == LOTTERY_MAGIC) {
    lotteryLockMs = rtcLotteryLockMs > LOTTERY_DAY_MS ? LOTTERY_DAY_MS : rtcLotteryLockMs;
    lotteryPhoto = rtcLotteryPhoto;
  }
  if (loaded.valid()) {
    foodUnits = bounded(loaded.food, 0, 6000);
    moodUnits = bounded(loaded.mood, 0, 6000);
    energyUnits = bounded(loaded.energy, 0, 6000);
    poopCount = bounded(loaded.poops, 0, 3);
    starvationMinutes = bounded(loaded.starvation, 0, 1440);
    age = bounded(loaded.age, 0, 1000000);
    dayMinutes = bounded(loaded.day, 0, 1439);
    awakePoopMinutes = bounded(loaded.poopMinutes, 0, 179);
    remainderMs = loaded.remainder % 60000;
    sleeping = loaded.sleeping; dead = loaded.dead;
  }
  if (resume && sleepStartedUs > 0) {
    const int64_t elapsed = rtcNowUs() - sleepStartedUs;
    if (elapsed > 0) {
      tickLottery(uint64_t(elapsed) / 1000);
      advanceElapsed(uint64_t(elapsed) / 1000);
    }
  }
  sleepStartedUs = 0;
#endif
  // millis is boot-relative: powered-off time cannot be recovered without an RTC.
  lastUpdateTime = millis();
  saveState();
}

void PetState::advanceMinute() {
  if (++dayMinutes == 1440) { dayMinutes = 0; ++age; }
  const bool wasEmpty = foodUnits == 0;
  foodUnits = bounded(foodUnits - (sleeping ? 2 : 10), 0, 6000);
  const int dirtPenalty = poopCount > 2 ? 2 : poopCount;
  moodUnits = bounded(moodUnits - (sleeping ? 1 : 8 + dirtPenalty), 0, 6000);
  energyUnits = bounded(energyUnits + (sleeping ? 12 : -4), 0, 6000);
  if (!sleeping && ++awakePoopMinutes == 180) {
    awakePoopMinutes = 0;
    if (poopCount < 3) ++poopCount;
  }
  if (foodUnits == 0) {
    if (wasEmpty && ++starvationMinutes >= 1440) dead = true;
  } else starvationMinutes = 0;
}

void PetState::update() {
  const uint32_t now = millis();
  const uint32_t delta = now - lastUpdateTime; // unsigned subtraction handles rollover
  lastUpdateTime = now;
  tickLottery(delta);  // The lottery clock keeps running even for a dead pet.
  if (dead) return;
  const uint32_t oldRemainder = remainderMs;
  advanceElapsed(delta);
#ifdef ARDUINO_ARCH_ESP32
  (void)oldRemainder;
  checkpoint();
#else
  if (uint64_t(oldRemainder) + delta >= 60000) saveState();
#endif
}

void PetState::advanceElapsed(uint64_t elapsedMs) {
  if (dead) return;
  const uint64_t elapsed = uint64_t(remainderMs) + elapsedMs;
  uint64_t minutes = elapsed / 60000;
  remainderMs = elapsed % 60000;
  // The existing starvation rule bounds catch-up, even after a long sleep.
  while (minutes-- && !dead) advanceMinute();
}

void PetState::feed() {
  update();
  if (dead) return;
  sleeping = false;
  foodUnits = bounded(foodUnits + 1800, 0, 6000);
  starvationMinutes = 0;
  saveState();
}

bool PetState::play(int bonus, bool earnedReward) {
  update();
  if (dead || energyUnits < 180) return false;
  sleeping = false;
  moodUnits = bounded(moodUnits + (earnedReward ? 30 + bounded(bonus, 0, 5) : 0) * 60, 0, 6000);
  energyUnits = bounded(energyUnits - 180, 0, 6000);
  saveState();
  return true;
}

void PetState::wakeUp() {
  update();
  if (dead) return;
  sleeping = false;
  saveState();
}

void PetState::forceSleep() {
  update();
  if (dead) return;
  sleeping = true;
  saveState();
}

void PetState::clean() {
  update();
  if (dead) return;
  poopCount = 0;
  saveState();
}

void PetState::saveState() {
#ifdef ARDUINO_ARCH_ESP32
  checkpoint();
#else
  preferences.putInt("foodUnits", foodUnits);
  preferences.putInt("moodUnits", moodUnits);
  preferences.putInt("energyUnits", energyUnits);
  preferences.putBool("dead", dead);
  preferences.putBool("sleeping", sleeping);
  preferences.putInt("poops", poopCount);
  preferences.putInt("starveMinutes", starvationMinutes);
  preferences.putInt("age", age);
  preferences.putInt("dayMinutes", dayMinutes);
  preferences.putInt("poopMinutes", awakePoopMinutes);
  preferences.putInt("remainderMs", remainderMs);
  preferences.putInt("version", 2);
  saveLottery();
#endif
}

void PetState::tickLottery(uint64_t elapsedMs) {
  lotteryLockMs = elapsedMs >= lotteryLockMs ? 0 : lotteryLockMs - uint32_t(elapsedMs);
  visitLockMs = elapsedMs >= visitLockMs ? 0 : visitLockMs - uint32_t(elapsedMs);
}

void PetState::saveLottery() {
#ifdef ARDUINO_ARCH_ESP32
  rtcLotteryMagic = LOTTERY_MAGIC;
  rtcLotteryLockMs = lotteryLockMs;
  rtcLotteryPhoto = lotteryPhoto;
  rtcVisitMagic = VISIT_MAGIC;
  rtcVisitLockMs = visitLockMs;
#endif
  // Keep failed writes pending for the next checkpoint.
  if (lotteryLockMs != savedLotteryLockMs &&
      preferences.putInt("lottoLockMs", int(lotteryLockMs)) == sizeof(int)) {
    savedLotteryLockMs = lotteryLockMs;
  }
  if (lotteryPhoto != savedLotteryPhoto &&
      preferences.putInt("lottoPhoto", lotteryPhoto) == sizeof(int)) {
    savedLotteryPhoto = lotteryPhoto;
  }
  if (visitLockMs != savedVisitLockMs &&
      preferences.putInt("visitLockMs", int(visitLockMs)) == sizeof(int)) {
    savedVisitLockMs = visitLockMs;
  }
}

uint32_t PetState::msUntilNextDay() const {
  // Until the pet's next day rollover (at most one full day, never 0).
  const uint64_t untilRollover = uint64_t(1440 - dayMinutes) * 60000 - remainderMs;
  return uint32_t(untilRollover == 0 ? 1 : untilRollover);
}

void PetState::lockLotteryUntilNextDay(int photo) {
  update();
  lotteryLockMs = msUntilNextDay();
  lotteryPhoto = photo;
  saveLottery();  // Immediately: unplugging right after a draw must not undo it.
}

bool PetState::visitFriend() {
  update();
  if (dead || sleeping || !visitAvailable()) return false;
  moodUnits = bounded(moodUnits + VISIT_MOOD_UNITS, 0, 6000);
  visitLockMs = msUntilNextDay();
  saveLottery();  // The lock at once, like a lottery draw: unplugging cannot undo it.
  saveState();
  return true;
}

void PetState::reset() {
  foodUnits = moodUnits = 4800;
  energyUnits = 6000;
  sleeping = dead = false;
  poopCount = starvationMinutes = age = dayMinutes = awakePoopMinutes = 0;
  remainderMs = 0;
  lastUpdateTime = millis();
  checkpoint(true);
}

void PetState::checkpoint(bool forceFlash) {
#ifdef ARDUINO_ARCH_ESP32
  SavedPet snapshot = {};
  snapshot.magic = PET_MAGIC;
  snapshot.food = foodUnits; snapshot.mood = moodUnits; snapshot.energy = energyUnits;
  snapshot.poops = poopCount; snapshot.starvation = starvationMinutes;
  snapshot.age = age; snapshot.day = dayMinutes; snapshot.poopMinutes = awakePoopMinutes;
  snapshot.remainder = remainderMs; snapshot.sleeping = sleeping; snapshot.dead = dead;
  rtcPet = snapshot;
  rtcLotteryMagic = LOTTERY_MAGIC;
  rtcLotteryLockMs = lotteryLockMs;
  rtcLotteryPhoto = lotteryPhoto;
  rtcVisitMagic = VISIT_MAGIC;
  rtcVisitLockMs = visitLockMs;
  // One atomic NVS blob, at most once per 15 minutes while active.
  // Sleep/reset explicitly flush progress; unchanged blobs do not wear Flash.
  if (forceFlash || !flashReady || uint32_t(millis() - lastFlashSave) >= 900000UL) {
    SavedPet previous = {};
    const bool exists = preferences.getBytesLength("snapshot") == sizeof(previous) &&
      preferences.getBytes("snapshot", &previous, sizeof(previous)) == sizeof(previous);
    if ((exists && memcmp(&snapshot, &previous, sizeof(snapshot)) == 0) ||
        preferences.putBytes("snapshot", &snapshot, sizeof(snapshot)) == sizeof(snapshot)) {
      flashReady = true; lastFlashSave = millis();
    }
    saveLottery();
  }
#else
  (void)forceFlash;
  saveState();
#endif
}

void PetState::prepareSleep() {
  update();
  checkpoint(true);
#ifdef ARDUINO_ARCH_ESP32
  sleepStartedUs = rtcNowUs();
#endif
}
