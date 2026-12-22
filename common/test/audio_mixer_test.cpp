#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "src/audio_mixer.h"
#include "src/audio_recorder.h"
#include "test/fake_audio_source.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

// Mono for readability: one value per frame.
class AudioMixerTest : public ::testing::Test {
 protected:
  void Add(size_t input, std::vector<float> values, int64_t position) {
    mixer_.Add(input, values.data(), static_cast<uint32_t>(values.size()), position);
  }

  std::vector<float> out_;
  AudioMixer mixer_{1, 2, [this](const float* samples, uint32_t frames, int64_t position) {
                      EXPECT_EQ(position, static_cast<int64_t>(out_.size()));
                      out_.insert(out_.end(), samples, samples + frames);
                    }};
};

// Collects what an AudioRecorder writes. Thread-safe.
class CollectingSink final : public IAudioSink {
 public:
  void WriteAudio(const float* samples, uint32_t frames, int64_t timestamp_hns) override {
    std::lock_guard lock(mutex_);
    EXPECT_EQ(timestamp_hns, static_cast<int64_t>(values_.size() / 2) * 10'000'000 / 48000);
    values_.insert(values_.end(), samples, samples + frames * 2);
  }
  std::vector<float> values() {
    std::lock_guard lock(mutex_);
    return values_;
  }

 private:
  std::mutex mutex_;
  std::vector<float> values_;
};

std::vector<std::unique_ptr<IAudioSource>> Sources(float a, float b) {
  std::vector<std::unique_ptr<IAudioSource>> sources;
  sources.push_back(std::make_unique<FakeAudioSource>(a));
  sources.push_back(std::make_unique<FakeAudioSource>(b));
  return sources;
}

}  // namespace

TEST_F(AudioMixerTest, WritesFramesOnceEveryInputHasThem) {
  Add(0, {0.1f, 0.2f, 0.3f}, 0);
  EXPECT_TRUE(out_.empty());
  Add(1, {0.5f, 0.5f}, 0);
  ASSERT_EQ(out_.size(), 2u);
  EXPECT_FLOAT_EQ(out_[0], 0.6f);
  EXPECT_FLOAT_EQ(out_[1], 0.7f);
  Add(1, {0.5f, 0.5f}, 2);
  ASSERT_EQ(out_.size(), 3u);
  EXPECT_FLOAT_EQ(out_[2], 0.8f);
  EXPECT_EQ(mixer_.position(), 3);
}

TEST_F(AudioMixerTest, ClipsTheSum) {
  Add(0, {0.8f, -0.8f}, 0);
  Add(1, {0.8f, -0.8f}, 0);
  EXPECT_EQ(out_, (std::vector<float>{1.0f, -1.0f}));
}

TEST(AudioMixerSingleInputTest, PassesFramesThrough) {
  std::vector<float> out;
  AudioMixer mixer(2, 1, [&](const float* samples, uint32_t frames, int64_t) {
    out.insert(out.end(), samples, samples + frames * 2);
  });
  const std::vector<float> values = {0.9f, -0.9f, 0.5f, 0.5f};
  mixer.Add(0, values.data(), 2, 0);
  EXPECT_EQ(out, values);
}

TEST(AudioRecorderTest, MixesSourcesIntoOneGaplessTrack) {
  CollectingSink sink;
  AudioRecorder recorder(Sources(0.25f, 0.5f));
  recorder.Start(&sink, MonotonicNowHns(), nullptr);
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  recorder.Finish(5'000'000);  // 500 ms: padded with silence after ~300 ms.
  const std::vector<float> values = sink.values();
  ASSERT_GE(values.size(), size_t{24000} * 2);
  // Well inside the captured part, both sources are summed.
  EXPECT_FLOAT_EQ(values[4800 * 2], 0.75f);
  EXPECT_FLOAT_EQ(values[4800 * 2 + 1], 0.75f);
  // The padding is silent.
  EXPECT_EQ(values.back(), 0.0f);
}

TEST(AudioRecorderTest, FailedSourceStopsTheOthers) {
  std::vector<std::unique_ptr<IAudioSource>> sources;
  sources.push_back(std::make_unique<FakeAudioSource>(0.25f));
  sources.push_back(std::make_unique<FakeAudioSource>(
      0.5f, RecorderError{ErrorCode::kAudioDeviceNotFound, "unplugged", std::nullopt}));
  CollectingSink sink;
  AudioRecorder recorder(std::move(sources));
  try {
    recorder.Start(&sink, MonotonicNowHns(), nullptr);
    FAIL() << "Start() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kAudioDeviceNotFound);
  }
  const size_t written = sink.values().size();
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  EXPECT_EQ(sink.values().size(), written) << "The first source must be stopped.";
}

TEST(AudioRecorderTest, RejectsNoSources) {
  EXPECT_THROW(AudioRecorder(std::vector<std::unique_ptr<IAudioSource>>{}),
               RecorderErrorException);
}

}  // namespace test
}  // namespace desktop_screen_recorder
