#include "HighScores.h"
#include <Preferences.h>
#include <stdio.h>

namespace {
constexpr const char* NAMESPACE = "games";

void key(char (&out)[16], const char* gameId) { snprintf(out, sizeof(out), "hs_%s", gameId); }
}

namespace HighScores {
int best(const char* gameId) {
  char name[16];
  key(name, gameId);
  Preferences preferences;
  // Read-write open: a read-only open of a namespace that was never written fails.
  if (!preferences.begin(NAMESPACE, false)) return -1;
  const int value = preferences.getUShort(name, 0);
  preferences.end();
  return value;
}

bool submit(const char* gameId, int score, int& previousBest) {
  previousBest = best(gameId);
  if (previousBest < 0 || score <= previousBest) return false;  // Never overwrite an unread record.
  char name[16];
  key(name, gameId);
  Preferences preferences;
  if (!preferences.begin(NAMESPACE, false)) return false;
  const bool stored = preferences.putUShort(name, uint16_t(score > 0xFFFF ? 0xFFFF : score)) == sizeof(uint16_t);
  preferences.end();
  return stored;
}
}
