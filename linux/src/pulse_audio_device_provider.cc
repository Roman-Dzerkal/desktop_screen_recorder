#include "pulse_audio_device_provider.h"

#include <gst/gst.h>

#include <algorithm>
#include <memory>
#include <string_view>

#include "gst_pipeline.h"

namespace desktop_screen_recorder {

namespace {

struct Unref {
  void operator()(gpointer object) const { gst_object_unref(object); }
};
struct FreeStructure {
  void operator()(GstStructure* structure) const { gst_structure_free(structure); }
};

std::string TakeString(gchar* text) {
  const std::string result = text ? text : "";
  g_free(text);
  return result;
}

}  // namespace

std::vector<AudioDeviceInfo> PulseAudioDeviceProvider::List() const {
  EnsureGStreamerStarted();
  const std::unique_ptr<GstDeviceProvider, Unref> provider(
      gst_device_provider_factory_get_by_name("pulsedeviceprovider"));
  // It knows the default device only once it was started.
  if (!provider || !gst_device_provider_start(provider.get())) return {};
  GList* devices = gst_device_provider_get_devices(provider.get());
  std::vector<AudioDeviceInfo> result;
  for (GList* item = devices; item; item = item->next) {
    GstDevice* device = GST_DEVICE(item->data);
    const std::unique_ptr<GstStructure, FreeStructure> properties(
        gst_device_get_properties(device));
    const gchar* kind =
        properties ? gst_structure_get_string(properties.get(), "device.class") : nullptr;
    if (!gst_device_has_classes(device, "Audio/Source") ||
        std::string_view(kind ? kind : "") == "monitor") {
      continue;
    }
    gchar* id = nullptr;
    g_object_get(device, "internal-name", &id, nullptr);
    gboolean is_default = FALSE;
    if (properties) gst_structure_get_boolean(properties.get(), "is-default", &is_default);
    result.push_back({TakeString(id), TakeString(gst_device_get_display_name(device)),
                      is_default != FALSE});
  }
  g_list_free_full(devices, gst_object_unref);
  gst_device_provider_stop(provider.get());
  std::stable_partition(result.begin(), result.end(),
                        [](const AudioDeviceInfo& device) { return device.is_default; });
  return result;
}

}  // namespace desktop_screen_recorder
