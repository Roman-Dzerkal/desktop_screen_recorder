#include "src/arrival_clock.h"

#include <gtest/gtest.h>

namespace desktop_screen_recorder {
namespace test {

namespace {

constexpr int64_t kMs = 10'000;
constexpr int64_t kStart = 5'000 * kMs;  // When the stream began.

}  // namespace

TEST(ArrivalClockTest, TheMostPunctualPacketTellsTheTime) {
  ArrivalClock clock;
  EXPECT_EQ(clock.Update(10 * kMs, kStart + 10 * kMs + 40 * kMs), kStart + 40 * kMs);
  EXPECT_EQ(clock.Update(20 * kMs, kStart + 20 * kMs + 5 * kMs), kStart + 5 * kMs);
  // Later ones do not move it.
  EXPECT_EQ(clock.Update(30 * kMs, kStart + 30 * kMs + 90 * kMs), kStart + 5 * kMs);
  EXPECT_EQ(clock.Update(40 * kMs, kStart + 40 * kMs + 80 * kMs), kStart + 5 * kMs);
}

TEST(ArrivalClockTest, ABurstAfterAStallKeepsTheTime) {
  ArrivalClock clock;
  int64_t start = 0;
  for (int i = 1; i <= 50; ++i) start = clock.Update(i * 10 * kMs, kStart + i * 10 * kMs);
  // Nothing for 300 ms, then everything at once.
  for (int i = 51; i <= 80; ++i) {
    EXPECT_EQ(clock.Update(i * 10 * kMs, kStart + 800 * kMs), start);
  }
}

// Device clocks run a little slower or faster than the computer's.
TEST(ArrivalClockTest, FollowsTheClockOfTheDevice) {
  for (const int drift : {-1, 1}) {  // Per mille.
    ArrivalClock clock;
    for (int64_t i = 1; i <= 6'000; ++i) {
      const int64_t late = i % 7 == 0 ? 0 : 20 * kMs;
      const int64_t end = i * 10 * kMs;
      const int64_t real = end + end * drift / 1000;
      const int64_t start = clock.Update(end, kStart + real + late);
      if (i >= 7) {  // One was punctual.
        EXPECT_NEAR(start, kStart + real - end, 2 * kMs);
      }
    }
  }
}

TEST(ArrivalClockTest, AStreamThatStoodStillGoesOnLater) {
  ArrivalClock clock;
  for (int i = 1; i <= 100; ++i) clock.Update(i * 10 * kMs, kStart + i * 10 * kMs);
  // The device was suspended for 5 s and recorded nothing.
  int64_t start = 0;
  for (int i = 101; i <= 250; ++i) {
    start = clock.Update(i * 10 * kMs, kStart + 5'000 * kMs + i * 10 * kMs);
  }
  EXPECT_EQ(start, kStart + 5'000 * kMs);
}

}  // namespace test
}  // namespace desktop_screen_recorder
