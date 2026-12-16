#include "PetState.h"
#include "esp_system.h"
#include <cassert>
#include <iostream>
uint32_t fakeMillis = 0;
int64_t fakeRtcUs = 1000000;
int resetReason = 0;
std::map<std::string, int> Preferences::data;
int Preferences::writes = 0;
void sleepFor(PetState& p, uint64_t durationMs) {
  p.prepareSleep();
  fakeRtcUs += durationMs * 1000;
  fakeMillis = 0;
  resetReason = ESP_RST_DEEPSLEEP;
}
int main() {
  PetState p; p.begin();
  assert(p.getHunger() == 80 && Preferences::writes == 1);
  for (int i=0;i<100;++i) { fakeMillis += 10; p.feed(); }
  assert(Preferences::writes == 1); // Many actions coalesced in RTC RAM.
  p.reset();
  fakeMillis += 30000; p.update();
  sleepFor(p, 59 * 60000ULL + 30000);
  PetState wake; wake.begin();
  assert(wake.getHunger() == 70 && wake.getHappiness() == 72 && wake.getEnergy() == 96);
  assert(!wake.isSleeping()); // Device sleep does not put the pet to bed.
  wake.update(); assert(wake.getHunger() == 70); // Catch-up applied once.
  wake.forceSleep();
  sleepFor(wake, 480 * 60000ULL);
  PetState rested; rested.begin();
  assert(rested.isSleeping() && rested.getEnergy() == 100 && rested.getHunger() == 54);
  rested.wakeUp();
  sleepFor(rested, 180 * 60000ULL);
  PetState dirty; dirty.begin();
  assert(dirty.getPoopCount() == 1);
  sleepFor(dirty, 3000 * 60000ULL);
  PetState dead; dead.begin(); assert(dead.isDead() && dead.getAge() >= 1);
  dead.reset(); dead.forceSleep(); dead.prepareSleep();
  // Simulated power loss ignores retained RAM and unknown powered-off duration.
  resetReason = 0; fakeRtcUs = 1000000; fakeMillis = 0;
  PetState cold; cold.begin();
  assert(cold.isSleeping() && !cold.isDead() && cold.getHunger() == 80 && cold.getAge() == 0);
  const int writes = Preferences::writes;
  cold.checkpoint(true); assert(Preferences::writes == writes);
  cold.wakeUp(); cold.feed();
  for (int i=0;i<14;++i) { fakeMillis += 60000; cold.update(); }
  assert(Preferences::writes == writes);
  fakeMillis += 60000; cold.update(); assert(Preferences::writes == writes + 1);
  // Invalid flags in a v3 snapshot must fall back to the legacy save.
  assert(Preferences::blob.size() == 44);
  Preferences::blob[41] = 0xff;
  Preferences::data["hunger"] = 33;
  PetState recovered; recovered.begin();
  assert(!recovered.isDead() && recovered.getHunger() == 33);

  Preferences::failWrites() = true;
  recovered.lockLotteryUntilNextDay(3);
  assert(recovered.visitFriend());
  assert(!Preferences::data.count("lottoPhoto"));
  Preferences::failWrites() = false;
  recovered.checkpoint(true);
  assert(Preferences::data.at("lottoPhoto") == 3);
  assert(Preferences::data.at("lottoLockMs") == int(recovered.lotteryMsLeft()));
  assert(Preferences::data.at("visitLockMs") == int(recovered.visitMsLeft()));
  std::cout << "RTC catch-up, NVS recovery and write coalescing passed\n";
}
