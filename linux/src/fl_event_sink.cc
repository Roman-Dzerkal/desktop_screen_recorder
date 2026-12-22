#include "fl_event_sink.h"

#include "channel_codec.h"

namespace desktop_screen_recorder {

FlEventSink::FlEventSink(FlBinaryMessenger* messenger, const char* channel_name) {
  g_autoptr(FlStandardMethodCodec) codec = fl_standard_method_codec_new();
  channel_ = fl_event_channel_new(messenger, channel_name, FL_METHOD_CODEC(codec));
  fl_event_channel_set_stream_handlers(channel_, OnListen, OnCancel, this, nullptr);
}

FlEventSink::~FlEventSink() {
  // The messenger may keep the channel: it must not call back into |this|.
  fl_event_channel_set_stream_handlers(channel_, nullptr, nullptr, nullptr, nullptr);
  g_object_unref(channel_);
}

void FlEventSink::Send(FlValue* event) {
  if (listening_) fl_event_channel_send(channel_, event, nullptr, nullptr);
}

void FlEventSink::SendError(const RecorderError& error) {
  if (!listening_) return;
  fl_event_channel_send_error(channel_, ErrorCodeName(error.code), error.message.c_str(),
                              ErrorDetails(error).get(), nullptr, nullptr);
}

FlMethodErrorResponse* FlEventSink::OnListen(FlEventChannel*, FlValue*, gpointer self) {
  static_cast<FlEventSink*>(self)->listening_ = true;
  return nullptr;
}

FlMethodErrorResponse* FlEventSink::OnCancel(FlEventChannel*, FlValue*, gpointer self) {
  static_cast<FlEventSink*>(self)->listening_ = false;
  return nullptr;
}

}  // namespace desktop_screen_recorder
