#ifndef DESKTOP_SCREEN_RECORDER_GST_PTR_H_
#define DESKTOP_SCREEN_RECORDER_GST_PTR_H_

#include <gst/gst.h>

#include <memory>

namespace desktop_screen_recorder {

// Owning pointers for GStreamer types.
struct GstUnref {
  void operator()(GstBuffer* buffer) const { gst_buffer_unref(buffer); }
  void operator()(GstCaps* caps) const { gst_caps_unref(caps); }
  void operator()(GstSample* sample) const { gst_sample_unref(sample); }
  void operator()(GstMessage* message) const { gst_message_unref(message); }
  void operator()(GstElement* element) const { gst_object_unref(element); }
  void operator()(GstBufferPool* pool) const { gst_object_unref(pool); }
};

using GstBufferPtr = std::unique_ptr<GstBuffer, GstUnref>;
using GstCapsPtr = std::unique_ptr<GstCaps, GstUnref>;
using GstSamplePtr = std::unique_ptr<GstSample, GstUnref>;
using GstMessagePtr = std::unique_ptr<GstMessage, GstUnref>;
using GstElementPtr = std::unique_ptr<GstElement, GstUnref>;
using GstBufferPoolPtr = std::unique_ptr<GstBufferPool, GstUnref>;

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_GST_PTR_H_
