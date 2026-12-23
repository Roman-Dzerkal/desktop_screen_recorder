#ifndef DESKTOP_SCREEN_RECORDER_ARRIVAL_CLOCK_H_
#define DESKTOP_SCREEN_RECORDER_ARRIVAL_CLOCK_H_

#include <cstdint>
#include <deque>

namespace desktop_screen_recorder {

// Tells when audio was captured from when it arrived.
//
// Packets arrive late by a delay that changes all the time, but never early.
// So the packet with the smallest delay of the last second shows how the time
// of the stream relates to the monotonic clock. Not thread-safe.
class ArrivalClock {
 public:
  static constexpr int64_t kWindowHns = 10'000'000;  // 1 s.

  // A packet arrived at |arrival_hns| (monotonic) that ends at |end_hns| of
  // its stream. Returns the monotonic time of the start of the stream; add
  // the stream time of a sample to get the time of the sample.
  int64_t Update(int64_t end_hns, int64_t arrival_hns);

 private:
  struct Arrival {
    int64_t time_hns;
    int64_t offset_hns;  // Arrival minus stream time.
  };
  std::deque<Arrival> window_;  // Offsets rise; the first is the smallest.
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_ARRIVAL_CLOCK_H_
