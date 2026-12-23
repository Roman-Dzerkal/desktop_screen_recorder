#import "desktop_screen_recorder/DesktopScreenRecorderPlugin.h"

#import "desktop_screen_recorder_core/DSRChannel.h"

namespace {

// A DSRChannel value as Flutter expects it.
id ToFlutterValue(id value) {
  if (value == DSRMethodNotImplemented) return FlutterMethodNotImplemented;
  if ([value isKindOfClass:[DSRChannelError class]]) {
    DSRChannelError* error = value;
    return [FlutterError errorWithCode:error.code message:error.message details:error.details];
  }
  return value;
}

}  // namespace

@implementation DesktopScreenRecorderPlugin {
  DSRChannel* _channel;
}

+ (void)registerWithRegistrar:(NSObject<FlutterPluginRegistrar>*)registrar {
  DesktopScreenRecorderPlugin* instance = [[DesktopScreenRecorderPlugin alloc] init];
  FlutterMethodChannel* methods =
      [FlutterMethodChannel methodChannelWithName:@"desktop_screen_recorder"
                                  binaryMessenger:registrar.messenger];
  [registrar addMethodCallDelegate:instance channel:methods];
  FlutterEventChannel* states =
      [FlutterEventChannel eventChannelWithName:@"desktop_screen_recorder/states"
                                binaryMessenger:registrar.messenger];
  [states setStreamHandler:instance];
}

- (instancetype)init {
  if ((self = [super init])) _channel = [[DSRChannel alloc] init];
  return self;
}

- (void)handleMethodCall:(FlutterMethodCall*)call result:(FlutterResult)result {
  [_channel handleMethodCall:call.method
                   arguments:call.arguments
                       reply:^(id value) {
                         result(ToFlutterValue(value));
                       }];
}

- (FlutterError*)onListenWithArguments:(id)arguments eventSink:(FlutterEventSink)events {
  _channel.eventSink = ^(id event) {
    events(ToFlutterValue(event));
  };
  return nil;
}

- (FlutterError*)onCancelWithArguments:(id)arguments {
  _channel.eventSink = nil;
  return nil;
}

- (void)detachFromEngineForRegistrar:(NSObject<FlutterPluginRegistrar>*)registrar {
  // Finalizes an active recording before the engine goes away.
  [_channel close];
}

@end
