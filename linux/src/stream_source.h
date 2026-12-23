#ifndef DESKTOP_SCREEN_RECORDER_STREAM_SOURCE_H_
#define DESKTOP_SCREEN_RECORDER_STREAM_SOURCE_H_

#include "gst_ptr.h"
#include "screen_cast.h"

namespace desktop_screen_recorder {

// Creates the GStreamer element that reads the video of a screen cast.
class IStreamSource {
 public:
  virtual ~IStreamSource() = default;

  // Throws RecorderErrorException if the element is not installed. Call it
  // before the user is asked anything.
  virtual void EnsureAvailable() const = 0;

  // |session| must outlive the element.
  virtual GstElementPtr Create(const IScreenCastSession& session) const = 0;
};

// Reads it with pipewiresrc.
class PipeWireStreamSource final : public IStreamSource {
 public:
  void EnsureAvailable() const override;
  GstElementPtr Create(const IScreenCastSession& session) const override;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_STREAM_SOURCE_H_
