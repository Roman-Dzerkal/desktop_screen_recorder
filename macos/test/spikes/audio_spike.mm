// Experiment: system audio through ScreenCaptureKit and the microphone
// through AVCaptureSession.
// - Does a window filter deliver only the audio of the window's app, and a
//   display filter everything (this process included)?
// - Are audio times on the host clock, like the video frames?
// - What does an audio-only stream (2x2 video at 1 fps) cost?
// - Microphone: permission, format, and the clock of its times.
//
//   audio_spike
//
// Plays a quiet 440 Hz tone from this process after 1 s and a quiet 1 kHz
// tone from another process (afplay) after 3.5 s, 1.5 s each, on the default
// output device.
#import <AVFoundation/AVFoundation.h>
#import <AppKit/AppKit.h>

#include <os/lock.h>
#include <spawn.h>
#include <sys/wait.h>

#include <cmath>
#include <map>
#include <string>
#include <vector>

#include "spike_utils.h"

extern char** environ;

// Collects the loudness of 0.5 s buckets and the age of the packets.
@interface AudioMeter : NSObject <SCStreamOutput, AVCaptureAudioDataOutputSampleBufferDelegate>
- (instancetype)initWithName:(const char*)name start:(double)start;
- (void)addSampleBuffer:(CMSampleBufferRef)sample;
- (void)printReport;
@end

@implementation AudioMeter {
  std::string _name;
  double _start;
  os_unfair_lock _lock;
  std::map<int, std::pair<double, long>> _buckets;  // Sum of squares, samples.
  std::vector<double> _ageMs;
  std::string _format;
  long _frames;
}

- (instancetype)initWithName:(const char*)name start:(double)start {
  if ((self = [super init])) {
    _name = name;
    _start = start;
    _lock = OS_UNFAIR_LOCK_INIT;
  }
  return self;
}

- (void)stream:(SCStream*)stream
    didOutputSampleBuffer:(CMSampleBufferRef)sample
                   ofType:(SCStreamOutputType)type {
  if (type == SCStreamOutputTypeAudio) [self addSampleBuffer:sample];
}

- (void)captureOutput:(AVCaptureOutput*)output
    didOutputSampleBuffer:(CMSampleBufferRef)sample
           fromConnection:(AVCaptureConnection*)connection {
  [self addSampleBuffer:sample];
}

- (void)addSampleBuffer:(CMSampleBufferRef)sample {
  const double now = spike::HostNow();
  const double time = CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(sample));
  const AudioStreamBasicDescription* asbd =
      CMAudioFormatDescriptionGetStreamBasicDescription(CMSampleBufferGetFormatDescription(sample));
  const CMItemCount frames = CMSampleBufferGetNumSamples(sample);
  // The size of the buffer list depends on the number of channels.
  size_t list_size = 0;
  CMSampleBufferGetAudioBufferListWithRetainedBlockBuffer(sample, &list_size, nullptr, 0, nullptr,
                                                          nullptr, 0, nullptr);
  std::vector<uint8_t> storage(list_size);
  auto* list = reinterpret_cast<AudioBufferList*>(storage.data());
  CMBlockBufferRef block = nullptr;
  const OSStatus status = CMSampleBufferGetAudioBufferListWithRetainedBlockBuffer(
      sample, nullptr, list, list_size, nullptr, nullptr,
      kCMSampleBufferFlag_AudioBufferList_Assure16ByteAlignment, &block);
  double sum = 0;
  long count = 0;
  const bool is_float = asbd && (asbd->mFormatFlags & kAudioFormatFlagIsFloat);
  if (status == noErr) {
    for (UInt32 b = 0; b < list->mNumberBuffers; ++b) {
      if (is_float) {
        const auto* values = static_cast<const float*>(list->mBuffers[b].mData);
        const size_t n = list->mBuffers[b].mDataByteSize / sizeof(float);
        for (size_t i = 0; i < n; ++i) sum += double(values[i]) * values[i];
        count += n;
      } else if (asbd && asbd->mBitsPerChannel == 16) {
        const auto* values = static_cast<const int16_t*>(list->mBuffers[b].mData);
        const size_t n = list->mBuffers[b].mDataByteSize / sizeof(int16_t);
        for (size_t i = 0; i < n; ++i) sum += (values[i] / 32768.0) * (values[i] / 32768.0);
        count += n;
      }
    }
  }
  if (block) CFRelease(block);
  os_unfair_lock_lock(&_lock);
  if (_format.empty() && asbd) {
    char text[200];
    snprintf(text, sizeof(text), "%.0f Hz, %u channels, %u bits, %s, %s, %u buffers",
             asbd->mSampleRate, asbd->mChannelsPerFrame, asbd->mBitsPerChannel,
             is_float ? "float" : "integer",
             (asbd->mFormatFlags & kAudioFormatFlagIsNonInterleaved) ? "planar" : "interleaved",
             status == noErr ? list->mNumberBuffers : 0);
    _format = text;
  }
  _frames += frames;
  // The age of the end of the packet: how late it arrives.
  const double duration = asbd ? frames / asbd->mSampleRate : 0;
  _ageMs.push_back((now - (time + duration)) * 1000);
  auto& bucket = _buckets[static_cast<int>((time - _start) * 2)];
  bucket.first += sum;
  bucket.second += count;
  os_unfair_lock_unlock(&_lock);
}

