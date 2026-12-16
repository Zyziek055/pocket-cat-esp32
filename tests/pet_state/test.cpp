#include "PetState.h"
#include <cassert>
#include <iostream>
#include <map>
#include <string>
uint32_t fakeMillis = 0;
std::map<std::string, int> Preferences::data;
int Preferences::writes = 0;
void minutes(PetState& p, unsigned n) { fakeMillis += n * 60000u; p.update(); }
void fresh(PetState& p) { Preferences::data.clear(); fakeMillis = 0; p.begin(); }
int main() {
  PetState p; fresh(p);
  minutes(p, 150);
  assert(p.getHunger() == 55 && p.getHappiness() == 60 && p.getEnergy() == 90);
  p.feed(); p.play();
  assert(p.getHunger() == 85 && p.getHappiness() == 90 && p.getEnergy() == 87);
  minutes(p, 30); assert(p.getPoopCount() == 1);
  p.clean(); assert(p.getPoopCount() == 0);
  int energy = p.getEnergy(); p.forceSleep(); assert(p.getEnergy() == energy);
  minutes(p, 480); assert(p.isSleeping() && p.getEnergy() == 100);
  p.wakeUp(); assert(!p.isSleeping());

  // Six and seven visits distributed over sixteen waking hours for two weeks.
  for (int visits : {6, 7}) {
    fresh(p);
    for (int day = 0; day < 14; ++day) {
      p.wakeUp();
      for (int visit = 0; visit < visits; ++visit) {
        p.feed(); assert(p.play()); p.clean();
        minutes(p, (visit + 1) * 960 / visits - visit * 960 / visits);
        assert(!p.isDead() && p.getHunger() > 15 && p.getHappiness() > 15);
      }
      p.forceSleep(); minutes(p, 480);
      assert(!p.isDead());
    }
    assert(p.getAge() == 14);
  }
  // An isolated missed visit is recoverable.
  fresh(p); minutes(p, 300); assert(!p.isDead() && p.getHunger() == 30);
  p.feed(); p.play(); assert(p.getHunger() == 60);

  // No screen-related update for hours still catches up, with a single save.
  fresh(p); Preferences::writes = 0; minutes(p, 360);
  assert(p.getHunger() == 20 && p.getPoopCount() == 2);
  assert(Preferences::writes == 12);
  // Sleeping never bypasses starvation; energy is irrelevant.
  fresh(p); minutes(p, 480); assert(p.getHunger() == 0 && !p.isDead());
  p.forceSleep(); minutes(p, 1439); assert(!p.isDead());
  minutes(p, 1); assert(p.isDead());
  const int food = p.getHunger(); p.feed(); p.play(); p.clean(); p.wakeUp();
  assert(p.isDead() && p.getHunger() == food);
  p.reset(); assert(!p.isDead() && !p.isSleeping() && p.getAge() == 0);
  minutes(p, 480); p.feed(); minutes(p, 1500); assert(!p.isDead());

  // Fractional minutes and rates survive a simulated restart; sleep persists.
  fresh(p); fakeMillis += 30000; p.forceSleep();
  fakeMillis += 30000; // Time after last saved action is intentionally not recovered.
  PetState reload; reload.begin(); assert(reload.isSleeping());
  minutes(reload, 29); fakeMillis += 30000; reload.update();
  assert(reload.getHunger() == 79 && reload.getEnergy() == 100);
  assert(Preferences::data["remainderMs"] == 0);

  // Unsigned millis rollover and reset rebase the clock correctly.
  fresh(p); fakeMillis = UINT32_MAX - 30000u; p.reset();
  fakeMillis += 60000u; p.update(); assert(Preferences::data["dayMinutes"] == 1);
  fakeMillis += 100000u; p.reset(); p.update(); assert(Preferences::data["dayMinutes"] == 0);

  Preferences::data = {{"hunger", 50}, {"happiness", 45}, {"energy", 60}, {"age", 49}, {"uptime", 10}, {"starving", 1000}};
  p.begin(); assert(p.getHunger() == 50 && p.getAge() == 2 && !p.isDead());
  assert(Preferences::data["dayMinutes"] == 70 && Preferences::data["starveMinutes"] == 0);
  // Reward caps and energy cost are independent of score.
  p.play(99); assert(p.getHappiness() == 80 && p.getEnergy() == 57);
  const int mood = p.getHappiness();
  assert(p.play(0, false) && p.getHappiness() == mood && p.getEnergy() == 54);
  Preferences::data["energyUnits"] = 179;
  Preferences::data["sleeping"] = 1;
  p.begin(); assert(!p.play() && p.isSleeping() && p.getEnergy() == 2);
  // Three poops apply the same capped +2/hour dirt penalty as two.
  for (int poops : {2, 3}) {
    fresh(p);
    Preferences::data["poops"] = poops;
    p.begin();
    minutes(p, 60);
    assert(p.getHappiness() == 70);
    assert(Preferences::data["moodUnits"] == 4200);
  }
  // Sleeping rates are exact and awake-only poop progress is paused.
  fresh(p); minutes(p, 179); p.forceSleep();
  const int sleepFood = Preferences::data["foodUnits"];
  const int sleepMood = Preferences::data["moodUnits"];
  minutes(p, 180);
  assert(Preferences::data["foodUnits"] == sleepFood - 6 * 60);
  assert(Preferences::data["moodUnits"] == sleepMood - 3 * 60);
  assert(p.getPoopCount() == 0 && Preferences::data["poopMinutes"] == 179);
  p.wakeUp(); minutes(p, 1); assert(p.getPoopCount() == 1);

  // Update frequency must not affect persisted state at identical action times.
  auto schedule = [&](bool perMinute) {
    PetState scheduled; fresh(scheduled);
    auto wait = [&](unsigned duration) {
      if (perMinute) {
        while (duration >= 60000) {
          fakeMillis += 60000; scheduled.update(); duration -= 60000;
        }
      }
      fakeMillis += duration; scheduled.update();
    };
    wait(197 * 60000u + 17000); scheduled.feed(); scheduled.play(2);
    wait(101 * 60000u + 23000); scheduled.forceSleep();
    wait(487 * 60000u + 11000); scheduled.wakeUp(); scheduled.clean();
    wait(701 * 60000u + 19000); scheduled.feed();
    wait(211 * 60000u + 7000); scheduled.forceSleep();
    wait(320 * 60000u + 5000); scheduled.saveState();
    assert(scheduled.getAge() == 1);
    assert(Preferences::data["starveMinutes"] > 0);
    return Preferences::data;
  };
  const auto bulkState = schedule(false);
  const auto frequentState = schedule(true);
  assert(bulkState == frequentState);
  std::cout << "PetState simulation tests passed\n";
}
