#import <FlutterMacOS/FlutterMacOS.h>

// Registers the channels of desktop_screen_recorder. The work is done by
// DSRChannel in desktop_screen_recorder_core.
@interface DesktopScreenRecorderPlugin : NSObject <FlutterPlugin, FlutterStreamHandler>
@end
