#include "stream_source.h"

#include <string>

#include "gst_pipeline.h"

namespace desktop_screen_recorder {

namespace {

GstElementPtr MakePipeWireSource() {
  EnsureGStreamerStarted();
  return MakeGstElement("pipewiresrc", "gstreamer1.0-pipewire", ErrorCode::kCaptureUnavailable);
}

}  // namespace

void PipeWireStreamSource::EnsureAvailable() const { MakePipeWireSource(); }

GstElementPtr PipeWireStreamSource::Create(const IScreenCastSession& session) const {
  GstElementPtr source = MakePipeWireSource();
  // The element duplicates the descriptor.
  g_object_set(source.get(), "fd", session.pipewire_fd(), "path",
               std::to_string(session.node_id()).c_str(), "do-timestamp", TRUE, nullptr);
  return source;
}

}  // namespace desktop_screen_recorder
