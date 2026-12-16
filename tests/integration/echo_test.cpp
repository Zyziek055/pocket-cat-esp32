// Host tests for the Cat echo minigame (Tamagotchi/EchoGame.{h,cpp}), driven
// through its Minigame interface with the integration fakes.
#include "EchoGame.h"
#include <cassert>
#include <iostream>
#include <vector>

uint32_t fakeMillis = 0;

struct Rig {
  DisplayManager display;
  InputManager input;
  SoundManager sound;
  CharacterManager cat;
  GameContext ctx{display, input, sound, cat};
  EchoGame game;
  uint32_t now = 1000;
  bool over = false;

  explicit Rig(long seedOffset) {
    fakeRandomOffset = seedOffset;  // start() seeds from random(1, 0x7fffffff).
    game.start(ctx, now);
    fakeRandomOffset = 0;
    game.draw(ctx);
  }
  // One host frame: step, then draw unless the round ended (as Tamagotchi.ino does).
  bool frame(uint32_t dt = 10) {
    assert(!over);
    now += dt;
    over = game.step(ctx, now);
    input = {};
    if (!over) game.draw(ctx);
    return over;
  }
  bool press(int pad, uint32_t dt = 10) {
    assert(pad >= 0 && pad < EchoGame::PADS);
    if (pad == 0) input.up = true;
    if (pad == 1) input.down = true;
    if (pad == 2) input.ok = true;
    return frame(dt);
  }
  int litPad() const {
    int lit = -1;
    for (int i = 0; i < EchoGame::PADS; ++i) {
      assert(game.pads[i] == ECHO_IDLE || game.pads[i] == ECHO_LIT);
      if (game.pads[i] == ECHO_LIT) { assert(lit < 0); lit = i; }  // One pad at a time.
    }
    return lit;
  }
  // Plays frames through a SHOW phase and returns the flashed pads in order.
  std::vector<int> watch() {
    assert(game.phase == EchoGame::PHASE_SHOW);
    std::vector<int> shown;
    int previous = litPad();
    const size_t tones = sound.tones.size();
    for (int guard = 0; game.phase == EchoGame::PHASE_SHOW; ++guard) {
      assert(guard < 10000);
      assert(!frame());
      const int lit = litPad();
      if (lit >= 0 && lit != previous) shown.push_back(lit);
      previous = lit;
    }
    assert(game.phase == EchoGame::PHASE_INPUT && litPad() < 0);
    assert(int(shown.size()) == game.length);
    // Every flash plays its pad's tone.
    assert(sound.tones.size() == tones + shown.size());
    for (size_t i = 0; i < shown.size(); ++i) assert(sound.tones[tones + i] == EchoGame::TONES[shown[i]]);
    return shown;
  }
  // Repeats a sequence correctly, then waits out the pause into the next SHOW.
  void repeat(const std::vector<int>& sequence) {
    assert(game.phase == EchoGame::PHASE_INPUT);
    for (size_t i = 0; i < sequence.size(); ++i) {
      assert(!press(sequence[i], 100));
      if (i + 1 < sequence.size()) assert(game.phase == EchoGame::PHASE_INPUT);
    }
    assert(game.phase == EchoGame::PHASE_PAUSE && game.score == int(sequence.size()));
    const int length = game.length;
    const uint32_t pressedAt = now;
    while (uint32_t(now - pressedAt) + 10 < EchoGame::PAUSE_MS) {
      assert(!frame());
      assert(game.phase == EchoGame::PHASE_PAUSE && game.length == length);
    }
    assert(!frame());
    assert(game.phase == EchoGame::PHASE_SHOW && game.length == length + 1);
  }
};

int expectedBonus(int score) { return std::min(5, (score * 5 + 7) / 8); }

