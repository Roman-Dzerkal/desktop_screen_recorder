#include "include/desktop_screen_recorder/desktop_screen_recorder_plugin.h"

#include <flutter_linux/flutter_linux.h>

#include <memory>

#include "src/channel_handler.h"
#include "src/fl_event_sink.h"
#include "src/main_context_dispatcher.h"
#include "src/unsupported_backend.h"

// Connects the ChannelHandler to Flutter. The logic is in src/.

#define DESKTOP_SCREEN_RECORDER_PLUGIN(obj)                                     \
  (G_TYPE_CHECK_INSTANCE_CAST((obj), desktop_screen_recorder_plugin_get_type(), \
                              DesktopScreenRecorderPlugin))

using desktop_screen_recorder::ChannelHandler;

struct _DesktopScreenRecorderPlugin {
  GObject parent_instance;
  ChannelHandler* handler;  // Owned.
};

G_DEFINE_TYPE(DesktopScreenRecorderPlugin, desktop_screen_recorder_plugin, g_object_get_type())

static void desktop_screen_recorder_plugin_dispose(GObject* object) {
  // Stops an active recording and waits for it.
  g_clear_pointer(&DESKTOP_SCREEN_RECORDER_PLUGIN(object)->handler,
                  [](ChannelHandler* handler) { delete handler; });
  G_OBJECT_CLASS(desktop_screen_recorder_plugin_parent_class)->dispose(object);
}

static void desktop_screen_recorder_plugin_class_init(DesktopScreenRecorderPluginClass* klass) {
  G_OBJECT_CLASS(klass)->dispose = desktop_screen_recorder_plugin_dispose;
}

static void desktop_screen_recorder_plugin_init(DesktopScreenRecorderPlugin* self) {
  self->handler = nullptr;
}

static void method_call_cb(FlMethodChannel*, FlMethodCall* method_call, gpointer user_data) {
  // Replies can come later: they keep the call alive.
  std::shared_ptr<FlMethodCall> call(FL_METHOD_CALL(g_object_ref(method_call)), g_object_unref);
  DESKTOP_SCREEN_RECORDER_PLUGIN(user_data)->handler->HandleMethodCall(
      fl_method_call_get_name(method_call), fl_method_call_get_args(method_call),
      [call](FlMethodResponse* response) { fl_method_call_respond(call.get(), response, nullptr); });
}

void desktop_screen_recorder_plugin_register_with_registrar(FlPluginRegistrar* registrar) {
  using namespace desktop_screen_recorder;

  FlBinaryMessenger* messenger = fl_plugin_registrar_get_messenger(registrar);
  auto* plugin = DESKTOP_SCREEN_RECORDER_PLUGIN(
      g_object_new(desktop_screen_recorder_plugin_get_type(), nullptr));
  plugin->handler = new ChannelHandler(
      std::make_unique<MainContextDispatcher>(),
      std::make_unique<FlEventSink>(messenger, "desktop_screen_recorder/states"),
      std::make_shared<const UnsupportedMonitorProvider>(),
      std::make_shared<const UnsupportedWindowProvider>(),
      std::make_shared<const UnsupportedAudioDeviceProvider>(),
      std::make_shared<UnsupportedScreenshotTaker>(), CreateUnsupportedSession);

  g_autoptr(FlStandardMethodCodec) codec = fl_standard_method_codec_new();
  g_autoptr(FlMethodChannel) channel =
      fl_method_channel_new(messenger, "desktop_screen_recorder", FL_METHOD_CODEC(codec));
  fl_method_channel_set_method_call_handler(channel, method_call_cb, plugin, g_object_unref);
}
