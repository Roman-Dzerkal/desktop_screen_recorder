#ifndef DESKTOP_SCREEN_RECORDER_HARDWARE_H264_ENCODER_H_
#define DESKTOP_SCREEN_RECORDER_HARDWARE_H264_ENCODER_H_

#include <windows.h>
#include <unknwn.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mftransform.h>

#include <winrt/base.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <string>

namespace desktop_screen_recorder {

struct HardwareH264Config {
  uint32_t width;   // Even.
  uint32_t height;  // Even.
  uint32_t fps;
  uint32_t bitrate;  // Bits per second.
};

// Drives a hardware H.264 encoder MFT (NVIDIA, AMD, Intel: whichever Media
// Foundation lists first that accepts the format) in its asynchronous mode.
// Input: NV12 D3D11 textures of the device behind |device_manager|, BT.709
// studio range. Output: H.264 samples.
//
// Driving the MFT ourselves instead of through the Sink Writer matters: the
// Sink Writer leaked ~8 OS handles per recording with the NVIDIA MFT, this
// leaks none (0.5.0 spike, zero_copy_spike_test.cpp).
//
// Used from one thread at a time.
class HardwareH264Encoder {
 public:
  using OutputHandler = std::function<void(IMFSample* sample)>;

  // Throws RecorderErrorException(kEncoderUnavailable) if no hardware H.264
  // encoder takes the configuration.
  HardwareH264Encoder(IMFDXGIDeviceManager* device_manager, const HardwareH264Config& config);
  ~HardwareH264Encoder();

  HardwareH264Encoder(const HardwareH264Encoder&) = delete;
  HardwareH264Encoder& operator=(const HardwareH264Encoder&) = delete;

  // The H.264 media type of the output, for a muxer.
  winrt::com_ptr<IMFMediaType> OutputType() const;

  // Friendly name of the encoder MFT, e.g. "NVIDIA H.264 Encoder MFT".
  const std::wstring& name() const { return name_; }

  // Waits until the encoder takes input, passing finished H.264 samples to
  // |on_output| meanwhile, then gives it |input|.
  // Throws RecorderErrorException(kRecordingFailed).
  void Encode(IMFSample* input, const OutputHandler& on_output);

  // Encodes everything given so far and passes it to |on_output|. No input
  // can follow. Throws RecorderErrorException(kRecordingFailed).
  void Drain(const OutputHandler& on_output);

 private:
  class EventQueue;

  // Tries one encoder. Returns false if it does not take the configuration.
  bool TryActivate(IMFActivate* activate, IMFDXGIDeviceManager* device_manager,
                   const HardwareH264Config& config);
  void Shutdown();
  // Handles events until one of type |wanted| comes. Output events are
  // handled on the way.
  void WaitFor(MediaEventType wanted, const OutputHandler& on_output);
  void ProcessOutput(const OutputHandler& on_output);

  winrt::com_ptr<IMFActivate> activate_;
  winrt::com_ptr<IMFTransform> transform_;
  winrt::com_ptr<EventQueue> events_;
  std::wstring name_;
  bool provides_samples_ = false;
  DWORD output_buffer_size_ = 0;
  // NeedInput events received but not yet answered with input.
  int pending_input_requests_ = 0;
  bool streaming_ = false;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_HARDWARE_H264_ENCODER_H_
