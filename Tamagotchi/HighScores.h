#pragma once
#include <stdint.h>

// Best score per minigame in NVS namespace "games", key "hs_<id>" (uint16).
// Separate from the versioned pet blob. Read only when a round ends; written
// only when a new record is set.
namespace HighScores {
// Stored best score, 0 when none; -1 when NVS cannot be read.
int best(const char* gameId);
// Records score if it beats the stored best (scores <= 0 never do).
// previousBest receives the best before this round (-1 if unreadable: then
// nothing is written). Returns true only when the new record was stored.
bool submit(const char* gameId, int score, int& previousBest);
}
