#include "arrival_clock.h"

namespace desktop_screen_recorder {

int64_t ArrivalClock::Update(int64_t end_hns, int64_t arrival_hns) {
  const int64_t offset = arrival_hns - end_hns;
  // An earlier arrival with a larger delay will never be the smallest again.
  while (!window_.empty() && window_.back().offset_hns >= offset) window_.pop_back();
  window_.push_back({arrival_hns, offset});
  while (window_.front().time_hns < arrival_hns - kWindowHns) window_.pop_front();
  return window_.front().offset_hns;
}

}  // namespace desktop_screen_recorder
