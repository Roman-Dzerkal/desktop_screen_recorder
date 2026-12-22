#include "gst_pipeline.h"

#include <cerrno>
#include <string>
#include <utility>

namespace desktop_screen_recorder {

namespace {

RecorderError ErrorFromMessage(GstMessage* message) {
  GError* error = nullptr;
  gst_message_parse_error(message, &error, nullptr);
  RecorderError result{ErrorCode::kRecordingFailed, error->message, std::nullopt};
  if (g_error_matches(error, GST_RESOURCE_ERROR, GST_RESOURCE_ERROR_NO_SPACE_LEFT)) {
    result.hresult = ENOSPC;
  }
  g_error_free(error);
  return result;
}

}  // namespace

void EnsureGStreamerStarted() {
  GError* error = nullptr;
  if (gst_init_check(nullptr, nullptr, &error)) return;
  std::string message = "GStreamer could not be started";
  if (error) message += std::string(": ") + error->message;
  g_clear_error(&error);
  throw RecorderErrorException(ErrorCode::kRecordingFailed, message + ".");
}

GstElementPtr MakeGstElement(const char* factory, const char* package, ErrorCode missing) {
  GstElement* element = gst_element_factory_make(factory, nullptr);
  if (!element) {
    throw RecorderErrorException(missing, std::string("The GStreamer element \"") + factory +
                                              "\" was not found. Install the package " + package +
                                              ".");
  }
  gst_object_ref_sink(element);
  return GstElementPtr(element);
}

GstPipeline::GstPipeline(std::initializer_list<GstElement*> elements, ErrorHandler on_error)
    : pipeline_(gst_pipeline_new(nullptr)), on_error_(std::move(on_error)) {
  gst_object_ref_sink(pipeline_.get());
  GstElement* previous = nullptr;
  for (GstElement* element : elements) {
    gst_bin_add(GST_BIN(pipeline_.get()), element);
    if (previous && !gst_element_link(previous, element)) {
      throw RecorderErrorException(ErrorCode::kRecordingFailed,
                                   "GStreamer elements could not be linked.");
    }
    previous = element;
  }
  GstBus* bus = gst_element_get_bus(pipeline_.get());
  gst_bus_set_sync_handler(bus, OnMessage, this, nullptr);
  gst_object_unref(bus);
}

GstPipeline::~GstPipeline() { Stop(); }

void GstPipeline::Play() {
  if (gst_element_set_state(pipeline_.get(), GST_STATE_PLAYING) != GST_STATE_CHANGE_FAILURE) return;
  throw RecorderErrorException(error().value_or(RecorderError{
      ErrorCode::kRecordingFailed, "The GStreamer pipeline could not be started.", std::nullopt}));
}

void GstPipeline::Stop() { gst_element_set_state(pipeline_.get(), GST_STATE_NULL); }

std::optional<RecorderError> GstPipeline::error() const {
  std::lock_guard lock(mutex_);
  return error_;
}

bool GstPipeline::WaitForEnd(std::chrono::milliseconds timeout) {
  std::unique_lock lock(mutex_);
  return ended_.wait_for(lock, timeout, [this] { return end_of_stream_ || error_; });
}

GstBusSyncReply GstPipeline::OnMessage(GstBus*, GstMessage* message, gpointer user_data) {
  // A handler that drops a message owns it. Messages refer to their element,
  // so a leaked one would keep the whole pipeline.
  const GstMessagePtr owned(message);
  auto* self = static_cast<GstPipeline*>(user_data);
  if (GST_MESSAGE_TYPE(message) == GST_MESSAGE_EOS) {
    std::lock_guard lock(self->mutex_);
    self->end_of_stream_ = true;
    self->ended_.notify_all();
  } else if (GST_MESSAGE_TYPE(message) == GST_MESSAGE_ERROR) {
    const RecorderError error = ErrorFromMessage(message);
    {
      std::lock_guard lock(self->mutex_);
      if (self->error_) return GST_BUS_DROP;  // A consequence of the first one.
      self->error_ = error;
      self->ended_.notify_all();
    }
    if (self->on_error_) self->on_error_(error);
  }
  return GST_BUS_DROP;
}

}  // namespace desktop_screen_recorder
