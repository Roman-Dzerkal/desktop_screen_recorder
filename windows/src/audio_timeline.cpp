#include "audio_timeline.h"

#include <algorithm>

#include "media_clock.h"

namespace desktop_screen_recorder {

AudioTimeline::AudioTimeline(AudioFormat format, int64_t start_hns, Writer write)
    : format_(format),
      start_hns_(start_hns),
      write_(std::move(write)),
      silence_(size_t{kMaxChunkFrames} * format.channels, 0.0f) {}

namespace {

// Rounded up, also for negative values.
int64_t CeilDiv(int64_t value, int64_t divisor) {
  return value >= 0 ? (value + divisor - 1) / divisor : -(-value / divisor);
}

}  // namespace

int64_t AudioTimeline::RecordedHns(int64_t time_hns) const {
  int64_t recorded = time_hns - start_hns_;
  for (const PausedSpan& span : paused_) {
    if (time_hns <= span.begin) break;
    recorded -= std::min(time_hns, span.end) - span.begin;
  }
  return recorded;
}

void AudioTimeline::Pause(int64_t time_hns) {
  if (!paused_.empty() && paused_.back().end == kOpen) return;
  paused_.push_back({time_hns, kOpen});
}

void AudioTimeline::Resume(int64_t time_hns) {
  if (paused_.empty() || paused_.back().end != kOpen) return;
  paused_.back().end = std::max(time_hns, paused_.back().begin);
}

int64_t AudioTimeline::FramesAt(int64_t time_hns) const {
  // Rounded down; negative before the start.
  const int64_t offset = RecordedHns(time_hns);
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

  // Leave out the frames captured while paused; each remaining part is
  // placed by its own time.
  const int64_t rate = format_.sample_rate;
  int64_t from = 0;  // First frame of the current part.
  for (const PausedSpan& span : paused_) {
    if (from >= packet.frames) break;
    // Frame i was captured at packet.time_hns + i * kHnsPerSecond / rate.
    const int64_t first = std::clamp<int64_t>(
        CeilDiv((span.begin - packet.time_hns) * rate, kHnsPerSecond), from, packet.frames);
    const int64_t last =
        span.end == kOpen
            ? packet.frames
            : std::clamp<int64_t>(CeilDiv((span.end - packet.time_hns) * rate, kHnsPerSecond),
                                  first, packet.frames);
    if (first > from) {
      PushPart(packet.time_hns + from * kHnsPerSecond / rate,
               packet.samples ? packet.samples + from * format_.channels : nullptr, first - from,
               packet.silent);
    }
    from = std::max(from, last);
  }
  if (from < packet.frames) {
    PushPart(packet.time_hns + from * kHnsPerSecond / rate,
             packet.samples ? packet.samples + from * format_.channels : nullptr,
             packet.frames - from, packet.silent);
  }
}

void AudioTimeline::PushPart(int64_t time_hns, const float* samples, int64_t frame_count,
                             bool silent) {
  const int64_t tolerance = kToleranceHns * format_.sample_rate / kHnsPerSecond;
  const int64_t expected = FramesAt(time_hns);
  int64_t skip = 0;
  if (expected > position_ + tolerance) {
    WriteSilence(expected - position_);
  } else if (expected < position_ - tolerance) {
    // Already covered, or before the start: keep only the new part.
    skip = position_ - expected;
  }
  if (skip >= frame_count) return;
  const int64_t frames = frame_count - skip;
  if (silent) {
    WriteSilence(frames);
  } else {
    Write(samples + skip * format_.channels, frames);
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
