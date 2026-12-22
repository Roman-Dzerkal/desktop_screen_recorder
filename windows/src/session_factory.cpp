#include "session_factory.h"

#include "audio_file_writer_factory.h"
#include "audio_recorder.h"
#include "fallback_video_encoder.h"
#include "mf_gpu_video_encoder.h"
#include "mf_video_encoder.h"
#include "recording_session.h"
#include "video_processor_scaler.h"
#include "wasapi_audio_source.h"

namespace desktop_screen_recorder {

namespace {

std::vector<std::unique_ptr<IAudioSource>> CreateAudioSources(const AudioCaptureOptions& options) {
  std::vector<std::unique_ptr<IAudioSource>> sources;
  if (options.system_audio) sources.push_back(WasapiAudioSource::SystemOutput());
  if (options.microphone) {
    sources.push_back(WasapiAudioSource::Microphone(options.microphone->device_id));
  }
  if (sources.empty()) {
    throw RecorderErrorException(ErrorCode::kAudioUnavailable, "No audio source was selected.");
  }
  return sources;
}

// Software H.264 unless the caller opts in. With the opt-in, NV12 textures go
// to the GPU's hardware encoder without leaving the GPU; if it cannot be used
// (no hardware encoder, BGRA frames), the software encoder takes over. The
// Sink Writer is never left to drive a hardware encoder: with the NVIDIA MFT
// it leaked ~8 OS handles per recording.
std::unique_ptr<IMediaEncoder> CreateEncoder(const winrt::com_ptr<ID3D11Device>& device,
                                             bool hardware) {
  auto software = [device] {
    return std::make_unique<MfVideoEncoder>(device, /*allow_hardware=*/false);
  };
  if (!hardware) return software();
  return std::make_unique<FallbackVideoEncoder>(std::make_unique<MfGpuVideoEncoder>(device),
                                                software);
}

}  // namespace

WgcSessionFactory::WgcSessionFactory(std::shared_ptr<CapturePlanner> planner,
                                     AudioSourceFactory audio)
    : planner_(std::move(planner)), audio_(audio ? std::move(audio) : CreateAudioSources) {}

WgcSessionFactory::WgcSessionFactory(std::shared_ptr<const IMonitorProvider> monitors)
    : WgcSessionFactory(std::make_shared<CapturePlanner>(std::move(monitors))) {}

std::unique_ptr<IRecordingSession> WgcSessionFactory::Create(const RecordingOptions& options) {
  auto device = planner_->Device();
  CapturePlan plan =
      planner_->Plan(options.source, CaptureOptions{options.show_cursor, options.show_border});
  // NV12 converted on the GPU: 2.7x less data read back per frame and no
  // color conversion on the CPU. BGRA (converted by the Sink Writer) when the
  // GPU cannot output NV12.
  const PixelFormat format = CanOutputNv12(device.get()) ? PixelFormat::kNv12 : PixelFormat::kBgra;
  auto processor = CreateFrameProcessor(device, plan, options.resolution, format);
  std::unique_ptr<IMediaEncoder> encoder = CreateEncoder(device, options.hardware_encoder);
  std::unique_ptr<AudioRecorder> audio;
  if (options.audio) audio = std::make_unique<AudioRecorder>(audio_(*options.audio));
  std::unique_ptr<IAudioFileWriter> audio_file;
  if (options.audio && !options.audio->separate_audio_path.empty()) {
    audio_file = CreateAudioFileWriter(options.audio->separate_audio_path);
  }
  IAudioSink* audio_sink = encoder.get();
  return std::make_unique<RecordingSession>(std::move(plan.capture), std::move(encoder), device,
                                            std::move(processor), std::move(audio), audio_sink,
                                            std::move(audio_file));
}

}  // namespace desktop_screen_recorder
