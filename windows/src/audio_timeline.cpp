#include "audio_timeline.h"

#include <algorithm>

#include "media_clock.h"

namespace desktop_screen_recorder {

AudioTimeline::AudioTimeline(AudioFormat format, int64_t start_hns, Writer write)
    : format_(format),
      start_hns_(start_hns),
      write_(std::move(write)),
      silence_(size_t{kMaxChunkFrames} * format.channels, 0.0f) {}

int64_t AudioTimeline::FramesAt(int64_t time_hns) const {
  // Rounded down; negative before the start.
  const int64_t offset = time_hns - start_hns_;
  const int64_t scaled = offset * format_.sample_rate;
  return scaled >= 0 ? scaled / kHnsPerSecond : -((-scaled + kHnsPerSecond - 1) / kHnsPerSecond);
}

void AudioTimeline::Push(const AudioPacket& packet) {
  if (finished_) return;
  if (packet.frames == 0) {
    const int64_t target = FramesAt(packet.time_hns - kHeartbeatLagHns);
    if (target > position_) WriteSilence(target - position_);
    return;
  }

  const int64_t tolerance = kToleranceHns * format_.sample_rate / kHnsPerSecond;
  const int64_t expected = FramesAt(packet.time_hns);
  int64_t skip = 0;
  if (expected > position_ + tolerance) {
    WriteSilence(expected - position_);
  } else if (expected < position_ - tolerance) {
    // Already covered, or before the start: keep only the new part.
    skip = position_ - expected;
  }
  if (skip >= packet.frames) return;
  const int64_t frames = packet.frames - skip;
  if (packet.silent) {
    WriteSilence(frames);
  } else {
    Write(packet.samples + skip * format_.channels, frames);
  }
}

void AudioTimeline::Finish(int64_t duration_hns) {
  if (finished_) return;
  const int64_t target = duration_hns * format_.sample_rate / kHnsPerSecond;
  if (target > position_) WriteSilence(target - position_);
  finished_ = true;
}

void AudioTimeline::WriteSilence(int64_t frames) {
  while (frames > 0) {
    const auto chunk = static_cast<uint32_t>(std::min<int64_t>(frames, kMaxChunkFrames));
    write_(silence_.data(), chunk, position_);
    position_ += chunk;
    frames -= chunk;
  }
}

void AudioTimeline::Write(const float* samples, int64_t frames) {
  while (frames > 0) {
    const auto chunk = static_cast<uint32_t>(std::min<int64_t>(frames, kMaxChunkFrames));
    write_(samples, chunk, position_);
    position_ += chunk;
    samples += size_t{chunk} * format_.channels;
    frames -= chunk;
  }
}

}  // namespace desktop_screen_recorder
