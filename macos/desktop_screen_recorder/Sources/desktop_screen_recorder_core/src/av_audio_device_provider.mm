#include "av_audio_device_provider.h"

#import <AVFoundation/AVFoundation.h>

namespace desktop_screen_recorder {

std::vector<AudioDeviceInfo> AvAudioDeviceProvider::List() const {
  @autoreleasepool {
    AVCaptureDeviceDiscoverySession* discovery = [AVCaptureDeviceDiscoverySession
        discoverySessionWithDeviceTypes:@[ AVCaptureDeviceTypeMicrophone, AVCaptureDeviceTypeExternal ]
                              mediaType:AVMediaTypeAudio
                               position:AVCaptureDevicePositionUnspecified];
    NSString* default_id = [AVCaptureDevice defaultDeviceWithMediaType:AVMediaTypeAudio].uniqueID;
    std::vector<AudioDeviceInfo> devices;
    for (AVCaptureDevice* device in discovery.devices) {
      if (!device.connected) continue;
      // The private aggregate devices Core Audio makes for an AVAudioEngine
      // of this process (CADefaultDeviceAggregate-<pid>-<n>) are no
      // microphones of their own.
      if ([device.uniqueID hasPrefix:@"CADefaultDeviceAggregate-"]) continue;
      AudioDeviceInfo info{device.uniqueID.UTF8String ?: "", device.localizedName.UTF8String ?: "",
                           static_cast<bool>([device.uniqueID isEqualToString:default_id])};
      if (info.is_default) {
        devices.insert(devices.begin(), std::move(info));
      } else {
        devices.push_back(std::move(info));
      }
    }
    return devices;
  }
}

}  // namespace desktop_screen_recorder
