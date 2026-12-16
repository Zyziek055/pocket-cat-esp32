#ifndef PET_STATE_H
#define PET_STATE_H

#include <Arduino.h>
#include <Preferences.h>

class PetState {
private:
  Preferences preferences;
  bool sleeping = false;
  bool dead = false;
  // Fixed point: 60 units per displayed point, preserving fractional hourly rates.
  int foodUnits = 4800;
  int moodUnits = 4800;
  int energyUnits = 6000;
  int poopCount = 0;
  int starvationMinutes = 0;
  int age = 0;
  int dayMinutes = 0;
  int awakePoopMinutes = 0;
  uint32_t lastUpdateTime = 0;
  uint32_t remainderMs = 0;
  void advanceMinute();
  void advanceElapsed(uint64_t elapsedMs);
  uint32_t lastFlashSave = 0;
  bool flashReady = false;
  // Lottery lock: counts down on its own clock (also while the pet is dead or
  // after a restart) and is stored outside the pet snapshot.
  uint32_t lotteryLockMs = 0;
  int lotteryPhoto = -1;
  uint32_t savedLotteryLockMs = 0;
  int savedLotteryPhoto = -1;
  // "Visit a friend": the same once-per-day lock, on the same clock and with
  // the same persistence, under its own key.
  uint32_t visitLockMs = 0;
  uint32_t savedVisitLockMs = 0;
  void tickLottery(uint64_t elapsedMs);  // Ticks both daily locks.
  void saveLottery();                    // Saves both daily locks.
  uint32_t msUntilNextDay() const;

public:
  static constexpr int WARNING_THRESHOLD = 35;
  static constexpr int CRITICAL_THRESHOLD = 20;
  PetState() = default;
  void begin();
  void update();
  void feed();
  bool play(int bonus = 0, bool earnedReward = true);
  void wakeUp();
  void forceSleep();
  void clean();
  void saveState();
  void checkpoint(bool forceFlash = false);
  void prepareSleep();
  void reset();
  int getHunger() const { return foodUnits / 60; }
  int getHappiness() const { return moodUnits / 60; }
  int getEnergy() const { return energyUnits / 60; }
  int getPoopCount() const { return poopCount; }
  bool isSleeping() const { return sleeping; }
  bool isDead() const { return dead; }
  int getAge() const { return age; }
  static constexpr uint32_t LOTTERY_DAY_MS = 1440UL * 60000UL;
  bool lotteryAvailable() const { return lotteryLockMs == 0; }
  uint32_t lotteryMsLeft() const { return lotteryLockMs; }
  int lastLotteryPhoto() const { return lotteryPhoto; }
  // One draw per pet day: locks until the pet's next day rollover and saves now.
  void lockLotteryUntilNextDay(int photo);
  static constexpr int VISIT_MOOD_UNITS = 1800;  // +30 Mood.
  bool visitAvailable() const { return visitLockMs == 0; }
  uint32_t visitMsLeft() const { return visitLockMs; }
  // A finished visit: +30 Mood (no energy cost), then locked until the pet's
  // next day rollover, saved at once. False (nothing changes) while dead,
  // asleep or already visited today.
  bool visitFriend();
};
#endif