int main() {
  // Start: watch phase, length 1, nothing lit during the start delay.
  {
    Rig r(41);
    assert(r.game.phase == EchoGame::PHASE_SHOW && r.game.length == 1 && r.game.score == 0);
    assert(r.game.sequenceSeed == 42 && r.cat.action == MINIGAME);
    assert(r.display.echoCue == "Watch" && r.display.topLabel == "Steps" && r.display.topValueLabel == "Level");
    assert(r.display.topScore == 0 && r.display.topValue == 1);
    for (int i = 0; i < EchoGame::PADS; ++i) assert(r.display.echoPads[i] == ECHO_IDLE);
    while (r.now + 10 < 1000 + EchoGame::START_DELAY_MS) { assert(!r.frame()); assert(r.litPad() < 0); }
  }

  // Deterministic for a seed; pads 0..2; each level replays the previous one plus one step;
  // INPUT accepts exactly what SHOW played.
  std::vector<std::vector<int>> bySeed;
  for (long seed : {0L, 6L, 99L, 12344L, 0x7ffffffdL}) {
    std::vector<int> previous;
    std::vector<int> last;
    for (int pass = 0; pass < 2; ++pass) {
      Rig r(seed);
      previous.clear();
      for (int level = 1; level <= 7; ++level) {
        const std::vector<int> shown = r.watch();
        assert(r.display.echoCue == "Your turn" && r.display.topValue == level);
        for (int pad : shown) assert(pad >= 0 && pad < EchoGame::PADS);
        assert(std::equal(previous.begin(), previous.end(), shown.begin()));  // Prefix kept.
        r.repeat(shown);
        assert(r.display.topScore == level);
        previous = shown;
      }
      if (pass == 0) last = previous;
      else assert(previous == last);  // Same seed, same sequence.
    }
    bySeed.push_back(last);
  }
  bool differs = false;
  for (const auto& sequence : bySeed) differs |= sequence != bySeed[0];
  assert(differs);  // The seed actually matters.
  // Over many seeds every pad shows up as the first step.
  {
    bool firstPad[EchoGame::PADS] = {};
    for (long k = 0; k < 30; ++k) {
      Rig r(k * 71234567L % 0x7ffffffeL);  // Spread like the device's random(1, 0x7fffffff).
      firstPad[r.watch()[0]] = true;
    }
    for (bool seen : firstPad) assert(seen);
  }

  // A wrong pad ends the round at once, with a sad tone; the score is the last
  // completed length.
  {
    Rig r(6);
    std::vector<int> shown;
    for (int level = 1; level <= 3; ++level) { shown = r.watch(); r.repeat(shown); }
    shown = r.watch();
    assert(!r.press(shown[0]));
    const int sad = r.sound.sadTones;
    assert(r.press((shown[1] + 1) % EchoGame::PADS));
    assert(r.game.phase == EchoGame::PHASE_OVER && r.sound.sadTones == sad + 1);
    const MinigameResult result = r.game.finish();
    assert(std::string(result.scoreLabel) == "Steps" && result.score == 3);
    assert(result.bonus == expectedBonus(3) && std::string(result.replayTitle) == "You lost!");
  }
  // Wrong on the very first step: score 0, no bonus.
  {
    Rig r(99);
    const std::vector<int> shown = r.watch();
    assert(r.press((shown[0] + 2) % EchoGame::PADS));
    const MinigameResult result = r.game.finish();
    assert(result.score == 0 && result.bonus == 0 && std::string(result.replayTitle) == "You lost!");
  }

  // 5 s without a press in the player's turn ends the round; each press restarts the clock.
  {
    Rig r(12344);
    std::vector<int> shown = r.watch();
    r.repeat(shown);
    shown = r.watch();
    uint32_t turnStarted = r.game.lastPressAt;
    assert(turnStarted == r.now);
    while (r.now + 10 < turnStarted + EchoGame::INPUT_TIMEOUT_MS) assert(!r.frame());
    assert(!r.press(shown[0], 9));  // At 4999 ms: still in time.
    assert(r.game.phase == EchoGame::PHASE_INPUT && r.game.lastPressAt == r.now);
    turnStarted = r.now;
    while (r.now + 10 < turnStarted + EchoGame::INPUT_TIMEOUT_MS) assert(!r.frame());
    const int sad = r.sound.sadTones;
    assert(r.frame(turnStarted + EchoGame::INPUT_TIMEOUT_MS - r.now));
    assert(r.game.phase == EchoGame::PHASE_OVER && r.sound.sadTones == sad + 1);
    assert(r.game.finish().score == 1);
  }

  // Presses while watching (and during the pause) are ignored: no failure, no
  // tone, and the sequence is unchanged.
  {
    Rig reference(77), r(77);
    const std::vector<int> first = reference.watch();
    std::vector<int> shownWhilePressing;
    int previous = -1;
    for (int guard = 0; r.game.phase == EchoGame::PHASE_SHOW; ++guard) {
      assert(guard < 10000);
      assert(!r.press(guard % EchoGame::PADS));
      const int lit = r.litPad();
      if (lit >= 0 && lit != previous) shownWhilePressing.push_back(lit);
      previous = lit;
    }
    // Same flashes and tones as without presses; no failure.
    assert(shownWhilePressing == first && r.sound.tones.size() == first.size() && r.sound.sadTones == 0);
    assert(r.game.phase == EchoGame::PHASE_INPUT && r.game.inputIndex == 0);
    // Watching with presses took the same frames: the shown sequence must still be accepted.
    for (size_t i = 0; i < first.size(); ++i) assert(!r.press(first[i], 100));
    assert(r.game.phase == EchoGame::PHASE_PAUSE && r.game.score == 1);
    const int index = r.game.inputIndex;
    for (int pad = 0; pad < EchoGame::PADS; ++pad) assert(!r.press(pad));
    assert(r.game.phase == EchoGame::PHASE_PAUSE && r.game.inputIndex == index && r.sound.sadTones == 0);
    while (r.game.phase == EchoGame::PHASE_PAUSE) assert(!r.frame());
    reference.repeat(first);
    assert(r.watch() == reference.watch());
  }

  // Pressed pads light as feedback; the same pad pressed again while lit goes dark first.
  {
    Rig r(5);
    r.repeat(r.watch());
    const std::vector<int> shown = r.watch();
    assert(!r.press(shown[0]));
    assert(r.litPad() == shown[0] && r.display.echoPads[shown[0]] == ECHO_LIT);
    while (r.litPad() >= 0) assert(!r.frame());  // Feedback ends after FEEDBACK_MS.
    assert(r.game.phase == EchoGame::PHASE_INPUT);
  }

  // finish(): bonus = min(5, (score*5+7)/8); "You win!" only at MAX_STEPS.
  {
    EchoGame game;
    const int scores[] = {0, 1, 2, 3, 4, 5, 7, 8, 9, 100, 65534};
    const int bonuses[] = {0, 1, 2, 2, 3, 4, 5, 5, 5, 5, 5};
    for (size_t i = 0; i < sizeof(scores) / sizeof(scores[0]); ++i) {
      game.score = scores[i];
      const MinigameResult result = game.finish();
      assert(result.score == scores[i] && result.bonus == bonuses[i] && result.bonus == expectedBonus(scores[i]));
      assert(std::string(result.scoreLabel) == "Steps" && std::string(result.replayTitle) == "You lost!");
    }
    game.score = EchoGame::MAX_STEPS;
    assert(game.finish().bonus == 5 && std::string(game.finish().replayTitle) == "You win!");
    assert(std::string(game.name()) == "Cat echo" && std::string(game.id()) == "echo");
    assert(game.inputMode() == InputMode::Menu);
  }
  std::cout << "Cat echo: sequence, input, timeout and result checks passed\n";
}
