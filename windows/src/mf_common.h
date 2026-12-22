#ifndef DESKTOP_SCREEN_RECORDER_MF_COMMON_H_
#define DESKTOP_SCREEN_RECORDER_MF_COMMON_H_

#include <windows.h>
#include <unknwn.h>
#include <mfapi.h>
#include <mfidl.h>  // Must precede mfreadwrite.h.
#include <mfreadwrite.h>

#include <winrt/base.h>

#include "audio_sink.h"
#include "hresult_errors.h"
#include "pcm16.h"

// Helpers shared by the Media Foundation writers.
namespace desktop_screen_recorder {

// Starts Media Foundation once for the whole process and never shuts it
// down: the Sink Writer releases its internals asynchronously after
// Finalize(), and an MFShutdown() per recording leaked ~24 handles each time.
// Throws RecorderErrorException(kEncoderUnavailable).
void EnsureMediaFoundationStarted();

// Adds an AAC stream that takes 16-bit PCM to |writer|.
HRESULT AddAacStream(IMFSinkWriter* writer, const AudioStreamConfig& config, DWORD* stream_index);

// A sample holding |frames| frames as 16-bit PCM. Throws
// RecorderErrorException(kRecordingFailed).
winrt::com_ptr<IMFSample> CreatePcm16Sample(const float* samples, uint32_t frames,
                                            int64_t timestamp_hns,
                                            const AudioStreamConfig& config);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MF_COMMON_H_
