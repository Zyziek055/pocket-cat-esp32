#pragma once
#include <stdint.h>

// Random gallery order. One Fisher-Yates shuffle per lap (Count swaps, Count bytes, no
// allocation); every photo shown or skipped after that is a single array lookup. Each lap
// shows every photo exactly once, and a new lap never opens with the photo that ended the
// previous one. Pure code (no Arduino) so host tests can check it.
template <int Count>
class PhotoShuffle {
  static_assert(Count >= 0 && Count <= 256, "gallery order is stored in uint8_t");
  uint8_t order[Count > 0 ? Count : 1];

public:
  void shuffle(long (*randomBelow)(long), int avoidFirst = -1) {
    for (int i = 0; i < Count; ++i) order[i] = uint8_t(i);
    for (int i = Count - 1; i > 0; --i) {
      const int j = int(randomBelow(i + 1));
      const uint8_t t = order[i]; order[i] = order[j]; order[j] = t;
    }
    if (Count > 1 && order[0] == avoidFirst) {
      const int j = 1 + int(randomBelow(Count - 1));
      const uint8_t t = order[0]; order[0] = order[j]; order[j] = t;
    }
  }

  // Zeroed or corrupted RTC memory (cold boot, brown-out) is not a permutation.
  // Checked only when the gallery opens, never per photo.
  bool valid() const {
    uint8_t seen[Count > 0 ? (Count + 7) / 8 : 1] = {};
    for (int i = 0; i < Count; ++i) {
      if (order[i] >= Count || (seen[order[i] / 8] & (1u << (order[i] % 8)))) return false;
      seen[order[i] / 8] |= 1u << (order[i] % 8);
    }
    return true;
  }

  int at(int position) const { return order[position]; }
};
