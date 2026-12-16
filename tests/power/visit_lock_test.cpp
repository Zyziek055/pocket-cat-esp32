// PetState "Visit a friend" lock: once per pet day, exactly like the lottery
// lock (same clock, RTC across deep sleep, NVS across power loss, where the
// wait can only get longer), +30 Mood clamped, refused while asleep or dead.
#include "PetState.h"
#include "esp_system.h"
#include <cassert>
#include <iostream>
uint32_t fakeMillis = 0;
int64_t fakeRtcUs = 1000000;
int resetReason = 0;
std::map<std::string, int> Preferences::data;
int Preferences::writes = 0;

// Power-on boot with this NVS content (no retained RTC state is read).
void powerOn(PetState& p, std::map<std::string, int> data) {
  Preferences::data = data;
  Preferences::blob.clear();
  resetReason = 0; fakeMillis = 0;
  p.begin();
}

void deepSleep(PetState& p, uint64_t durationMs) {
  p.prepareSleep();
  fakeRtcUs += durationMs * 1000;
  fakeMillis = 0;
  resetReason = ESP_RST_DEEPSLEEP;
}

void advance(PetState& p, uint32_t ms) { fakeMillis += ms; p.update(); }

int main() {
  const std::map<std::string, int> oldSave = {
    {"version", 2}, {"foodUnits", 4800}, {"moodUnits", 2400}, {"energyUnits", 6000}, {"lottoLockMs", 0}};

  // A save from before the visit lock (no "visitLockMs") loads, available.
  PetState p; powerOn(p, oldSave);
  assert(p.visitAvailable() && p.visitMsLeft() == 0 && p.getHappiness() == 40);
  advance(p, 5 * 60000 + 1234);  // Mid-day: the lock runs to the rollover, not 24 h.

  // Visit and draw at the same moment: the two locks are identical.
  const int mood = p.getHappiness();  // 2360 units after 5 awake minutes.
  assert(p.visitFriend());
  p.lockLotteryUntilNextDay(-1);
  assert(p.getHappiness() == mood + 30 && !p.visitAvailable());
  assert(p.visitMsLeft() == p.lotteryMsLeft() && p.visitMsLeft() == PetState::LOTTERY_DAY_MS - 5 * 60000 - 1234);
  assert(Preferences::data.at("visitLockMs") == int(p.visitMsLeft()));  // In NVS at once.
  assert(!p.visitFriend() && p.getHappiness() == mood + 30);  // Once per day.

  // Ticks on the lottery clock, through deep sleep (RTC memory).
  advance(p, 3600000);
  assert(p.visitMsLeft() == p.lotteryMsLeft());
  const uint32_t beforeSleep = p.visitMsLeft();
  deepSleep(p, 2 * 3600000ULL);
  { PetState w; w.begin();
    assert(!w.visitAvailable() && w.visitMsLeft() == beforeSleep - 2 * 3600000 && w.visitMsLeft() == w.lotteryMsLeft());
    // Sleeping across the rollover unlocks both.
    deepSleep(w, w.visitMsLeft());
    PetState next; next.begin();
    assert(next.visitAvailable() && next.lotteryAvailable());
  }

  // Available again exactly at the pet's day rollover while awake.
  powerOn(p, oldSave);
  assert(p.visitFriend());
  p.lockLotteryUntilNextDay(-1);
  const int age = p.getAge();
  advance(p, p.visitMsLeft() - 1);
  assert(!p.visitAvailable() && p.getAge() == age);
  advance(p, 1);
  assert(p.visitAvailable() && p.lotteryAvailable() && p.getAge() == age + 1);
  assert(p.visitFriend());  // A new day: one more visit.

  // Power loss: the last NVS value returns (the outage is not counted), the
  // same as the lottery: the wait can only get longer, never be skipped.
  powerOn(p, oldSave);
  assert(p.visitFriend());
  p.lockLotteryUntilNextDay(-1);
  for (int i = 0; i < 20; ++i) advance(p, 60000);   // NVS is refreshed at most every 15 min.
  const uint32_t atLoss = p.visitMsLeft();
  resetReason = 0; fakeMillis = 0; fakeRtcUs += 6 * 3600000LL;
  { PetState cold; cold.begin();
    assert(!cold.visitAvailable() && cold.visitMsLeft() >= atLoss && cold.visitMsLeft() == cold.lotteryMsLeft());
    assert(cold.visitMsLeft() == uint32_t(Preferences::data.at("visitLockMs")));
  }
  // Out-of-range NVS values are clamped to one day.
  { auto data = oldSave; data["visitLockMs"] = -5; PetState q; powerOn(q, data); assert(q.visitAvailable()); }
  { auto data = oldSave; data["visitLockMs"] = 0x7FFFFFFF; PetState q; powerOn(q, data);
    assert(q.visitMsLeft() == PetState::LOTTERY_DAY_MS); }

  // +1800 units, clamped at 6000.
  { auto data = oldSave; data["moodUnits"] = 5400; PetState q; powerOn(q, data);
    assert(q.visitFriend() && q.getHappiness() == 100); }
  { auto data = oldSave; data["moodUnits"] = 6000; PetState q; powerOn(q, data);
    assert(q.visitFriend() && q.getHappiness() == 100 && !q.visitAvailable()); }
  // No energy cost.
  { PetState q; powerOn(q, oldSave); const int energy = q.getEnergy();
    assert(q.visitFriend() && q.getEnergy() == energy); }

  // Asleep or dead: refused, nothing changes, nothing is locked.
  { PetState q; powerOn(q, oldSave); q.forceSleep();
    assert(!q.visitFriend() && q.visitAvailable() && q.getHappiness() == 40 && q.isSleeping()); }
  { auto data = oldSave; data["dead"] = 1; PetState q; powerOn(q, data);
    assert(q.isDead() && !q.visitFriend() && q.visitAvailable() && q.getHappiness() == 40); }

  // The visit lock is separate from the lottery lock.
  { PetState q; powerOn(q, oldSave); q.lockLotteryUntilNextDay(-1);
    assert(!q.lotteryAvailable() && q.visitAvailable() && q.visitFriend()); }
  { PetState q; powerOn(q, oldSave); assert(q.visitFriend()); assert(q.lotteryAvailable()); }
  std::cout << "Visit lock: daily rollover, deep sleep, power loss, old saves, clamp and refusals passed\n";
}