- (void)printReport {
  os_unfair_lock_lock(&_lock);
  printf("%s: %s, %ld frames\n", _name.c_str(), _format.empty() ? "no audio" : _format.c_str(),
         _frames);
  std::string line = "  dBFS per 0.5 s:";
  for (const auto& [index, bucket] : _buckets) {
    if (index < 0) continue;
    const double rms = bucket.second ? std::sqrt(bucket.first / bucket.second) : 0;
    char text[40];
    snprintf(text, sizeof(text), " %.1f:%s", index / 2.0,
             rms > 0 ? std::to_string(static_cast<int>(20 * std::log10(rms))).c_str() : "-inf");
    line += text;
  }
  printf("%s\n", line.c_str());
  if (!_ageMs.empty()) {
    std::vector<double> age = _ageMs;
    std::sort(age.begin(), age.end());
    printf("  packet age at arrival (host clock): min %.1f, median %.1f, max %.1f ms, %zu packets\n",
           age.front(), age[age.size() / 2], age.back(), age.size());
  }
  os_unfair_lock_unlock(&_lock);
}
@end

namespace {

NSWindow* g_window;

SCStream* StartAudioStream(SCContentFilter* filter, AudioMeter* meter, dispatch_queue_t queue) {
  SCStreamConfiguration* config = [[SCStreamConfiguration alloc] init];
  config.capturesAudio = YES;
  config.excludesCurrentProcessAudio = NO;
  config.sampleRate = 48000;
  config.channelCount = 2;
  config.width = 2;  // Video cannot be switched off; keep it tiny.
  config.height = 2;
  config.minimumFrameInterval = CMTimeMake(1, 1);
  SCStream* stream = [[SCStream alloc] initWithFilter:filter configuration:config delegate:nil];
  NSError* error = nil;
  [stream addStreamOutput:meter type:SCStreamOutputTypeAudio sampleHandlerQueue:queue error:&error];
  dispatch_semaphore_t done = dispatch_semaphore_create(0);
  [stream startCaptureWithCompletionHandler:^(NSError* e) {
    if (e) printf("audio stream failed: %s\n", e.localizedDescription.UTF8String);
    dispatch_semaphore_signal(done);
  }];
  dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
  return stream;
}

void StopStream(SCStream* stream) {
  dispatch_semaphore_t done = dispatch_semaphore_create(0);
  [stream stopCaptureWithCompletionHandler:^(NSError*) {
    dispatch_semaphore_signal(done);
  }];
  dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
}

// A sine tone of this process on the default output device.
AVAudioEngine* PlayTone(double frequency, double amplitude) {
  AVAudioEngine* engine = [[AVAudioEngine alloc] init];
  AVAudioFormat* format = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:48000 channels:2];
  __block double phase = 0;
  AVAudioSourceNode* node = [[AVAudioSourceNode alloc]
      initWithFormat:format
         renderBlock:^OSStatus(BOOL*, const AudioTimeStamp*, AVAudioFrameCount frames,
                               AudioBufferList* buffers) {
           for (AVAudioFrameCount i = 0; i < frames; ++i) {
             const float value = static_cast<float>(amplitude * std::sin(phase));
             phase += 2 * M_PI * frequency / 48000;
             for (UInt32 b = 0; b < buffers->mNumberBuffers; ++b) {
               static_cast<float*>(buffers->mBuffers[b].mData)[i] = value;
             }
           }
           return noErr;
         }];
  [engine attachNode:node];
  [engine connect:node to:engine.mainMixerNode format:format];
  NSError* error = nil;
  if (![engine startAndReturnError:&error]) {
    printf("tone failed: %s\n", error.localizedDescription.UTF8String);
  }
  return engine;
}

