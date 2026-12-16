#pragma once
#include <cstdint>
#include <bits/types/struct_timeval.h>
extern int64_t fakeRtcUs;
inline int gettimeofday(timeval* t, void*) {
  t->tv_sec = fakeRtcUs / 1000000; t->tv_usec = fakeRtcUs % 1000000; return 0;
}
