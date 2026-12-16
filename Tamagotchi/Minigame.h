#pragma once
#include "DisplayManager.h"
#include "InputManager.h"
#include "SoundManager.h"
#include "CharacterManager.h"

// Everything a minigame may touch. The pet's stats are deliberately absent:
// the host applies the reward through PetState::play() after finish().
struct GameContext {
  DisplayManager& display;
  InputManager& input;
  SoundManager& sound;
  CharacterManager& cat;
};

// score <= 0 earns no Mood reward (the round still costs energy).
// bonus is the extra Mood on top of the base reward, clamped by the host to 0..5.
struct MinigameResult {
  const char* scoreLabel;  // Result line, e.g. "Caught" -> "Caught: 12".
  int score;
  int bonus;
  const char* replayTitle = nullptr;  // Present a replay menu when supplied.
};

// One round of a minigame. The host (Tamagotchi.ino) owns the state machine:
// game list, energy check, long-press exit, reward, result screen and deep sleep.
// Per frame it calls step() and, while the round goes on, draw(); it presents
// the frame itself. Games keep only small fixed state, draw incrementally
// (no full-screen redraws after start(), no new full-screen buffers) and never
// call present(), delay() or PetState.
class Minigame {
public:
  virtual const char* name() const = 0;  // Game list label, at most 14 characters.
  virtual const char* id() const = 0;    // Stable id (future NVS key "hs_<id>"), at most 12 characters.
  virtual InputMode inputMode() const { return InputMode::GameDirections; }
  // Prepare a new round and paint its first screen.
  virtual void start(GameContext& ctx, uint32_t now) = 0;
  // Advance the round to now. Returns true when the round is over; draw() is
  // then not called for that frame and the host calls finish().
  virtual bool step(GameContext& ctx, uint32_t now) = 0;
  virtual void draw(GameContext& ctx) = 0;
  virtual MinigameResult finish() = 0;
  // Long press left the round: no reward is given and the result is not shown.
  virtual void abort(GameContext&) {}

protected:
  ~Minigame() = default;  // Static instances only; never deleted through the base.
};

constexpr int MINIGAME_COUNT = 3;
// The game list has 6 rows: the games, then "Visit a friend" and Back.
static_assert(MINIGAME_COUNT >= 1 && MINIGAME_COUNT <= 4, "the game list has 6 rows including Visit a friend and Back");
extern Minigame* const MINIGAMES[MINIGAME_COUNT];