// Writes a 1.5 s 1 kHz tone at -26 dBFS for afplay.
NSString* WriteToneFile() {
  NSString* path = [NSTemporaryDirectory() stringByAppendingPathComponent:@"spike_tone.wav"];
  AVAudioFormat* format = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:48000 channels:2];
  AVAudioPCMBuffer* buffer = [[AVAudioPCMBuffer alloc] initWithPCMFormat:format frameCapacity:72000];
  buffer.frameLength = 72000;
  for (AVAudioFrameCount i = 0; i < 72000; ++i) {
    const float value = static_cast<float>(0.05 * std::sin(2 * M_PI * 1000 * i / 48000));
    buffer.floatChannelData[0][i] = value;
    buffer.floatChannelData[1][i] = value;
  }
  NSError* error = nil;
  AVAudioFile* file = [[AVAudioFile alloc] initForWriting:[NSURL fileURLWithPath:path]
                                                 settings:format.settings
                                                    error:&error];
  [file writeFromBuffer:buffer error:&error];
  return path;
}

}  // namespace

int main() {
  return spike::RunApp(
      [] {
        g_window = spike::ShowWindow(NSMakeRect(300, 300, 320, 200), [[NSView alloc] init]);
      },
      []() -> int {
        usleep(800000);
        SCShareableContent* content = spike::GetShareableContent(nullptr);
        if (!content) return 2;
        SCWindow* own = spike::FindWindow(content, (CGWindowID)g_window.windowNumber);
        dispatch_queue_t queue = dispatch_queue_create("spike.audio", DISPATCH_QUEUE_SERIAL);
        const double start = spike::HostNow();
        AudioMeter* display_meter = [[AudioMeter alloc] initWithName:"display filter" start:start];
        AudioMeter* window_meter = [[AudioMeter alloc] initWithName:"own window filter" start:start];
        AudioMeter* mic_meter = [[AudioMeter alloc] initWithName:"microphone" start:start];

        const double cpu_start = spike::CpuSeconds();
        SCStream* display_stream = StartAudioStream(
            [[SCContentFilter alloc] initWithDisplay:spike::MainDisplay(content)
                                    excludingWindows:@[]],
            display_meter, queue);
        SCStream* window_stream = StartAudioStream(
            [[SCContentFilter alloc] initWithDesktopIndependentWindow:own], window_meter, queue);

        printf("microphone permission: %ld (0 not determined, 2 denied, 3 authorized)\n",
               static_cast<long>([AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio]));
        AVCaptureDevice* mic = [AVCaptureDevice defaultDeviceWithMediaType:AVMediaTypeAudio];
        AVCaptureSession* session = [[AVCaptureSession alloc] init];
        NSError* error = nil;
        AVCaptureDeviceInput* input = mic ? [AVCaptureDeviceInput deviceInputWithDevice:mic
                                                                                  error:&error]
                                          : nil;
        if (input && [session canAddInput:input]) {
          [session addInput:input];
          AVCaptureAudioDataOutput* output = [[AVCaptureAudioDataOutput alloc] init];
          output.audioSettings = @{
            AVFormatIDKey : @(kAudioFormatLinearPCM),
            AVSampleRateKey : @48000,
            AVNumberOfChannelsKey : @2,
            AVLinearPCMBitDepthKey : @32,
            AVLinearPCMIsFloatKey : @YES,
            AVLinearPCMIsNonInterleaved : @NO,
          };
          [output setSampleBufferDelegate:mic_meter queue:queue];
          [session addOutput:output];
          [session startRunning];
          printf("microphone: %s (%s), running %d\n", mic.localizedName.UTF8String,
                 mic.uniqueID.UTF8String, session.running);
        } else {
          printf("microphone not opened: %s\n",
                 error ? error.localizedDescription.UTF8String : "no device");
        }

        NSString* tone_path = WriteToneFile();
        usleep(static_cast<useconds_t>((start + 1 - spike::HostNow()) * 1e6));
        AVAudioEngine* engine = PlayTone(440, 0.05);
        usleep(1500000);
        [engine stop];
        usleep(static_cast<useconds_t>((start + 3.5 - spike::HostNow()) * 1e6));
        pid_t player = 0;
        char* argv[] = {const_cast<char*>("/usr/bin/afplay"),
                        const_cast<char*>(tone_path.UTF8String), nullptr};
        posix_spawn(&player, "/usr/bin/afplay", nullptr, nullptr, argv, environ);
        waitpid(player, nullptr, 0);
        usleep(1000000);

        const double wall = spike::HostNow() - start;
        StopStream(display_stream);
        StopStream(window_stream);
        [session stopRunning];
        printf("CPU %.1f %% of one core for two audio streams and the microphone\n",
               (spike::CpuSeconds() - cpu_start) / wall * 100);
        printf("expected: 440 Hz from this process at 1.0-2.5 s, 1 kHz from afplay at "
               "3.5-5.0 s\n");
        [display_meter printReport];
        [window_meter printReport];
        [mic_meter printReport];
        return 0;
      });
}
